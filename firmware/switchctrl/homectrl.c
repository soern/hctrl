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

#include <avr/interrupt.h>
#include "time.h"

/**** Switch config ***********
 *  --> README <--
 *
 *
 *
 */

sw_stat_t sw_stat;
uint8_t sw_prio_state = 0;
uint8_t sw_tx_serial = 0;


void swctrl_init()
{
	uint8_t i;

	sw_prio_state = 0;

	for (i=0; i<sizeof(sw_stat); i++)
		sw_stat[i] = 0x00;
}

void swctrl_trigger_sw_update (homectrl_ctx_t *ctx)
{
	sw_prio_state = 3;
	sw_tx_serial++;
	swctrl_swstat_tx (ctx);
}


void swctrl_swstat_set (uint8_t in_block, uint8_t in_stat, homectrl_ctx_t *ctx)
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
		swctrl_trigger_sw_update(ctx);
	}
}


void swctrl_swstat_tx (homectrl_ctx_t *ctx)
{
	const uint8_t i_max = sizeof(sw_stat_t); 
	uint8_t i;
	homectrl_pkt_swstat_t pkt;

	pkt.ser = sw_tx_serial;

	for (i=0; i<i_max; i++)
	{
		pkt.sw_stat[i] = sw_stat[i];
	}

	homectrl_finalize_packet (ctx, &pkt.hdr, ha_type_swstat);
	homectrl_tx_packet ((uint8_t *) &pkt, sizeof(homectrl_pkt_swstat_t));
}



void swctrl_tick(homectrl_ctx_t *ctx)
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
		time_delta = 1000;
	}


	/* fire status packet, set up next delta, switch prio if needed */
	if (next_sw_tx <= time_delta)
	{
		/* neighbour is being flashed: the idle keepalive (prio 0) holds its mouth.
		 * prio bursts (1..3) are switch press reporting and still go out -- we
		 * accept the collision risk there. bookkeeping keeps running so the
		 * keepalive cadence stays phase-stable. */
		if (sw_prio_state == 0 && swctrl_bus_is_quiet ())
		{
			next_sw_tx = HOMECTRL_TX_INTERVAL_DFLT;
			return;
		}

		if (sw_tx_packets < HOMECTRL_NUM_SW_REPEAT)
		{
			sw_tx_packets++;
		} else if (sw_prio_state > 0)
		{
			sw_prio_state--;
			sw_tx_packets = 0;
		}
		swctrl_swstat_tx(ctx);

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


/**** bootloader-traffic holdback ********
 *
 * A neighbour node is being flashed over the same bus. The host<->target
 * transactions (fill_page / commit_page) must not be disturbed, and some of
 * them leave the bus looking idle for up to ~550ms while the target is busy
 * (boot_program_page) or the host is pacing itself.
 *
 * So: on foreign bootloader traffic, hold back periodic transmissions for
 * HOMECTRL_BL_QUIET_MS. Switch press reporting is exempt (see swctrl_tick).
 */

static uint16_t quiet_until_ms = 0;
static volatile uint8_t quiet_armed = 0;

uint8_t swctrl_bus_is_quiet (void)
{
	uint16_t now = time_get_mono_ms ();
	uint16_t until;
	uint8_t armed;

	cli();
	until = quiet_until_ms;
	armed = quiet_armed;
	sei();

	if (!armed)
		return 0;

	/* signed compare: 16-bit wrap does the right thing for spans < 32768ms */
	if ((int16_t) (now - until) >= 0)
	{
		quiet_armed = 0;
		return 0;
	}

	return 1;
}

static void _swctrl_quiet_set (uint16_t hold_ms)
{
	cli();
	quiet_until_ms = time_get_mono_ms () + hold_ms;
	quiet_armed = 1;
	sei();
}

/* called from homectrl_rx_handler() (common) when a foreign-addressed packet
 * arrived and passed its CRC. only reaches here for the types listed in
 * homectrl_sniff_candidate(). */
void homectrl_foreign_pkt_hook (homectrl_ctx_t *ctx, homectrl_hdr_t *hdr)
{
	uint16_t until;

	(void) ctx;

	switch (hdr->type)
	{
		/* session start, bulk traffic, page-end reply, commit (followed by the
		 * 550ms flash write during which the target hears nothing), status
		 * returns (commit -> next page / retransmit gaps). all of them re-arm. */
		case ha_type_ctrl_rst:
		case ha_bl485_init:
		case ha_bl485_fill_page:
		case ha_bl485_crc_page:
		case ha_bl485_commit_page:
		case ha_bl485_error:
			_swctrl_quiet_set (HOMECTRL_BL_QUIET_MS);
		break;

		/* end of session, the host is done. only hold back for the target's
		 * reboot settle time -- unless a longer hold is already running, in
		 * which case there is probably another device behind this one. */
		case ha_bl485_boot:
			if (swctrl_bus_is_quiet ())
			{
				cli();
				until = quiet_until_ms;
				sei();

				/* keep a longer hold if one is already running, clamp otherwise */
				if ((int16_t) (time_get_mono_ms () - (uint16_t) (until - HOMECTRL_BL_TAIL_MS)) < 0)
					_swctrl_quiet_set (HOMECTRL_BL_TAIL_MS);
			} else
			{
				_swctrl_quiet_set (HOMECTRL_BL_TAIL_MS);
			}
		break;

		default:
			/* not a candidate type -- shouldn't happen */
		break;
	}
}
