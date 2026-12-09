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

/* blupdater - interim "bootloader" running as a normal app at 0x0000.
 *
 * The real BL can't be rewritten while it executes. This app speaks the same
 * page protocol as nakkaloader485 (fill_page / crc_page / commit_page / boot),
 * but programs only a STAGING area in app flash. The actual SPM happens in the
 * trampoline in the last flash page (trampoline.S). A separate `copy` command
 * then moves the verified staged image into the boot section in one bus-silent
 * burst. It also reports the fuses (dbg 0xF0) so the host can pick the BL
 * binary that matches this chip's BOOTSZ.
 *
 * Vectors stay at 0x0000 (no IVSEL move), no jump-to-app timeout.
 */
#include <inttypes.h>
#include <avr/io.h>
#include <avr/boot.h>
#include <avr/eeprom.h>
#include <avr/wdt.h>
#include <avr/interrupt.h>
#include <avr/pgmspace.h>
#include <string.h>
#include <util/crc16.h>

#include "../../common/protocol.h"
#include <homectrl_common.h>
#include "time.h"

#define UPDATER_VER   1
#ifndef TRAMP_PAGE
#define TRAMP_PAGE    255       /* last flash page; see Makefile for the per-node workaround */
#endif
#define TRAMP_ADDR    ((uint16_t) (TRAMP_PAGE * 128u))
#define TRAMP_MAGIC   ((uint16_t) (TRAMP_ADDR + 0x7Cu))
#define LAST_BLS_PAGE TRAMP_PAGE /* trampoline page: never written by us */

#define SPMCSR_PGLOAD   0x01
#define SPMCSR_PGERASE  0x03
#define SPMCSR_PGWRITE  0x05

extern void    tramp_spm (uint16_t z, uint16_t data, uint8_t spmcsr);
extern uint8_t tramp_lpm (uint16_t z);

static uint8_t pdata[SPM_PAGESIZE];

typedef struct
{
	homectrl_hdr_t hdr;
	uint8_t len;
	uint8_t data[16];
} dbg_pkt_t;

/* ---- flash helpers ------------------------------------------------------ */

static uint8_t tramp_version (void)
{
	if (pgm_read_byte_near (TRAMP_MAGIC) != 'T' || pgm_read_byte_near (TRAMP_MAGIC + 1) != 'R')
		return 0;
	uint8_t v = pgm_read_byte_near (TRAMP_MAGIC + 2);
	if ((uint8_t) ~v != pgm_read_byte_near (TRAMP_MAGIC + 3))
		return 0;
	return v;
}

/* erase + fill + write one page. caller keeps interrupts off. */
static void spm_page (uint16_t addr, const uint8_t *buf)
{
	uint8_t i;

	tramp_spm (addr, 0, SPMCSR_PGERASE);
	for (i = 0; i < SPM_PAGESIZE; i += 2)
	{
		tramp_spm (addr + i, buf[i] | ((uint16_t) buf[i + 1] << 8), SPMCSR_PGLOAD);
	}
	tramp_spm (addr, 0, SPMCSR_PGWRITE);
}

/* erase only: leaves the page blank (0xFF) */
static void spm_erase_page (uint16_t addr)
{
	tramp_spm (addr, 0, SPMCSR_PGERASE);
}

static uint16_t flash_crc16 (uint16_t addr)
{
	uint16_t crc = 0xffff;
	uint8_t i;

	for (i = 0; i < SPM_PAGESIZE; i++)
		crc = _crc16_update (crc, pgm_read_byte_near (addr + i));
	return crc;
}

static uint8_t flash_page_equals (uint16_t addr, const uint8_t *buf)
{
	uint8_t i;

	for (i = 0; i < SPM_PAGESIZE; i++)
		if (pgm_read_byte_near (addr + i) != buf[i])
			return 0;
	return 1;
}

/* ---- fuse / boot info --------------------------------------------------- */

