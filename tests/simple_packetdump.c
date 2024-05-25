/* Copyright (C) 2024 Sören Heisrath <forename at surname dot org>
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
 * homectrl.c - commandline utility to control and debug homectrl devices
 */

#include <errno.h>
#include <fcntl.h> 
#include <string.h>
#include <termios.h>
#include <unistd.h>
#include <getopt.h>
#include <stdio.h>
#include "../common/protocol.h"
#include "../common/homectrl_common.h"
#include "../host/common/debug.h"
#include "../host/common/host_crc8.h"
#include <time.h>

#ifndef MIN
	#define MIN(a,b) ((a > b) ? b : a)
#endif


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

int main (int ac, char *av[])
{
	char portname[256];
	int fd = 0;

	memset (portname, 0x00, sizeof(portname));

	/* serial port default */
	strcpy (portname, "/dev/ttyUSB0");

	if (ac == 2)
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
	
	set_interface_attribs (fd, B57600, 0);  // set speed to 57600bps, 8n1 (no parity)
	
	while (1)
	{
		uint8_t readbuf[256];
		int rv = read(fd, readbuf, sizeof(readbuf));
		
		if (rv == 0)
			continue;

		if (rv < 0)
		{
			printf("rv: %i\n", rv);
			return -1;
		}

		for (int i=0; i<rv; i++)
		{
			static int lastnl = 0;

			if (readbuf[i] == HOMECTRL_PREAMBLE)
			{
				lastnl = 0;
				printf("\n");
			}
			
			if (lastnl == sizeof(homectrl_hdr_t))
				printf ("\t");

			printf ("%02x ", readbuf[i]);
			lastnl++;
		}
		fflush(0);
	}
		
	return 0;
}
