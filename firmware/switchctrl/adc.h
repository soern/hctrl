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
#include <avr/interrupt.h>

#ifndef ADC_H
#define ADC_H

/* take this many samples to average */
#define ADCLIB_CHANNEL_AVG256 0x03
#define ADCLIB_CHANNEL_AVG16  0x02
#define ADCLIB_CHANNEL_AVG4   0x01
#define ADCLIB_CHANNEL_AVG0   0x00
#define ADCLIB_CHANNEL_AVG_MASK   0x03

/* channel state */
#define ADCLIB_CHANNEL_STATE_INIT      0x00
#define ADCLIB_CHANNEL_STATE_READY     0x80
#define ADCLIB_CHANNEL_STATE_DISABLED  0x40
#define ADCLIB_CHANNEL_STATE_MASK      0xC0

typedef struct adc_channel_params_s
{
	uint16_t avg;
	uint8_t flags;
	uint8_t counter; /* looping counter for polling applications to check for updates */
} adc_channel_params_t;

void adc_select_channel (uint8_t p);
void adc_init();
void adc_tick();
uint8_t adc_get_u8 (uint8_t channel);


#endif

