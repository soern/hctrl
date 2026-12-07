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

#include <stdint.h>
#include <avr/io.h>

#pragma once

#define UART_TX_PRE (PORTC |= (_BV(PC3)));     (PORTB |= (_BV(PB5)))
#define UART_TX_POST (PORTC &= ~(_BV(PC3)));   (PORTB &= (~(_BV(PB5))))

#ifndef COMMON_H
#define COMMON_H 1


typedef uint8_t color_t[3];
#endif
