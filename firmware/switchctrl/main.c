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
 * switchctrl firmware
 *
 * TODO
 * - add TWI temp sensor support
 *
 */
#include <avr/io.h>
#include <avr/power.h>
#include <avr/sleep.h>
#include <avr/wdt.h>
#include <avr/interrupt.h>
#include <util/delay.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>

#include "../common/homectrl_common.h"

#include "switchctrl_config.h"
#include "uart.h"
#include "adc.h"
#include "time.h"
#include "switchctrl_homectrl.h"
#include "onewire.h"
#include "ds18x20.h"
#include "ow_temp.h"
#include "twi_master.h"

#define SWITCHMSK (_BV(PD6) | _BV(PD5) | _BV(PD4) | _BV(PD3))
#define MYUBBR 16

#define D0 PORTB &= ~(_BV(PB5))
#define D1 PORTB |= (_BV(PB5))

static uint8_t select_block = 0;

/* BAT ADC:
 * 
 * 2.82V   135
 *
 */



void powerdown_sequence ()
{
	return;
	_delay_ms(10);
	clock_prescale_set(clock_div_128);

	DDRB = 0x00;
	PORTB = 0x00;

	DDRD = 0x00;
	PORTD = 0x00;

	cli();
	sleep_enable();
	sleep_bod_disable();
	power_all_disable();
	sleep_cpu();
}


ISR(PCINT2_vect)
{
}

/* @description switches select blocks
 *
 */

void switch_task()
{
	static uint8_t period = 0;

	if (period == 0)
	{
		PORTB |= (_BV(PB0) | _BV(PB1) | _BV(PB2) | _BV(PB3) | _BV(PB4));
		PORTC |= (_BV(PC0) | _BV(PC1));
		PORTD |= (_BV(PD7));
		period++;
	} else if (period == 1)
	{
		/* setup time */
		//PCICR &= ~(_BV(PCIE2));
		if (select_block == 7)
		{
			select_block = 0;
		} else
		{
			select_block++;
		}


		switch (select_block)
		{
			case 0:
				PORTD |= (_BV(PD7));
				PORTB &= ~(_BV(PB0));
			break;
			case 1:
				PORTB |= (_BV(PB0));
				PORTB &= ~(_BV(PB1));
			break;
			case 2:
				PORTB |= (_BV(PB1));
				PORTB &= ~(_BV(PB2));
			break;
			case 3:
				PORTB |= (_BV(PB2));
				PORTB &= ~(_BV(PB3));
			break;
			case 4:
				PORTB |= (_BV(PB3));
				PORTB &= ~(_BV(PB4));
			break;
			case 5:
				PORTB |= (_BV(PB4));
				PORTC &= ~(_BV(PC0));
			break;
			case 6:
				PORTC |= (_BV(PC0));
				PORTC &= ~(_BV(PC1));
			break;
			case 7:
				PORTC |= (_BV(PC1));
				PORTD &= ~(_BV(PD7));
			break;
		}


		/* pin change interrupts */
		//PCICR |= _BV(PCIE2);
		period++;
	} else
	{
		uint8_t sw_state = (PIND & (_BV(PD3) | _BV(PD4) | _BV(PD5) | _BV(PD6))) >> 3;
		swctrl_swstat_set (select_block, sw_state);
		period = 1;
	}

}
void homectrl_rx_handler_local (homectrl_ctx_t *ctx)
{
	asm volatile ("nop");
}


int main(void)
{
	homectrl_ctx_t ctx;
	cli();
	wdt_disable();
	MCUSR &= ~(_BV(WDRF));
	MCUCR |= _BV(IVCE);
	MCUCR &= ~(_BV(IVSEL));

	/* Block select outputs: Lower left PD7, PB0 .. PB4, lower right: PC0, PC1 */
	DDRB |= (_BV(PB0) | _BV(PB1) | _BV(PB2) | _BV(PB3) | _BV(PB4));
	DDRC |= (_BV(PC0) | _BV(PC1));
	DDRD |= (_BV(PD7));

	/* Inputs: PD3..PD7, PB0 */
	DDRD &= ~(_BV(PD3) | _BV(PD4) | _BV(PD5) | _BV(PD6));
	PORTD |= (_BV(PD3) | _BV(PD4) | _BV(PB5) | _BV(PD6));

	/* RS485 ~read_enable / tx_enable on PD3. set to output and disable */
	DDRC |= (_BV(PC3));
	PORTC &= ~(_BV(PC3));
	
	/* TX pin */
	DDRD |= _BV(PD1);
	/* RX pin pullup */
	PORTC &= _BV(PD0);

	/* pin change interrupts */
	PCMSK2 |= _BV(PCINT19) | _BV(PCINT20) | _BV(PCINT21) | _BV(PCINT22);

	// DBG LED
	DDRB |= _BV(PB5);
	
	homectrl_init (&ctx);

	time_init();
	adc_init();
	//uart_init(BAUD_CALC(57600));
	uart_init(UART_BAUD_SELECT(57600,F_CPU)); // 8n1 transmission is set as default

	wdt_enable (WDTO_2S);
	
	
	sei();


	ow_temp_init();


	tw_init (TW_FREQ_100K, true);

	homectrl_tx_devinfo (&ctx, 0, time_get_s(), time_get_m(), time_get_uptime_h());


	/*
	adc_channel_enable(0);
	adc_channel_enable(1);
	adc_channel_enable(2);
	*/

	while(23)
	{
		adc_tick();
		switch_task();
		swctrl_tick(&ctx);
		ow_temp_tick(&ctx);
		homectrl_rx_handler(&ctx);

		wdt_reset();
	}
}
