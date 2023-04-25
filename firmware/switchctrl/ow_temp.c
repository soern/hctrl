/* Copyright (C) 2020-2023 Sören Heisrath <forename at surname dot org>
 * This file is part of the homectrl system.
 *
 * The homectrl system is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * The homectrl system is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with the homectrl system; if not, see
 * <https://www.gnu.org/licenses/>.
 *
 * switchctrl firmware / onewire temperature sensor handling funcs 
 *
 */
#include "ow_temp.h"

uint8_t ow_devbuf[8][8];
uint8_t ow_num_devs;

#if 0
void ow_print_dev (uint8_t buf[8], uint8_t idx)
{
	int16_t t;
	uint8_t rc;

	/*
	printf ("OW dev addr: %02X %02X %02X %02x - %02X %02X %02X %02X\r\n",
		buf[0], 	buf[1], 	buf[2], 	buf[3], 
		buf[4], 	buf[5], 	buf[6], 	buf[7]);
	*/

	if (buf[0] != DS18B20_ID && buf[0] != DS18S20_ID)
		return;
	
	if (buf[0] == DS18B20_ID)
	{
      		onewire_match_rom(buf);
		ds18B20_convert_t(0);
		_delay_ms(750);
      		onewire_match_rom(buf);
		rc =ds18B20_read_temp(&t);
		//if (rc != ONEWIRE_OK) // printf("CRCFAIL.\r\n");
	} else
	{
      		onewire_match_rom(buf);
		ds18S20_convert_t(0);
		_delay_ms(750);
      		onewire_match_rom(buf);
		rc = ds18S20_read_temp(&t);
		//if (rc != ONEWIRE_OK) // printf("CRCFAIL.\r\n");
	}

	// printf ("temp: %i\r\n", t);
}
#endif

uint8_t ow_read_measurement (int16_t *r, uint8_t dev_buf[8])
{
	uint8_t rv = ~ONEWIRE_OK;

	if (dev_buf[0] == DS18B20_ID)
	{
      		onewire_match_rom(dev_buf);
		rv = ds18B20_read_temp (r);
	}
	if (dev_buf[0] == DS18S20_ID)
	{
      		onewire_match_rom(dev_buf);
		rv = ds18S20_read_temp(r);
	}
	return rv;
}
void ow_start_measurement (uint8_t dev_buf[8])
{
	if (dev_buf[0] == DS18B20_ID)
	{
      		onewire_match_rom(dev_buf);
		ds18B20_convert_t(0);
	}
	if (dev_buf[0] == DS18S20_ID)
	{
      		onewire_match_rom(dev_buf);
		ds18S20_convert_t(0);
	}
}

void ow_temp_tick(homectrl_ctx_t *ctx)
{
	/* next transmission counter. iterated every 750ms */
	static uint8_t next_tx_cnt = 5; /* 5s after boot */
		//(uint8_t) HOMECTRL_TEMP_MEAS_INTERVAL; // + HOMECTRL_TEMP_MEAS_INTERVAL/3);
	static uint8_t next_s = 0;
	uint8_t s = time_get_s();

	//
	//  XXX XXX packetflood!
	//
	if (s != next_s)
		return;
	
	next_tx_cnt--;
	next_s = s+1;

	if (next_s > 59)
		next_s = 0;

	if (next_tx_cnt > 1)
		return;
	
	/* prepare */
	if (next_tx_cnt == 1)
	{
		onewire_skip_rom();
		ds18B20_convert_t(0);
		
		onewire_skip_rom();
		ds18S20_convert_t(0);

		/*
		uint8_t i;
		

		for (i=0; i<ow_num_devs; i++)
			ow_start_measurement (ow_devbuf[i]);
		*/
		return;
	}

	// if (next_tx_cnt == 0)
	{
		uint8_t i;
		uint8_t rv;
		homectrl_pkt_temp_t pkt;

		pkt.len = ow_num_devs;
		
		for (i=0; i<ow_num_devs; i++)
		{
			rv = ow_read_measurement (&pkt.data[i], ow_devbuf[i]);

			if (rv != ONEWIRE_OK)
			{
				pkt.data[i] = 0xFFFF;
			}
		}
		homectrl_finalize_packet (ctx, (homectrl_hdr_t *) &pkt, ha_type_temp);
		homectrl_tx_packet ((uint8_t *) &pkt, sizeof(pkt));
		
		next_tx_cnt = HOMECTRL_TEMP_MEAS_INTERVAL; 
	}
}


uint8_t ow_temp_init()
{
	uint8_t rc;
	uint8_t i = 0;

	ow_num_devs = 0;

	ONEWIRE_STRONG_PU_ON

	onewire_search_init(ow_devbuf[0]);

	for (i=0; i<8; i++)
	{
		rc = onewire_search (ow_devbuf[ow_num_devs], ONEWIRE_SEARCH_ROM);

		if (rc == ONEWIRE_OK || rc == ONEWIRE_LAST_CODE)
		{
			if (ow_devbuf[ow_num_devs][0] == DS18B20_ID
				|| ow_devbuf[ow_num_devs][0] == DS18S20_ID)
			{
				ow_num_devs++;

			}
		} else
		{
			/* if we fell down here, it means some error occured. */
			return 0;
		}

		if (rc == ONEWIRE_LAST_CODE)
			break;
	}

	//uart_print_strn (okstr, strlen(okstr));
	//uart_print_u8(i+1);
	//// printf("found %1u OW devices.\r\n", i+1);
	// printf("found %u devices\r\n", i+1);

	return i+1;
}
