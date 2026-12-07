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

int main(void)
{
	DDRD &= ~(_BV(PD6) | _BV(PD5) | _BV(PD4) | _BV(PD3));
	PORTD|= (_BV(PD6) | _BV(PD5) | _BV(PD4) | _BV(PD3));

	DDRB |= _BV(PB5);

	while(1)
	{
		if (PIND & _BV(PD6))
			PORTB |= _BV(PB5);
		else
			PORTB &= ~(_BV(PB5));
	}
}
