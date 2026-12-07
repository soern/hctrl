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

#include "homectrl.h"

/**** Switch config ***********
 *  --> README <--
 *
 *
 *
 */

sw_stat_t sw_stat;
uint8_t sw_prio_state = 0;
uint8_t sw_tx_serial = 0;
uint8_t rxbuf[HOMECTRL_RX_BUF_SIZE];
uint8_t rxbuf_len = 0;
uint8_t my_addr;

/* rx handler for local functionality (e.g. relaisctrl)  */
extern void homectrl_rx_handler_local (uint8_t *);

void homectrl_init()
{
	uint8_t i;

	sw_prio_state = 0;
	my_addr = eeprom_read_byte (HOMECTRL_EEP_ADDR);

	for (i=0; i<sizeof(sw_stat); i++)
		sw_stat[i] = 0x00;
}

void homectrl_trigger_sw_update ()
{
	sw_prio_state = 3;
	sw_tx_serial++;
	homectrl_swstat_tx ();
}

void homectrl_swstat_set (uint8_t in_block, uint8_t in_stat)
{
	uint8_t idx = in_block >> 1;
	uint8_t new_msk = 0x0F;
	uint8_t inv_msk = 0xF0;
	uint8_t new_stat = in_stat;

	if (idx >= sizeof(sw_stat))
	{
		return;
	}

	if (in_block & 0x01)
	{
		new_msk = 0xF0;
		inv_msk = 0x0F;
		new_stat <<= 4;
	}

	if (new_stat != (sw_stat[idx] & new_msk))
	{
		sw_stat[idx] &= inv_msk;
		sw_stat[idx] |= new_stat;
		homectrl_trigger_sw_update();
	}
}

void homectrl_tx_packet (uint8_t *data, uint8_t len)
{
	uint8_t i;
	
	PORTC |= _BV(PC3);
	_delay_us(500);
	for (i=0; i<len; i++)
		uart0_putc (data[i]);
	
	uart0_flush();
	_delay_us(500);
	PORTC &= ~(_BV(PC3));
}

void homectrl_swstat_tx ()
{
	const uint8_t i_max = sizeof(sw_stat_t); 
	uint8_t i;
	homectrl_pkt_swstat_t pkt;
	pkt.sw_stat[0] = 0xaa;
	pkt.sw_stat[3] = 0xaa;

	pkt.ser = sw_tx_serial;

	for (i=0; i<i_max; i++)
	{
		pkt.sw_stat[i] = sw_stat[i];
	}

	homectrl_finalize_packet ((homectrl_hdr_t *) &pkt, ha_type_swstat);
	
	homectrl_tx_packet ((uint8_t *) &pkt, sizeof(homectrl_pkt_swstat_t));
}

void _homectrl_reset_rxbuf()
{
	memset (rxbuf, 0x00, HOMECTRL_RX_BUF_SIZE);
	rxbuf_len = 0;
}

/* an attempt to recover from a garbled buffer:
 *
 * 1) try to find a preamble
 * 2) move buffer to start of preamble
 * 
 * if no preamble is found, clear rx buffer completely
 */
void _homectrl_align_rxbuf()
{
	uint8_t pre_offset;
	uint8_t pre_found = 0;
	uint8_t i;

	for (pre_offset = 1; pre_offset < rxbuf_len; pre_offset++)
	{
		if (rxbuf[pre_offset] == HOMECTRL_PREAMBLE)
		{
			pre_found = 1;
			break;
		}
	}

	if (pre_found)
	{
		rxbuf_len -= pre_offset;

		for (i=0; i<rxbuf_len; i++)
		{
			rxbuf[i] = rxbuf[i+pre_offset];
		}
		
		if (rxbuf_len < sizeof(homectrl_hdr_t))
			return; /* not there yet... */

	} else /* no luck. clear buffer, start from beginning */
	{
		_homectrl_reset_rxbuf();
	}
}

