/* Copyright (C) 2022-2023 Sören Heisrath <forename at surname dot org>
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
 * relaisctrl firmware
 *
 * TODO
 *
 *
 * OPTIONAL
 * - implement memory function?
 * -- option A: switches send relais commands on short press, a dimmer-controlled channel is re-enabled to previous state when seeing a relais on command?
 * -- option B: switches always send dimmer relative commands
 */


#include <avr/io.h>
#include <avr/power.h>
#include <avr/sleep.h>
#include <avr/wdt.h>
#include <avr/interrupt.h>
#include <util/delay.h>
#include <stdio.h>
#include <string.h>

#include "uart.h"
#include "time.h"
#include "protocol.h"
//#include "homectrl_fw_common.h"
#include "homectrl_common.h"
#include "relaisctrl_config.h"


#define DIMMER_CHAN_INVALID ((uint8_t) 0xff)

static relais_stat_t relais_stat;
static dim_stat4_t dim_stat;
static uint8_t _relaisctrl_status_prio = 0;
static uint8_t _relaisctrl_status_ser = 0;
static uint16_t ocr_values[N_DIMMER_CHANNELS];
static uint8_t ocr_channels[N_DIMMER_CHANNELS];
static void _dimmer_isr();
void _relaisctrl_status_update();

/* mask of enabled dimmer channels */
static uint8_t dimmer_channels;
void _dimmer_update_schedule();
extern void homectrl_rx_handler_local (homectrl_ctx_t *ctx);
extern void homectrl_tx_enable();
extern void homectrl_rx_enable();

ISR(PCINT2_vect)
{
}

ISR(TIMER1_COMPA_vect)
{
	_dimmer_isr();
}

ISR(TIMER1_OVF_vect)
{
}
void homectrl_tx_enable()
{
	PORTC |= _BV(PC0);
}
void homectrl_rx_enable()
{
	PORTC &= ~(_BV(PC0));
}


void homectrl_rx_enable();

/* internal state handling - does not actuate relais
 */
void _set_relais_state (uint8_t id, uint8_t new_state)
{
	uint8_t idx = id / 8;
	uint8_t setmsk = (0x01 << (id & 0x07));

	if (id > sizeof(relais_stat_t) * 8)
		return;
	
	if (0x00 == new_state)
	{
		relais_stat[idx] &= ~(setmsk);
	} else
	{
		relais_stat[idx] |= setmsk;
	}
}



/* @description switches select blocks
 *
 */

void _set_relais (uint8_t id, uint8_t new_state)
{
	volatile uint8_t *set_port = &PORTB;
	uint8_t set_msk = 0x00;

	switch (id)
	{
		/* 
		 * enumeration starts from south PIN S.2 ... S.9 to North N.2 ... N.9
		 */
		case 0: /* S.2 + Dim 0 */
			set_port = &PORTD;
			set_msk  = (_BV(PD3));
			break;
		case 1: /* S.3 + Dim 1 */
			set_port = &PORTD;
			set_msk  = (_BV(PD2));
			break;
		case 2: /* S.4 + Dim 2 */
			set_port = &PORTD;
			set_msk  = (_BV(PD4));
			break;
		case 3: /* S.5 + Dim 3 */
			set_port = &PORTD;
			set_msk  = (_BV(PD6));
			break;
		case 4: /* S.6 */
			set_port = &PORTD;
			set_msk  = (_BV(PD5));
			break;
		case 5: /* S.7 */
			set_port = &PORTD;
			set_msk  = (_BV(PD7));
			break;
		case 6: /* S.8 */
			set_port = &PORTB;
			set_msk  = (_BV(PB0));
			break;
		case 7: /* S.9 */
			set_port = &PORTB;
			set_msk  = (_BV(PB1));
			break;
		case 8: /* N.2 */
			set_port = &PORTC;
			set_msk  = (_BV(PC5));
			break;
		case 9: /* N.3 */
			set_port = &PORTC;
			set_msk  = (_BV(PC4));
			break;
		case 10: /* N.4 */
			set_port = &PORTC;
			set_msk  = (_BV(PC3));
			break;
		case 11: /* N.5 */
			set_port = &PORTC;
			set_msk  = (_BV(PC2));
			break;
		case 12: /* N.6 */
			set_port = &PORTB;
			set_msk  = (_BV(PB2));
			break;
		case 13: /* N.7 */
			set_port = &PORTB;
			set_msk  = (_BV(PB5));
			break;
		case 14: /* N.8 */
			set_port = &PORTB;
			set_msk  = (_BV(PB3));
			break;
		case 15: /* N.9 */
			set_port = &PORTB;
			set_msk  = (_BV(PB4));
			break;

		default:
			return; /* invalid ID provided */
	}

	_set_relais_state (id, new_state);
	if (id < N_DIMMER_CHANNELS
		&& (dimmer_channels & (0x01<<id)))
	{
		/* do not actually actuate port, but let dimmer ISR handle this */
		return;
	}

	/* actuate relais */
	if (new_state && set_msk)
	{
		*set_port |= set_msk;
	} else if (!new_state && set_msk)
	{
		*set_port &= ~(set_msk);
	}

	_relaisctrl_status_update();
}

