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

#include "debug.h"

void dbg_print_P (homectrl_ctx_t *ctx, const char *str)
{
	uint8_t i;
	uint8_t tx_len = _HA_HDR_SIZE(homectrl_pkt_dbg_str_t);
	const uint8_t i_max = sizeof(((homectrl_pkt_dbg_str_t *) 0)->data);

	homectrl_pkt_dbg_str_t pkt;
	
	
	/* copy until end of buffer, or if \0 encountered. */
	for (i=0; i<i_max; i++)
	{
		pkt.data[i] = str[i];
		if (str[i] == '\0')
			break;
	}

	pkt.len = i;
	tx_len += i;
	homectrl_finalize_packet (ctx, (homectrl_hdr_t *) &pkt, ha_type_dbg_str);
	
	PORTC &= ~(_BV(PC3));
	for (i=0; i<tx_len; i++)
	{
		uart0_putc (((char *) &pkt)[i]);
	}
	PORTC |= (_BV(PC3));
}