static uint16_t bl_base_from_hfuse (uint8_t hfuse)
{
	/* BOOTSZ = hfuse bits 2:1; BLS = 4096 B >> BOOTSZ  (2048/1024/512/256 words) */
	return 0x8000u - (0x1000u >> ((hfuse >> 1) & 3));
}

static uint16_t bls_used_end (uint16_t base)
{
	uint16_t a;

	/* last non-0xFF byte in base..0x7F7F (the trampoline page is excluded on purpose) */
	for (a = TRAMP_ADDR; a > base; a--)
		if (pgm_read_byte_near (a - 1) != 0xff)
			return a;
	return 0;
}

/* diagnostic: dbg tag 0xF2 {page_lo, page_hi, off} -> dbg tag 0xF3 {page(2), off, 8 raw flash bytes}.
 * lets the host see WHAT a bad staging write actually contains. */
#define DBG_TAG_RD_RQ 0xF2
#define DBG_TAG_RD    0xF3

static void tx_rd (homectrl_ctx_t *ctx, const uint8_t *rq)
{
	dbg_pkt_t pkt;
	uint16_t a = (rq[1] | ((uint16_t) rq[2] << 8)) * SPM_PAGESIZE + (rq[3] & 0x78);
	uint8_t i;

	memset (&pkt, 0, sizeof(pkt));
	pkt.len = 12;
	pkt.data[0] = DBG_TAG_RD;
	pkt.data[1] = rq[1];
	pkt.data[2] = rq[2];
	pkt.data[3] = rq[3] & 0x78;
	for (i = 0; i < 8; i++)
		pkt.data[4 + i] = pgm_read_byte_near (a + i);
	homectrl_finalize_packet (ctx, &pkt.hdr, ha_type_dbg);
	homectrl_tx_packet ((uint8_t *) &pkt, 5 + pkt.len);
}

/* diagnostics, read-only:
 *  dbg 0xF4          -> dbg 0xF5 {sig0,sig1,sig2, osccal, wdtcsr, mcusr_at_entry, spmcsr, sreg_irq_state, f_cpu/1e6}
 *  dbg 0xF6 {lo,hi}  -> dbg 0xF7 {lo,hi, 8 eeprom bytes}                                              */
#define DBG_TAG_CHIP_RQ 0xF4
#define DBG_TAG_CHIP    0xF5
#define DBG_TAG_EE_RQ   0xF6
#define DBG_TAG_EE      0xF7

uint8_t mcusr_at_entry __attribute__((section(".noinit")));
void get_mcusr (void) __attribute__((naked, used, section(".init3")));
void get_mcusr (void)
{
	mcusr_at_entry = MCUSR;
	MCUSR = 0;
	wdt_disable ();
}

/* dbg 0xF8 {lo,hi} -> dbg 0xF9 {lo,hi, 8 bytes of data space}. only r0..r31 and SRAM (>=0x100):
 * the I/O window is off limits (reading UDR would eat received bytes) */
#define DBG_TAG_RAM_RQ 0xF8
#define DBG_TAG_RAM    0xF9

static void tx_ram (homectrl_ctx_t *ctx, const uint8_t *rq)
{
	dbg_pkt_t pkt;
	uint16_t a = (rq[1] | ((uint16_t) rq[2] << 8)) & 0x0ff8;
	uint8_t i;

	memset (&pkt, 0, sizeof(pkt));
	pkt.len = 11;
	pkt.data[0] = DBG_TAG_RAM;
	pkt.data[1] = a & 0xff;
	pkt.data[2] = a >> 8;
	for (i = 0; i < 8; i++)
	{
		uint16_t x = a + i;

		pkt.data[3 + i] = (x < 0x20 || (x >= 0x100 && x < 0x900)) ? *(volatile uint8_t *) x : 0xee;
	}
	homectrl_finalize_packet (ctx, &pkt.hdr, ha_type_dbg);
	homectrl_tx_packet ((uint8_t *) &pkt, 5 + pkt.len);
}

