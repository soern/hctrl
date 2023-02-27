#include "host_crc8.h"

uint8_t _crc8_ccitt_update (uint8_t inCrc, uint8_t inData)
{
#pragma pack(push,1)
	uint8_t   i;
	uint8_t   data;

	data = inCrc ^ inData;

	for ( i = 0; i < 8; i++ )
	{
		if (( data & 0x80 ) != 0 )
		{
			data <<= 1;
			data &= (uint8_t) 0xff;
			data ^= (uint8_t) 0x07;
		} else
		{
			data <<= 1;
			data &= (uint8_t) 0xff;
		}
	}
	return data;
#pragma pack(pop)
}
