#include "homectrl_common.h"


#if HOMECTRL_ON_MCU
void homectrl_reset_mcu()
{
	cli();
	wdt_disable();
	wdt_reset();
	wdt_enable(WDTO_15MS);
	while(23) asm volatile ("nop");
}
#endif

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
	ctx->rxbuf[0] = 0x00;
	ctx->rxbuf_len = 0;
}

/* remove <len> bytes from rxbuf and adjust state accordingly
 */
void homectrl_clear_packet (homectrl_ctx_t *ctx, uint8_t len)
{
	if (len == 0)
		return;

	if (ctx->rxbuf_len <= len)
	{
		_homectrl_reset_rxbuf(ctx);
		return;
	}
	_homectrl_align_rxbuf (ctx);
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

	if (!pre_found || pre_offset == ctx->rxbuf_len)
	{
		_homectrl_reset_rxbuf (ctx);
		return;
	}

	for (i=0; i<ctx->rxbuf_len - pre_offset; i++)
	{
		ctx->rxbuf[i] = ctx->rxbuf[i+pre_offset];
	}
	ctx->rxbuf_len -= pre_offset;
}

/* append data to rxbuf. returns the amount of consumed data
 */
uint8_t homectrl_rx_fillbuf (homectrl_ctx_t *ctx, uint8_t *in_data, uint8_t len)
{
	uint8_t i=0;
	for (i=0; i<len && ctx->rxbuf_len < sizeof(ctx->rxbuf); ctx->rxbuf_len++, i++)
	{
		ctx->rxbuf[ctx->rxbuf_len] = in_data[i];
	}

	return i;
}


/* new rx handler. function can be routinely called in the main() loop */
void homectrl_rx_handler (homectrl_ctx_t *ctx)
{
	uint8_t expect_len = 0;
	homectrl_hdr_t *hdr;

	/* shift data in rxbuf so that the first byte is the preamble */
	if (ctx->rxbuf[0] != HOMECTRL_PREAMBLE)
	{
		_homectrl_align_rxbuf(ctx);
	}

	if (ctx->rxbuf_len < sizeof(homectrl_hdr_t))
		return; /* minimum size not yet reached */
	
	hdr = (homectrl_hdr_t *) ctx->rxbuf;
	expect_len = homectrl_pktlen (hdr->type, ctx->rxbuf);
	if (expect_len == 0)
	{
		/* also clears unknown packets - e.g. on bootloader */
		_homectrl_align_rxbuf(ctx);
		return;
	}
	
	if (expect_len <= ctx->rxbuf_len)
	{
		uint8_t expect_crc8;
		expect_crc8 = homectrl_crc_packet (ctx->rxbuf, expect_len);

		if (expect_crc8 != hdr->crc)
		{
			//printf("\n\n *** PACKET DROPPED %02x %02x ***\n\n", expect_crc8, hdr->crc);
			#if HOMECTRL_ON_MCU
			// PORTB ^= _BV(PB5);
			#endif
			_homectrl_align_rxbuf(ctx);
			return;
		}
	} else
	{
		return;
	}

	#if HOMECTRL_ON_MCU
	PORTB ^= _BV(PB5);
	#endif
	
	/* this is the default handler for common types. all other types need to be handled by the calling func */
	switch (hdr->type)
	{
		case ha_type_dbg_echo_rq:
			hdr->type = ha_type_dbg_echo_reply;
			homectrl_echo_packet (ctx);
			homectrl_clear_packet (ctx, expect_len);
		break;
	#ifdef HOMECTRL_ON_MCU
		case ha_type_ctrl_rst:
		{
			homectrl_pkt_ctrl_rst_t *pkt_in = (homectrl_pkt_ctrl_rst_t *) ctx->rxbuf;

			if (pkt_in->magic != (ctx->my_addr ^ HOMECTRL_CTRL_RESET_M0)) break;
			
			homectrl_reset_mcu();
			/* not reached */
		}
		break;
	#endif
		default:
			homectrl_rx_handler_local (ctx);
			homectrl_clear_packet (ctx, expect_len);
			return; /* let it be handled by calling function */ 
	}
	return;
}

