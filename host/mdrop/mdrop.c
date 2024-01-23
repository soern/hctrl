/* Copyright (C) 2020-2024 Sören Heisrath <forname at surname dot org>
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
 * mdrop - daemon to receive and submit commands from homectrl devices to an MQTT server
 */


#include <errno.h>
#include <fcntl.h> 
#include <string.h>
#include <termios.h>
#include <unistd.h>
#include <stdio.h>
#include "../../common/protocol.h"
#include "../../common/homectrl_common.h"
#include "../common/debug.h"
#include <host_crc8.h>
#include <mosquitto.h>

#ifndef MIN
	#define MIN(a,b) ((a > b) ? b : a)
#endif

extern void homectrl_rx_handler_local (homectrl_ctx_t *);
/* dummy */
void homectrl_rx_handler_local (homectrl_ctx_t *ctx)
{
}

/* debug output */
int _dbg_file = 2;

typedef struct
{
	uint8_t sw_group;
	uint8_t sw_id;
	uint8_t event;
	uint8_t serial;
} swctrl_state_t;

int set_interface_attribs (int fd, int speed, int parity)
{
	struct termios tty;
	if (tcgetattr (fd, &tty) != 0)
	{
		err ("error %d from tcgetattr", errno);
		return -1;
	}

	cfsetospeed (&tty, speed);
	cfsetispeed (&tty, speed);
	dbg ("original c_iflags: %04X", tty.c_iflag);

	tty.c_cflag = (tty.c_cflag & ~CSIZE) | CS8;     // 8-bit chars
	// disable IGNBRK for mismatched speed tests; otherwise receive break
	// as \000 chars
	tty.c_iflag &= ~(IGNBRK | INLCR | ICRNL);         // ignore breaks, disable NL/CR translation and vice versa, 
	tty.c_lflag = 0;                // no signaling chars, no echo,
	// no canonical processing
	tty.c_oflag = 0;                // no remapping, no delays
	tty.c_cc[VMIN]  = 0;            // read doesn't block
	tty.c_cc[VTIME] = 5;            // 0.5 seconds read timeout

	tty.c_iflag &= ~(IXON | IXOFF | IXANY); // shut off xon/xoff ctrl

	tty.c_cflag |= (CLOCAL | CREAD);// ignore modem controls,
	// enable reading
	tty.c_cflag &= ~(PARENB | PARODD);      // shut off parity
	tty.c_cflag |= parity;
	tty.c_cflag &= ~CSTOPB;
	tty.c_cflag &= ~CRTSCTS;
	dbg ("final c_iflags: %04X", tty.c_iflag);

	if (tcsetattr (fd, TCSANOW, &tty) != 0)
	{
		err ("error %d from tcsetattr", errno);
		return -1;
	}
	return 0;
}

void set_blocking (int fd, int should_block)
{
	struct termios tty;
	memset (&tty, 0, sizeof tty);
	if (tcgetattr (fd, &tty) != 0)
	{
		err ("error %d from tggetattr", errno);
		return;
	}

	tty.c_cc[VMIN]  = should_block ? 1 : 0;
	tty.c_cc[VTIME] = 5;            // 0.5 seconds read timeout

	if (tcsetattr (fd, TCSANOW, &tty) != 0)
	err ("error %d setting term attributes", errno);
}

void homectrl_handle_swstat (homectrl_pkt_swstat_t *pkt)
{
	// to replace inner logic of swxtrl_tx
}

