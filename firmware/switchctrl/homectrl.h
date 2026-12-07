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
#include <string.h>
#include "../common/protocol.h"
#include "../common/homectrl_common.h"
#include "time.h"

#ifndef HOMECTRL_H
#define HOMECTRL_H


/* interval in ms for prio X messages */
#define HOMECTRL_TX_INTERVAL_P0 41
#define HOMECTRL_TX_INTERVAL_P1 157
#define HOMECTRL_TX_INTERVAL_P2 421
#define HOMECTRL_TX_INTERVAL_P3 3701

/* number of repetitions per prio */
#define HOMECTRL_NUM_SW_REPEAT 4
#define HOMECTRL_NUM_PRIO_LEVELS 4

/* time [s] between temperature measurements
 * maximum: 196
 */
//#define HOMECTRL_TEMP_MEAS_INTERVAL 45 /*7 */
#define HOMECTRL_TEMP_MEAS_INTERVAL 47 /*7 */

#define HOMECTRL_TX_INTERVAL_DFLT HOMECTRL_TX_INTERVAL_P3

#ifndef MIN
	#define MIN(a,b) ((a<b)?a:b)
#endif


extern sw_stat_t sw_stat;

void swctrl_tick(homectrl_ctx_t *ctx);

/* @description set current state of switch status */
void swctrl_swstat_set (uint8_t in_block, uint8_t in_stat, homectrl_ctx_t *ctx);

/* @description trigger immediate switch status transmission */
void swctrl_trigger_sw_update (homectrl_ctx_t *ctx);

/* @description transmit current switch status packet */
void swctrl_swstat_tx (homectrl_ctx_t *ctx);



#endif /* ifndef HOMECTRL_H */
