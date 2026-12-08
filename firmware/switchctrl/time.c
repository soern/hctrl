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

#include "time.h"

static volatile uint16_t time_ms;
static volatile uint16_t mono_ms;   /* free-running, wraps every 65s. delta arithmetic is fine */
static volatile uint8_t  time_s;
static volatile uint8_t  time_m;
static volatile uint8_t  time_h;

static volatile uint16_t uptime_h;

void time_init()
{
	/* CLK / 64 ==> 250 ticks/ms */
	TCCR0B = _BV(CS01) | _BV(CS00);
	
	/* CompA interrupt enabled */
	TIMSK0 = _BV(OCIE0A);

	OCR0A = 250;

	time_ms = 0;
	mono_ms = 0;
	time_s = 0;
	time_m = 0;
	time_h = 0;

	uptime_h = 0;
}

uint8_t time_get_s()
{
	return time_s;
}
uint8_t time_get_qms()
{
	return (uint8_t) (time_ms >> 2);
}

uint16_t time_get_ms()
{
	return time_ms;
}

/* free-running ms counter. time_get_ms() wraps every second and is therefore
 * useless for timeouts longer than that. */
uint16_t time_get_mono_ms()
{
	uint16_t rv;

	cli();
	rv = mono_ms;
	sei();

	return rv;
}

uint8_t time_get_m()
{
	return time_m;
}

uint8_t time_get_h()
{
	return time_h;
}

uint16_t time_get_uptime_h()
{
	return uptime_h;
}

ISR(TIMER0_COMPA_vect)
{
	mono_ms++;

	time_ms++;
	if (time_ms < 1000)
		return;
	
	time_ms = 0;
	time_s++;

	if (time_s < 60)
		return;
	
	time_s = 0;
	time_m++;

	if (time_m < 60)
		return;
	
	time_m = 0;
	time_h++;
	uptime_h++;
}
