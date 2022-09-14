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

#ifndef MIN
	#define MIN(a,b) ((a > b) ? b : a)
#endif

extern void homectrl_rx_handler_local (uint8_t *rxbuf);
/* dummy */
void homectrl_rx_handler_local (uint8_t *rxbuf)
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

void print_help(char *av[])
{
	printf ("usage: %s <oppts>\n"
		"the following opts are supported:\n"
		"\t-p <portname>  set the serial port name\n"
		"\t-n <repeat>    emit the same transmission multiple times\n"
		,
		av[0]);
}

int main (int ac, char *av[])
{
	char portname[256];
	int fd = 0;
	int opt;
	uint8_t i;
	homectrl_pkt_dbg_echo_t pkt;
	
	/* serial port default */
	strcpy (portname, "/dev/ttyUSB0");
	
	while (opt = getopt(ac, av, "phn:"))
	{
		switch (opt)
		{
			case 'p':
				strncpy (portname, optarg, strlen(optarg));
			break;
			case 'n':
				n_tx = atoi(optarg);
				if (n_tx < 1 || n_tx > 9999)
				{
					printf ("error: repeat %i times - are you serious?\n", n_tx);
					return - __LINE__;
				}
			break;
			case 'h':
			default:
				print_help(av);
				return - __LINE__;
			break;
		}
	}

	printf("using device %s\n", portname);
	
	fd = open (portname, O_RDWR | O_NOCTTY | O_SYNC);
	if (fd < 0)
	{
		err ("error %d opening %s: %s", errno, portname, strerror (errno));
		return -1;
	}
	
	set_interface_attribs (fd, B57600, 0);  // set speed to 57600bps, 8n1 (no parity)
	

	pkt.hdr.id = 0x42;
	pkt.hdr.pre = HOMECTRL_PREAMBLE;
	pkt.hdr.type = ha_type_dbg_echo_rq;
	
	for (i=0; i<sizeof(pkt.data); i++)
		pkt.data[i] = i ^ 0xa5;

	write (fd, &pkt, sizeof(pkt));

	usleep ((3 + 25) * 100 * sizeof(pkt));             // sleep enough to transmit the 7 plus
	// receive 25:  approx 100 uS per char transmit
	char buf [4096];

	memset (buf, 0x00, sizeof(buf));

	return 0;
}
