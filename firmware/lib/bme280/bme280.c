/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Sören Heisrath <hctrl _47_ ms _d07_ 3dots _d07_ de>
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

/*
 * bme280.c - BME280 driver, integer compensation per Bosch BME280 datasheet
 * (Q-format integer arithmetic, no float - the AVR has no FPU).
 *
 * Register map (BME280):
 *   0xD0 chip id (0x60)
 *   0x88..0x9F calibration (dig_T1..dig_T3, dig_P1..dig_P9), 0xA1 dig_H1
 *   0xE1..0xE7 calibration (dig_H2..dig_H6)
 *   0xF2 ctrl_hum, 0xF4 ctrl_meas, 0xF5 config
 *   0xF7..0xFE raw data (pres, temp, hum)
 */

#include <stdint.h>
#include <string.h>

#include "bme280.h"
#include <twi_master.h>

/* registers */
#define BME280_REG_ID         0xD0
#define BME280_REG_CALIB      0x88   /* 24 bytes: 0x88..0x9F (T1..P9) */
#define BME280_REG_CALIB_H1   0xA1   /* dig_H1 (0xA0 is a gap) */
#define BME280_REG_CALIB2     0xE1   /* 7 bytes:  0xE1..0xE7 */
#define BME280_REG_CTRL_HUM   0xF2
#define BME280_REG_CTRL_MEAS  0xF4
#define BME280_REG_CONFIG     0xF5
#define BME280_REG_DATA       0xF7   /* 8 bytes */

/* ctrl_meas: osrs_t x16 (101), osrs_p x16 (101), mode set per call */
#define BME280_OSRS_T_P_X16   ((0x05 << 5) | (0x05 << 2))
#define BME280_MODE_SLEEP     0x00
#define BME280_MODE_FORCED    0x01
/* ctrl_hum: osrs_h x16 */
#define BME280_CTRL_HUM_X16      0x05
/* config: standby 0.5 ms, filter off */
#define BME280_CONFIG_DFLT       0x00

typedef struct
{
	uint8_t addr;

	uint16_t dig_T1;
	int16_t  dig_T2;
	int16_t  dig_T3;

	uint16_t dig_P1;
	int16_t  dig_P2;
	int16_t  dig_P3;
	int16_t  dig_P4;
	int16_t  dig_P5;
	int16_t  dig_P6;
	int16_t  dig_P7;
	int16_t  dig_P8;
	int16_t  dig_P9;

	uint8_t  dig_H1;
	int16_t  dig_H2;
	uint8_t  dig_H3;
	int16_t  dig_H4;   /* 12-bit signed */
	int16_t  dig_H5;   /* 12-bit signed */
	int8_t   dig_H6;
} bme280_calib_t;

static bme280_calib_t calib;
static int32_t t_fine;

/* --- low level I2C helpers --------------------------------------- */

static uint8_t bme280_read_regs(uint8_t reg, uint8_t *buf, uint8_t len)
{
	if (tw_master_transmit(calib.addr, &reg, 1, false) != SUCCESS)
		return 0;
	/* separate START after STOP - the BME280 keeps the register pointer */
	if (tw_master_receive(calib.addr, buf, len) != SUCCESS)
		return 0;
	return 1;
}

static uint8_t bme280_write_reg(uint8_t reg, uint8_t val)
{
	uint8_t d[2];
	d[0] = reg;
	d[1] = val;
	return (tw_master_transmit(calib.addr, d, 2, false) == SUCCESS);
}

/* --- Bosch integer compensation ----------------------------------- */

/* returns temperature in 0.01 degC, sets t_fine (needed by pres/hum) */
static int32_t bme280_comp_temp(int32_t adc_T)
{
	int32_t var1, var2;

	var1 = ((((adc_T >> 3) - ((int32_t)calib.dig_T1 << 1))) *
	        ((int32_t)calib.dig_T2)) >> 11;
	var2 = (((((adc_T >> 4) - ((int32_t)calib.dig_T1)) *
	         ((adc_T >> 4) - ((int32_t)calib.dig_T1))) >> 12) *
	        ((int32_t)calib.dig_T3)) >> 14;

	t_fine = var1 + var2;

	return (t_fine * 5 + 128) >> 8;
}

/* returns pressure in Pa (32-bit fixed point, doc/bme280-i2c.md §7) */
static uint32_t bme280_comp_pres(int32_t adc_P)
{
	int32_t var1, var2;
	uint32_t p;

	var1 = (((int32_t)t_fine) >> 1) - (int32_t)64000;
	var2 = (((var1 >> 2) * (var1 >> 2)) >> 11) * ((int32_t)calib.dig_P6);
	var2 = var2 + ((var1 * ((int32_t)calib.dig_P5)) << 1);
	var2 = (var2 >> 2) + (((int32_t)calib.dig_P4) << 16);
	var1 = (((calib.dig_P3 * (((var1 >> 2) * (var1 >> 2)) >> 13)) >> 3) +
	        ((((int32_t)calib.dig_P2) * var1) >> 1)) >> 18;
	var1 = ((((32768 + var1)) * ((int32_t)calib.dig_P1)) >> 15);

	if (var1 == 0)
		return 0; /* avoid division by zero */

	p = (((uint32_t)((int32_t)1048576) - adc_P) - (var2 >> 12)) * 3125;
	if (p < (uint32_t)0x80000000)
		p = (p << 1) / ((uint32_t)var1);
	else
		p = (p / (uint32_t)var1) * 2;

	var1 = (((int32_t)calib.dig_P9) *
	        ((int32_t)(((p >> 3) * (p >> 3)) >> 13))) >> 12;
	var2 = (((int32_t)(p >> 2)) * ((int32_t)calib.dig_P8)) >> 13;

	return p + ((var1 + var2 + calib.dig_P7) >> 4);
}

