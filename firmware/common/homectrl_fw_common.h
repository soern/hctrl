#include <stdint.h>
#include <util/crc16.h>
#include <stddef.h>
#include <avr/eeprom.h>
#include <avr/wdt.h>
#include <util/delay.h>
#include <string.h> /* memset() */

/* below files have to have correct include path from project */
//#include "../../common/protocol.h"
#include "../common/protocol.h"

#include "debug.h"
#include "time.h"

#ifndef HOMECTRL_FW_COMMON_H
#define HOMECTRL_FW_COMMON_H


#define HOMECTRL_EEP_ADDR 0x00

/* interval in ms for prio X messages */
#define HOMECTRL_TX_INTERVAL_P0 41
#define HOMECTRL_TX_INTERVAL_P1 157
#define HOMECTRL_TX_INTERVAL_P2 421
#define HOMECTRL_TX_INTERVAL_P3 3701

/* number of repetitions per prio */
#define HOMECTRL_NUM_SW_REPEAT 4
#define HOMECTRL_NUM_PRIO_LEVELS 4

/* time [s] between temperature measurements
 * maximum: 196
 */
//#define HOMECTRL_TEMP_MEAS_INTERVAL 45 /*7 */
#define HOMECTRL_TEMP_MEAS_INTERVAL 47 /*7 */

#define HOMECTRL_TX_INTERVAL_DFLT HOMECTRL_TX_INTERVAL_P3

#ifndef MIN
	#define MIN(a,b) ((a<b)?a:b)
#endif


extern sw_stat_t sw_stat;

void homectrl_tick();
void homectrl_init();

/* @description fill standard header fields (id, preamble, type)
 */
void homectrl_fill_hdr (homectrl_hdr_t *, homectrl_type_e);

/* @description generate a header's CRC and return it. No modification to the hdr is made.
 * @param packet_data pointer to the start of the packet (first header byte)
 * @param packet_len length of the packet in bytes
 */
uint8_t homectrl_crc_packet (uint8_t *, uint8_t);

/* @description set type, preamble, id and calculate CRC-8 in accordance with type and length
 * @param hdr pointer to header (packet data)
 */
void homectrl_finalize_packet (homectrl_hdr_t *, homectrl_type_e);

/* @description set current state of switch status */
void homectrl_swstat_set (uint8_t in_block, uint8_t in_stat);


void homectrl_tx_packet (uint8_t *data, uint8_t len);

void homectrl_rx_handler_DEFUNCT();

#endif /* ifndef HOMECTRL_FW_COMMON_H */