/* @brief internal func to either set relative or absolute dimmer values. parses incoming commands from RS485.
 * @param id                identifier of dimmer channel
 * @param new_state         relative or absolute value to subtract, add, or set
 * @param cmd_relative      indicating whether the setting is relative (1) or absolute (0)
 * @param cmd_relative_dir  indicating whether the value is to be subtracted (1) or added (0)
 */

void _set_dimmer (uint8_t id, uint8_t new_state, uint8_t cmd_relative, uint8_t cmd_relative_dir)
{
	/* sanity checks */
	if (id >= N_DIMMER_CHANNELS) return;
	if (new_state > 100) return;
	
	/* mark as dimmer channel */
	dimmer_channels |= (0x01 << id);

	/* a previously relais-controled channel will be turned off
	 * turn relais stat off, in case it was previously enabled */
	_set_relais_state(id, 0);
	
	if (cmd_relative)
	{
		uint8_t tmp = dim_stat[id];
		if (cmd_relative_dir)
		{
			if (tmp < new_state)
			{
				tmp = 0;
			} else
			{
				tmp -= new_state;
			}
			dim_stat[id] = tmp;
		} else
		{
			tmp += new_state;
			if (tmp > 100)
				tmp = 100;

			dim_stat[id] = tmp;
		}
	} else
	{
		dim_stat[id] = new_state;
	}
	_dimmer_update_schedule();
	_relaisctrl_status_update();
}

void homectrl_rx_handler_local (homectrl_ctx_t *ctx)
{
	/* not doing checks on packet len, all done in homectrl_rx_handler() from common */
	homectrl_hdr_t *hdr = (homectrl_hdr_t *) ctx->rxbuf;

	switch (hdr->type)
	{
		case ha_type_relais_stat:
			break;

		case ha_type_relais_set:
		{
			homectrl_pkt_relaisset_t *cmd = (homectrl_pkt_relaisset_t *) ctx->rxbuf;

			if (cmd->r0_do_set != 0x0)
			{
				_set_relais (cmd->id0, cmd->r0_cmd);
			}
			if (cmd->r1_do_set != 0x0)
			{
				_set_relais (cmd->id1, cmd->r1_cmd);
			}
		}
		break;

		case ha_type_dim_set:
		{
			homectrl_pkt_dim_set_t *cmd = (homectrl_pkt_dim_set_t *) ctx->rxbuf;
			_set_dimmer (cmd->id, cmd->dim_value, cmd->dim_relative, cmd->dim_relative_dir);
		}
		break;

		default:
			return;
	}
}


/* @brief transmit current status
 */
