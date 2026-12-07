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

#include <avr/io.h>
#include <avr/power.h>
#include <avr/sleep.h>
#include <avr/wdt.h>
#include <avr/interrupt.h>
#include <util/delay.h>
#include <stdio.h>
#include <string.h>

#include "common.h"
#include "usart.h"
#include "time.h"
#include "homectrl.h"

#define SWITCHMSK (_BV(PD6) | _BV(PD5) | _BV(PD4) | _BV(PD3))
#define MYUBBR 16

#define D0 PORTB &= ~(_BV(PB5))
#define D1 PORTB |= (_BV(PB5))

static uint8_t select_block = 0;




ISR(PCINT2_vect)
{
}

/* @description switches select blocks
 *
 */

static void homectrl_rx_handler_local (uint8_t *rxbuf)
{
	/* not doing checks on packet len, all done in homectrl_rx_handler() from common */
	homectrl_hdr_t *hdr = (homectrl_hdr_t *) rxbuf;
}


int main(void)
{
	uint8_t rc;
	
	/* outputs */
	DDRD |= (_BV(PD2) | _BV(PD3) | _BV(PD4) | _BV(PD5) | _BV(PD6) | _BV(PD7));
	DDRB |= (_BV(PB0) | _BV(PB1) | _BV(PB2) | _BV(PB3) | _BV(PB4) | _BV(PB5));
	DDRC |= (_BV(PC2) | _BV(PC3) | _BV(PC4) | _BV(PC5));

	/* rs485 rx/tx */
	DDRC |= (_BV(PC0));


	/* RS485 ~read_enable / tx_enable */
	DDRC |= (_BV(PC0));
	PORTC &= ~(_BV(PC0));

	/* pin change interrupts */
	PCMSK2 |= _BV(PCINT19) | _BV(PCINT20) | _BV(PCINT21) | _BV(PCINT22);

	// DBG LED
	DDRB |= _BV(PB5);


	time_init();
	uart_init(BAUD_CALC(57600));
	//uart_init(BAUD_CALC(19200));
	//uart_init(UART_BAUD_SELECT(57600,F_CPU)); // 8n1 transmission is set as default

	homectrl_init();
	wdt_enable (WDTO_2S);
	
	
	sei();


	dbg_print_P ("hi there!");



	/*
	adc_channel_enable(0);
	adc_channel_enable(1);
	adc_channel_enable(2);
	*/

	while(23)
	{
		homectrl_tick();
		homectrl_rx_handler();

		wdt_reset();
	}
}
