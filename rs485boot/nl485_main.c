/*   NAKKALOADER - a bootloader for AVR microcontrollers & RFM12
 *   transceivers. (firmware)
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
 *   Copyright (C) 2012
 *       Soeren Heisrath (forename at surename dot org)
 *       Hans-Gert Dahmen (hansinator at das-labor dot org)
 */
#include <inttypes.h>
#include <avr/io.h>
#include <avr/boot.h>
#include <avr/interrupt.h>
#include <avr/pgmspace.h>
#include <stdint.h>
#include <string.h>
#include <util/crc16.h>
#include <util/delay.h>

#include "nl485_config.h"
#include "../common/protocol.h"
#include "time.h"


static void (*app_ptr)(void) = (void *)0x0000;
static uint8_t myaddress;
volatile static uint8_t rxbuf[HOMECTRL_RX_BUF_SIZE];

void boot_program_page (uint32_t page, uint8_t *buf)
{
	uint16_t i;
	uint8_t sreg;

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
}


static void bl485_boot_app ( void )
{
	cli();

	//move interrupts back 
	#if (MCU == atmega328p) || (MCU == atmega168)
	MCUCR = _BV(IVCE);
	MCUCR &= ~(_BV(IVSEL));
	//MCUCR = 0x00;
	#else
	GICR = (1 << IVCE);
	GICR = 0;
	#endif

	app_ptr();
}

void bl485_rx_handler ()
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
	
	if (expect_len > 0 && rxbuf_len < expect_len)
		return; /* we have identified the type and wait for the buffer to fill */
		
	/* if we came here, we have a somewhat valid header, or something that looks like it
	 *  ...but may not have a full packet yet */
	
	if (expect_len == 0)
	{
		if (hdr->id != my_addr)
		{
			_homectrl_align_rxbuf();
			return;
		}

		expect_len = homectrl_pktlen (hdr->type, (uint8_t *) hdr);
		if (expect_len == 0)
			return; /* try again next round or invalid packet */
	}

	if (expect_len > rxbuf_len)
		return;
	
	switch (hdr->type)
	{
		case ha_bl485_init:
		break;
		case ha_bl485_boot:
			bl485_boot_app();
		break;
		case ha_bl485_fill_page:
		break;
		default:
			_homectrl_align_rxbuf();
			return; /* try again next call */
	}

	expect_len = 0;
	_homectrl_reset_rxbuf();
}

void bl485_tick()
{
	static uint8_t seen_host = 0;


}

int main (void)
//int __attribute__ ((naked)) main (void)
{
	uint32_t i = 1;
	uint8_t k, mystate = NLPROTO_SLAVE_CONFIG;
	uint8_t *rxbuf;
	uint8_t mypage[SPM_PAGESIZE];
	uint32_t pagenum = 0;
	uint16_t crcsum = 0;
	nl_flashcmd *mycmd;
	
	/* pollin board */
	DDRD |= _BV(PD7) | _BV(PD5) | _BV(PD6);
	PORTD |= _BV(PD7); // FSK

	/* read address */
	myaddress =
		eeprom_read_byte ((uint8_t *) (((uint8_t) i) + ((uint8_t) NL_ADDRESSPOS)));

	/* move interrupt vector table to bootloader section */
	cli();

	#if (MCU == atmega328p) || (MCU == atmega168)
	MCUCR = (1<<IVCE);
	MCUCR = (1<<IVSEL);
	#else
	GICR = (1<<IVCE);
	GICR = (1<<IVSEL);
	#endif
	sei();
	
	time_init();
	

	while (2)
	{

	}
}
