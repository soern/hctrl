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


static void (*app_ptr)(void) = (void *)0x0000;
static uint8_t pdata[SPM_PAGESIZE];

void bl485_tx_error (homectrl_ctx_t *ctx, uint8_t ecode)
{
	bl485_error_t epk;

	epk.errornum = ecode;
	homectrl_finalize_packet (ctx, (homectrl_hdr_t *) &epk, ha_bl485_error);
	homectrl_tx_packet ((uint8_t *) &epk, sizeof(epk));
}

void boot_program_page (uint16_t in_page, uint8_t *buf)
{
	uint16_t i;
	uint8_t sreg;
	uint32_t page = in_page;
	#if HOMECTRL_ON_MCU
		PORTB ^= _BV(PB5); 
	#endif

	sreg = SREG;
	cli();

	page *= SPM_PAGESIZE;

	eeprom_busy_wait ();

	boot_page_erase (page);
	boot_spm_busy_wait ();      /* Wait until the memory is erased. */

	for (i=0; i<SPM_PAGESIZE; i+=2)
	{
		boot_page_fill (page + i, *((uint16_t *) (buf + i)));
	}

	boot_page_write (page);     // Store buffer in flash page.
	boot_spm_busy_wait();       // Wait until the memory is written.

	/* re-enable flash */
	boot_rww_enable ();

	// Re-enable interrupts (if they were ever enabled).
	SREG = sreg;
	#if HOMECTRL_ON_MCU
		PORTB ^= _BV(PB5); 
	#endif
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



void bl485_tick()
{
	static uint8_t seen_host = 0;


}

int main (void)
//int __attribute__ ((naked)) main (void)
{
	homectrl_ctx_t ctx;
	uint8_t time_last_s = 0, time_s = 0;
	uint8_t last_tx_s = 0;
	uint8_t seen_host = 0;

	uint16_t current_page = 0;

	/* WDT reset flag clear */
	MCUSR &= ~(1 << WDRF);
	wdt_disable();
	
	/* move interrupt vector table to bootloader section */
	cli();
	
	/* RS485 ~read_enable / tx_enable */
	DDRC |= (_BV(PC3));
	PORTC &= ~(_BV(PC3));
	
	/* debug led */
	DDRB |= (_BV(PB5));
	PORTB &= ~(_BV(PB5));

	/* tx pin */
	DDRD |= (_BV(PD0));
	/* rx pullup */
	PORTD |= _BV(PD1);
	

	#if (MCU == atmega328p) || (MCU == atmega168)
	MCUCR = _BV(IVCE);
	MCUCR = (1<<IVSEL);
	#else
		#error MCU not defined, edit the makefile.
	#endif
	

	homectrl_init (&ctx);
	uart_init(UART_BAUD_SELECT(57600,F_CPU)); // 8n1 transmission is set as default


	time_init();
	time_last_s = time_get_s();
	sei();
	
	homectrl_tx_devinfo (&ctx, 1, time_get_s(), time_get_m(), time_get_uptime_h());
	

	while (2)
	{
		uint8_t rv;
		homectrl_hdr_t *hdr = (homectrl_hdr_t *) ctx.rxbuf;
		rv = homectrl_rx_handler (&ctx);
		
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

		if (rv != HCTRL_RX_DATA_READY)
			continue;
		
		/* RX'd somethin ! */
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
				uint8_t rv = bl485_fill_page ((bl485_fill_page_t *) ctx.rxbuf);
				seen_host = 1;

				if (rv != 2)
					break;

				current_page = ((bl485_fill_page_t *) ctx.rxbuf)->page;
			}	
			/* fallthrough if rv == 2 */

			case ha_bl485_crc_page:
				bl485_tx_crc16 (&ctx);
			break;
			case ha_bl485_commit_page:
				boot_program_page (current_page, pdata);
				bl485_tx_error (&ctx, 0x00);
			break;
			#if 0
			{
				bl485_fill_page_t *fp = ctx.rxbuf;
				uint16_t local_crc = 0xffff;
				uint8_t i;
				seen_host = 1;

				for (i=0; i<SPM_PAGESIZE; i++)
				{
					local_crc = _crc16_update (local_crc, fp->data[i]);
				}

				if (local_crc != fp->crc16)
				{
					bl485_tx_error (&ctx, 0xEC);
					break;
				} else
				{
					//boot_program_page (fp->page, fp->data);
					bl485_tx_error (&ctx, 0x00);
				}
			}
			#endif
			break;
			default:
			break;
		}
		ctx.expect_len = 0;
		_homectrl_reset_rxbuf(&ctx);
	}
}