/* returns humidity, Q22.10 (divide by 1024 for %RH) */
static uint32_t bme280_comp_hum(int32_t adc_H)
{
	int32_t var1;

	var1 = (t_fine - ((int32_t)76800));
	var1 = (((((adc_H << 14) - (((int32_t)calib.dig_H4) << 20) -
	         (((int32_t)calib.dig_H5) * var1)) + ((int32_t)16384)) >> 15) *
	       (((((((var1 * ((int32_t)calib.dig_H6)) >> 10) *
	         (((var1 * ((int32_t)calib.dig_H3)) >> 11) + ((int32_t)32768))) >> 10) +
	         ((int32_t)2097152)) * ((int32_t)calib.dig_H2) + 8192) >> 14));
	var1 = (var1 - (((((var1 >> 15) * (var1 >> 15)) >> 7) *
	        ((int32_t)calib.dig_H1)) >> 4));

	if (var1 < 0)
		var1 = 0;
	if (var1 > 419430400)
		var1 = 419430400;

	return (uint32_t)(var1 >> 12);
}

/* --- public API ---------------------------------------------------- */

uint8_t bme280_probe(uint8_t *addr)
{
	uint8_t addrs[2] = { BME280_ADDR_SDO_LOW, BME280_ADDR_SDO_HIGH };
	uint8_t id;
	uint8_t i;

	for (i = 0; i < 2; i++)
	{
		calib.addr = addrs[i];

		if (!bme280_read_regs(BME280_REG_ID, &id, 1))
			continue;

		if (id == BME280_CHIP_ID)
		{
			*addr = calib.addr;
			return 1;
		}
	}

	return 0;
}

uint8_t bme280_init(uint8_t addr)
{
	uint8_t c;
	uint8_t buf[7];

	calib.addr = addr;

	/* sanity: chip id */
	if (!bme280_read_regs(BME280_REG_ID, &c, 1) || c != BME280_CHIP_ID)
		return 0;

	/* calibration block 1: 0x88..0x9F = dig_T1..dig_P9 (24 bytes);
	 * note the 1-byte gap at 0xA0 before dig_H1. */
	if (!bme280_read_regs(BME280_REG_CALIB, (uint8_t *)&calib.dig_T1, 24))
		return 0;
	if (!bme280_read_regs(BME280_REG_CALIB_H1, &calib.dig_H1, 1))
		return 0;

	/* calibration block 2: 0xE1..0xE7 (7 bytes), read into a scratch buf
	 * because dig_H4/H5 need the sign-extension trick. */
	if (!bme280_read_regs(BME280_REG_CALIB2, buf, 7))
		return 0;

	calib.dig_H2 = (int16_t)(((uint16_t)buf[1] << 8) | buf[0]);
	calib.dig_H3 = buf[2];
	/* doc §7: dig_H4 = 0xE4[11:4] | 0xE5[3:0], dig_H5 = 0xE6[11:4] | 0xE5[7:4];
	 * both are 12-bit signed. (int8)x << 4 sign-extends bit 11 into int16. */
	calib.dig_H4 = (int16_t)(((int8_t)buf[3] << 4) | (buf[4] & 0x0F));
	calib.dig_H5 = (int16_t)(((int8_t)buf[5] << 4) | ((buf[4] >> 4) & 0x0F));
	calib.dig_H6 = (int8_t)buf[6];

	/* configure while still in sleep mode (doc §4): config, then ctrl_hum,
	 * then ctrl_meas last (commits ctrl_hum). Stay in sleep until trigger. */
	if (!bme280_write_reg(BME280_REG_CONFIG, BME280_CONFIG_DFLT))
		return 0;
	if (!bme280_write_reg(BME280_REG_CTRL_HUM, BME280_CTRL_HUM_X16))
		return 0;
	if (!bme280_write_reg(BME280_REG_CTRL_MEAS, BME280_OSRS_T_P_X16 | BME280_MODE_SLEEP))
		return 0;

	return 1;
}

void bme280_trigger(void)
{
	/* forced mode: one conversion, then back to sleep */
	bme280_write_reg(BME280_REG_CTRL_MEAS, BME280_OSRS_T_P_X16 | BME280_MODE_FORCED);
}

uint8_t bme280_read(int16_t *temp, uint16_t *hum, uint16_t *pres)
{
	uint8_t d[8];
	int32_t adc_T, adc_P, adc_H;
	int32_t t;
	uint32_t h, p;

	if (!bme280_read_regs(BME280_REG_DATA, d, 8))
		return 0;

	adc_P = ((int32_t)d[0] << 12) | ((int32_t)d[1] << 4) | ((int32_t)(d[2] >> 4));
	adc_T = ((int32_t)d[3] << 12) | ((int32_t)d[4] << 4) | ((int32_t)(d[5] >> 4));
	adc_H = ((int32_t)d[6] << 8) | ((int32_t)d[7]);

	t = bme280_comp_temp(adc_T);   /* 0.01 degC */
	p = bme280_comp_pres(adc_P);   /* Pa */
	h = bme280_comp_hum(adc_H);    /* Q22.10 %RH*1024 */

	/* scale to homectrl packet units */
	*temp = (int16_t)((t * 16) / 100);          /* 1/16 degC */
	*pres = (uint16_t)(p / 10);                 /* 0.1 hPa  */
	*hum  = (uint16_t)((h * 10) / 1024);        /* 0.1 %RH  */

	return 1;
}