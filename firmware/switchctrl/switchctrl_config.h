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
 * configuration file for switchctrl firmware 
 *
 */
#include <stdint.h>
#include <avr/io.h>

#pragma once

#define UART_TX_PRE (PORTC |= (_BV(PC3)));     (PORTB |= (_BV(PB5)))
#define UART_TX_POST (PORTC &= ~(_BV(PC3)));   (PORTB &= (~(_BV(PB5))))
