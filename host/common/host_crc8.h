#include <stdint.h>
#include <protocol.h>
#include <stddef.h>
#include <assert.h>

#ifndef HOST_CRC8_H
#define HOST_CRC8_H


uint8_t _crc8_ccitt_update (uint8_t inCrc, uint8_t inData);
uint8_t homectrl_crc_packet (uint8_t *packet_data, uint8_t packet_len);

#endif
