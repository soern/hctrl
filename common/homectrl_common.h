#ifdef F_CPU
	#ifndef HOMECTRL_ON_MCU
		#define HOMECTRL_ON_MCU 1
	#endif
#else
	#ifndef HOMECTRL_ON_HOST
		#define HOMECTRL_ON_HOST 1
	#endif
#endif

#include <stdint.h>
#include <stddef.h>
#include "protocol.h"


#ifdef HOMECTRL_ON_MCU
	#include <uart.h>
	#include <util/crc16.h>
	#include <util/delay.h>
	#include <avr/interrupt.h>
	#include <avr/eeprom.h>
	#include <avr/wdt.h>
#endif

#if HOMECTRL_ON_HOST
	#include <host_crc8.h>
	#include <stdio.h>
#endif

#pragma once

/* broadcast address */
#define HCTRL_ADDR_BCAST 0xff

#define HOMECTRL_RXBUF_LEN 130
#define HOMECTRL_EEP_ADDR 0x00

#define HCTRL_RX_DATA_READY 1
#define HCTRL_RX_DATA_NONE  0

/** Homectrl context configuration flags ***********/
/* accept data to broadcast address */
#define HCTRL_CONFIG_BCAST 0x01
/* trigger local rx handler on any address */
#define HCTRL_CONFIG_PROMISC      0x02

/* default configuration */
#define HCTRL_CONFIG_DEFAULT 0x00

/* convenience funcs to enable/disable config settings */
#define homectrl_set_broadcast(ctx,flag) (flag) ? \
	(ctx)->config |= HCTRL_CONFIG_BCAST : \
	(ctx)->config &= ~(HCTRL_CONFIG_BCAST)

#define homectrl_set_promisc(c,f) ((f) ?        \
	(c)->config |= HCTRL_CONFIG_PROMISC :   \
	(c)->config &= ~(HCTRL_CONFIG_PROMISC))

typedef enum
{
	homectrl_error_none = 0x00,               /* no error */
	homectrl_error_crc = 0x01,                /* crc mismatch */
	homectrl_error_unknown_packettype = 0x02, /* unknown type */
	homectrl_error_format = 0x04              /* packet formatting */
} homectrl_error_cause_e;

typedef struct homectrl_ctx_s
{
	uint8_t my_addr;
	uint8_t rxbuf[HOMECTRL_RXBUF_LEN];

	uint8_t rxbuf_len;
	uint8_t config;
#if HOMECTRL_ON_HOST
	/* application context data, used on host applications only */
	void *app_ctx;
	void (*rawdata_handler)(struct homectrl_ctx_s *, uint8_t *, homectrl_error_cause_e);
#endif
} homectrl_ctx_t;


void homectrl_init (homectrl_ctx_t *ctx);
void _homectrl_reset_rxbuf (homectrl_ctx_t *ctx);
void _homectrl_align_rxbuf (homectrl_ctx_t *ctx);
void homectrl_rx_handler (homectrl_ctx_t *ctx);
void homectrl_clear_packet (homectrl_ctx_t *ctx, uint8_t len);
uint8_t homectrl_rx_fillbuf (homectrl_ctx_t *ctx, uint8_t *in_data, uint8_t len);
void homectrl_set_app_ctx (homectrl_ctx_t *ctx, void *app_ctx);
void _homectrl_handle_error (homectrl_ctx_t *ctx, uint8_t *data, homectrl_error_cause_e err);


/* @brief returns full packet length from dynamic and static length packets */
uint8_t homectrl_pktlen (homectrl_type_e in_type, uint8_t *pkt);

/* @description generate a header's CRC and returns it. No modification to the hdr is made.
 * @param packet_data pointer to the start of the packet (first header byte)
 * @param packet_len length of the packet in bytes
 */
uint8_t homectrl_crc_packet (uint8_t *packet_data, uint8_t packet_len);

/* @description fill standard header fields (id, preamble, type)
 */
void homectrl_fill_hdr (homectrl_ctx_t *ctx, homectrl_hdr_t *hdr, homectrl_type_e type);

/* @description set type, preamble, id and calculate CRC-8 in accordance with type and length
 * @param hdr pointer to header (packet data)
 */
void homectrl_finalize_packet (homectrl_ctx_t *ctx, homectrl_hdr_t *hdr, homectrl_type_e type);
void homectrl_echo_packet (homectrl_ctx_t *ctx);

void homectrl_tx_devinfo (homectrl_ctx_t *ctx, uint8_t bl_mode,
	uint8_t uptime_s, uint8_t uptime_m, uint16_t uptime_h);

void homectrl_tx_packet (uint8_t *data, uint8_t len);

/* generate reset packet and magic */
void homectrl_gen_reset (homectrl_ctx_t *ctx, uint8_t *pktbuf, uint8_t target_addr);


void homectrl_rx_handler_local (homectrl_ctx_t *);
void homectrl_tx_enable();
void homectrl_rx_enable();

#ifdef HOMECTRL_ON_MCU
void homectrl_reset_mcu();
#endif