void _relaisctrl_status_tx(homectrl_ctx_t *ctx)
{
	const uint8_t i_max = sizeof(relais_stat_t); 
	uint8_t i;
	homectrl_pkt_relais_stat_t pkt;

	pkt.ser = _relaisctrl_status_ser;

	for (i=0; i<i_max; i++)
	{
		pkt.relais_stat[i] = relais_stat[i];
	}

	for (i=0; i<sizeof(dim_stat4_t); i++)
	{
		pkt.dim_stat[i] = dim_stat[i];
	}

	homectrl_finalize_packet (ctx, &pkt.hdr, ha_type_relais_stat);
	homectrl_tx_packet ((uint8_t *) &pkt, sizeof(homectrl_pkt_relais_stat_t));
}

/* @brief trigger status update to be sent. will be handled within status task.
 */
void _relaisctrl_status_update()
{
	_relaisctrl_status_ser++;
	_relaisctrl_status_prio = 3;
}

void _status_task(homectrl_ctx_t *ctx)
{
	static uint16_t next_sw_tx = 0;
	static uint16_t last_invocation = 0;
	uint16_t time_now, time_delta;

	time_now = time_get_ms();

	/* next second? */
	if (time_now < last_invocation)
	{
		time_now += 1000;
	}
	time_delta = time_now - last_invocation;
	last_invocation = time_get_ms();

	if (time_delta > 1000)
	{
		time_delta = 1000;
	}
	
	switch (_relaisctrl_status_prio)
	{
		case 0:
			next_sw_tx = HOMECTRL_TX_INTERVAL_DFLT;
			break;
		case 1:
			next_sw_tx = HOMECTRL_TX_INTERVAL_P3;
			break;
			
		case 2:
			next_sw_tx = HOMECTRL_TX_INTERVAL_P2;
			break;
		
		case 3:
		default:
			next_sw_tx = HOMECTRL_TX_INTERVAL_P1;
			break;
	}

	if (next_sw_tx <= time_delta)
	{
		_relaisctrl_status_tx(ctx);
		
		if (_relaisctrl_status_prio > 0)
			_relaisctrl_status_prio--;
	} else
	{
		next_sw_tx -= time_delta;
	}
}

void _dimmer_init()
{
	/* using mode 6: fast pwm, 9b
	 */

	TCCR1A = _BV(WGM11); /* mode 6: fast pwm, 9b, no pin toggles */
	TCCR1B = _BV(WGM12) | _BV(CS11) | _BV(CS10); /* mode 6, clk / 64 */
	TCCR1C = 0x00; /* no output compares */

	/* interrupt */
	TIMSK1 = _BV(OCIE1A);
}

/* set actual value for dimmer channel output */
inline void _dimmer_act_channel (uint8_t id, uint8_t set_value)
{
	uint8_t set_msk = 0x00;
	

	switch (id)
	{
		case 0:
			set_msk = _BV(PD3);
		break;
		case 1:
			set_msk = _BV(PD2);
		break;
		case 2:
			set_msk = _BV(PD4);
		break;
		case 3:
			set_msk = _BV(PD6);
		break;
		default:
			return;
	}

	if (set_msk && set_value)
	{
		PORTD |= set_msk;
	} else
	{
		PORTD &= ~(set_msk);
	}
}

/* dimmer_isr() - called from counter match interrupt
 * - is periodically called from timer ISR
 * - sets up next-in-line OCR value
 */

