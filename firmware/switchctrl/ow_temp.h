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
 * switchctrl firmware / onewire temperature sensor handling funcs 
 *
 */
#include <string.h> /* memcpy */

#include "onewire.h"
#include "ds18x20.h"
#include "switchctrl_homectrl.h"
#include <homectrl_common.h>
#include <protocol.h>
#include "time.h"

#ifndef OW_TEMP_H
#define OW_TEMP_H

uint8_t ow_temp_init();
void ow_temp_tick(homectrl_ctx_t *ctx);

#endif
