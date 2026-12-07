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

/* crc_ref.c — reference CRC harness for cross-checking tools/bootloaderctrl.py.
 *
 * The CRC routines below are VERBATIM copies of the C originals:
 *   - _crc8_ccitt_update():  host/common/host_crc8.c
 *   - _bl_crc16():           host/bootloaderctrl/main.c  (== CRC-16/ARC)
 *   - crc_packet():          homectrl_crc_packet() rule from common/homectrl_common.c
 *                            (crc byte slot at offset 3 computed as 0x00)
 *
 * Protocol: stdin, one vector per line:  V <hex bytes, space separated>
 * Output:   one line per vector:         <crc8> <crc16>   (both lowercase hex)
 * Vectors must be <= 255 bytes (homectrl_crc_packet takes a uint8_t length).
 *
 * Build + use (test_crc_crosscheck_vs_c_harness in test_bootloaderctrl.py
 * does this automatically):
 *   gcc -Wall -O2 -o crc_ref crc_ref.c
 *   echo "V aa 7c d1 14 00 01 01 01 00 00 00" | ./crc_ref   ->  14 <crc16>
 */
#include <stdint.h>
#include <stdio.h>

/* verbatim from host/common/host_crc8.c */
uint8_t _crc8_ccitt_update(uint8_t inCrc, uint8_t inData)
{
	uint8_t   i;
	uint8_t   data;

	data = inCrc ^ inData;

	for ( i = 0; i < 8; i++ )
	{
		if (( data & 0x80 ) != 0 )
		{
			data <<= 1;
			data ^= 0x07;
		} else
		{
			data <<= 1;
		}
	}
	return data;
}

/* verbatim from host/bootloaderctrl/main.c */
uint16_t _bl_crc16(uint16_t crc, uint8_t a)
{
	int i;

	crc ^= a;
	for (i = 0; i < 8; ++i)
	{
		if (crc & (uint16_t) 0x0001)
			crc = (crc >> 1) ^ (uint16_t) 0xA001;
		else
			crc = (crc >> 1);
	}
	return crc;
}

/* homectrl_crc_packet() equivalent: crc slot (offset 3) treated as 0x00 */
static uint8_t crc_packet(uint8_t *d, uint8_t len)
{
	uint8_t c = 0x00;
	uint8_t i;

	for (i = 0; i < len; i++)
		c = _crc8_ccitt_update(c, i == 3 ? 0x00 : d[i]);
	return c;
}

int main(void)
{
	char line[4096];

	while (fgets(line, sizeof(line), stdin)) {
		if (line[0] != 'V')
			continue;
		char *p = line + 1;
		while (*p == ' ')
			p++;
		uint8_t buf[255];
		int n = 0;
		while (*p && *p != '\n' && n < 255) {
			unsigned v;
			if (sscanf(p, "%2x", &v) != 1)
				break;
			buf[n++] = (uint8_t) v;
			while (*p && *p != ' ')
				p++;
			while (*p == ' ')
				p++;
		}
		uint16_t c16 = 0xffff;
		int i;
		for (i = 0; i < n; i++)
			c16 = _bl_crc16(c16, buf[i]);
		printf("%02x %04x\n", crc_packet(buf, (uint8_t) n), c16);
	}
	return 0;
}