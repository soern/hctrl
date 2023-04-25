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
#include <avr/interrupt.h>
#include <avr/io.h>

#ifndef TIME_H
#define TIME_H

void time_init();
uint16_t time_get_ms();
uint8_t time_get_qms();
uint8_t time_get_s();
uint8_t time_get_m();
uint8_t time_get_h();

uint16_t time_get_uptime_h();

#endif
