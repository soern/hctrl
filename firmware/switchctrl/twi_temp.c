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

#include "twi_temp.h"

#include <string.h>

#include "bme280.h"
#include "homectrl.h"
#include <homectrl_common.h>
#include <protocol.h>
#include <twi_master.h>
#include "time.h"

static uint8_t bme280_active = 0;

/* announce the detected sensor on the bus (dbg_str, visible to the logger) */
static void twi_announce(homectrl_ctx_t *ctx, const char *s)
{
	homectrl_pkt_dbg_str_t pkt;
	uint8_t n = strlen(s);

	if (n > sizeof(pkt.data))
		n = sizeof(pkt.data);

	pkt.len = n;
	memcpy(pkt.data, s, n);

	homectrl_finalize_packet (ctx, (homectrl_hdr_t *) &pkt, ha_type_dbg_str);
	homectrl_tx_packet ((uint8_t *) &pkt, sizeof(pkt));
}

uint8_t twi_temp_init(homectrl_ctx_t *ctx)
{
	uint8_t addr;

	bme280_active = 0;

	if (bme280_probe(&addr))
	{
		if (bme280_init(addr))
		{
			bme280_active = 1;
			twi_announce (ctx, "sensor: bme280");
			return SENSOR_BME280;
		}
	}

	twi_announce (ctx, "sensor: 1wire");
	return SENSOR_1WIRE;
}

void twi_temp_tick(homectrl_ctx_t *ctx)
{
	/* next transmission counter. iterated every second (time_get_s gate) */
	static uint8_t next_tx_cnt = 5; /* 5s after boot */
	static uint8_t next_s = 0;
	uint8_t s = time_get_s();

	if (!bme280_active)
		return;

	/*
	 *  XXX XXX packetflood!
	 */
	if (s != next_s)
		return;

	/* neighbour is being flashed: hold the temp/hum/pres packet back. the schedule
	 * freezes (no counter updates), so the reading is delayed, not lost. */
	if (swctrl_bus_is_quiet ())
		return;

	next_tx_cnt--;
	next_s = s+1;

	if (next_s > 59)
		next_s = 0;

	if (next_tx_cnt > 1)
		return;

	/* prepare: kick a forced-mode conversion, read it back next second */
	if (next_tx_cnt == 1)
	{
		/* conversion is kicked even while held back -- it takes a while and the
		 * readout in the following round is what would collide. */
		bme280_trigger();
		return;
	}

	{
		int16_t temp;
		uint16_t hum, pres;
		homectrl_pkt_hpt_t pkt;

		/* neighbour flashing: don't send. keep the measurement window open, the
		 * next round converts and reads again. */
		if (swctrl_bus_is_quiet ())
		{
			next_tx_cnt = 1;
			return;
		}

		if (!bme280_read (&temp, &hum, &pres))
		{
			/* I2C hiccup: skip this round, retry next interval */
			next_tx_cnt = HOMECTRL_TEMP_MEAS_INTERVAL;
			return;
		}

		pkt.hum = hum;
		pkt.pres = pres;
		pkt.temp = temp;

		homectrl_finalize_packet (ctx, (homectrl_hdr_t *) &pkt, ha_type_temp_hum);
		homectrl_tx_packet ((uint8_t *) &pkt, sizeof(pkt));

		next_tx_cnt = HOMECTRL_TEMP_MEAS_INTERVAL;
	}
}