void mqtt_treport_tx (struct mosquitto *mqt, homectrl_pkt_temp_t *pkt)
{
	int i;
	char mqtt_topic[256];
	char mqtt_msg[256];

	for (i = 0; i<pkt->len; i++)
	{
		dbg ("treport id = %02x, #%u (%04x) %3.4f", pkt->hdr.id, i, pkt->data[i], (pkt->data[i] * 0.1f));

		snprintf (mqtt_topic, sizeof(mqtt_topic), "rs485/%02x/temperature/%u", pkt->hdr.id, i);
		snprintf (mqtt_msg, sizeof(mqtt_msg), "%3.4f", (pkt->data[i] * 0.1f));
		mosquitto_publish(mqt, NULL, mqtt_topic, strlen(mqtt_msg), mqtt_msg, 0, true);
	}

}
void mqtt_swctrl_tx (struct mosquitto *mqt, homectrl_pkt_swstat_t *pkt)
{
	int i;
	static swctrl_state_t ls[256];
	static int init_done = 0;

	int sw_idx = 0;
	uint8_t sw_group = 0;
	uint8_t sw_id = 0;
	uint8_t event = 255;
	uint8_t serial = pkt->ser;

	char mqtt_topic[256];
	char mqtt_state[256];

	memset (mqtt_state, '\0', sizeof(mqtt_state));
	memset (mqtt_topic, '\0', sizeof(mqtt_topic));
	if (!init_done)
	{
		memset (ls, 0x00, sizeof(ls));
		init_done = 1;
	}

	for (i=0; i<sizeof(pkt->sw_stat); i++)
	{
		if (pkt->sw_stat[i] != 0xff)
			break;
	}

	if (i == sizeof(pkt->sw_stat))
	{
		strcpy (mqtt_state, "release");
		sw_group = ls[pkt->hdr.id].sw_group;
		sw_id = ls[pkt->hdr.id].sw_id;
		event = 0;
	} else
	{
		uint8_t sw_msk = pkt->sw_stat[i] & 0x0F;

		sw_idx = i * 2;

		if ((pkt->sw_stat[i] & 0xF0) != 0xF0)
		{
			sw_idx++;
			sw_msk = pkt->sw_stat[i] >> 4;
		}

		sw_group = sw_idx;

		sw_msk &= 0x0F;
		sw_msk ^= 0x0F;

		switch (sw_msk)
		{
			case 0x01:
				sw_id = 0;
			break;
			case 0x02:
				sw_id = 1;
			break;
			case 0x04:
				sw_id = 2;
			break;
			case 0x08:
				sw_id = 3;
			break;

			default:
				dbg ("unknown sw_msk: %02x -- stat = %02x", sw_msk, pkt->sw_stat[i]);
				sw_id = 0xff;
			break;
		}
		strcpy (mqtt_state, "press");
		event = 1;

	}
	
	/* only transmit on change */ 
//	if (ls[pkt->hdr.id].event != event
//		|| ls[pkt->hdr.id].sw_id != sw_id 
//		|| ls[pkt->hdr.id].sw_group != sw_idx)
	if (ls[pkt->hdr.id].serial != serial)
	{
		snprintf (mqtt_topic, sizeof(mqtt_topic), "rs485/%02x/sw/%u/%u", pkt->hdr.id, sw_group, sw_id);
		mosquitto_publish(mqt, NULL, mqtt_topic, strlen(mqtt_state), mqtt_state, 0, true);
		dbg ("sending mqtt msg: %s = %s", mqtt_topic, mqtt_state);
	}
	ls[pkt->hdr.id].sw_id = sw_id;
	ls[pkt->hdr.id].sw_group = sw_idx;
	ls[pkt->hdr.id].event = event;
	ls[pkt->hdr.id].serial = serial;
}

// return: total number of parsed bytes, <0 on error
void hctrl_dump_pkt (uint8_t *buf, size_t len)
{
	size_t i;
	char pstr[2048];

	memset (pstr, '\0', sizeof(pstr));

	for (i=0; i*3<sizeof(pstr) && i<len; i++)
	{
		sprintf (&pstr[i*3], "%02x ", buf[i]);
	}
	dbg ("packet dump: %s", pstr);
}