static void _dimmer_isr()
{
	static uint8_t current_chan = 0;
	uint8_t i;
	
	/* this shouldn't occur, unless OCR1A is set to 0
	 * - nonetheless, we'll tackle this case here.
	 */
	if (TCNT1 == (uint16_t) 0)
	{
		for (i=0; i < N_DIMMER_CHANNELS; i++)
			_dimmer_act_channel(i, 0);

		return;
	}
	
	/* turn channel off, unless relais_stat is set to 1, which is interpreted as "channel driven in relais mode"
	 */
	if (ocr_values[current_chan] == (uint16_t) 0
		&& 0x00 == (relais_stat[0] & (0x01 << current_chan)))
	{
		_dimmer_act_channel(current_chan, 0);
	} else
	{
		_dimmer_act_channel (current_chan, 1);
		
		/* also set channels that have equal OCR value */
		for (i=current_chan; i < N_DIMMER_CHANNELS-1; i++)
		{
			if (ocr_values[i] != ocr_values[i+1])
				break;

			_dimmer_act_channel (current_chan, 1);
			current_chan++;
		}
	}

	if (current_chan < N_DIMMER_CHANNELS-1)
	{
		current_chan++;	
	} else
	{
		current_chan = 0;
	}
	
	OCR1A = ocr_values[current_chan];
}

void _dimmer_update_schedule()
{
	uint8_t i, k, min = 255, min_chan = 255;
	
	for (k=0; k<N_DIMMER_CHANNELS; k++)
	{
		uint16_t tmp;

		for (i=0; i<N_DIMMER_CHANNELS; i++)
		{
			if (min < dim_stat[i])
				continue;

			min = dim_stat[i];
			min_chan = i;
		}

		if (dim_stat[k] == 100)
		{
			_dimmer_act_channel (k, 1);
			min_chan = DIMMER_CHAN_INVALID;
		} else if (dim_stat[min_chan] == 0)
		{
			_dimmer_act_channel (k, 0);
			min_chan = DIMMER_CHAN_INVALID;
		}

		ocr_channels[k] = min_chan;

		tmp = dim_stat[k] * 512;
		tmp /= ((uint16_t) 100);
		ocr_values[k] = tmp;
	}
}


int main(void)
{
	uint8_t i;
	homectrl_ctx_t ctx;

	cli();
	wdt_disable();
	MCUSR &= ~(_BV(WDRF));
	MCUCR |= _BV(IVCE);
	MCUCR &= ~(_BV(IVSEL));
	
	/* outputs */
	DDRD |= (_BV(PD2) | _BV(PD3) | _BV(PD4) | _BV(PD5) | _BV(PD6) | _BV(PD7));
	DDRB |= (_BV(PB0) | _BV(PB1) | _BV(PB2) | _BV(PB3) | _BV(PB4) | _BV(PB5));
	DDRC |= (_BV(PC2) | _BV(PC3) | _BV(PC4) | _BV(PC5));

	/* rs485 tx: output */
	DDRC |= (_BV(PC1));
	/* rx: input */
	PORTC |= _BV(PC0);


	/* RS485 ~read_enable / tx_enable */
	DDRC |= (_BV(PC0));
	PORTC &= ~(_BV(PC0));

	/* pin change interrupts */
	PCMSK2 |= _BV(PCINT19) | _BV(PCINT20) | _BV(PCINT21) | _BV(PCINT22);

	// DBG LED
	DDRB |= _BV(PB5);

	/* init relais / dimmer states */
	for (i=0; i<sizeof(relais_stat_t); i++)
		relais_stat[i] = 0;
	for (i=0; i<N_DIMMER_CHANNELS; i++)
		dim_stat[i] = 0;
	/* no dimmer channels enabled - may consider to do this via EEPROM config later
	 * for the moment, this will be decided on the fly, i.e. a dimmer channel is enabled
	 * upon the reception of the first dimming command
	 */	
	dimmer_channels = 0x00;

	time_init();
	uart_init(UART_BAUD_SELECT(57600,F_CPU)); // 8n1 transmission is set as default
	//uart_init(BAUD_CALC(19200));
	//uart_init(UART_BAUD_SELECT(57600,F_CPU)); // 8n1 transmission is set as default

	homectrl_init(&ctx);
	wdt_enable (WDTO_2S);

	_dimmer_init();

	
	sei();


	homectrl_tx_devinfo (&ctx, 0, time_get_s(), time_get_m(), time_get_uptime_h());



	while(23)
	{
		homectrl_rx_handler(&ctx);
		_status_task(&ctx);
		wdt_reset();
	}
}
