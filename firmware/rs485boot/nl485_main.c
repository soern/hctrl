/*   NAKKALOADER485 - a half duplex RS485 bootloader with too many dependencies. 
 *
 *   This program is free software; you can redistribute it and/or modify
 *   it under the terms of the GNU General Public License as published by
 *   the Free Software Foundation; either version 2 of the License, or
 *   (at your option) any later version.
 *
 *   This program is distributed in the hope that it will be useful,
 *   but WITHOUT ANY WARRANTY; without even the implied warranty of
 *   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *   GNU General Public License for more details.
 *
 *   You should have received a copy of the GNU General Public License
 *   along with this program; if not, write to the Free Software
 *   Foundation, Inc., 675 Mass Ave, Cambridge, MA 02139, USA.
 *
 *   Copyright (C) 2020
 *       Soeren Heisrath (forename at surname dot org)
 */
#include <inttypes.h>
#include <avr/io.h>
#include <avr/wdt.h>
#include <avr/boot.h>
#include <avr/interrupt.h>
#include <avr/pgmspace.h>
#include <stdint.h>
#include <string.h>
#include <util/crc16.h>
#include <util/delay.h>

#include "nl485_config.h"
#include "../../common/protocol.h"
#include <homectrl_common.h>
#include "time.h"

#define WRITEGUARD_UNLOCKED 0x8491


static void (*app_ptr)(void) = (void *)0x0000;
static uint8_t pdata[SPM_PAGESIZE];

extern void homectrl_rx_handler_local (homectrl_ctx_t *);
int8_t seen_host = 0;
uint16_t current_page = 0;

/* safeguard values to prevent accidental write */
uint16_t write_guard = 0x0000;

#define SGUARD_FILLPAGE    0x01
#define SGUARD_TXCRC16     0x02
#define SGUARD_COMMITPAGE  0x10
#define SGUARD_MAIN        0x80
#define SGUARD_ALL         (SGUARD_FILLPAGE | SGUARD_TXCRC16 | SGUARD_COMMITPAGE | SGUARD_MAIN)
uint8_t state_guard = 0x00;

uint8_t bl485_fill_page (bl485_fill_page_t *fp);
static void bl485_boot_app (void);
void bl485_tx_crc16 (homectrl_ctx_t *ctx);
void boot_program_page (uint16_t in_page, uint8_t *buf);
void bl485_tx_error (homectrl_ctx_t *ctx, uint8_t ecode);


void homectrl_rx_handler_local (homectrl_ctx_t *ctx)
{

	homectrl_hdr_t *hdr = (homectrl_hdr_t *) ctx->rxbuf;
	uint8_t proc_bl_packet = 1;

	switch (hdr->type)
	{
		case ha_bl485_init:
			seen_host = 1;
		break;
		case ha_bl485_boot:
			bl485_boot_app();
		break;
		case ha_bl485_fill_page:
		{
			bl485_fill_page_t *fpcmd = (bl485_fill_page_t *) ctx->rxbuf;
			uint8_t rv = bl485_fill_page (fpcmd);
			seen_host = 1;

			if (rv != 2)
				break;

			current_page = fpcmd->page;
			state_guard |= SGUARD_FILLPAGE;
		}	
		/* fallthrough if rv == 2 */

		case ha_bl485_crc_page:
			//PORTB ^= _BV(PB5); 
			//_delay_ms(30);
			bl485_tx_crc16 (ctx);
			state_guard |= SGUARD_TXCRC16;
		break;
		case ha_bl485_commit_page:
			state_guard |= SGUARD_COMMITPAGE;
			boot_program_page (current_page, pdata);
			state_guard = 0x00;
			bl485_tx_error (ctx, 0x00);
		break;
		default:
			proc_bl_packet = 0;
		break;
	}
	
	/* reset WDT only if we processed a bootloader packet */
	if (proc_bl_packet)
		wdt_reset();
}


void bl485_tx_error (homectrl_ctx_t *ctx, uint8_t ecode)
{
	bl485_error_t epk;

	epk.errornum = ecode;
	homectrl_finalize_packet (ctx, &epk.hdr, ha_bl485_error);
	homectrl_tx_packet ((uint8_t *) &epk, sizeof(epk));
}

void boot_program_page (uint16_t in_page, uint8_t *buf)
{
	uint16_t i;
	uint8_t sreg;
	uint32_t page = in_page;

	// sanity check 1: really seen the host?
	if (!seen_host) return;

	sreg = SREG;
	cli();

#if 1
	page = 0;
	for (i=0; i<in_page; i++)
		page += SPM_PAGESIZE;
#else
	page *= SPM_PAGESIZE;
#endif
	// sanity check 2: have we gone through the expected code flow?
	if (SGUARD_ALL != state_guard)
	{
		while(42);
		homectrl_reset_mcu();
		return; /* not reached */
	}
	
	eeprom_busy_wait ();

	boot_page_erase (page);
	boot_spm_busy_wait ();      /* Wait until the memory is erased. */

	for (i=0; i<SPM_PAGESIZE; i+=2)
	{
		boot_page_fill (page + i, *((uint16_t *) (buf + i)));
	}
	
	eeprom_busy_wait ();

	boot_page_write (page);     // Store buffer in flash page.
	boot_spm_busy_wait();       // Wait until the memory is written.

	/* re-enable flash */
	boot_rww_enable ();

	// Re-enable interrupts (if they were ever enabled).
	SREG = sreg;
	state_guard = 0x00;
}

