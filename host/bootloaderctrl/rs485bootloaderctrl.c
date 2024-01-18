/* Copyright (C) 2020-2023 Sören Heisrath <forename at surname dot org>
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
 * rs485bootloaderctrl - commandline utility to control the rs485boot bootloader
 */

#include <errno.h>
#include <fcntl.h> 
#include <string.h>
#include <termios.h>
#include <unistd.h>
#include <stdio.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <fcntl.h>
#include <stdlib.h>
#include <assert.h>

#include "../../common/protocol.h"
#include "../../common/homectrl_common.h"
#include "../common/debug.h"
#include <host_crc8.h>
#include <sys/random.h>

#ifndef MIN
	#define MIN(a,b) ((a > b) ? b : a)
#endif

/* debug output */
int _dbg_file = 2;
typedef enum {
	state_wait_for_target,
	state_expect_crc,
	state_expect_e_none,
	state_flash_page,
	state_done
} bl_host_state_e;

typedef struct 
{
	uint8_t *file_buf;
	size_t file_size;
	int serial_fd;
	int file_fd;
	uint32_t page_num;
	uint32_t page_size;
	uint32_t page_offset;
	bl_host_state_e mystate;
	homectrl_ctx_t *ctx;
	uint16_t expect_crc16;
	struct timeval last_tx;
	int seen_target;
} bl_host_ctx_t;

void hctrl_dump_pkt (uint8_t *buf, size_t len);


extern void homectrl_rx_handler_local (homectrl_ctx_t *ctx);
int set_interface_attribs (int serial_fd, int speed, int parity)
{
	struct termios tty;
	if (tcgetattr (serial_fd, &tty) != 0)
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

	if (tcsetattr (serial_fd, TCSANOW, &tty) != 0)
	{
		err ("error %d from tcsetattr", errno);
		return -1;
	}
	return 0;
}

void set_blocking (int serial_fd, int should_block)
{
	struct termios tty;
	memset (&tty, 0, sizeof tty);
	if (tcgetattr (serial_fd, &tty) != 0)
	{
		err ("error %d from tggetattr", errno);
		return;
	}

	tty.c_cc[VMIN]  = should_block ? 1 : 0;
	tty.c_cc[VTIME] = 5;            // 0.5 seconds read timeout

	if (tcsetattr (serial_fd, TCSANOW, &tty) != 0)
	err ("error %d setting term attributes", errno);
}

uint16_t _bl_crc16 (uint16_t crc, uint8_t a)
{
	int i;

	crc ^= a;
	for (i = 0; i < 8; ++i)
	{
		if (crc & (uint16_t) 0x0001)
			crc = (crc >> 1) ^ (uint16_t) 0xA001;
		else
			crc = (crc >> 1);
	}
	return crc;
}

int bl_check_timeout (bl_host_ctx_t *hc)
{
	struct timeval c;

	gettimeofday (&c, NULL);
	
	if (c.tv_sec > hc->last_tx.tv_sec+1)
	{
		dbg("timeout.");
		return 1;
	}

	return 0;
}

void bl_tx_packet (bl_host_ctx_t *hc, uint8_t *txdata, size_t len)
{
	int i = 0;
	do
	{
		i += write (hc->serial_fd, txdata + i, len-i);

	} while (i<len);
	hctrl_dump_pkt (txdata, len);
	gettimeofday (&hc->last_tx, NULL);
}

void bl_request_crc (bl_host_ctx_t *hc)
{
	bl485_crc_page_t pkt;

	dbg ("expected crc: %04x", hc->expect_crc16);

	pkt.crc16 = hc->expect_crc16;
	homectrl_finalize_packet (hc->ctx, (homectrl_hdr_t *) &pkt, ha_bl485_crc_page);
	bl_tx_packet (hc, (uint8_t *) &pkt, sizeof(pkt));
}


void bl_reset_target (bl_host_ctx_t *hc)
{
	homectrl_pkt_ctrl_rst_t pkt_rst;

	homectrl_gen_reset (hc->ctx, (uint8_t *) &pkt_rst, hc->ctx->my_addr);
	bl_tx_packet (hc, (uint8_t *) &pkt_rst, sizeof(pkt_rst));
}

void bl_commit_page (bl_host_ctx_t *hc)
{
	homectrl_hdr_t pkt;
	homectrl_finalize_packet (hc->ctx, &pkt, ha_bl485_commit_page);
	bl_tx_packet (hc, (uint8_t *) &pkt, sizeof(pkt));
	hc->mystate = state_expect_e_none;
	dbg("sending commit packet...");
}

void bl_boot_app (bl_host_ctx_t *hc)
{
	homectrl_hdr_t pkt;
	homectrl_finalize_packet (hc->ctx, &pkt, ha_bl485_boot);
	bl_tx_packet (hc, (uint8_t *) &pkt, sizeof(pkt));
}

