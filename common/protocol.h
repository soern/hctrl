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

	/* bootloader self-update ("blupdater", interim app, see firmware/blupdater) */
	ha_bl485_crc_flash_rq    = 0xB3, /* host -> target: crc16 of a flash page? */
	ha_bl485_crc_flash       = 0xB4, /* target -> host: page + crc16 of flash page */
	ha_bl485_copy            = 0xB6, /* host -> target: copy staged pages into the BLS */
} homectrl_type_e;

/* blupdater fuse/boot report and query ride on ha_type_dbg, data[0] = tag */
#define HA_DBG_TAG_BLINFO     0xF0  /* target -> host, see homectrl_blinfo_t */
#define HA_DBG_TAG_BLINFO_RQ  0xF1  /* host -> target: send a BLINFO report now */

/* firmware version report and query ride on ha_type_dbg, data[0] = tag.
 * payload: [len=7, tag, ver_major, ver_minor, hash[4]]. hash = the 8-hex-char
 * `git rev-parse --short=8 HEAD` value as LE uint32; dirty tree -> low nibble
 * of byte 0 forced to 0xC (hosts render '+'); 0xFFFFFFFF = unknown.
 * NOTE: 0xF2..0xFD are taken by blupdater diagnostics -- don't reuse. */
#define HA_DBG_TAG_FWVER      0xFE  /* target -> host: fw version report */
#define HA_DBG_TAG_FWVER_RQ   0xFF  /* host -> target: send a FWVER report now */

/* bl485_error codes of the blupdater (0x00 = ok; 0xEC is the BL's crc error) */
#define BL485_E_OK         0x00
#define BL485_E_PROTECTED  0x01  /* page not writable via commit (updater/BLS/trampoline) */
#define BL485_E_RANGE      0x02  /* copy: bad src/dst/count */
#define BL485_E_FUSE       0x03  /* copy: BOOTRST/BOOTSZ/lock bits say no */
#define BL485_E_IMAGE      0x04  /* copy: staged image fails sanity check */
#define BL485_E_NOTRAMP    0x05  /* trampoline not installed */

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

/* blupdater: crc16 of a page in *flash* (the BL's crc_page only covers the RAM buffer) */
typedef struct
{
	homectrl_hdr_t hdr;
	uint16_t page;
} bl485_crc_flash_rq_t;

typedef struct
{
	homectrl_hdr_t hdr;
	uint16_t page;
	uint16_t crc16;
} bl485_crc_flash_t;

/* blupdater: copy count pages from staging (src_page) into the BLS (dst_page) */
typedef struct
{
	homectrl_hdr_t hdr;
	uint16_t src_page;
	uint16_t dst_page;
	uint8_t count;
} bl485_copy_t;

/* payload of the dbg packet with tag HA_DBG_TAG_BLINFO (data[0] is the tag).
 * all multibyte fields little-endian. 11 bytes <= data[16]. */
typedef struct
{
	uint8_t tag;          /* HA_DBG_TAG_BLINFO */
	uint8_t lfuse;
	uint8_t hfuse;        /* BOOTSZ = bits 2:1, BOOTRST = bit 0 (0 = programmed) */
	uint8_t efuse;
	uint8_t lock;         /* BLB1 = bits 5:4 */
	uint16_t bl_base;     /* byte address of the BLS start derived from BOOTSZ */
	uint16_t bls_used_end;/* 1 + last non-0xFF byte in bl_base..0x7F7F, 0 = empty */
	uint8_t tramp_ver;    /* 0 = trampoline missing */
	uint8_t updater_ver;
	uint8_t stage_page;   /* first staging page (flash page number) */
} homectrl_blinfo_t;


/* biggest possible rx buffer */
#define HOMECTRL_RX_BUF_SIZE sizeof(homectrl_pkt_dbg_str_t)

#define HOMECTRL_ADDR_BCAST 0xff

#pragma pack(pop)

#endif /* ifndef COMMON_PROTOCOL_H */