#ifdef B0_GADGET
/* ONE-OFF for node 0xB0, whose historical BL (source lost) zeroes every boot-section page we commit
 * to it. its page-write routine lives at 0x7108: (r25:r24 page, r23:r22 buffer), guarded by two
 * bytes in ITS ram: [0x0122] == 0x93 and [0x0125] != 0. we call it directly, quiet, from here.
 * dbg 0xFA {page_lo, page_hi} writes our pdata to that page via the BL routine. */
#define DBG_TAG_BLW_RQ 0xFA
#define BL_WRITE_PAGE_FN ((void (*)(uint16_t, uint8_t *)) (0x7108 / 2))
static uint8_t blbuf[SPM_PAGESIZE];

static void bl_gadget_write (uint16_t page)
{
	volatile uint8_t *g22 = (volatile uint8_t *) 0x0122, *g25 = (volatile uint8_t *) 0x0125;
	uint8_t s22 = *g22, s25 = *g25;

	memcpy (blbuf, pdata, SPM_PAGESIZE);
	cli ();
	*g22 = 0x93;
	*g25 = 1;
	BL_WRITE_PAGE_FN (page, blbuf);
	*g22 = s22;
	*g25 = s25;
	sei ();
}
#endif

#ifdef B0_GADGET
/* write-only: enter the BL routine's tail (0x717c: PGWRITE + wait + RWWSRE + `pop r29,r28,r17,r16; ret`)
 * with a faked frame: [continuation address][r16][r17][r28][r29]. no erase, no fill. */
#define DBG_TAG_BLTAIL_RQ 0xFB
static void bl_tail_write (uint16_t addr)
{
	volatile uint8_t *g22 = (volatile uint8_t *) 0x0122;

	*g22 = 0;
	cli ();
	asm volatile (
		"movw r24, %[a]\n"
		"in r20, __SREG__\n"
		"ldi r30, lo8(gs(1f))\n push r30\n ldi r30, hi8(gs(1f))\n push r30\n"
		"push r16\n push r17\n push r28\n push r29\n"
		"jmp 0x717c\n"
		"1:\n"
		:: [a] "r" (addr) : "r20", "r24", "r25", "r30", "r31", "memory");
	sei ();
}
#endif

#ifdef B0_GADGET
/* fill + write, NO erase: enter the BL routine at 0x7150 (r18:r19 = addr, r22:r23 = buf, r24:r25 = addr, r20 = SREG) */
#define DBG_TAG_BLFW_RQ 0xFC
static void bl_fillwrite (uint16_t addr)
{
	memcpy (blbuf, pdata, SPM_PAGESIZE);
	*(volatile uint8_t *) 0x0122 = 0;
	cli ();
	asm volatile (
		"movw r24, %[a]\n"
		"movw r18, %[a]\n"
		"movw r22, %[b]\n"
		"in r20, __SREG__\n"
		"ldi r30, lo8(gs(1f))\n push r30\n ldi r30, hi8(gs(1f))\n push r30\n"
		"push r16\n push r17\n push r28\n push r29\n"
		"jmp 0x7150\n"
		"1:\n"
		:: [a] "r" (addr), [b] "r" (blbuf) : "r18", "r19", "r20", "r21", "r22", "r23", "r24", "r25", "r30", "r31", "memory");
	sei ();
}
#endif

static void tx_chip (homectrl_ctx_t *ctx)
{
	dbg_pkt_t pkt;

	memset (&pkt, 0, sizeof(pkt));
	pkt.len = 10;
	pkt.data[0] = DBG_TAG_CHIP;
	cli ();
	pkt.data[1] = boot_signature_byte_get (0);
	pkt.data[2] = boot_signature_byte_get (2);
	pkt.data[3] = boot_signature_byte_get (4);
	sei ();
	pkt.data[4] = OSCCAL;
	pkt.data[5] = WDTCSR;
	pkt.data[6] = mcusr_at_entry;
	pkt.data[7] = SPMCSR;
	/* Vcc in mV from the 1.1 V bandgap (ADMUX = AVcc ref, MUX=1110). 2 bytes LE. */
	{
		uint16_t v;
		uint8_t n;

		ADMUX = _BV(REFS0) | 0x0e;
		ADCSRA = _BV(ADEN) | 0x07;
		for (n = 0; n < 8; n++) { ADCSRA |= _BV(ADSC); while (ADCSRA & _BV(ADSC)); (void) ADC; }
		v = 0;
		for (n = 0; n < 8; n++) { ADCSRA |= _BV(ADSC); while (ADCSRA & _BV(ADSC)); v += ADC; }
		v >>= 3;
		ADCSRA = 0;
		v = v ? (uint16_t) (1125300UL / v) : 0;
		pkt.data[8] = v & 0xff;
		pkt.data[9] = v >> 8;
	}
	homectrl_finalize_packet (ctx, &pkt.hdr, ha_type_dbg);
	homectrl_tx_packet ((uint8_t *) &pkt, 5 + pkt.len);
}

