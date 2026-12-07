/*
 * bme280.h - Bosch BME280 (temp/humidity/pressure) driver for AVR,
 * integer-only compensation (no float). Built on the avr-i2c-library
 * twi_master API.
 */

#ifndef BME280_H
#define BME280_H

#include <stdint.h>

/* I2C addresses depending on SDO strap */
#define BME280_ADDR_SDO_LOW   0x76
#define BME280_ADDR_SDO_HIGH  0x77

/* chip id register value */
#define BME280_CHIP_ID        0x60

/* @description probe the I2C bus for a BME280. On success stores the
 * found address in *addr and returns 1, else 0.
 */
uint8_t bme280_probe(uint8_t *addr);

/* @description read calibration data and configure the sensor.
 * Returns 1 on success.
 */
uint8_t bme280_init(uint8_t addr);

/* @description start a single forced-mode measurement. The conversion
 * takes < 50 ms at x2 oversampling; read back after that.
 */
void bme280_trigger(void);

/* @description read + compensate the last measurement.
 * @param temp temperature in 1/16 degC (matches homectrl 1wire scaling)
 * @param hum  humidity in 0.1 %RH
 * @param pres pressure in 0.1 hPa
 * Returns 1 on success, 0 on I2C / sanity failure.
 */
uint8_t bme280_read(int16_t *temp, uint16_t *hum, uint16_t *pres);

#endif /* BME280_H */