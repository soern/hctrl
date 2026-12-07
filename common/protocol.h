/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Sören Heisrath <hctrl _47_ ms _d07_ 3dots _d07_ de>
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include <stdint.h>

#ifndef COMMON_PROTOCOL_H
#define COMMON_PROTOCOL_H

#pragma pack(push,1)

/* initial CRC8 value */
#define HOMECTRL_CRC8_IV   0x00

/* preamble */
#define HOMECTRL_PREAMBLE 0xAA

/* reset magic */
#define HOMECTRL_CTRL_RESET_M0 0x59
//#define HOMECTRL_CTRL_RESET_M1 0x16 /* not used */


/* header size of a given packet type minus sizeof(pointer) */
#define _HA_HDR_SIZE(pkttype) sizeof(pkttype)-sizeof(((pkttype *)0)->data)

typedef enum __attribute__ ((__packed__))
{
	ha_type_swstat           = 0x5a,
	ha_type_temp             = 0xa5,
	ha_type_temp_hum         = 0xa6,

	ha_type_relais_stat      = 0xb5,
	ha_type_relais_set       = 0xb2,
	ha_type_dim_set          = 0xbd,

	ha_type_dbg_str          = 0xf6, /* debug string */
	ha_type_dbg              = 0xfc, /* debug data */
	ha_type_dbg_echo_rq      = 0xfe, /* echo data request */
	ha_type_dbg_echo_reply   = 0xfa, /* echo data reply */
	ha_type_ctrl_rst         = 0xc0, /* reset device */

	ha_type_devinfo          = 0xD1, /* device info */

	/* bootloader */
	ha_bl485_init            = 0xB1, /* init bootloader */
	ha_bl485_boot            = 0xB7, /* boot fw */
	ha_bl485_error           = 0xBE, /* error or status return */
	ha_bl485_fill_page       = 0xBF, /* fill page */
	ha_bl485_crc_page        = 0xBC, /* crc16 page buffer */
	ha_bl485_commit_page     = 0xB0, /* write page */
} homectrl_type_e;

typedef struct
{
	uint8_t pre;
	uint8_t id;
	homectrl_type_e type;
	uint8_t crc;
} homectrl_hdr_t;

/* switch status */
typedef uint8_t sw_stat_t[4];
typedef struct
{
	homectrl_hdr_t hdr;
	uint8_t ser;          /* serial num */
	sw_stat_t sw_stat;    /* switch status */
} homectrl_pkt_swstat_t;

/* temperature */
typedef int16_t homectrl_temp_data_t;
typedef struct
{
	homectrl_hdr_t hdr;
	uint8_t len;                /* number of sensors */
	homectrl_temp_data_t data[8]; /* sensor data */
} homectrl_pkt_temp_t;

/* humidity, pressure, temp */
typedef uint16_t homectrl_hum_data_t;
typedef uint16_t homectrl_pres_data_t;
typedef struct
{
	homectrl_hdr_t hdr;
	homectrl_hum_data_t   hum;
	homectrl_pres_data_t  pres;
	homectrl_temp_data_t  temp;
} homectrl_pkt_hpt_t;
/*** relaisctrl: new stuff June 2022 ***/
/* homectrl_pkt_relaisset_t: command to actuate 2 relais at a time */
typedef struct
{
	homectrl_hdr_t hdr;
	uint8_t ser;         /* serial num */
	uint8_t id0:4,       /* IDs of relais to set */
		id1:4;
	uint8_t r0_cmd:1,    /* command for relais #0 */
		r1_cmd:1,    /* command for relais #1 */
		r0_do_set:1, /* evaluate r0_cmd and set relais */
		r1_do_set:1; /* evaluate r1_cmd and set relais */
} homectrl_pkt_relaisset_t;

/* homectrl_pkt_dimset_t: command to actuate 2 relais at a time */
typedef struct
{
	homectrl_hdr_t hdr;
	uint8_t channel;          /* channel (0..3 for HW rev 1) */
	uint8_t dim_relative:1,   /* relative (1) or absolute (0) dimming */
		dim_value:7;      /* absolute or relative value (0..100) */
} homectrl_pkt_dimset_t;


/* relais status & absolute setting */
typedef uint8_t relais_stat_t[4];
typedef uint8_t dim_stat_t[4];

typedef struct
{
	homectrl_hdr_t hdr;
	uint8_t ser;                 /* serial num */
	relais_stat_t relais_stat;   /* switch status */
	dim_stat_t dim_stat;         /* dim status */
} homectrl_pkt_relaisstat_t;

/*** relais ctrl: REVIEW below additions from Q1/2022 ***/

/* pin association */
typedef struct rctrl_pin_assoc_s
{
	uint8_t set:1;
	uint8_t port:2;
	uint8_t pin:3;
} rctrl_pin_assoc_t;

/* EEPROM config switch status assoc */
typedef struct rctrl_cfg_sw_assoc_s
{
	uint8_t sw_addr;
	uint8_t sw_stat_bit : 5;
	uint8_t bit_value : 1;
	uint8_t enable : 1;
} rctrl_cfg_sw_assoc_t;

/* Switch status watchlist entry */
typedef struct rctrl_sw_stat_rx_s
{
	uint8_t sw_addr;
	uint8_t last_ser;
	uint8_t sw_stat_bit;
	uint8_t last_state;
} rctrl_sw_stat_rx_t;

/* Switch configuration command */
typedef struct
{
	homectrl_hdr_t hdr;
	uint8_t len;
	rctrl_cfg_sw_assoc_t assoc[4];
} homectrl_pkt_rctrl_sw_assoc_set_t;


/*** debug */
typedef struct
{
	homectrl_hdr_t hdr;
	uint8_t len;      /* payload len */
	uint8_t data[16];    /* payload data */
} homectrl_pkt_dbg_t;

/*** debug str */
typedef struct
{
	homectrl_hdr_t hdr;
	uint8_t len;      /* payload len */
	char data[16];    /* payload data */
} homectrl_pkt_dbg_str_t;

typedef struct
{
	homectrl_hdr_t hdr;
	uint8_t magic;          /* reset magic */
} homectrl_pkt_ctrl_rst_t;

typedef struct
{
	homectrl_hdr_t hdr;
	uint8_t data[8];
} homectrl_pkt_dbg_echo_t;

/*** device info */
typedef struct
{
	homectrl_hdr_t hdr;
	uint8_t ver_major;
	uint8_t ver_minor;
	uint8_t mode;
	uint8_t uptime_s;
	uint8_t uptime_m;
	uint16_t uptime_h;
} homectrl_pkt_devinfo_t;


typedef struct
{
	homectrl_hdr_t hdr;
	uint16_t page;
	//uint16_t crc16;
	uint8_t offset;
	uint8_t data[8];
} bl485_fill_page_t;


typedef struct
{
	homectrl_hdr_t hdr;
	uint8_t errornum;
} bl485_error_t;

typedef struct
{
	homectrl_hdr_t hdr;
	uint16_t crc16;
} bl485_crc_page_t;


/* biggest possible rx buffer */
#define HOMECTRL_RX_BUF_SIZE sizeof(homectrl_pkt_dbg_str_t)

#define HOMECTRL_ADDR_BCAST 0xff

#pragma pack(pop)

#endif /* ifndef COMMON_PROTOCOL_H */
