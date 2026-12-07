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