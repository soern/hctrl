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

#include "homectrl_common.h"



void homectrl_init (homectrl_ctx_t *ctx)
{
	_homectrl_reset_rxbuf (ctx);
	ctx->expect_len = 0;
#if HOMECTRL_ON_MCU
	ctx->my_addr = eeprom_read_byte (HOMECTRL_EEP_ADDR);
#else
	ctx->my_addr = 0x00;
#endif
}

void _homectrl_reset_rxbuf (homectrl_ctx_t *ctx)
{
	uint8_t i;
	for (i=0; i<sizeof(ctx->rxbuf); i++)
		ctx->rxbuf[i] = 0x00;
	ctx->rxbuf_len = 0;
}


/* an attempt to recover from a garbled buffer:
 *
 * 1) try to find a preamble
 * 2) move buffer to start of preamble
 * 
 * if no preamble is found, clear rx buffer completely
 */
void _homectrl_align_rxbuf (homectrl_ctx_t *ctx)
{
	uint8_t pre_offset;
	uint8_t pre_found = 0;
	uint8_t i;

	for (pre_offset = 1; pre_offset < ctx->rxbuf_len; pre_offset++)
	{
		if (ctx->rxbuf[pre_offset] == HOMECTRL_PREAMBLE)
		{
			pre_found = 1;
			break;
		}
	}

	if (pre_found)
	{
		ctx->rxbuf_len -= pre_offset;

		for (i=0; i<ctx->rxbuf_len; i++)
		{
			ctx->rxbuf[i] = ctx->rxbuf[i+pre_offset];
		}
		
		if (ctx->rxbuf_len < sizeof(homectrl_hdr_t))
			return; /* not there yet... */

	} else /* no luck. clear buffer, start from beginning */
	{
		_homectrl_reset_rxbuf (ctx);
	}
}


uint8_t homectrl_rx_handler (homectrl_ctx_t *ctx)
{
	static uint8_t init_done = 0;
	homectrl_hdr_t *hdr = (homectrl_hdr_t *) ctx->rxbuf;
	uint8_t pkt_crc;
	
	if (!init_done)
	{
		_homectrl_reset_rxbuf(ctx);
		init_done = 1;
	}

	for (; ctx->rxbuf_len<HOMECTRL_RX_BUF_SIZE;)
	{
		unsigned int rv;
		/* HOST CODE IS MISSING HERE. */
	#if HOMECTRL_ON_MCU	
		rv = uart_getc();


		if (rv & UART_NO_DATA)
			break; /* done or empty */

		ctx->rxbuf[ctx->rxbuf_len] = (uint8_t) rv;
		if (ctx->rxbuf_len == 0)
		{
			if (hdr->pre != HOMECTRL_PREAMBLE)
				continue; /* don't increment, wait until preamble is received */
		}
	#endif
		ctx->rxbuf_len++;
	}

	if (ctx->rxbuf_len < sizeof(homectrl_hdr_t))
		return HCTRL_RX_DATA_NONE; /* not there yet... */
	
	if (ctx->expect_len > 0 && ctx->rxbuf_len < ctx->expect_len)
		return HCTRL_RX_DATA_NONE; /* expecting something, but not there yet */
		
	/* if we came here, we have a somewhat valid header, or something that looks like it
	 *  ...but may not have a full packet yet */
	
	if (ctx->expect_len == 0)
	{
		if (hdr->id != ctx->my_addr)
		{
		#ifdef HOMECTRL_SNIFF_FOREIGN
			/* not our packet, but it may be bootloader traffic of a neighbour.
			 * expect_len is our own rx latch and stays untouched: we simply return
			 * and re-evaluate on the next call, rxbuf keeps the partial packet. */
			if (homectrl_sniff_candidate (hdr->type))
			{
				uint8_t sniff_len = homectrl_pktlen (hdr->type, ctx->rxbuf);

				if (sniff_len > ctx->rxbuf_len)
					return HCTRL_RX_DATA_NONE; /* not there yet, keep buffering */

				/* full packet available: verify before we react to it.
				 * a bogus "pseudo header" costs at most one packet of latency --
				 * align_rxbuf shifts within rxbuf, it does not eat uart bytes. */
				if (homectrl_crc_packet (ctx->rxbuf, sniff_len) == hdr->crc)
				{
					homectrl_foreign_pkt_hook (ctx, hdr);
					_homectrl_reset_rxbuf (ctx);
					return HCTRL_RX_DATA_NONE;
				}
				/* crc mismatch: not a real packet, fall through to realign */
			}
		#endif
			_homectrl_align_rxbuf(ctx);

			return HCTRL_RX_DATA_NONE;
		}

	#ifndef IS_BOOTLOADER
		/* variable-length types carry their length in rxbuf[4]: don't evaluate it
		 * before that byte has actually arrived (the stale byte would be used) */
		if ((hdr->type == ha_type_dbg || hdr->type == ha_type_dbg_str)
			&& ctx->rxbuf_len <= sizeof(homectrl_hdr_t))
			return HCTRL_RX_DATA_NONE;
	#endif

		ctx->expect_len = homectrl_pktlen (hdr->type, ctx->rxbuf);
		
		/* unknown packet type */
		if (ctx->expect_len == 0)
		{
			_homectrl_align_rxbuf(ctx);
			return HCTRL_RX_DATA_NONE; /* try again next call */
		}
	}

	if (ctx->expect_len > ctx->rxbuf_len)
		return HCTRL_RX_DATA_NONE;
	
	/* expect_len <= rxbuf_len ==> fully received */

	pkt_crc = homectrl_crc_packet (ctx->rxbuf, ctx->expect_len);
	if (hdr->crc != pkt_crc)
	{
		_homectrl_align_rxbuf(ctx);
		ctx->expect_len = 0;
	#ifdef HOMECTRL_ON_MCU
		PORTB ^= _BV(PB5); 
	#endif
		return HCTRL_RX_DATA_NONE;
	}
	
	/* this is the default handler for common types. all other types need to be handled by the calling func */
	switch (hdr->type)
	{
		case ha_type_dbg_echo_rq:
			hdr->type = ha_type_dbg_echo_reply;
			homectrl_echo_packet (ctx);
		break;
	#ifdef HOMECTRL_ON_MCU
		#ifndef IS_BOOTLOADER
		case ha_type_ctrl_rst:
		{
			/* do nothing if compiled for the bootloader */
			homectrl_pkt_ctrl_rst_t *pkt_in = (homectrl_pkt_ctrl_rst_t *) ctx->rxbuf;

			if (pkt_in->magic != (ctx->my_addr ^ HOMECTRL_CTRL_RESET_M0)) break;
			
			_homectrl_reset_rxbuf(ctx);
			cli();
			wdt_disable();
			wdt_reset();
			wdt_enable(WDTO_15MS);
			while(23) asm volatile ("nop");
		}
		break;
		#endif
	#endif
		default:
			return HCTRL_RX_DATA_READY; /* let it be handled by calling function */ 
	}

	ctx->expect_len = 0;
	_homectrl_reset_rxbuf(ctx);
	return HCTRL_RX_DATA_NONE;
}