static void tx_ee (homectrl_ctx_t *ctx, const uint8_t *rq)
{
	dbg_pkt_t pkt;
	uint16_t a = (rq[1] | ((uint16_t) rq[2] << 8)) & 0x3f8;
	uint8_t i;

	memset (&pkt, 0, sizeof(pkt));
	pkt.len = 11;
	pkt.data[0] = DBG_TAG_EE;
	pkt.data[1] = a & 0xff;
	pkt.data[2] = a >> 8;
	for (i = 0; i < 8; i++)
		pkt.data[3 + i] = eeprom_read_byte ((const uint8_t *) (a + i));
	homectrl_finalize_packet (ctx, &pkt.hdr, ha_type_dbg);
	homectrl_tx_packet ((uint8_t *) &pkt, 5 + pkt.len);
}

static void tx_blinfo (homectrl_ctx_t *ctx)
{
	dbg_pkt_t pkt;
	homectrl_blinfo_t *bi = (homectrl_blinfo_t *) pkt.data;
	uint8_t tv = tramp_version ();
	uint8_t hf = 0xff;
	uint16_t base, used;

	memset (&pkt, 0, sizeof(pkt));
	pkt.len = 12;
	bi->tag = HA_DBG_TAG_BLINFO;
	/* no trampoline in page 255 (BL refused / mis-wrote it): calling tramp_lpm would
	 * execute erased flash and reset-loop the node. report tramp_ver=0 + 0xFF fuses instead. */
	if (tv)
	{
		hf = tramp_lpm (0x0003);
		bi->lfuse = tramp_lpm (0x0000);
		bi->efuse = tramp_lpm (0x0002);
		bi->lock = tramp_lpm (0x0001);
	} else
	{
		/* no trampoline: boot_lock_fuse_bits_get() (SPMCSR=BLBSET|SELFPRGEN, lpm within 3
		 * cycles) is allowed from the application section, so the fuses are still readable.
		 * that is the whole point of the probe on a node whose BL won't take our trampoline. */
		cli ();
		bi->lfuse = boot_lock_fuse_bits_get (GET_LOW_FUSE_BITS);
		hf = boot_lock_fuse_bits_get (GET_HIGH_FUSE_BITS);
		bi->efuse = boot_lock_fuse_bits_get (GET_EXTENDED_FUSE_BITS);
		bi->lock = boot_lock_fuse_bits_get (GET_LOCK_BITS);
		sei ();
	}
	base = bl_base_from_hfuse (hf);
	used = bls_used_end (base);
	bi->hfuse = hf;
	bi->bl_base = base;
	bi->bls_used_end = used;
	bi->tramp_ver = tv;
	bi->updater_ver = UPDATER_VER;
	bi->stage_page = STAGE_PAGE;

	homectrl_finalize_packet (ctx, &pkt.hdr, ha_type_dbg);
	homectrl_tx_packet ((uint8_t *) &pkt, 5 + pkt.len);
}

/* ---- protocol handlers -------------------------------------------------- */

static void tx_error (homectrl_ctx_t *ctx, uint8_t ecode)
{
	bl485_error_t epk;

	epk.errornum = ecode;
	homectrl_finalize_packet (ctx, &epk.hdr, ha_bl485_error);
	homectrl_tx_packet ((uint8_t *) &epk, sizeof(epk));
}