int hctrl_parse_pkt (struct mosquitto *mqt, uint8_t *buf, ssize_t len)
{
	int bytes_processed = -1;
	homectrl_hdr_t *hdr = (homectrl_hdr_t *) buf;
	uint8_t expect_len = 0;
	uint8_t expect_crc = 0;
	int crc_correct = 0;

	const char crc_wrong[] = "\033[31mFAIL\033[39m";
	const char crc_ok[] = "\033[32m ok \033[39m";
	const char *crc_s = crc_wrong;

	if (len < sizeof(homectrl_hdr_t))
	{
		dbg ("not a hctrl message.\n");
		return - __LINE__;
	}

	if (hdr->pre != HOMECTRL_PREAMBLE)
	{
		dbg ("invalid preamble.\n");
		return 1; 
	}
	
	expect_len = homectrl_pktlen (hdr->type, buf);

	if (expect_len != 0 && expect_len <= len)
	{
	/* packet complete */
		expect_crc = homectrl_crc_packet (buf, expect_len);

		if (expect_crc == hdr->crc)
		{
			crc_correct = 1;
			crc_s = crc_ok;
		} else
		{
			dbg ("CRC mismatch: expected %02x, got %02x", expect_crc, hdr->crc);
		}
	} else if (expect_len < len)
	{
	/* not yet the expected len */
		return 0;
	}

	switch (hdr->type)
	{
		case ha_type_dbg_str:
		case ha_type_dbg:
		{
			const size_t raw_hdr_size = sizeof(homectrl_pkt_dbg_str_t) - sizeof(((homectrl_pkt_dbg_str_t *) 0)->data);
			homectrl_pkt_dbg_str_t *hp;
			char dbg_str[1024];

			if (len < raw_hdr_size)
				return - __LINE__;

			if (len == raw_hdr_size)
			{
				dbg("received empty debug pkt\n");
				return - __LINE__;
			}

			hp = (homectrl_pkt_dbg_str_t *) buf;

			memset (dbg_str, 0x00, sizeof(dbg_str));
			strncpy (dbg_str, (char *) hp->data, MIN(sizeof(dbg_str), hp->len));


			
			dbg ("received dbg msg: '%s'", dbg_str);
			bytes_processed = raw_hdr_size + hp->len;
		}
		break;

		case ha_type_devinfo:
		{
			homectrl_pkt_devinfo_t *di = (homectrl_pkt_devinfo_t *) buf;

			if (len < sizeof(homectrl_pkt_devinfo_t))
			{
				dbg ("received too short devinfo packet. rxlen = %zu, expect len %zu\n", len, sizeof(homectrl_pkt_devinfo_t));
				hctrl_dump_pkt (buf, len);
				return - __LINE__;
			}



			dbg ("devinfo packet: src %02x, mode %s, version %u.%u, uptime %u hr %um %us, chk: %02x [%s]",
				di->hdr.id,
				(di->mode == 1) ? "bootloader": "normal",
				di->ver_major,
				di->ver_minor,
				di->uptime_h,
				di->uptime_m,
				di->uptime_s,
				di->hdr.crc,
				crc_s);
			
			bytes_processed = sizeof(homectrl_pkt_devinfo_t);
		}
		break;

		case ha_type_swstat:
		{
			uint8_t crc;
			homectrl_pkt_swstat_t *st = (homectrl_pkt_swstat_t *) buf;

			if (len < sizeof(homectrl_pkt_swstat_t))
			{
				dbg ("received to short swstat packet. rxlen = %zu\n", len);
				return - __LINE__;
			}



			crc = homectrl_crc_packet ((uint8_t *) st, sizeof(homectrl_pkt_swstat_t));

			if (crc == expect_crc)
				crc_s = crc_ok;
			
			dbg ("swstat packet: src %02x, serial %02x, data %02x %02x %02x %02x, chk: %02x [%s]",
				st->hdr.id, st->ser, st->sw_stat[3], st->sw_stat[2], st->sw_stat[1], st->sw_stat[0], st->hdr.crc,
				crc_s);

			if (crc_correct)
			{
				mqtt_swctrl_tx (mqt, st);
			}
			bytes_processed = sizeof(homectrl_pkt_swstat_t);
		}
		break;

		case ha_type_temp:
		{
			const size_t raw_hdr_size = sizeof(homectrl_pkt_temp_t) - sizeof(((homectrl_pkt_temp_t *) 0)->data);
			homectrl_pkt_temp_t *hp;
			
			if (len < sizeof(homectrl_pkt_temp_t))
			{
				dbg ("received to short temp reportpacket. rxlen = %zu\n", len);
				return - __LINE__;
			}
			
			hp = (homectrl_pkt_temp_t *) buf;
			if (len == raw_hdr_size)
			{
				dbg ("received empty treport. rxlen = %zu, id = 0x%02X\n", len, hdr->id);
				return - __LINE__;
			}
			#if 0
			
			if (len != raw_hdr_size + (hp->len * sizeof(homectrl_temp_data_t)))
			{
				err ("len field (%u) in treport not matching received packet len (%u). id = 0x%02X", hp->len, len, hdr->id);
				return - __LINE__;
			}
			#endif

			#if 0
			for (i = 0; i<hp->len; i++)
			{
				dbg ("treport id = %02x, #%u (%04x) %3.4f", hdr->id, i, hp->data[i], (hp->data[i] * 0.1f));
			}
			#endif
			if (expect_crc == hdr->crc)
				mqtt_treport_tx (mqt, hp);

			bytes_processed = sizeof(homectrl_pkt_temp_t);

		}
		break;

		case ha_bl485_commit_page:
		case ha_bl485_init:
		case ha_bl485_boot:
		case ha_bl485_error:
		case ha_bl485_fill_page:
		case ha_bl485_crc_page:
		{
			char data_str[1024];
			int i, k=sizeof(homectrl_hdr_t);
			memset (data_str, '\0', sizeof(data_str));

			for (i=0; i<sizeof(data_str)-1 && k<len; i+=3)
			{
				snprintf (&data_str[i], 4, "%02x ", buf[k++]);
			}
			dbg ("bl485 packet, type = %02x, crc %s, data = %s", hdr->type, crc_s, data_str);
			bytes_processed = expect_len;
		}
		break;

		default: /* unknown packet, collision, etc. Try to walk forward to the next (likely) preamble */
		{
			char s[1024];
			int i, k=1;
			memset (s, '\0', sizeof(s));
			
			for (i=0; i<sizeof(s)-1 && k<len; i += 3, k++)
			{
				if (buf[k] == HOMECTRL_PREAMBLE)
				{
					k--;
					break;
				}
				snprintf (&s[i], 4, "%02x ", buf[k]);
				
			}
			
			

			dbg ("received unknown packet, totallen %zu, proclen %i: %s", len, k+1, s);
			bytes_processed = 1; /* forward-iterate parent caller by 1 byte, let them attempt another time... */
		}
		break;
	}

	return bytes_processed;
}

