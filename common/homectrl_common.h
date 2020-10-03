#ifdef MCU
	#ifdef F_CPU
		#ifndef HOMECTRL_ON_MCU
			#define HOMECTRL_ON_MCU 1
		#endif
	#endif
#endif

#ifndef MCU
	#ifndef F_CPU
		#ifndef HOMECTRL_ON_HOST
			#define HOMECTRL_ON_HOST 1
		#endif
	#endif
#endif

#include <stdint.h>

#ifdef HOMECTRL_ON_MCU
	#include <usart.h>
	#include <util/crc16.h>
#else
	#include <host_crc8.h>
#endif

#pragma once

#define HOMECTRL_RXBUF_LEN 140

typedef struct
{
	uint8_t my_addr;
	uint8_t rxbuf[HOMECTRL_RXBUF_LEN];

	uint8_t rxbuf_len;
	uint8_t expect_len;
} homectrl_ctx_t;

void homectrl_init (homectrl_ctx_t *ctx);
void _homectrl_reset_rxbuf (homectrl_ctx_t *ctx);
void _homectrl_align_rxbuf (homectrl_ctx_t *ctx);
uint8_t homectrl_rx_handler (homectrl_ctx_t *ctx);
uint8_t homectrl_pktlen (homectrl_type_e in_type, uint8_t *pkt);
uint8_t homectrl_crc_packet (uint8_t *packet_data, uint8_t packet_len);
void homectrl_fill_hdr (homectrl_hdr_t *hdr, homectrl_type_e type);
void homectrl_finalize_packet (homectrl_hdr_t *hdr, homectrl_type_e type);
void homectrl_echo_packet (homectrl_ctx_t *ctx);

#ifdef HOMECTRL_ON_MCU
void homectrl_tx_packet (uint8_t *data, uint8_t len);
#endif
