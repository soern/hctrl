#include <avr/io.h>
#include <avr/power.h>
#include <avr/sleep.h>
#include <avr/wdt.h>
#include <avr/interrupt.h>
#include <util/delay.h>
#include <stdio.h>
#include <string.h>

#include "relaisctrl_common.h"
#include "uart.h"
#include "time.h"
#include "protocol.h"
//#include "homectrl_fw_common.h"
#include "homectrl_common.h"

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

	switch (hdr->type)
	{
		case ha_type_relais_stat:
			break;

		case ha_type_relais_set:
			break;

		case ha_type_dim_set:
			break;

		default:
			return;
	}
}


int main(void)
{
	homectrl_ctx_t ctx;

	cli();
	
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
	uart_init(UART_BAUD_SELECT(57600,F_CPU)); // 8n1 transmission is set as default
	//uart_init(BAUD_CALC(19200));
	//uart_init(UART_BAUD_SELECT(57600,F_CPU)); // 8n1 transmission is set as default

	homectrl_init(&ctx);
	wdt_enable (WDTO_2S);
	
	sei();


	homectrl_tx_devinfo (&ctx, 0, time_get_s(), time_get_m(), time_get_uptime_h());



	/*
	adc_channel_enable(0);
	adc_channel_enable(1);
	adc_channel_enable(2);
	*/

	while(23)
	{
		homectrl_rx_handler(&ctx);

		wdt_reset();
	}
}
