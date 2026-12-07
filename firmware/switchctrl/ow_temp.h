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

#include <string.h> /* memcpy */

#include "onewire.h"
#include "ds18x20.h"
#include "homectrl.h"
#include <homectrl_common.h>
#include <protocol.h>
#include "time.h"

#ifndef OW_TEMP_H
#define OW_TEMP_H

uint8_t ow_temp_init();
void ow_temp_tick(homectrl_ctx_t *ctx);

#endif
