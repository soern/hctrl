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