uint8_t bl485_fill_page (bl485_fill_page_t *fp)
{
	uint8_t i, o = fp->offset;

	for (i=0; i<sizeof(fp->data); i++)
	{
		if (o >= SPM_PAGESIZE)
			return 1;
		pdata[o] = fp->data[i];
		o++;
	}

	if (o == SPM_PAGESIZE)
		return 2;
	
	return 0;
}

void bl485_tx_crc16 (homectrl_ctx_t *ctx)
{
	bl485_crc_page_t pkt;
	uint8_t i;

	pkt.crc16 = 0xffff;

	for (i=0; i<SPM_PAGESIZE; i++)
	{
		pkt.crc16 = _crc16_update (pkt.crc16, pdata[i]);
	}

	homectrl_finalize_packet (ctx, (homectrl_hdr_t *) &pkt, ha_bl485_crc_page);
	homectrl_tx_packet ((uint8_t *) &pkt, sizeof(pkt));
}


static void bl485_boot_app ( void )
{
	cli();
	

	#if (MCU == atmega328p) || (MCU == atmega168)
	MCUCR = _BV(IVCE);
	MCUCR = 0x00;
	#endif
	
	/* sort of failsafe in case the app is fried */
	wdt_enable (WDTO_2S);


	app_ptr();
}


void homectrl_tx_enable()
{
#ifndef RS485_EN_PIN
	#error "RS485_EN_PIN not defined. Did you forget to specify a targetboard?"
#endif
	RS485_EN_PORT |= _BV(RS485_EN_PIN);
}
void homectrl_rx_enable()
{
	RS485_EN_PORT &= ~(_BV(RS485_EN_PIN));
}

void _rx_uart(homectrl_ctx_t *ctx)
{
	unsigned int rv;
	rv = uart_getc();

	if (rv & UART_NO_DATA)
		return; /* done or empty */

	if (ctx->rxbuf_len >= sizeof(ctx->rxbuf))
		return;

	ctx->rxbuf[ctx->rxbuf_len] = (uint8_t) rv;
	if (ctx->rxbuf_len == 0)
	{
		if (ctx->rxbuf[0] != HOMECTRL_PREAMBLE)
			return; /* don't increment, wait until preamble is received */
	}
	ctx->rxbuf_len++;
}


int main (void)
//int __attribute__ ((naked)) main (void)
{
	homectrl_ctx_t ctx;
	uint8_t time_last_s = 0, time_s = 0;
	current_page = 0;

	seen_host = 0;
	
	/* WDT reset flag clear */
	MCUSR &= ~(1 << WDRF);
	wdt_disable();
	
	cli();
	/* move interrupt vector table to bootloader section */
	#if (MCU == atmega328p) || (MCU == atmega168)
	MCUCR = _BV(IVCE);
	MCUCR = (1<<IVSEL);
	#else
		#error MCU not defined, edit the makefile.
	#endif
	wdt_reset();
	wdt_enable(WDTO_8S);
	
	/* RS485 ~read_enable / tx_enable */
	RS485_EN_DDR |= (_BV(RS485_EN_PIN));
	homectrl_rx_enable();
	
	/* debug led */
	DDRB |= (_BV(PB5));
	PORTB &= ~(_BV(PB5));

	/* tx pin */
	RS485_TX_DDR |= (_BV(RS485_TX_PIN));
	/* rx pullup */
	RS485_RX_PORT |= _BV(RS485_RX_PIN);


	homectrl_init (&ctx);
	uart_init(UART_BAUD_SELECT(57600,F_CPU)); // 8n1 transmission is set as default

	time_init();
	time_last_s = time_get_s();
	sei();
	
	homectrl_tx_devinfo (&ctx, 1, time_get_s(), time_get_m(), time_get_uptime_h());

	while (2)
	{
		_rx_uart (&ctx);
		homectrl_rx_handler (&ctx);
		
		/* timeout handling */
		if (time_get_s() != time_last_s)
		{
			time_last_s = time_get_s();
			time_s++;

			if (!seen_host)
				homectrl_tx_devinfo (&ctx, 1, time_get_s(), time_get_m(), time_get_uptime_h());
		}

		if (time_s >= BL_TIMEOUT_S && !seen_host)
		{
			bl485_boot_app ();
		}

		state_guard |= SGUARD_MAIN;
	}
}
