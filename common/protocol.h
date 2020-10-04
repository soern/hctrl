#include <stdint.h>

#ifndef COMMON_PROTOCOL_H
#define COMMON_PROTOCOL_H

#pragma pack(push,1)

/* initial CRC8 value */
#define HOMECTRL_CRC8_IV   0x00

/* preamble */
#define HOMECTRL_PREAMBLE 0xAA

/* reset magic */
#define HOMECTRL_CTRL_RESET_M0 0x89
#define HOMECTRL_CTRL_RESET_M1 0x11
#define HOMECTRL_CTRL_RESET_M2 0xf9
#define HOMECTRL_CTRL_RESET_M3 0xe7


/* header size of a given packet type minus sizeof(pointer) */
#define _HA_HDR_SIZE(pkttype) sizeof(pkttype)-sizeof(((pkttype *)0)->data)

typedef enum __attribute__ ((__packed__))
{
	ha_type_swstat           = 0x5a,
	ha_type_temp             = 0xa5,
	ha_type_dbg_str          = 0xf6, /* debug string */
	ha_type_dbg              = 0xfc, /* debug data */
	ha_type_dbg_echo_rq      = 0xfe, /* echo data request */
	ha_type_dbg_echo_reply   = 0xfa, /* echo data reply */
	ha_type_ctrl_rst         = 0xc0, /* reset device */
	ha_type_ctrl_push_page   = 0xc1, /* push page */
	ha_type_ctrl_crc_page    = 0xc2, /* crc page */
	ha_type_ctrl_commit_page = 0xc3, /* commit page  */

	ha_type_devinfo          = 0xD1, /* device info */

	/* bootloader */
	ha_bl485_init            = 0xB1, /* init bootloader */
	ha_bl485_boot            = 0xB7, /* boot fw */
	ha_bl485_error           = 0xBE, /* error or status return */
	ha_bl485_fill_page       = 0xBF, /* fill page */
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

/* debug */
typedef struct
{
	homectrl_hdr_t hdr;
	uint8_t len;      /* payload len */
	uint8_t data[16];    /* payload data */
} homectrl_pkt_dbg_t;

/* debug str */
typedef struct
{
	homectrl_hdr_t hdr;
	uint8_t len;      /* payload len */
	char data[16];    /* payload data */
} homectrl_pkt_dbg_str_t;

typedef struct
{
	homectrl_hdr_t hdr;
	uint8_t magic[4];          /* reset magic */
} homectrl_pkt_ctrl_rst_t;

typedef struct
{
	homectrl_hdr_t hdr;
	uint8_t data[8];
} homectrl_pkt_dbg_echo_t;

/* device info */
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
	uint16_t page;
	uint16_t crc16;
	uint8_t data[128];
} bl485_fill_page_t;

typedef enum
{
	bl485_error_none = 0xE0,
	bl485_error_crc  = 0xEC
} bl485_error_t;

/* biggest possible rx buffer */
#define HOMECTRL_RX_BUF_SIZE sizeof(homectrl_pkt_dbg_str_t)

#define HOMECTRL_ADDR_BCAST 0xff

#pragma pack(pop)

#endif /* ifndef COMMON_PROTOCOL_H */
