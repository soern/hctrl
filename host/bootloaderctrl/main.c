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
#include <sys/random.h>

#ifndef MIN
	#define MIN(a,b) ((a > b) ? b : a)
#endif

/* debug output */
int _dbg_file = 2;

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
	tty.c_iflag &= ~IGNBRK;         // disable break processing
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

int hctrl_parse_pkt (uint8_t *buf, ssize_t len)
{
	int bytes_processed = -1;
	homectrl_hdr_t *hdr = (homectrl_hdr_t *) buf;

	if (len < sizeof(homectrl_hdr_t))
	{
		dbg ("not a hctrl message.\n");
		return - __LINE__;
	}

	if (hdr->pre != HOMECTRL_PREAMBLE)
	{
		dbg ("invalid preamble: %02x %02x %02x %02x.\n", buf[0], buf[1], buf[2], buf[3]);
		return 1; 
	}
	switch (hdr->type)
	{
		case ha_type_dbg_str:
		case ha_type_dbg:
		{
			const size_t raw_hdr_size = sizeof(homectrl_pkt_dbg_str_t) - sizeof(((homectrl_pkt_dbg_str_t *) 0)->data);
			homectrl_pkt_dbg_str_t *hp;
			int i;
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
		case ha_type_dbg_echo_reply:
		case ha_type_dbg_echo_rq:
		{
			uint8_t crc;
			homectrl_pkt_dbg_echo_t *ec = (homectrl_pkt_dbg_echo_t *) buf;

			if (len < sizeof(homectrl_pkt_dbg_echo_t))
			{
				dbg ("received to short echo packet. rxlen = %i\n", len);
				return - __LINE__;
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
		{
			uint8_t crc;
			homectrl_pkt_swstat_t *st = (homectrl_pkt_swstat_t *) buf;

			if (len < sizeof(homectrl_pkt_swstat_t))
			{
				dbg ("received to short swstat packet. rxlen = %i\n", len);
				return - __LINE__;
			}


			crc = homectrl_crc_packet ((uint8_t *) st, sizeof(homectrl_pkt_swstat_t));
			dbg ("swstat packet: src %02x, serial %02x, data %02x %02x %02x %02x, chk: %02x \t[%s]",
				st->hdr.id, st->ser, st->sw_stat[3], st->sw_stat[2], st->sw_stat[1], st->sw_stat[0], st->hdr.crc,
				((st->hdr.crc == crc) ? "\033[1;32mOK\033[0m" : "\033[1;31m**ERROR**\033[0m"));
			
			bytes_processed = sizeof(homectrl_pkt_swstat_t);

		}
		break;

		case ha_type_devinfo:
		{
			uint8_t crc;
			homectrl_pkt_devinfo_t *di = (homectrl_pkt_devinfo_t *) buf;

			if (len < sizeof(homectrl_pkt_devinfo_t))
			{
				dbg ("received to short devinfo packet. rxlen = %i, expect len %zu\n", len, sizeof(homectrl_pkt_devinfo_t));
				hctrl_dump_pkt (buf, len);
				return - __LINE__;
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
			
			crc = homectrl_crc_packet ((uint8_t *) di, sizeof(homectrl_pkt_devinfo_t));
			if (crc != di->hdr.crc)
			{
				dbg ("wrong crc! expected %02x, got %02x", crc, di->hdr.crc);

			}
			bytes_processed = sizeof(homectrl_pkt_devinfo_t);
		}
		break;

		case ha_type_temp:
		{
			const size_t raw_hdr_size = sizeof(homectrl_pkt_temp_t) - sizeof(((homectrl_pkt_temp_t *) 0)->data);
			homectrl_pkt_temp_t *hp;
			size_t i;
			
			if (len < sizeof(homectrl_pkt_temp_t))
			{
				dbg ("received to short temp reportpacket. rxlen = %i\n", len);
				return - __LINE__;
			}
			
			hp = (homectrl_pkt_temp_t *) buf;
			bytes_processed = sizeof(homectrl_pkt_temp_t);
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

			dbg ("received unknown packet, totallen %i, proclen %i: %s", len, k+1, s);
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
	int fd = 0;
	uint8_t i;
	uint8_t target_addr = 0;
	homectrl_pkt_dbg_echo_t pkt;
	homectrl_pkt_ctrl_rst_t pkt_rst;
	homectrl_ctx_t ctx;
	
	homectrl_init (&ctx);
	
	/* args */
	if (ac < 2)
	{
		printf ("usage: %s <target> <serial_device>\n", av[0]);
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

	/* serial init foo */
	strcpy (portname, "/dev/ttyUSB0");
	if (ac == 3)
	{
		strncpy (portname, av[1], strlen(av[1]));
	}
	printf("using device %s\n", portname);

	fd = open (portname, O_RDWR | O_NOCTTY | O_SYNC);
	if (fd < 0)
	{
		err ("error %d opening %s: %s", errno, portname, strerror (errno));
		return -1;
	}
	
	set_interface_attribs (fd, B57600, 0);  // set speed to 115,200 bps, 8n1 (no parity)
	//set_interface_attribs (fd, B19200, 0);  // set speed to 115,200 bps, 8n1 (no parity)
	//set_blocking (fd, 0);                // set no blocking
/*	
	getrandom (pkt.data, sizeof(pkt.data), 0);
	homectrl_finalize_packet (&ctx, &pkt.hdr, ha_type_dbg_echo_rq);
	hctrl_dump_pkt ((uint8_t *) &pkt, sizeof(pkt));
*/
	homectrl_gen_reset (&ctx, (uint8_t *) &pkt_rst, target_addr);
	hctrl_dump_pkt ((uint8_t *) &pkt_rst, sizeof(pkt_rst));
	write (fd, &pkt, sizeof(pkt_rst));

	usleep ((3 + 25) * 200 * sizeof(pkt));             // sleep enough to transmit the 7 plus
	// receive 25:  approx 100 uS per char transmit

	while (42)
	{
		ssize_t n = read (fd, ctx.rxbuf, sizeof (ctx.rxbuf));  // read up to 100 characters if ready to read
		size_t bpos = 0;
		int rv;

		while (n > 0)
		{
			int rv;
			rv = hctrl_parse_pkt (&ctx.rxbuf[bpos], n);
			if (rv < 0)
			{
				dbg ("dropped %i bytes due to parse_packet error %i", n, rv);
				break;
			}
			bpos += rv;
			n -= rv;
		}

	}

	return 0;
}
