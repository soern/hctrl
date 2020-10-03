#include "host_crc8.h"

uint8_t _crc8_ccitt_update (uint8_t inCrc, uint8_t inData)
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

uint8_t homectrl_crc_packet (uint8_t *packet_data, uint8_t packet_len)
{
	const uint8_t crc_pos = offsetof(homectrl_hdr_t, crc);
	uint8_t c = HOMECTRL_CRC8_IV;
	uint8_t i;

	for (i=0; i<packet_len; i++)
	{
		if (i == crc_pos)
		{
			c = _crc8_ccitt_update (c, 0x00);
		} else
		{
			c = _crc8_ccitt_update (c, packet_data[i]);
		}
	}

	return c;
}
