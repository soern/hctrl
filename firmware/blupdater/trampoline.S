/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Sören Heisrath <hctrl _47_ ms _d07_ 3dots _d07_ de>
 *
 * SPM trampoline. Lives in the LAST flash page (0x7F80..0x7FFF), which is inside
 * the boot section for every BOOTSZ setting, so SPM executes from here even when
 * called from the application section. The blupdater (running at 0x0000) is the
 * only caller. Never erased by any BL image (the BL must end below 0x7F80).
 *
 * ABI (fixed addresses, do NOT move; bump TRAMP_VER if the behaviour changes):
 *   0x7F80 tramp_spm(Z=r25:r24, data=r23:r22, spmcsr=r20)   -- one timed SPM
 *   0x7FC0 tramp_lpm(Z=r25:r24) -> r24                      -- fuse/lock read
 *   0x7FFC 'T' 'R' ver ~ver                                 -- magic
 *
 * Interrupts stay off for the whole call. After every page erase/write we issue
 * RWWSRE *before* returning: the caller sits in the RWW section, and fetching
 * the instruction after `ret` from a busy RWW section is undefined.
 */
#include <avr/io.h>

#define TRAMP_VER 2   /* v2: settle delay after the post-erase/write RWWSRE (v1 returned into RWW too early) */

#define SPMCSR_IO   _SFR_IO_ADDR(SPMCSR)
#define SELFPRGEN_B 0
#define BLBSET_V    0x08
#define RWWSRE_V    0x11

	.section .tramp,"ax",@progbits

	.global tramp_spm
	.type   tramp_spm, @function
tramp_spm:
	in	r19, _SFR_IO_ADDR(SREG)
	cli
	movw	r30, r24		; Z = address
	movw	r0, r22			; r1:r0 = data word
1:	sbic	_SFR_IO_ADDR(EECR), EEPE	; EEPROM write blocks SPM
	rjmp	1b
2:	in	r18, SPMCSR_IO
	sbrc	r18, SELFPRGEN_B
	rjmp	2b
	out	SPMCSR_IO, r20
	spm				; must follow within 4 cycles
3:	in	r18, SPMCSR_IO
	sbrc	r18, SELFPRGEN_B
	rjmp	3b
	mov	r18, r20		; erase (0x02) or write (0x04)?
	andi	r18, 0x06
	breq	5f
	ldi	r18, RWWSRE_V		; yes: re-enable RWW before we return into it
	out	SPMCSR_IO, r18
	spm
4:	in	r18, SPMCSR_IO
	sbrc	r18, SELFPRGEN_B
	rjmp	4b
#ifndef NO_SETTLE
	; settle: SELFPRGEN clearing does not mean the RWW array is readable again. the caller
	; sits in RWW and fetches its next instruction right after our ret. field node 0x2A:
	; the first instructions after the erase call came out bit-flipped without this
	; (ldi r17,1 executed as ldi r17,0 -> the fill read the register file instead of pdata).
	ldi	r18, 0			; 256 * 3 cycles = ~48 us @ 16 MHz
8:	dec	r18
	brne	8b
#endif
5:	clr	r1			; avr-gcc zero reg
	out	_SFR_IO_ADDR(SREG), r19
	ret
	.size tramp_spm, .-tramp_spm

	.org	0x40
	.global tramp_lpm
	.type   tramp_lpm, @function
tramp_lpm:
	in	r19, _SFR_IO_ADDR(SREG)
	cli
	movw	r30, r24
6:	sbic	_SFR_IO_ADDR(EECR), EEPE
	rjmp	6b
7:	in	r18, SPMCSR_IO
	sbrc	r18, SELFPRGEN_B
	rjmp	7b
	ldi	r18, (BLBSET_V | 0x01)	; BLBSET | SELFPRGEN
	out	SPMCSR_IO, r18
	lpm	r24, Z			; must follow within 3 cycles
	clr	r25
	out	_SFR_IO_ADDR(SREG), r19
	ret
	.size tramp_lpm, .-tramp_lpm

	.org	0x7C
	.byte	'T', 'R', TRAMP_VER, (~TRAMP_VER) & 0xFF