/* returns 2 once the page buffer is full (same contract as the BL) */
static uint8_t fill_page (bl485_fill_page_t *fp)
{
	uint8_t i, o = fp->offset;

	for (i = 0; i < sizeof(fp->data); i++)
	{
		if (o >= SPM_PAGESIZE)
			return 1;
		pdata[o++] = fp->data[i];
	}
	return (o == SPM_PAGESIZE) ? 2 : 0;
}

static void tx_crc16 (homectrl_ctx_t *ctx)
{
	bl485_crc_page_t pkt;
	uint8_t i;

	pkt.crc16 = 0xffff;
	for (i = 0; i < SPM_PAGESIZE; i++)
		pkt.crc16 = _crc16_update (pkt.crc16, pdata[i]);

	homectrl_finalize_packet (ctx, (homectrl_hdr_t *) &pkt, ha_bl485_crc_page);
	homectrl_tx_packet ((uint8_t *) &pkt, sizeof(pkt));
}

static void tx_crc_flash (homectrl_ctx_t *ctx, uint16_t page)
{
	bl485_crc_flash_t pkt;

	pkt.page = page;
	pkt.crc16 = (page < 256) ? flash_crc16 (page * SPM_PAGESIZE) : 0;
	homectrl_finalize_packet (ctx, &pkt.hdr, ha_bl485_crc_flash);
	homectrl_tx_packet ((uint8_t *) &pkt, sizeof(pkt));
}

static uint8_t commit_allowed (uint16_t page)
{
	/* plain commit only ever touches the staging area. never the updater itself,
	 * never the BLS, never the trampoline. */
	return page >= STAGE_PAGE && page < (STAGE_PAGE + STAGE_PAGES);
}

/* staged image -> boot section. everything the host checks, we check again. */
static uint8_t do_copy (bl485_copy_t *cp)
{
	uint8_t hf, lock, i;
	uint16_t base, dst, src, cnt = cp->count;
	uint16_t w0, w1, target;

	if (tramp_version () == 0)
		return BL485_E_NOTRAMP;

	hf = tramp_lpm (0x0003);
	lock = tramp_lpm (0x0001);
	/* BOOTRST must be programmed (else the BL is never entered) and BLB1 must not
	 * forbid SPM in the BLS (BLB12:11 = lock bits 5:4, 11 = no restrictions) */
	if ((hf & 0x01) || (((lock >> 4) & 3) != 3))
		return BL485_E_FUSE;

	base = bl_base_from_hfuse (hf);
	dst = cp->dst_page;
	src = cp->src_page;

	if (cnt == 0 || cnt > STAGE_PAGES)
		return BL485_E_RANGE;
	if (src < STAGE_PAGE || (src + cnt) > (STAGE_PAGE + STAGE_PAGES))
		return BL485_E_RANGE;
	/* must start exactly at the BLS start the fuses say, and stay below the trampoline */
	if (dst * SPM_PAGESIZE != base || (dst + cnt) > LAST_BLS_PAGE)
		return BL485_E_RANGE;

	/* staged image sanity: starts with a JMP whose target is inside the new BL range */
	w0 = pgm_read_word_near (src * SPM_PAGESIZE);
	w1 = pgm_read_word_near (src * SPM_PAGESIZE + 2);
	if ((w0 & 0xfe0e) != 0x940c)
		return BL485_E_IMAGE;
	target = w1 << 1;
	if (target < base || target >= (uint16_t) (base + cnt * SPM_PAGESIZE))
		return BL485_E_IMAGE;

	cli ();
	for (i = 0; i < cnt; i++)
	{
		uint8_t j;
		uint16_t sa = (src + i) * SPM_PAGESIZE, da = (dst + i) * SPM_PAGESIZE;

		for (j = 0; j < SPM_PAGESIZE; j++)
			pdata[j] = pgm_read_byte_near (sa + j);
		/* idempotent resume: don't touch pages that are already right */
		if (!flash_page_equals (da, pdata))
			spm_page (da, pdata);
	}
	/* wipe what is left of the old BL behind the new image, up to (not including)
	 * the trampoline page. stale old code after the new BL is harmless to execution
	 * but makes bls_used_end lie and is not what anyone expects to find there. */
	memset (pdata, 0xff, sizeof(pdata));
	for (i = cnt; (uint16_t) (dst + i) < LAST_BLS_PAGE; i++)
	{
		uint16_t da = (dst + i) * SPM_PAGESIZE;

		if (!flash_page_equals (da, pdata))
			spm_erase_page (da);
	}
	sei ();
	return BL485_E_OK;
}