/* initialize remote bootloader
 */
void bl_init_remote (bl_host_ctx_t *hc)
{
	homectrl_hdr_t pkt;
	homectrl_finalize_packet (hc->ctx, &pkt, ha_bl485_init);
	bl_tx_packet (hc, (uint8_t *) &pkt, sizeof(pkt));

}

void bl_push_page (bl_host_ctx_t *hc)
{
	size_t f_offset = hc->page_size * hc->page_num;
	size_t bytes_remaining= 0;
	int i;
	bl485_fill_page_t fpcmd;
	const size_t max_tx_bytes = MIN(sizeof(fpcmd.data), hc->page_size);

	memset (fpcmd.data, 0x0d, sizeof(fpcmd.data));
	dbg ("--- pushing page %i -----", hc->page_num);
	hc->mystate = state_flash_page;

	if (f_offset >= hc->file_size)
	{
		hc->mystate = state_done;
		return;
	}

	hc->expect_crc16 = 0xffff;
	for (i=0; i<hc->page_size; i++)
	{
		hc->expect_crc16 = _bl_crc16 (hc->expect_crc16, hc->file_buf[f_offset + i]);
	}

	for (hc->page_offset = 0; hc->page_offset < hc->page_size; hc->page_offset += sizeof(fpcmd.data))
	{
		usleep (500);
		bytes_remaining = hc->file_size - f_offset;
		if (bytes_remaining > max_tx_bytes)
			bytes_remaining = max_tx_bytes;
		
		memset (fpcmd.data, 0xff, sizeof(fpcmd.data));
		if (bytes_remaining > 0)
			memcpy (fpcmd.data, hc->file_buf + f_offset + hc->page_offset, bytes_remaining);

		fpcmd.page = hc->page_num;
		fpcmd.offset = hc->page_offset;

		homectrl_finalize_packet (hc->ctx, &fpcmd.hdr, ha_bl485_fill_page);
		
		assert (fpcmd.hdr.crc == homectrl_crc_packet ((uint8_t *) &fpcmd, sizeof(fpcmd)));
		
		bl_tx_packet (hc, (uint8_t *) &fpcmd, sizeof(fpcmd));
		usleep (500);
	}
	hc->mystate = state_expect_crc;
	usleep (550);
	
}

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

/* returns negative numbers in case of error, with negative value indicating bytes to discard,
 * 0 on recoverable errors and positive value if bytes have been consumed
 */

