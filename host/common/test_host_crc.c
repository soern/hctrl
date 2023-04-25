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
 * test for the host-side crc8 implementation
 */
#include <stdio.h>
#include <stdlib.h>
#include <protocol.h>
#include "host_crc8.h"

int main (int ac, char *av[])
{
	uint8_t testdata[] = {0x01, 0x83, 0x7e, 0x82, 0xE4, 0x47, 0x94, 0xAA, 0x81, 0xBF, 0xBB};
	homectrl_pkt_swstat_t *swstat;
	int i;
	uint8_t crc;

	swstat = (homectrl_pkt_swstat_t *) testdata;

	for (i=0; i<200; i++)
	{
		swstat->ser++;
		crc = homectrl_crc_packet ((uint8_t *) swstat, sizeof(testdata));
		printf ("crc: %02x, %02x\n", crc, swstat->hdr.crc);
	}
	
	return 0;
}
