/* Copyright (C) 2020-2024 Sören Heisrath <forename at surname dot org>
 * This file is part of the homectrl system.
 *
 * The homectrl system is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public
 * License as published by the Free Software Foundation; either
 * version 3 of the License, or (at your option) any later version.
 *
 * The homectrl system is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public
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
#include <avr/eeprom.h>

#include "homectrl_common.h"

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

static uint8_t select_block = 0;
static uint8_t pir_config = 0x00;
static uint8_t portb_select_pins = 0x00;

extern void homectrl_rx_handler_local (homectrl_ctx_t *ctx);
extern void homectrl_tx_enable();
extern void homectrl_rx_enable();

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



ISR(PCINT2_vect)
{
}

uint8_t pins_get_status (uint8_t select_block)
{
	/* return normal reading for switch channels */
	if (select_block < 1
		|| select_block > 4
		|| !(pir_config & (0x01 << (select_block-1))))
		return (PIND & (_BV(PD3) | _BV(PD4) | _BV(PD5) | _BV(PD6))) >> 3;
	
	switch (select_block)
	{
		case 1: /* PIR channel 0 */
			return (PINB & _BV(PB1)) ? 0x0E : 0x0F;
		case 2: /* PIR channel 1 */
			return (PINB & _BV(PB2)) ? 0x0D : 0x0F;
		case 3: /* PIR channel 2 */
			return (PINB & _BV(PB3)) ? 0x0B : 0x0F;
		case 4: /* PIR channel 3 */
			return (PINB & _BV(PB4)) ? 0x07 : 0x0F;
	}
	/* should not happen.. */
	return 0xff;
}

/* @description switches select blocks
 *
 */

void switch_task()
{
	static uint8_t period = 0;

	if (period == 0)
	{
		PORTB |= portb_select_pins;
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
				IF_PIR_DISABLED(0, PORTB &= ~(_BV(PB1)));
			break;
			case 2:
				IF_PIR_DISABLED(0, PORTB |= (_BV(PB1)));
				IF_PIR_DISABLED(1, PORTB &= ~(_BV(PB2)));
			break;
			case 3:
				IF_PIR_DISABLED(1, PORTB |= (_BV(PB2)));
				IF_PIR_DISABLED(2, PORTB &= ~(_BV(PB3)));
			break;
			case 4:
				IF_PIR_DISABLED(2, PORTB |= (_BV(PB3)));
				IF_PIR_DISABLED(3, PORTB &= ~(_BV(PB4)));
			break;
			case 5:
				IF_PIR_DISABLED(3, PORTB |= (_BV(PB4)));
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
		uint8_t sw_state; // = (PIND & (_BV(PD3) | _BV(PD4) | _BV(PD5) | _BV(PD6))) >> 3;
		
		sw_state = pins_get_status(select_block);
		swctrl_swstat_set (select_block, sw_state);
		period = 1;
	}

}
void homectrl_rx_handler_local (homectrl_ctx_t *ctx)
{
	asm volatile ("nop");
}

void read_pir_config ()
{
	uint8_t tmp = eeprom_read_byte(SWITCHCTRL_EEP_PIR_CONFIG);

	if (tmp >= 0x01 && tmp <= 0x0f)
	{
		pir_config = tmp;
	} else
	{
		/* unprogrammed or disabled */
		pir_config = 0x00;
	}
}

static int uart_print (char c, FILE *s)
{
	uart_putc(c);
	return 0;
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



int main(void)
{
	homectrl_ctx_t ctx;
	cli();
	wdt_disable();
	read_pir_config();
	static FILE _stdout = FDEV_SETUP_STREAM(uart_print, NULL, _FDEV_SETUP_WRITE);
	stdout = &_stdout;

	MCUSR &= ~(_BV(WDRF));
	MCUCR |= _BV(IVCE);
	MCUCR  = 0x00;
	//MCUCR &= ~(_BV(IVSEL));
	// DBG LED
	DDRB |= _BV(PB5);

	/* Block select outputs: Lower left PD7, PB0 .. PB4, lower right: PC0, PC1 */
	portb_select_pins |= (_BV(PB0));
	IF_PIR_DISABLED(0, portb_select_pins |= (_BV(PB1)));
	IF_PIR_DISABLED(1, portb_select_pins |= (_BV(PB2)));
	IF_PIR_DISABLED(2, portb_select_pins |= (_BV(PB3)));
	IF_PIR_DISABLED(3, portb_select_pins |= (_BV(PB4)));
	DDRB |= portb_select_pins;

	/* pullups for PIRs */
	PORTB |= ~(portb_select_pins);
	
	DDRC |= (_BV(PC0) | _BV(PC1));
	DDRD |= (_BV(PD7));

	/* Inputs: PD3..PD7, PB0 */
	DDRD &= ~(_BV(PD3) | _BV(PD4) | _BV(PD5) | _BV(PD6));
	PORTD |= (_BV(PD3) | _BV(PD4) | _BV(PD5) | _BV(PD6));

	/* RS485 ~read_enable / tx_enable on PD3. set to output and disable */
	DDRC |= (_BV(PC3));
	PORTC &= ~(_BV(PC3));
	
	/* tx pin */
	RS485_TX_DDR |= (_BV(RS485_TX_PIN));
	/* rx pullup */
	RS485_RX_DDR &= ~(_BV(RS485_RX_PIN));
	RS485_RX_PORT |= _BV(RS485_RX_PIN);

	/* pin change interrupts XXX 2024-04-07 */
	//PCMSK2 |= _BV(PCINT19) | _BV(PCINT20) | _BV(PCINT21) | _BV(PCINT22);

	
	homectrl_init (&ctx);

	time_init();
	adc_init();
	//uart_init(BAUD_CALC(57600));
	uart_init(UART_BAUD_SELECT(57600,F_CPU)); // 8n1 transmission is set as default

	wdt_enable (WDTO_8S);
	
	sei();

	ow_temp_init();

	tw_init (TW_FREQ_100K, true);

	homectrl_tx_devinfo (&ctx, pir_config, time_get_s(), time_get_m(), time_get_uptime_h());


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
		// ow_temp_tick(&ctx);
		_rx_uart(&ctx);
		homectrl_rx_handler(&ctx);
		wdt_reset();
		
	}
}
