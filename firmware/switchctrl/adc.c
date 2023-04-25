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
 * switchctrl firmware / adc handling functions
 *
 */
#include "adc.h"

volatile static adc_channel_params_t _adc_channel[8];

void adc_select_channel (uint8_t p)
{
	ADMUX &= 0xf0;
	ADMUX |= p;
}

void adc_init()
{
	uint8_t i;

	/* reference AREF on AVCC, MUX = ADC0 */
	ADMUX = _BV(ADLAR) | _BV(REFS0) | 0x07;
	
	/* prescaler 256 */
	ADCSRA = _BV(ADEN) | _BV(ADSC) | _BV(ADPS2) | _BV(ADPS1) | _BV(ADPS0);

	/* free running */
	ADCSRB = 0x00;

	for (i=0; i<8; i++)
	{
		_adc_channel[i].avg   = 0x00;
		_adc_channel[i].flags = ADCLIB_CHANNEL_STATE_INIT | ADCLIB_CHANNEL_STATE_DISABLED;
	}
}

void adc_store_result (uint8_t chan)
{
	switch (_adc_channel[chan].flags & ADCLIB_CHANNEL_AVG_MASK)
	{
		case ADCLIB_CHANNEL_AVG0:
		break;
		case ADCLIB_CHANNEL_AVG4:
			_adc_channel[chan].avg -= _adc_channel[chan].avg >> 2;
			break;
		case ADCLIB_CHANNEL_AVG16:
			_adc_channel[chan].avg -= _adc_channel[chan].avg >> 4;
			break;
		case ADCLIB_CHANNEL_AVG256:
			_adc_channel[chan].avg -= _adc_channel[chan].avg >> 8;
			break;
		default:
			break;
	}
	_adc_channel[chan].avg += ADCH;
}

uint8_t adc_get_u8 (uint8_t chan)
{
	switch (_adc_channel[chan].flags & ADCLIB_CHANNEL_AVG_MASK)
	{
		case ADCLIB_CHANNEL_AVG0:
			return (uint8_t) (_adc_channel[chan].avg & 0xff);

		case ADCLIB_CHANNEL_AVG4:
			return (uint8_t) ((_adc_channel[chan].avg >> 2) & 0xff);

		case ADCLIB_CHANNEL_AVG16:
			return (uint8_t) ((_adc_channel[chan].avg >> 4) & 0xff);

		case ADCLIB_CHANNEL_AVG256:
			return (uint8_t) ((_adc_channel[chan].avg >> 8) & 0xff);
	}
	return 0;
}

void adc_tick()
{
	static uint8_t c_channel = 0;
	
	if (!(_adc_channel[c_channel].flags & ADCLIB_CHANNEL_STATE_DISABLED)
		&& (ADCSRA & _BV(ADSC)))
	{
		_adc_channel[c_channel].counter++;
		adc_store_result (c_channel);

		if ((_adc_channel[c_channel].counter & 0x03) < 0x03)
			ADCSRA |= _BV(ADSC) | _BV(ADEN);
	
		/* state transition: init => ready */
		if (_adc_channel[c_channel].flags & ADCLIB_CHANNEL_STATE_INIT)
		{
			uint8_t min = 0xff;

			switch (_adc_channel[c_channel].flags & ADCLIB_CHANNEL_AVG_MASK)
			{
				case ADCLIB_CHANNEL_AVG0:
					min = 0;
					break;


				case ADCLIB_CHANNEL_AVG4:
					min = 4;
					break;

				case ADCLIB_CHANNEL_AVG16:
					min = 16;
					break;

				default:
					break;
			}

			if (min <= _adc_channel[c_channel].counter)
			{
				_adc_channel[c_channel].flags &= ADCLIB_CHANNEL_STATE_MASK;
				_adc_channel[c_channel].flags |= ADCLIB_CHANNEL_STATE_READY;
			}
		}
	}
	
		

	if ((_adc_channel[c_channel].counter & 0x03) < 0x03
		&&  !(_adc_channel[c_channel].flags & ADCLIB_CHANNEL_STATE_DISABLED))
		return;

	/* counter or disabled */
	for (; c_channel < 8; c_channel++)
	{
		if (!(_adc_channel[c_channel].flags & ADCLIB_CHANNEL_STATE_DISABLED))
			break;
	}

	if (c_channel >= 8)
		c_channel = 0;

	/* we've come to channel 0, but it was disabled */
	if ((_adc_channel[c_channel].flags & ADCLIB_CHANNEL_STATE_DISABLED))
		return;

	adc_select_channel(c_channel);
	ADCSRA |= _BV(ADSC) | _BV(ADEN);
}

void adc_channel_enable (uint8_t channel)
{
	if (!(_adc_channel[channel].flags |= ADCLIB_CHANNEL_STATE_DISABLED))
		return;

	_adc_channel[channel].flags &= ADCLIB_CHANNEL_STATE_MASK;
	_adc_channel[channel].flags |= ADCLIB_CHANNEL_STATE_INIT;
	_adc_channel[channel].counter = 0;
}

void adc_channel_disable (uint8_t channel)
{
	if (_adc_channel[channel].flags |= ADCLIB_CHANNEL_STATE_DISABLED)
		return;
	
	_adc_channel[channel].flags &= ADCLIB_CHANNEL_STATE_MASK;
	_adc_channel[channel].flags |= ADCLIB_CHANNEL_STATE_DISABLED;
}
