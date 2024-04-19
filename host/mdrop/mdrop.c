/* Copyright (C) 2020-2024 Sören Heisrath <forname at surname dot org>
 * This file is part of the homectrl system.
 *
 * The homectrl system is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public
 * License as published by the Free Software Foundation; either
 * version 3 of the License, or (at your option) any later version.
 *
 * The homectrl system is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public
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

void homectrl_rawdata_handler_local (homectrl_ctx_t *ctx, homectrl_error_cause_e err)
{
	homectrl_hdr_t *h = (homectrl_hdr_t *) ctx->rxbuf;
	switch (err)
	{
		case homectrl_error_crc:
			dbg ("ERROR: CRC error, src = %02x, type = %02x\n", h->id, h->type);
		break;
		case homectrl_error_unknown_packettype:
			dbg ("ERROR: Unknown packet type, src = %02x, type = %02x\n", h->id, h->type);
		break;
		case homectrl_error_format:
			dbg ("ERROR: packet format error, src = %02x, type = %02x\n", h->id, h->type);
		break;
		case homectrl_error_none:
		break;

		default:
			dbg ("error with unhandled cause\n");
			return;
	}
}

void homectrl_rx_handler_local (homectrl_ctx_t *c)
{
	homectrl_hdr_t *hdr = (homectrl_hdr_t *) c->rxbuf;
	struct mosquitto *mqt = c->app_ctx;

	switch (hdr->type)
	{
		case ha_type_swstat:
		{
			homectrl_pkt_swstat_t *st = (homectrl_pkt_swstat_t *) c->rxbuf;

			dbg ("swstat packet: src %02x, serial %02x, data %02x %02x %02x %02x, chk: %02x",
				st->hdr.id, st->ser, st->sw_stat[3], st->sw_stat[2], st->sw_stat[1], st->sw_stat[0], st->hdr.crc);

			mqtt_swctrl_tx (mqt, st);
		}
		break;

		case ha_type_temp:
		{
			homectrl_pkt_temp_t *hp = (homectrl_pkt_temp_t *) c->rxbuf;
			mqtt_treport_tx (mqt, hp);
		}
		break;

		default:
		break;
	}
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
	struct mosquitto *m_sess;
	ssize_t n;
	size_t bpos = 0;
	char buf [4096];
	homectrl_ctx_t ctx;
	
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

	/* homectrl init */
	homectrl_init(&ctx);

	
	/* moquitto */
	portname_to_clientname (clientname, portname);
	printf("MQTT client name: %s\n", clientname);
	m_sess = mosquitto_new (clientname, true, NULL);
	mosquitto_connect (m_sess, hostname, 1883, 5);
	
	homectrl_set_app_ctx(&ctx, m_sess);
	ctx.rawdata_handler = homectrl_rawdata_handler_local;
	
	memset (buf, 0x00, sizeof(buf));

	while (42)
	{
		int rv;
		n = read (fd, buf, sizeof(buf));
		homectrl_rx_fillbuf (&ctx, buf, n);
		homectrl_rx_handler (&ctx);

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