void portname_to_clientname (char *clientname, char *portname)
{
	char *r;

	strcpy (clientname, "homeCtrlX");

	r = strstr (portname, "/dev/");
	if (r == NULL)
		return;
	
	snprintf (clientname, 256, "homeCtrl%s", &portname[5]);
}

int main (int ac, char *av[])
{
	char portname[256];
	char clientname[256];
	char hostname[256];
	int fd = 0;
	uint8_t i;
	homectrl_pkt_dbg_echo_t pkt;
	struct mosquitto *m_sess;
	ssize_t n;
	size_t bpos = 0;
	char buf [4096];
	
	mosquitto_lib_init();
	
	/* serial init foo */
	strcpy (portname, "/dev/ttyUSB0");
	if (ac >= 2)
	{
		strncpy (portname, av[1], strlen(av[1]));
	}
	printf("using device %s\n", portname);

	/* MQTT host argument */
	strcpy (hostname, "localhost");
	if (ac >= 3)
	{
		strncpy (hostname, av[2], MIN(sizeof(hostname)-1, strlen(av[2])));
	}
	printf("using host %s\n", hostname);

	
	fd = open (portname, O_RDWR | O_NOCTTY | O_SYNC);
	if (fd < 0)
	{
		err ("error %d opening %s: %s", errno, portname, strerror (errno));
		return -1;
	}
	
	set_interface_attribs (fd, B57600, 0);  // set speed to 115,200 bps, 8n1 (no parity)
	//set_interface_attribs (fd, B19200, 0);  // set speed to 115,200 bps, 8n1 (no parity)
	//set_blocking (fd, 0);                // set no blocking
	
	/* moquitto */
	portname_to_clientname (clientname, portname);
	printf("MQTT client name: %s\n", clientname);
	m_sess = mosquitto_new (clientname, true, NULL);
	mosquitto_connect (m_sess, hostname, 1883, 5);

	pkt.hdr.id = 0x42;
	pkt.hdr.pre = HOMECTRL_PREAMBLE;
	pkt.hdr.type = ha_type_dbg_echo_rq;
	
	for (i=0; i<sizeof(pkt.data); i++)
		pkt.data[i] = i ^ 0xa5;

	write (fd, &pkt, sizeof(pkt));

	usleep ((3 + 25) * 100 * sizeof(pkt));             // sleep enough to transmit the 7 plus
	// receive 25:  approx 100 uS per char transmit

	memset (buf, 0x00, sizeof(buf));

	while (42)
	{
		int rv;
		int readmax = sizeof(buf) - bpos;

		if (readmax <= 0)
		{
			dbg ("buggy rx code dropped %zu bytes", sizeof(buf) - readmax);
			bpos = 0;
			readmax = sizeof(buf);
		}
		n = read (fd, &buf[bpos], readmax);

		while (n > 0)
		{
			int rv;
			rv = hctrl_parse_pkt (m_sess, (uint8_t *) &buf[bpos], n);
			if (rv < 0)
			{
				dbg ("dropped %zu bytes due to parse_packet error %i", n, rv);
				// XXX this adds garbage in buf[], will inevitably cause buf to overflow
				bpos++;
				n--;
				break;
			}

			bpos += rv;
			n -= rv;
		}
		if (rv == 0)
		{
			/* didn't yet receive the expected len */
			continue;
		}

		rv = mosquitto_loop (m_sess, 10, 1);
		if (MOSQ_ERR_SUCCESS != rv)
		{
			dbg ("mosquitto_loop returned error %x, reconnecting...", rv);
			mosquitto_reinitialise (m_sess, clientname, true, NULL);
			mosquitto_connect (m_sess, hostname, 1883, 5);
		}

	}

	return 0;
}