void homectrl_rx_handler ()
{
	static uint8_t init_done = 0;
	static uint8_t expect_len = 0;
	uint8_t rv;
	homectrl_hdr_t *hdr = (homectrl_hdr_t *) rxbuf;
	
	if (!init_done)
	{
		_homectrl_reset_rxbuf();
		init_done = 1;
	}

	for (; rxbuf_len<HOMECTRL_RX_BUF_SIZE;)
	{
		rv = uart0_LoadData(&rxbuf[rxbuf_len]);
		
		if (rv == 0)
			break; /* done or empty */

		if (rv != 1)
			return; /* unknown value, wtf? */
		

		if (rxbuf_len == 0)
		{
			if (hdr->pre != HOMECTRL_PREAMBLE)
				continue; /* don't increment, wait until preamble is received */
		}
		rxbuf_len++;
	}

	if (rxbuf_len < sizeof(homectrl_hdr_t))
		return; /* not there yet... */
	PORTB ^= _BV(PB5);
	
	if (expect_len > 0 && rxbuf_len < expect_len)
		return;
		
	/* if we came here, we have a somewhat valid header, or something that looks like it
	 *  ...but may not have a full packet yet */
	
	if (expect_len == 0)
	{
		if (hdr->id != my_addr)
		{
			_homectrl_align_rxbuf();
			return;
		}

		switch (hdr->type)
		{
			case ha_type_dbg_echo_rq:
				expect_len = sizeof(ha_type_dbg_echo_rq);
			break;
			case ha_type_ctrl_rst:
				expect_len = sizeof(ha_type_ctrl_rst);
			break;
			default:
				_homectrl_align_rxbuf();
				return; /* try again next call */
		}
	}

	if (expect_len < rxbuf_len)
		return;
	
	switch (hdr->type)
	{
		case ha_type_dbg_echo_rq:
			hdr->type = ha_type_dbg_echo_reply;
			homectrl_tx_packet (rxbuf, sizeof(homectrl_pkt_dbg_echo));
		break;
		case ha_type_ctrl_rst:
		{
			homectrl_pkt_ctrl_rst *pkt = rxbuf;

			if (pkt->magic[0] != my_addr ^ HOMECTRL_CTRL_RESET_M0) break;
			if (pkt->magic[1] != my_addr ^ HOMECTRL_CTRL_RESET_M1) break;
			if (pkt->magic[2] != my_addr ^ HOMECTRL_CTRL_RESET_M2) break;
			if (pkt->magic[3] != my_addr ^ HOMECTRL_CTRL_RESET_M3) break;

			cli();
			wdt_enable(WDTO_15MS);
			while(23);
		}
		break;
		default:
			/* call implementation-specific rx handler */
			homectrl_rx_handler_local (rxbuf);
			_homectrl_align_rxbuf();
			return; /* try again next call */
	}

	expect_len = 0;
	_homectrl_reset_rxbuf();
}

void homectrl_tick()
{
	/* last switchstate tx */
	static uint16_t next_sw_tx = 0;
	static uint16_t last_invocation = 0;
	uint16_t time_now, time_delta;

	/* switch status transmissions within current priority period */
	static uint8_t sw_tx_packets = 0;

	time_now = time_get_ms();

	/* next second? */
	if (time_now < last_invocation)
	{
		time_now += 1000;
	}
	time_delta = time_now - last_invocation;
	last_invocation = time_get_ms();

	if (time_delta > 1000)
	{
		dbg_print_P ("/me slept 2long");
		time_delta = 1000;
	}


	/* fire status packet, set up next delta, switch prio if needed */
	if (next_sw_tx <= time_delta)
	{
		if (sw_tx_packets < HOMECTRL_NUM_SW_REPEAT)
		{
			sw_tx_packets++;
		} else if (sw_prio_state > 0)
		{
			sw_prio_state--;
			sw_tx_packets = 0;
		}
		homectrl_swstat_tx();

		switch (sw_prio_state)
		{
			case 3:
				next_sw_tx = HOMECTRL_TX_INTERVAL_P0;
			break;
			case 2:
				next_sw_tx = HOMECTRL_TX_INTERVAL_P1;
			break;
			case 1:
				next_sw_tx = HOMECTRL_TX_INTERVAL_P2;
			break;

			default:
			case 0:
				next_sw_tx = HOMECTRL_TX_INTERVAL_DFLT;
			break;
		}
	} else
	{
		next_sw_tx -= time_delta;
	}
}

uint8_t homectrl_crc_packet (uint8_t *packet_data, uint8_t packet_len)
{
	const uint8_t crc_pos = offsetof(homectrl_hdr_t, crc);
	uint8_t c = HOMECTRL_CRC8_IV;
	uint8_t i;
	

	for (i=0; i<packet_len; i++)
	{
		if (i == crc_pos)
		{
			c = _crc8_ccitt_update (c, 0x00);
		} else
		{
			c = _crc8_ccitt_update (c, packet_data[i]);
		}
	}

	return c;
}

void homectrl_fill_hdr (homectrl_hdr_t *hdr, homectrl_type_e type)
{

	hdr->pre = HOMECTRL_PREAMBLE;
	hdr->type = type;
	hdr->id = my_addr;
}

void homectrl_finalize_packet (homectrl_hdr_t *hdr, homectrl_type_e type)
{
	uint8_t p_len = sizeof(homectrl_hdr_t); /* default size */
	homectrl_fill_hdr (hdr, type);

	switch (type)
	{
		case ha_type_dbg:
		case ha_type_dbg_str:
			p_len = _HA_HDR_SIZE(homectrl_pkt_dbg_t);
			p_len += ((homectrl_pkt_dbg_t *) hdr)->len;
		break;
		case ha_type_temp:
			p_len = sizeof(homectrl_pkt_temp_t);
		break;
		case ha_type_swstat:
			p_len = sizeof(homectrl_pkt_swstat_t);
		break;
		default:
			dbg_print_P("finalize_pkt: wtf?");
		break;
	}

	//hdr->crc = homectrl_crc_packet ((uint8_t *) hdr, p_len);
}