uint8_t homectrl_rx_handler_old (homectrl_ctx_t *ctx)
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
	#if HOMECTRL_ON_MCU	
		unsigned int rv;
		/* HOST CODE IS MISSING HERE. */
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
	{
		return HCTRL_RX_DATA_NONE; /* not there yet... */
	}
	
	if (ctx->expect_len > 0 && ctx->rxbuf_len < ctx->expect_len)
	{
		return HCTRL_RX_DATA_NONE; /* expecting something, but not there yet */
	}
		
	/* if we came here, we have a somewhat valid header, or something that looks like it
	 *  ...but may not have a full packet yet */
	
	if (ctx->expect_len == 0)
	{
	#if HOMECTRL_ON_MCU
		if (hdr->id != ctx->my_addr)
	#else
		if (hdr->id != ctx->my_addr && ctx->my_addr != 0xff)
	#endif
		{
			return HCTRL_RX_DATA_NONE;
		}

		ctx->expect_len = homectrl_pktlen (hdr->type, ctx->rxbuf);
		
		/* unknown packet type */
		if (ctx->expect_len == 0)
		{
			_homectrl_align_rxbuf(ctx);
			return HCTRL_RX_DATA_NONE; /* try again next call */
		}
	}

	if (ctx->expect_len > ctx->rxbuf_len)
	{
		return HCTRL_RX_DATA_NONE;
	}
	
	/* expect_len <= rxbuf_len ==> fully received */

	pkt_crc = homectrl_crc_packet (ctx->rxbuf, ctx->expect_len);
	if (hdr->crc != pkt_crc)
	{
	#ifdef HOMECTRL_ON_MCU
		//PORTB ^= _BV(PB5); 
	#else
		printf ("CRC error: expected %02x, got %02x [%02x %02x %02x %02x %02x %02x]\n", pkt_crc, hdr->crc,
			ctx->rxbuf[0], ctx->rxbuf[1], ctx->rxbuf[2], ctx->rxbuf[3], ctx->rxbuf[4], ctx->rxbuf[5]);
	#endif
		_homectrl_align_rxbuf(ctx);
		ctx->expect_len = 0;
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
		case ha_type_ctrl_rst:
		{
			homectrl_pkt_ctrl_rst_t *pkt_in = (homectrl_pkt_ctrl_rst_t *) ctx->rxbuf;

			if (pkt_in->magic != (ctx->my_addr ^ HOMECTRL_CTRL_RESET_M0)) break;
			
			homectrl_reset_mcu();
			/* not reached */
		}
		break;
	#endif
		default:
			homectrl_rx_handler_local (ctx);
			//_homectrl_align_rxbuf(ctx);
			homectrl_clear_packet (ctx, ctx->expect_len);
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

uint8_t homectrl_pktlen (homectrl_type_e in_type, uint8_t *pkt)
{
	switch (in_type)
	{
	#ifndef IS_BOOTLOADER

		case ha_type_dbg:
		case ha_type_dbg_str:
		{
			homectrl_hdr_t *hdr = (homectrl_hdr_t *) pkt;
			uint8_t p_len = _HA_HDR_SIZE(homectrl_pkt_dbg_t);
			p_len += ((homectrl_pkt_dbg_t *) hdr)->len;
			return p_len;
		}
		break;
		case ha_type_temp:
			return sizeof(homectrl_pkt_temp_t);
		break;
		case ha_type_swstat:		return sizeof(homectrl_pkt_swstat_t);
		
		case ha_type_relais_stat:	return sizeof(homectrl_pkt_relais_stat_t);
		case ha_type_relais_set:	return sizeof(homectrl_pkt_relaisset_t);
		case ha_type_dim_set:		return sizeof(homectrl_pkt_dim_set_t);
		
		case ha_type_dbg_echo_reply:
		case ha_type_dbg_echo_rq:	return sizeof(homectrl_pkt_dbg_echo_t);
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
	hdr->id = ctx->my_addr; //eeprom_read_byte (HOMECTRL_EEP_ADDR);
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
	
	homectrl_tx_enable();
	_delay_us(30);
	for (i=0; i<len; i++)
		uart_putc (data[i]);

	/* conservative delay: 17us/bit -> add 200us per Byte */
	for (i=0; i<len; i++)
		_delay_us(200); 
	homectrl_rx_enable();
#endif
}
