/* Copyright (C) 2023 Sören Heisrath <forename at surname dot org>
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
 * homectrl.c - commandline utility to control and debug homectrl devices
 */

#include <errno.h>
#include <fcntl.h> 
#include <string.h>
#include <termios.h>
#include <unistd.h>
#include <getopt.h>
#include <stdio.h>
#include "../../common/protocol.h"
#include "../../common/homectrl_common.h"
#include "../common/debug.h"
#include <host_crc8.h>
#include <time.h>

#ifndef MIN
	#define MIN(a,b) ((a > b) ? b : a)
#endif

typedef struct
{
	char namestr[32];
	homectrl_type_e type;
} type2enum_t;

static type2enum_t t2e[] = {
	{"swstat", ha_type_swstat},
	{"temp", ha_type_temp},
	{"temp_hum", ha_type_temp_hum},
	{"relais_stat", ha_type_relais_stat},
	{"relais_set", ha_type_relais_set},
	{"dim_set", ha_type_dim_set},
	{"dbg_str", ha_type_dbg_str},
	{"dbg", ha_type_dbg},
	{"dbg_echo_rq", ha_type_dbg_echo_rq},
	{"dbg_echo_reply", ha_type_dbg_echo_reply},
	{"ctrl_rst", ha_type_ctrl_rst},
	{"devinfo", ha_type_devinfo},
	{"init", ha_bl485_init},
	{"boot", ha_bl485_boot},
	{"error", ha_bl485_error},
	{"fill_page", ha_bl485_fill_page},
	{"crc_page", ha_bl485_crc_page},
	{"commit_page", ha_bl485_commit_page},
	{"invalid", ha_type_invalid}	
};