void homectrl_tx_devinfo (homectrl_ctx_t *ctx, uint8_t bl_mode,
	uint8_t uptime_s, uint8_t uptime_m, uint16_t uptime_h)
{
#ifdef HOMECTRL_ON_MCU
	homectrl_pkt_devinfo_t pkt;
	
	pkt.mode = bl_mode;
	pkt.ver_minor = FW_VER_MINOR;
	pkt.ver_major = FW_VER_MAJOR;
	pkt.uptime_s = uptime_s;
	pkt.uptime_m = uptime_m;
	pkt.uptime_h = uptime_h;
	
	homectrl_finalize_packet (ctx, &pkt.hdr, ha_type_devinfo);
	homectrl_tx_packet ((uint8_t *) &pkt, sizeof(homectrl_pkt_devinfo_t));
#endif
}

/* FW_GIT_HASH comes from the generated build/gitver.h (see the Makefiles).
 * Fallback for trees that don't generate it (e.g. rs485boot): unknown. */
#ifndef FW_GIT_HASH
#define FW_GIT_HASH 0xFFFFFFFFU
#endif

/* fw version report: [len=7, HA_DBG_TAG_FWVER, major, minor, hash LE].
 * switchctrl + blupdater only; the real bootloader doesn't answer this. */
void homectrl_tx_fwver (homectrl_ctx_t *ctx)
{
#ifdef HOMECTRL_ON_MCU
	#ifndef IS_BOOTLOADER
	homectrl_pkt_dbg_t pkt;

	pkt.len = 7;
	pkt.data[0] = HA_DBG_TAG_FWVER;
	pkt.data[1] = FW_VER_MAJOR;
	pkt.data[2] = FW_VER_MINOR;
	pkt.data[3] = (FW_GIT_HASH) & 0xFF;
	pkt.data[4] = ((FW_GIT_HASH) >> 8) & 0xFF;
	pkt.data[5] = ((FW_GIT_HASH) >> 16) & 0xFF;
	pkt.data[6] = ((FW_GIT_HASH) >> 24) & 0xFF;

	homectrl_finalize_packet (ctx, &pkt.hdr, ha_type_dbg);
	homectrl_tx_packet ((uint8_t *) &pkt, _HA_HDR_SIZE(homectrl_pkt_dbg_t) + pkt.len);
	#endif
#endif
}

