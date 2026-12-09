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

#ifdef F_CPU
	#ifndef HOMECTRL_ON_MCU
		#define HOMECTRL_ON_MCU 1
	#endif
#else
	#ifndef HOMECTRL_ON_HOST
		#define HOMECTRL_ON_HOST 1
	#endif
#endif

#include <stdint.h>
#include <stddef.h>
#include "protocol.h"


#ifdef HOMECTRL_ON_MCU
	#include <uart.h>
	#include <util/crc16.h>
	#include <util/delay.h>
	#include <avr/interrupt.h>
	#include <avr/eeprom.h>
	#include <avr/wdt.h>
#endif

#if HOMECTRL_ON_HOST
	#include <host_crc8.h>
#endif

#pragma once

#define HOMECTRL_RXBUF_LEN 130
#define HOMECTRL_EEP_ADDR 0x00

#define HCTRL_RX_DATA_READY 1
#define HCTRL_RX_DATA_NONE  0

typedef struct
{
	uint8_t my_addr;
	uint8_t rxbuf[HOMECTRL_RXBUF_LEN];

	uint8_t rxbuf_len;
	uint8_t expect_len;
} homectrl_ctx_t;

void homectrl_init (homectrl_ctx_t *ctx);
void _homectrl_reset_rxbuf (homectrl_ctx_t *ctx);
void _homectrl_align_rxbuf (homectrl_ctx_t *ctx);
uint8_t homectrl_rx_handler (homectrl_ctx_t *ctx);
uint8_t homectrl_pktlen (homectrl_type_e in_type, uint8_t *pkt);

/* @description generate a header's CRC and returns it. No modification to the hdr is made.
 * @param packet_data pointer to the start of the packet (first header byte)
 * @param packet_len length of the packet in bytes
 */
uint8_t homectrl_crc_packet (uint8_t *packet_data, uint8_t packet_len);

/* @description fill standard header fields (id, preamble, type)
 */
void homectrl_fill_hdr (homectrl_ctx_t *ctx, homectrl_hdr_t *hdr, homectrl_type_e type);

/* @description set type, preamble, id and calculate CRC-8 in accordance with type and length
 * @param hdr pointer to header (packet data)
 */
void homectrl_finalize_packet (homectrl_ctx_t *ctx, homectrl_hdr_t *hdr, homectrl_type_e type);
/* sniff foreign (not-ours) packets. only compiled into switchctrl, see Makefile.
 * switchctrl needs to notice bootloader traffic of a neighbour node and then
 * keep its mouth shut for a while, so the flashing session is not disturbed. */
#ifdef HOMECTRL_SNIFF_FOREIGN
/* @description packet types that hold the bus for a while / signal an ongoing
 * bootloader session. candidate for sniffing: they get buffered and CRC-checked. */
static inline uint8_t homectrl_sniff_candidate (homectrl_type_e type)
{
	switch (type)
	{
		case ha_type_ctrl_rst:
		case ha_bl485_init:
		case ha_bl485_fill_page:
		case ha_bl485_crc_page:
		case ha_bl485_commit_page:
		case ha_bl485_error:
		case ha_bl485_boot:
			return 1;
		break;
		default:
		break;
	}
	return 0;
}

void homectrl_foreign_pkt_hook (homectrl_ctx_t *ctx, homectrl_hdr_t *hdr);
#endif /* HOMECTRL_SNIFF_FOREIGN */

void homectrl_echo_packet (homectrl_ctx_t *ctx);

void homectrl_tx_devinfo (homectrl_ctx_t *ctx, uint8_t bl_mode,
	uint8_t uptime_s, uint8_t uptime_m, uint16_t uptime_h);

void homectrl_tx_fwver (homectrl_ctx_t *ctx);

void homectrl_tx_packet (uint8_t *data, uint8_t len);

/* generate reset packet and magic */
void homectrl_gen_reset (homectrl_ctx_t *ctx, uint8_t *pktbuf, uint8_t target_addr);
