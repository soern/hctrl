/* Copyright (C) 2020-2024 Sören Heisrath <forename at surname dot org>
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
 * debug helper macros 
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <stdint.h>

#pragma once

extern int _dbg_file;
#define dbg(f, a...) dprintf (_dbg_file, "%*s:%*s:% 5i:\t" f "\n", 20, __FILE__, 22, __func__, __LINE__, ##a)
#define err(f, a...) fprintf (stderr, "%*s:%*s:% 5i:\t" f "\n", 20, __FILE__, 22, __func__, __LINE__, ##a)
#ifndef MAX
	#define MAX(a,b) ((a>b)?a:b)
#endif
