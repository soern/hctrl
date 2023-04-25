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
 * homectrl firmware common functions / time tracking helpers
 *
 */
#include "time.h"

static volatile uint16_t time_ms;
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
