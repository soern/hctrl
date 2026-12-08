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

#include <avr/interrupt.h>
#include <avr/io.h>

#ifndef TIME_H
#define TIME_H

/*
struct time_task_ctx_s;
typedef void (*time_task_t) (struct *time_task_ctx_s);
typedef struct time_task_ctx_s
{
	time_task_t task;
	// next execution?
} time_task_ctx_t;
*/
void time_init();
uint16_t time_get_ms();
uint16_t time_get_mono_ms();   /* free-running, wraps after 65s */
uint8_t time_get_qms();
uint8_t time_get_s();
uint8_t time_get_m();
uint8_t time_get_h();

uint16_t time_get_uptime_h();

#endif
