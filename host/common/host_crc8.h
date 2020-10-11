#include <stdint.h>
#include <protocol.h>
#include <stddef.h>
#include <assert.h>

#ifndef HOST_CRC8_H
#define HOST_CRC8_H


#pragma pack(push,1)
uint8_t _crc8_ccitt_update (uint8_t inCrc, uint8_t inData);
#pragma pack(pop)

#endif