void dump_packet (int len, uint8_t *pkt);
extern void homectrl_rx_handler_local (homectrl_ctx_t *ctx);
/* dummy */
void homectrl_rx_handler_local (homectrl_ctx_t *ctx)
{
	int i;
	const int idx_max = (sizeof(t2e) / sizeof(type2enum_t)) -1;
	homectrl_hdr_t *hdr = (homectrl_hdr_t *) ctx->rxbuf;
	uint8_t plen = homectrl_pktlen(hdr->type, ctx->rxbuf);

	if (ctx->rxbuf_len == 0)
		return;
	
	/* search for a matching type */
	for (i=0; i<idx_max; i++)
	{
		if (hdr->type == t2e[i].type)
		{
			break;
		}
	}
	printf ("\e[1;%im%20s\t\e[m, id: %02x  ", 30+(i%6), t2e[i].namestr, hdr->id);
	dump_packet (plen, ctx->rxbuf);

	switch (hdr->type)
	{
		case ha_type_relais_stat:
		{
		#if 0
		# BROKEN / SEGFAULT
			homectrl_pkt_relais_stat_t *rsp = (homectrl_pkt_relais_stat_t *) ctx->rxbuf;
			char rstat_str[sizeof(rsp->relais_stat) * 9 + 1];
			int k, idx, msk;


			for (k=0; k<sizeof(rstat_str)*8; k++)
			{
				idx = k + k/8;
				msk = 0x01 << (k % 8);
				
				rstat_str[8*(k/8)] = ' '; // does this go through?
				rstat_str[idx] = (rsp->relais_stat[idx] & msk) ? '_' : 'X';
			}
			rstat_str[sizeof(rstat_str)-1] = '\0';
			printf (" relais: %s dim: %u %u %u %u\n",
				rstat_str, rsp->dim_stat[0], rsp->dim_stat[1], rsp->dim_stat[2], rsp->dim_stat[3] 
				);
		#endif
		}
		break;
		default:
		break;
	}
	printf ("\n");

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

void print_iface_attribs (int fd)
{
	static struct termios prev_tty;
	static int init_done = 0;
	struct termios tty;

	tcgetattr (fd, &tty);
	
	
	if (!init_done)
	{
		init_done = 1;
		memcpy (&prev_tty, &tty, sizeof(struct termios));
		return;
	}

	if (memcmp(&prev_tty, &tty, sizeof(struct termios)) == 0)
		return;
	
	printf ("new iface attribs: \n"
		"  c_iflag: %08x\n"
		"  c_oflag: %08x\n"
		"  c_cflag: %08x\n"
		"  c_lflag: %08x\n",
		tty.c_iflag, tty.c_oflag, tty.c_cflag, tty.c_lflag);

	printf ("previous attribs:\n"
		"  c_iflag: %08x\n"
		"  c_oflag: %08x\n"
		"  c_cflag: %08x\n"
		"  c_lflag: %08x\n",
		prev_tty.c_iflag, prev_tty.c_oflag, prev_tty.c_cflag, prev_tty.c_lflag);

	memcpy (&prev_tty, &tty, sizeof(struct termios));
}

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

// return: total number of parsed bytes, <0 on error
void hctrl_dump_pkt (uint8_t *buf, size_t len)
{
	size_t i;
	char pstr[2048];

	memset (pstr, '\0', sizeof(pstr));

	for (i=0; i*3<sizeof(pstr) && i<len; i++)
	{
		sprintf (&(pstr[i*3]), "%02x ", buf[i]);
	}

	dbg ("packet dump: %s", pstr);
}

void print_help(char *av[])
{
	printf ("usage: %s <oppts>\n"
		"the following opts are supported:\n"
		"\t-a <address>   address [hex]\n"
		"\t-d <data>      hex string data, e.g. 090ea9a9\n"
		"\t-D             do a dry run\n"
		"\t-n <repeat>    emit the same transmission multiple times\n"
		"\t-p <portname>  set the serial port name\n"
		"\t-t <type>      packet type - hex or str. -t ? gives a list.\n"
		"\t-m             dump mode - keep running and dump packets\n"
		"\t-R             reset target device\n"
		"\t-r <id> <0,1>  set relais <id> on or off\n"
		"\t-f <id> <val>  fade / dim <id> absolute or relative. use +/- prefix for relative dimming\n",
		av[0]);
}

void print_supported_types ()
{
	int i, last_i = sizeof(t2e) / sizeof(type2enum_t);

	for (i=0; i<last_i; i++)
	{
		printf ("%s%c ", t2e[i].namestr, (i == last_i-1) ? ' ' : ',');
	}
}

homectrl_type_e hctrl_type_from_string (const char *str)
{
	int i;

	for (i=0; i<sizeof(t2e) / sizeof(type2enum_t); i++)
	{
		if (strcasecmp (str, t2e[i].namestr) == 0)
			return t2e[i].type;
	}

	return ha_type_invalid;	
}

void dump_packet (int len, uint8_t *pkt)
{
	int i;


	for (i=0; i<len; i++)
	{
		printf ("%02x%c", pkt[i],
			(i == len-1) ? ']' : ',');
	}
}

void dummy_tx (homectrl_generic_pkt_t *pkt)
{
	uint8_t len = homectrl_pktlen(pkt->hdr.type, (uint8_t *) pkt);
	homectrl_hdr_t *hdr = &pkt->hdr;

	if (len == 0 || hdr->type == ha_type_invalid)
	{
		err ("couldn't determine length for packet type 0x%02x or len (%02x)", hdr->type, len);
		return;
	}

	printf ("dummy tx: len=%u, pre=%02x, id=%02x, type=%02x, crc=%02x [",
		len, hdr->pre, hdr->id, hdr->type, hdr->crc);

	dump_packet (len, (uint8_t *) pkt);
	printf ("\n");
}

int main (int ac, char *av[])
{
	char portname[256];
	int fd = 0;
	int i;
	int opt, current_opt = 1;
	int n_tx = 1; /* number of transmissions */
	homectrl_generic_pkt_t *pkt = malloc (sizeof(homectrl_hdr_t) + 256);
	homectrl_ctx_t ctx;
	uint8_t *pkt_data = pkt->data;
	homectrl_hdr_t *hdr = (homectrl_hdr_t *) pkt;
	size_t pkt_len = sizeof(homectrl_hdr_t);
	int dryrun = 0, dump_mode = 0;
	
	assert (pkt != NULL);

	memset (pkt, 0x00, sizeof(homectrl_hdr_t) + 256);
	/* serial port default */
	strcpy (portname, "/dev/ttyUSB0");

	homectrl_init (&ctx);
	ctx.my_addr = 0xff;
	
	while ((opt = getopt(ac, av, "a:d:Dh:n:p:t:r:mf:R")) != -1)
	{
		switch (opt)
		{
			case 'a':
			{
				unsigned int tmp = 0;
				if (strlen(optarg) != 2 || optarg == NULL)
				{
					printf ("error: address argument requires 2 hex digits\n");
					return - __LINE__;
				}
				if (1 != sscanf (optarg, "%02x", &tmp))
				{
					printf ("error: couldn't parse type\nsupported types: ");
					print_supported_types ();
					printf ("\n");
					return - __LINE__;
				}
				hdr->id = 0xff & tmp;
				ctx.my_addr = hdr->id;
			}
			break;
			case 'd':
			{
				size_t len = strlen(optarg);
				char *rbuf = optarg;

				if (len % 2)
				{
					printf ("error: data array len seems awkward\n");
					return - __LINE__;
				}

				for (i=0; i<len/2; i++)
				{
					unsigned int tmp = 0;

					if (1 != sscanf (rbuf, "%02x", &tmp))
					{
						printf("error: failed to parse data string at byte %i\n", i);
						return - __LINE__;
					}
					pkt_data[i] = 0xff & tmp;
					rbuf += 2;
					pkt_len++;
				}
				
			}
			break;
			case 'D':
				dryrun = 1;
			break;
			case 'p':
				strncpy (portname, optarg, MIN(sizeof(portname)-1, strlen(optarg)));
			break;
			case 'n':
				n_tx = atoi(optarg);
				if (n_tx < 1 || n_tx > 9999)
				{
					printf ("error: repeat %i times - r u nuts?\n", n_tx);
					return - __LINE__;
				}
			break;
			case 'r':
			{
				int relais_id, onoff;
				static int relais_idx = 0;
				homectrl_pkt_relaisset_t *rpkt = (homectrl_pkt_relaisset_t *) pkt;

				if (ac < optind-2)
				{
					err("not enough arguments for relais command. need <id> and <value>");
					break;
				}

				relais_id = atoi(optarg);


				if (0 == strcasecmp(av[optind], "on") || 0 == atoi(av[optind]))
				{
					onoff = 0;
				} else if (0 == strcasecmp(av[optind], "off") || 1 == atoi(av[optind]))
				{
					onoff = 1;
				} else
				{
					err("can't parse relais arguments properly\n");
					break;
				}

				/* random serial */
				rpkt->ser = ((uint8_t) (time(NULL) ^ hdr->id) & 0xff);

				dbg ("setting relais #%i id %i to %i", relais_idx, relais_id, onoff);
				if (relais_idx == 0)
				{
					rpkt->id0 = relais_id;
					rpkt->r0_cmd = onoff;
					rpkt->r0_do_set = 1;
				} else
				{
					rpkt->id1 = relais_id;
					rpkt->r1_cmd = onoff;
					rpkt->r1_do_set = 1;
				}

				pkt_len = sizeof(homectrl_pkt_relaisset_t);

				hdr->type = ha_type_relais_set;
				
				optind++;
				relais_idx++;
			}
			break;
			case 'f':
			{
				homectrl_pkt_dim_set_t *dpkt = (homectrl_pkt_dim_set_t *) pkt;
				int dim_channel = -1;
				int dim_value = -1;

				if (ac < optind-2)
				{
					err("not enough values for dimming command. need <id> and <value>");
					break;
				}
				
				/* random serial */
				//dpkt->ser = ((uint8_t) (time(NULL) ^ hdr->id) & 0xff);

				dim_channel = atoi(optarg);
				if (dim_channel >= 32 || dim_channel < 0)
				{
					err("invalid dimmer channel");
					break;
				}
				dpkt->id = dim_channel;
				
				if (av[optind][0] == '-')
				{
					dbg("relative -");
					dpkt->dim_relative = 1;
					dpkt->dim_relative_dir = 1;
				} else if (av[optind][0] == '+')
				{
					dbg("relative +");
					dpkt->dim_relative = 1;
					dpkt->dim_relative_dir = 0;
				} else
				{
					dbg("absolute");
					dpkt->dim_relative = 0;
				}

				dim_value = abs(atoi(av[optind]));
				if (dim_value < 0 || dim_value > 100)
				{
					err("dim value out of bounds");
					break;
				}

				dpkt->dim_value = dim_value;
				pkt_len = sizeof(homectrl_pkt_dim_set_t);
				hdr->type = ha_type_dim_set;
				optind++;
			}
			break;
			case 't':
				if (strlen(optarg) >= 3)
				{
					hdr->type = hctrl_type_from_string(optarg);
				} else
				{
					unsigned int tmp = 0;
					if (1 != sscanf (optarg, "%02x", &tmp))
					{
						printf ("error: couldn't parse type\nsupported types: ");
						print_supported_types ();
						printf ("\n");
						return - __LINE__;
					}
					hdr->type = 0xff & tmp;
				}
			break;
			case 'R':
				homectrl_gen_reset(&ctx, (uint8_t *) pkt, hdr->id);
			break;
			case 'm':
				dump_mode = 1;
			break;
			case 'h':
			default:
				printf ("opt: %c, optarg: %s\n", opt, optarg);
				print_help(av);
				return - __LINE__;
			break;
		}
		current_opt++;
	}
	
	homectrl_finalize_packet (&ctx, hdr, hdr->type);

	if (homectrl_pktlen(hdr->type, (uint8_t *) pkt) != pkt_len)
	{
		printf ("packet size mismatch. packet type %02x should be %u bytes long, but have %zi bytes\n",
			hdr->type, homectrl_pktlen(hdr->type, (uint8_t *) pkt), pkt_len);
	}
	dump_packet (4, pkt_data);
	if (!dryrun)
	{

		printf("using device %s\n", portname);
		
		fd = open (portname, O_RDWR | O_NOCTTY | O_SYNC);
		if (fd < 0)
		{
			err ("error %d opening %s: %s", errno, portname, strerror (errno));
			return -1;
		}
		
		set_interface_attribs (fd, B57600, 0);  // set speed to 57600bps, 8n1 (no parity)
		
		if (dump_mode)
		{
			printf ("dump mode\n");

			while (1)
			{
				uint8_t readbuf[256];
				int rv = read(fd, readbuf, sizeof(readbuf));
				
				if (rv > 0)
				{
					printf ("rxbuf len old %u\n", ctx.rxbuf_len);
					homectrl_rx_fillbuf (&ctx, readbuf, rv);
					printf ("rxbuf len new %u\n", ctx.rxbuf_len);
				}
				while (ctx.rxbuf_len > 0)
				{
					printf ("rxbuf len pre-handler %u\n", ctx.rxbuf_len);
					dump_packet (ctx.rxbuf_len, ctx.rxbuf);
					homectrl_rx_handler (&ctx);
					printf ("rxbuf len post-handler %u\n", ctx.rxbuf_len);
				}

				#if 0

				if (ctx.rxbuf_len > 0 && rv2 == HCTRL_RX_DATA_READY)
				{
					bpos += ctx.rxbuf_len;
					assert (bpos < sizeof(ctx.rxbuf));
				} else
				{
					bpos = 0;
				}
				#endif

			}
			
		} else
		{

			for (i=0; i<n_tx; i++)
			{
				ssize_t wrv = write (fd, pkt, pkt_len);

				printf ("sending packet: ");
				dump_packet (pkt_len, (uint8_t *) pkt);
				printf ("\n");

				if (wrv != pkt_len)
					printf ("write returned %zi\n", wrv);

				usleep ((3 + 25) * 1000 * pkt_len);
			}
		}
	} else
	{
		dbg ("doing dummy tx");
		dummy_tx (pkt);
	}

	
	// receive 25:  approx 100 uS per char transmit
	char buf [4096];
	memset (buf, 0x00, sizeof(buf));

	return 0;
}
