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

typedef struct
{
	uint8_t address;
	union
	{
		uint8_t pir_config;
		uint8_t pir0:1,
			pir1:1,
			pir2:1,
			pir3:1;
	};
} switchctrl_config_t;

/* PIR config byte eeprom offset
 *
 * PIR config is a bitmask:
 * - bit 0 enables sw_sel_2 (PB1) as PIR input (PIR port 0)
 * - bit 1 enables sw_sel_3 (PB2) as PIR input (PIR port 1)
 * - bit 2 enables sw_sel_4 (PB3) as PIR input (PIR port 2)
 * - bit 3 enables sw_sel_5 (PB4) as PIR input (PIR port 3)
 */
#define SWITCHCTRL_EEP_PIR_CONFIG ((uint8_t *) 0x01)

/* helper macro to check if PIR config is not set of given PIR port
 */
#define IF_PIR_DISABLED(pir_port,expr) if (!(pir_config & (0x01 << pir_port))) (expr)
