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

#include <stdint.h>
#include <homectrl_common.h>

#ifndef TWI_TEMP_H
#define TWI_TEMP_H

/* sensor modes reported by twi_temp_init() */
#define SENSOR_NONE    0
#define SENSOR_1WIRE   1
#define SENSOR_BME280  2

/* @description auto-detect the attached sensor at startup: probe the I2C
 * bus for a BME280; if found, init it and announce via dbg_str packet.
 * Returns SENSOR_BME280, or SENSOR_1WIRE (caller must then run
 * ow_temp_init()).
 */
uint8_t twi_temp_init(homectrl_ctx_t *ctx);

/* @description poll the BME280 every HOMECTRL_TEMP_MEAS_INTERVAL seconds,
 * mirroring the ow_temp_tick() cadence. No-op unless BME280 is active.
 */
void twi_temp_tick(homectrl_ctx_t *ctx);

#endif /* ifndef TWI_TEMP_H */