uint8_t homectrl_pktlen (homectrl_type_e in_type, uint8_t *pkt)
{
	homectrl_hdr_t *hdr = (homectrl_hdr_t *) pkt;
	switch (in_type)
	{
	#ifndef IS_BOOTLOADER
		case ha_type_dbg:
		case ha_type_dbg_str:
		{
			uint8_t p_len = _HA_HDR_SIZE(homectrl_pkt_dbg_t);
			uint8_t d_len = ((homectrl_pkt_dbg_t *) hdr)->len;
			if (d_len > sizeof(((homectrl_pkt_dbg_t *) 0)->data))
				return 0; /* lying length: treat as unknown, don't wait for bytes that never fit */
			p_len += d_len;
			return p_len;
		}
		break;
		case ha_type_temp:
			return sizeof(homectrl_pkt_temp_t);
		break;
		case ha_type_temp_hum:
			return sizeof(homectrl_pkt_hpt_t);
		break;
		case ha_type_swstat:		return sizeof(homectrl_pkt_swstat_t);
		
		case ha_type_relais_stat:	return sizeof(homectrl_pkt_relaisstat_t);
		case ha_type_relais_set:	return sizeof(homectrl_pkt_relaisset_t);
		case ha_type_dim_set:		return sizeof(homectrl_pkt_dimset_t);
		
		case ha_type_dbg_echo_reply:
		case ha_type_dbg_echo_rq:	return sizeof(homectrl_pkt_dbg_echo_t);

		case ha_bl485_crc_flash_rq:	return sizeof(bl485_crc_flash_rq_t);
		case ha_bl485_crc_flash:	return sizeof(bl485_crc_flash_t);
		case ha_bl485_copy:		return sizeof(bl485_copy_t);
		
	#endif
		case ha_type_ctrl_rst:		return sizeof(homectrl_pkt_ctrl_rst_t);
		
		case ha_type_devinfo:		return sizeof(homectrl_pkt_devinfo_t);
		
		case ha_bl485_fill_page:	return sizeof(bl485_fill_page_t);
		
		case ha_bl485_error:		return sizeof(bl485_error_t);
		
		case ha_bl485_crc_page:		return sizeof(bl485_crc_page_t);
		
		case ha_bl485_init:
		case ha_bl485_commit_page:
		case ha_bl485_boot:		return sizeof(homectrl_hdr_t);

		default:
			/* do nothing, return 0 at the end */
		break;
	}

	return 0;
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

void homectrl_fill_hdr (homectrl_ctx_t *ctx, homectrl_hdr_t *hdr, homectrl_type_e type)
{

	hdr->pre = HOMECTRL_PREAMBLE;
	hdr->type = type;
	hdr->id = ctx->my_addr;
}


void homectrl_finalize_packet (homectrl_ctx_t *ctx, homectrl_hdr_t *hdr, homectrl_type_e type)
{
	uint8_t p_len = sizeof(homectrl_hdr_t); /* default size */
	homectrl_fill_hdr (ctx, hdr, type);

	p_len = homectrl_pktlen (type, (uint8_t *) hdr);
	if (p_len == 0)
	{
		/* unknown packet -- should not happen... */
		hdr->crc = 0xEE;
		return;
	}
#if HOMECTRL_ON_MCU
	hdr->id = eeprom_read_byte (HOMECTRL_EEP_ADDR);
#endif
	hdr->crc = homectrl_crc_packet ((uint8_t *) hdr, p_len);
}

/* note: assumes echo request is contained in rxbuf */
void homectrl_echo_packet (homectrl_ctx_t *ctx)
{
	homectrl_pkt_dbg_echo_t *pkt = (homectrl_pkt_dbg_echo_t *) ctx->rxbuf;

	homectrl_finalize_packet (ctx, &pkt->hdr, ha_type_dbg_echo_reply);
	homectrl_tx_packet ((uint8_t *) pkt, sizeof(homectrl_pkt_dbg_echo_t));
}

void homectrl_gen_reset (homectrl_ctx_t *ctx, uint8_t *pktbuf, uint8_t target_addr)
{
	homectrl_pkt_ctrl_rst_t *r = (homectrl_pkt_ctrl_rst_t *) pktbuf;

	r->magic = target_addr ^ HOMECTRL_CTRL_RESET_M0;
	homectrl_finalize_packet (ctx, &r->hdr, ha_type_ctrl_rst);
}

void homectrl_tx_packet (uint8_t *data, uint8_t len)
{
#ifdef HOMECTRL_ON_MCU
	uint8_t i;
	
	PORTC |= _BV(PC3);
	//_delay_us(500);
	_delay_ms(5);
	for (i=0; i<len; i++)
		uart_putc (data[i]);
	
	_delay_ms(8); /* XXX this is crude. it should be disabled after the transmission actually ends */
	PORTC &= ~(_BV(PC3));
#endif
}