static void reset_now (void)
{
	cli ();
	wdt_enable (WDTO_15MS);
	for (;;) ;
}

int main (void)
{
	homectrl_ctx_t ctx;
	uint8_t t_last = 0, t_now;
	uint16_t uptime_s = 0, next_report_s = 0, quiet_until_s = 0;
	uint16_t current_page = 0;

	/* the old BL arms a 2 s WDT before jumping here: kill it first thing */
	(void) 0;
	wdt_disable ();
	cli ();

	/* RS485 ~read_enable / tx_enable */
	DDRC |= _BV(PC3);
	PORTC &= ~_BV(PC3);
	/* debug led */
	DDRB |= _BV(PB5);
	PORTB &= ~_BV(PB5);
	/* tx pin, rx pullup */
	DDRD |= _BV(PD0);
	PORTD |= _BV(PD1);

	memset (pdata, 0xff, sizeof(pdata));
	homectrl_init (&ctx);
	uart_init (UART_BAUD_SELECT (57600, F_CPU));
	time_init ();
	t_last = time_get_s ();
	sei ();

	for (;;)
	{
		homectrl_hdr_t *hdr = (homectrl_hdr_t *) ctx.rxbuf;
		uint8_t rv = homectrl_rx_handler (&ctx);

		t_now = time_get_s ();
		if (t_now != t_last)
		{
			t_last = t_now;
			uptime_s++;

			/* announce ourselves: every 1 s for the first 10 s, then every 5 s.
			 * silent while a host is talking to us. */
			if (uptime_s >= next_report_s && uptime_s >= quiet_until_s)
			{
				homectrl_tx_devinfo (&ctx, 2, time_get_s (), time_get_m (), time_get_uptime_h ());
				tx_blinfo (&ctx);
				next_report_s = uptime_s + ((uptime_s < 10) ? 1 : 5);
			}
		}

		if (rv != HCTRL_RX_DATA_READY)
			continue;

		quiet_until_s = uptime_s + 15;

		switch (hdr->type)
		{
			case ha_bl485_init:
			break;
			case ha_bl485_boot:
				reset_now ();
			break;
			case ha_bl485_fill_page:
			{
				bl485_fill_page_t *fp = (bl485_fill_page_t *) ctx.rxbuf;

				if (fill_page (fp) != 2)
					break;
				current_page = fp->page;
			}
			/* fallthrough: page buffer complete, answer with its crc */
			case ha_bl485_crc_page:
				tx_crc16 (&ctx);
			break;
			case ha_bl485_commit_page:
				if (!commit_allowed (current_page))
				{
					tx_error (&ctx, BL485_E_PROTECTED);
				} else
				{
					cli ();
					spm_page (current_page * SPM_PAGESIZE, pdata);
					sei ();
					tx_error (&ctx, BL485_E_OK);
				}
				memset (pdata, 0xff, sizeof(pdata));
			break;
			case ha_bl485_crc_flash_rq:
				tx_crc_flash (&ctx, ((bl485_crc_flash_rq_t *) ctx.rxbuf)->page);
			break;
			case ha_bl485_copy:
				tx_error (&ctx, do_copy ((bl485_copy_t *) ctx.rxbuf));
			break;
			case ha_type_dbg:
				if (((dbg_pkt_t *) ctx.rxbuf)->len >= 1 && ((dbg_pkt_t *) ctx.rxbuf)->data[0] == HA_DBG_TAG_BLINFO_RQ)
					tx_blinfo (&ctx);
				else if (((dbg_pkt_t *) ctx.rxbuf)->len >= 1 && ((dbg_pkt_t *) ctx.rxbuf)->data[0] == HA_DBG_TAG_FWVER_RQ)
					homectrl_tx_fwver (&ctx);
				else if (((dbg_pkt_t *) ctx.rxbuf)->len >= 4 && ((dbg_pkt_t *) ctx.rxbuf)->data[0] == DBG_TAG_RD_RQ)
					tx_rd (&ctx, ((dbg_pkt_t *) ctx.rxbuf)->data);
#ifdef B0_GADGET
				else if (((dbg_pkt_t *) ctx.rxbuf)->len >= 3 && ((dbg_pkt_t *) ctx.rxbuf)->data[0] == DBG_TAG_BLW_RQ)
				{
					bl_gadget_write (((dbg_pkt_t *) ctx.rxbuf)->data[1] | ((uint16_t) ((dbg_pkt_t *) ctx.rxbuf)->data[2] << 8));
					memset (pdata, 0xff, sizeof(pdata));
					tx_error (&ctx, BL485_E_OK);
				}
				else if (((dbg_pkt_t *) ctx.rxbuf)->len >= 3 && ((dbg_pkt_t *) ctx.rxbuf)->data[0] == 0xFD)
				{
					/* scratch test: erase+fill+write pdata to ANY page through OUR trampoline */
					cli ();
					spm_page ((((dbg_pkt_t *) ctx.rxbuf)->data[1] | ((uint16_t) ((dbg_pkt_t *) ctx.rxbuf)->data[2] << 8)) * SPM_PAGESIZE, pdata);
					sei ();
					memset (pdata, 0xff, sizeof(pdata));
					tx_error (&ctx, BL485_E_OK);
				}
				else if (((dbg_pkt_t *) ctx.rxbuf)->len >= 3 && ((dbg_pkt_t *) ctx.rxbuf)->data[0] == DBG_TAG_BLFW_RQ)
				{
					bl_fillwrite ((((dbg_pkt_t *) ctx.rxbuf)->data[1] | ((uint16_t) ((dbg_pkt_t *) ctx.rxbuf)->data[2] << 8)) * SPM_PAGESIZE);
					memset (pdata, 0xff, sizeof(pdata));
					tx_error (&ctx, BL485_E_OK);
				}
				else if (((dbg_pkt_t *) ctx.rxbuf)->len >= 3 && ((dbg_pkt_t *) ctx.rxbuf)->data[0] == DBG_TAG_BLTAIL_RQ)
				{
					bl_tail_write ((((dbg_pkt_t *) ctx.rxbuf)->data[1] | ((uint16_t) ((dbg_pkt_t *) ctx.rxbuf)->data[2] << 8)) * SPM_PAGESIZE);
					tx_error (&ctx, BL485_E_OK);
				}
#endif
				else if (((dbg_pkt_t *) ctx.rxbuf)->len >= 3 && ((dbg_pkt_t *) ctx.rxbuf)->data[0] == DBG_TAG_RAM_RQ)
					tx_ram (&ctx, ((dbg_pkt_t *) ctx.rxbuf)->data);
				else if (((dbg_pkt_t *) ctx.rxbuf)->len >= 1 && ((dbg_pkt_t *) ctx.rxbuf)->data[0] == DBG_TAG_CHIP_RQ)
					tx_chip (&ctx);
				else if (((dbg_pkt_t *) ctx.rxbuf)->len >= 3 && ((dbg_pkt_t *) ctx.rxbuf)->data[0] == DBG_TAG_EE_RQ)
					tx_ee (&ctx, ((dbg_pkt_t *) ctx.rxbuf)->data);
			break;
			default:
			break;
		}
		ctx.expect_len = 0;
		_homectrl_reset_rxbuf (&ctx);
	}
}