int hctrl_parse_pkt (uint8_t *buf, ssize_t len, bl_host_ctx_t *hc)
{
	int bytes_processed = -1;
	homectrl_hdr_t *hdr = (homectrl_hdr_t *) buf;
	static int e_count = 0;
	
	static int expect_len = 0;

	if (len < sizeof(homectrl_hdr_t))
		return 0;
	
	/* data without preamble -> garbled packet, or started reading in the middle of ongoing transmission */
	if (hdr->pre != HOMECTRL_PREAMBLE)
	{
		int i=0;

		for (i=1; i<len; i++)
		{
			if (buf[i] == HOMECTRL_PREAMBLE)
				break;
		}
		return i; /* consume all bytes until preamble */
	}
	
	/* we've got a preamble - attempt to match */
	expect_len = homectrl_pktlen (hdr->type, buf);
	if (expect_len == 0)
		return 1; /* type is unknown - consume preamble and try again */

	if (expect_len <= len)
	{
	/* packet complete */
		uint8_t expect_crc8;
		expect_crc8 = homectrl_crc_packet (buf, expect_len);

		if (expect_crc8 != hdr->crc)
		{
			dbg ("CRC8 mismatch: expected %02x, got %02x", expect_crc8, hdr->crc);
			hctrl_dump_pkt (buf, expect_len);
			return 1; /* still only consume 1 byte - maybe this wasn't a hctrl packet at all */
		}
	} else if (expect_len < len)
	{
		/* not yet the expected len - don't consume anything, but wait until more data is read */
		return 0;
	}

	/*** if we're here, we've received a valid packet of a known type ***/
	switch (hdr->type)
	{
		case ha_type_dbg_str:
		case ha_type_dbg:
		{
			const size_t raw_hdr_size = sizeof(homectrl_pkt_dbg_str_t) - sizeof(((homectrl_pkt_dbg_str_t *) 0)->data);
			homectrl_pkt_dbg_str_t *hp;
			char dbg_str[1024];

			if (len < raw_hdr_size)
				return 1;

			if (len == raw_hdr_size)
			{
				dbg("received empty debug pkt\n");
				return 1;
			}

			hp = (homectrl_pkt_dbg_str_t *) buf;

			memset (dbg_str, 0x00, sizeof(dbg_str));
			strncpy (dbg_str, (char *) hp->data, MIN(sizeof(dbg_str), hp->len));


			
			dbg ("received dbg msg: '%s'", dbg_str);
			bytes_processed = raw_hdr_size + hp->len;
		}
		break;
		case ha_type_dbg_echo_reply:
		case ha_type_dbg_echo_rq:
		{
			uint8_t crc;
			homectrl_pkt_dbg_echo_t *ec = (homectrl_pkt_dbg_echo_t *) buf;

			if (len < sizeof(homectrl_pkt_dbg_echo_t))
			{
				dbg ("received too short echo packet. rxlen = %zu\n", len);
				return 1;
			}
			crc = homectrl_crc_packet ((uint8_t *) ec, sizeof(homectrl_pkt_dbg_echo_t));
			
			dbg ("echo packet: src %02x, data %02x %02x %02x %02x   %02x %02x %02x %02x, ... %02x %02x chk: %02x [%s]",
				ec->hdr.id, 
				ec->data[7], ec->data[6], ec->data[5], ec->data[4],
				ec->data[3], ec->data[2], ec->data[1], ec->data[0],
				ec->hdr.crc,
				buf[5], buf[6],
				((ec->hdr.crc == crc) ? "\033[1;32mOK\033[0m" : "\033[1;31m**ERROR**\033[0m"));
			bytes_processed = sizeof(homectrl_pkt_dbg_echo_t);
		}
		break;

		case ha_type_swstat:
		break;

		case ha_type_devinfo:
		{
			uint8_t crc;
			homectrl_pkt_devinfo_t *di = (homectrl_pkt_devinfo_t *) buf;


			if (len < sizeof(homectrl_pkt_devinfo_t))
			{
				dbg ("received too short devinfo packet. rxlen = %zu, expect len %zu\n", len, sizeof(homectrl_pkt_devinfo_t));
				hctrl_dump_pkt (buf, len);
				return 1;
			}
			crc = homectrl_crc_packet ((uint8_t *) di, sizeof(homectrl_pkt_devinfo_t));
			if (crc != di->hdr.crc)
			{
				dbg ("wrong crc! expected %02x, got %02x", crc, di->hdr.crc);
				bytes_processed = sizeof(homectrl_pkt_devinfo_t);
				break;
			}
			
			if (di->hdr.id == hc->ctx->my_addr && di->mode == 1)
			{
				dbg("target matches - sending init command to let them know the host is here");
				hc->seen_target = 1;
				bl_init_remote(hc);
				usleep (55000);
			}

			dbg ("devinfo packet: src %02x, mode %s, version %u.%u, uptime %u hr %um %us, chk: %02x",
				di->hdr.id,
				(di->mode == 1) ? "bootloader": "normal",
				di->ver_major,
				di->ver_minor,
				di->uptime_h,
				di->uptime_m,
				di->uptime_s,
				di->hdr.crc);
			
			bytes_processed = sizeof(homectrl_pkt_devinfo_t);

			usleep (250000);

			bl_push_page (hc);
			usleep (10000);
			bl_request_crc (hc);
		}
		break;

		
		case ha_bl485_error:
		{
			bl485_error_t *pkt = (bl485_error_t *) buf;

			switch (pkt->errornum)
			{
				case 0:
					if (hc->mystate != state_expect_e_none)
					{
						dbg("received unexpected E_NONE! expect state = %0x", hc->mystate);
						break;
					}
					dbg("received E_NONE response.");
					hc->page_num++;
					if (hc->page_num * hc->page_size >= hc->file_size)
					{
						printf ("all done!\n");
						usleep (15000);
						bl_boot_app (hc);
						usleep (15000);
					} else
					{
						usleep (55000);
						bl_push_page (hc);
					}
				break;
				case 0xEC:
					/* CRC error */
					dbg("target sent crc error, retransmitting");
					bl_push_page (hc);
				break;
				default:
					dbg("unknown error code received: %02x", pkt->errornum);
					break;
			}
			bytes_processed = sizeof(bl485_error_t);
		}
		break;

		case ha_bl485_crc_page:
		{
			bl485_crc_page_t *pkt = (bl485_crc_page_t *) buf;
			dbg("received crc: %04x", pkt->crc16);
			if (pkt->crc16 == hc->expect_crc16)
			{
				dbg("CRC OK");
				usleep(145000);
				bl_commit_page (hc);
				usleep(555000);
				e_count = 0;
			} else
			{
				e_count++;
				dbg("CRC WRONG - expected %04x, received %04x", hc->expect_crc16, pkt->crc16);
				usleep(555000);
				bl_push_page (hc);
			}
			bytes_processed = sizeof(bl485_crc_page_t);
		}
		break;
		
		/* packet that this program doesn't care about */
		default:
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


void homectrl_rx_handler_local (homectrl_ctx_t *ctx)
{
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

int homectrl_host_serial_init (bl_host_ctx_t *hc, char *portname)
{
	struct stat s;
	uint8_t *tmpbuf;
	size_t buf_alloc_sz;
	
	if (fstat (hc->file_fd, &s) < 0)
	{
		printf ("can't stat file\n");
		return - __LINE__;
	}


	hc->file_size = s.st_size;
	hc->page_size = 128; // XXX static
	hc->page_num = 0;
	hc->seen_target = 0;

	buf_alloc_sz = hc->page_size * ((s.st_size / hc->page_size) + ((s.st_size % hc->page_size > 0) ? 1 : 0));

	tmpbuf = mmap (NULL, s.st_size, PROT_READ, MAP_PRIVATE, hc->file_fd, 0);
	hc->file_buf = malloc (buf_alloc_sz);
	assert (hc->file_buf != NULL);
	assert (tmpbuf != NULL);
	memset (hc->file_buf, 0xff, buf_alloc_sz);
	memcpy (hc->file_buf, tmpbuf, s.st_size);
	

	hc->serial_fd = open (portname, O_RDWR | O_NOCTTY | O_SYNC);
	if (hc->serial_fd < 0)
	{
		err ("error %d opening %s: %s", errno, portname, strerror (errno));
		return -1;
	}

	set_interface_attribs (hc->serial_fd, B57600, 0);  // set speed, 8n1
	//set_interface_attribs (hc->serial_fd, B9600, 0);  // set speed, 8n1
	return 0;
}

int main (int ac, char *av[])
{
	char portname[256];
	uint32_t target_addr = 0;
	homectrl_pkt_dbg_echo_t pkt;
	homectrl_ctx_t ctx;
	bl_host_ctx_t hc;
	
	homectrl_init (&ctx);

	
	/* args */
	if (ac < 3)
	{
		printf ("usage: %s <target> <file> <serial_device>\n", av[0]);
		return -1;
	}

	/* target addr */
	if (sscanf (av[1], "0x%02x", &target_addr) < 1
		&& sscanf (av[1], "%02x", &target_addr) < 1)
	{
		printf ("address not understood. use hex format 0x12 or just 12\n");
		return - __LINE__;
	} else
	{
		printf ("target addr is 0x%02x\n", target_addr);
	}

	ctx.my_addr = target_addr;
	

	/* file handling */
	hc.file_fd = open(av[2], O_RDONLY);
	if (hc.file_fd < 0)
	{
		printf ("can't open file '%s'\n", av[2]);
		return - __LINE__;
	}

	/* serial init foo */
	strcpy (portname, "/dev/ttyUSB0");
	if (ac == 4)
	{
		strncpy (portname, av[3], strlen(av[3]));
	}
	printf("using device %s\n", portname);
	hc.ctx = &ctx;
	homectrl_host_serial_init (&hc, portname);
	
	bl_reset_target (&hc);
	usleep ((3 + 25) * 200 * sizeof(pkt));             // sleep enough to transmit the 7 plus
	// receive 25:  approx 100 uS per char transmit

	while (42)
	{
		static size_t buflen = 0;
		static size_t readpos = 0;
		size_t readmax = sizeof(ctx.rxbuf) - buflen;
		int rv;
		ssize_t n;

		n = read (hc.serial_fd, &ctx.rxbuf[readpos], readmax);
		
		if (n < 0 && n != EAGAIN)
		{
			err ("read returned %s (0x%zX)\n", strerror_l(rv, NULL), n);
			return - __LINE__;
		}

		buflen += n;
		while (n > 0 && (rv = hctrl_parse_pkt (ctx.rxbuf, buflen, &hc)))
		{
			memmove (ctx.rxbuf, &ctx.rxbuf[rv], sizeof(ctx.rxbuf)-rv);
			readpos = buflen - rv;;
			buflen -= rv;

			assert (readpos < sizeof(ctx.rxbuf));
		}

		if (hc.page_num * hc.page_size >= hc.file_size)
		{
			dbg("page num exceeds file size");
			return 0;
		}

		if (bl_check_timeout(&hc) && hc.seen_target)
		{
			switch (hc.mystate)
			{
				case state_expect_crc:
					bl_request_crc(&hc);
				break;
				case state_expect_e_none:
					bl_commit_page(&hc);
				break;

				default:
					bl_push_page(&hc);
			}
		}

		if (bl_check_timeout(&hc) && !hc.seen_target)
		{
			dbg ("resetting target");
			bl_reset_target (&hc);
		}

	}

	return 0;
}
