#include <stdint.h>
#include <util/crc16.h>

#include <usart.h>


#pragma once
#define HCTRL_RX_DATA_READY 1
#define HCTRL_RX_DATA_NONE  0

uint8_t homectrl_rx_handler ()
{
	static uint8_t init_done = 0;
	static uint8_t expect_len = 0;
	uint8_t rv;
	homectrl_hdr_t *hdr = (homectrl_hdr_t *) rxbuf;
	
	if (!init_done)
	{
		_homectrl_reset_rxbuf();
		init_done = 1;
	}

	for (; rxbuf_len<HOMECTRL_RX_BUF_SIZE;)
	{
		rv = uart0_LoadData(&rxbuf[rxbuf_len]);
		
		if (rv == 0)
			break; /* done or empty */

		if (rv != 1)
			return HCTRL_RX_DATA_NONE; /* unknown value, wtf? */
		

		if (rxbuf_len == 0)
		{
			if (hdr->pre != HOMECTRL_PREAMBLE)
				continue; /* don't increment, wait until preamble is received */
		}
		rxbuf_len++;
	}

	if (rxbuf_len < sizeof(homectrl_hdr_t))
		return HCTRL_RX_DATA_NONE; /* not there yet... */
	
	if (expect_len > 0 && rxbuf_len < expect_len)
		return HCTRL_RX_DATA_NONE; /* expecting something, but not there yet */
		
	/* if we came here, we have a somewhat valid header, or something that looks like it
	 *  ...but may not have a full packet yet */
	
	if (expect_len == 0)
	{
		if (hdr->id != my_addr)
		{
			_homectrl_align_rxbuf();
			return HCTRL_RX_DATA_NONE;
		}

		switch (hdr->type)
		{
			case ha_type_dbg_echo_rq:
				expect_len = sizeof(ha_type_dbg_echo_rq);
			break;
			case ha_type_ctrl_rst:
				expect_len = sizeof(ha_type_ctrl_rst);
			break;
			default:
				_homectrl_align_rxbuf();
				return HCTRL_RX_DATA_NONE; /* try again next call */
		}
	}

	if (expect_len < rxbuf_len)
		return HCTRL_RX_DATA_NONE;
	
	switch (hdr->type)
	{
		case ha_type_dbg_echo_rq:
			hdr->type = ha_type_dbg_echo_reply;
			homectrl_tx_packet (rxbuf, sizeof(homectrl_pkt_dbg_echo));
		break;
		case ha_type_ctrl_rst:
		{
			homectrl_pkt_ctrl_rst *pkt = rxbuf;

			if (pkt->magic[0] != my_addr ^ HOMECTRL_CTRL_RESET_M0) break;
			if (pkt->magic[1] != my_addr ^ HOMECTRL_CTRL_RESET_M1) break;
			if (pkt->magic[2] != my_addr ^ HOMECTRL_CTRL_RESET_M2) break;
			if (pkt->magic[3] != my_addr ^ HOMECTRL_CTRL_RESET_M3) break;

			cli();
			wdt_enable(WDTO_15MS);
			while(23);
		}
		break;
		default:
			_homectrl_align_rxbuf();
			return; /* try again next call */
	}

	expect_len = 0;
	_homectrl_reset_rxbuf();
}

extern uint8_t rxbuf[];
extern uint8_t myaddr;
