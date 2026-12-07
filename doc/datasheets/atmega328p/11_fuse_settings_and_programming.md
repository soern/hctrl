# ATmega328P — Fuse Settings and Programming

> **Source PDF:** `~/tmp/Atmel-7810-Automotive-Microcontrollers-ATmega328P_Datasheet.pdf` (Atmel/Microchip ATmega328P datasheet, doc id 7810D–AVR–01/15)

> Source: Atmel/Microchip ATmega328P datasheet, doc id **7810D–AVR–01/15** (Automotive), chapters 24 (debugWIRE), 25 (Self-Programming the Flash), 26 (Boot Loader Support – RWW Self-Programming), 27 (Memory Programming). Pages 221–257.

## 1. debugWIRE On-Chip Debug System (Ch 24)

- Single-wire, bi-directional interface (RESET pin becomes dW) for program-flow control and programming of non-volatile memories. Real-time operation, unlimited software break points, non-intrusive, emulates all functions except the RESET pin.
- **Activation**: debugWIRE is active only when the **DWEN fuse is programmed** (set to "0") **and the lock bits are unprogrammed**. Then RESET is configured as a wire-AND (open-drain) bi-directional I/O with pull-up enabled. System clock is unaffected (still CKSEL-selected).
- Hardware rules: pull-up on dW/(RESET) must be ≥ 10 kΩ (not required); connecting RESET directly to VCC will not work; capacitors on RESET must be disconnected; all external reset sources must be disconnected.
- Break points are implemented by inserting the AVR `BREAK` instruction into flash — **flash must be re-programmed each time a break point changes**, which reduces flash data retention. Debugged devices should not be shipped.
- **Limitations**: dW shares the RESET pin, so external reset is not supported while debugWIRE is enabled. Programmed DWEN keeps some clock system parts running in all sleep modes → higher sleep current; **disable DWEN when debugWIRE is not used**.
- **DWDR** (debugWire Data Register, I/O address R/W, init 0x00): communication channel from running program to the debugger; accessible only via debugWIRE.
- **Disabling**: since DWEN is a fuse bit, debugWIRE is disabled only by programming the DWEN fuse bit (via HVSP/ISP with a programmer), or by a chip erase of... note: fuses are *not* cleared by chip erase — DWEN must be re-programmed through the serial/parallel programming interface. (Also: once lock bits are programmed, debugWIRE is deactivated.)

## 2. Self-Programming the Flash (Ch 25) — no RWW

On the ATmega328P (as documented in Ch 25): there is **no read-while-write support and no separate boot loader section** in this view — the SPM instruction can be executed from the entire flash (governed by the SELFPRGEN extended fuse; see §3.2).

### Page programming procedure

Flash is programmed **page by page** (64 words/page, see §7). The temporary page buffer is filled one word at a time with SPM, then written. Two legal sequences:

- **Alt 1**: fill temp page buffer → page erase → page write (allows read-modify-write: read old page first)
- **Alt 2**: page erase → fill temp page buffer → page write

The buffer is accessed in random order; the page address in page erase and page write **must be the same page**. Buffer auto-erases after a page write, after writing RWWSRE, and after system reset. Each buffer word may be written only once per erase cycle. **An EEPROM write in the middle of an SPM page-load loses all loaded data.**

### SPM timed sequences (write SPMCSR, then SPM within **4 clock cycles**)

| Operation | Value written to SPMCSR | Notes |
|---|---|---|
| Page erase | `00000011` (PGERS+SELFPRGEN) | Address from PCPAGE in Z; R1:R0 ignored; CPU halted during operation |
| Page load (buffer fill) | `00000001` (SELFPRGEN only) | Data in R1:R0; PCWORD part of Z addresses buffer word; Z LSB ignored |
| Page write | `00000101` (PGWRT+SELFPRGEN) | Data from temp buffer, page address from Z high; R1:R0 ignored; CPU halted |

### Z-pointer addressing (Table 26-9 mapping)

| Variable | Value | Z-value | Meaning |
|---|---|---|---|
| PCMSB | 13 | Z14 | MSB of program counter (PC is 14 bits PC[13:0]) |
| PAGEMSB | 5 | Z6 | MSB addressing word within page (64 words/page needs PC[5:0]) |
| PCPAGE | PC[13:6] | Z14:Z7 | Page select — for page erase & page write |
| PCWORD | PC[5:0] | Z6:Z1 | Word select within page — for buffer fill (must be zero during page write) |

Z15 always ignored; Z0 must be zero for SPM commands (byte select for LPM).

### Other SPM facts

- **EEPROM write blocks flash SPM**: check EECR.EEPE is cleared before writing SPMCSR; fuse/lock reads are also blocked during EEPROM write.
- **Reading fuses/lock bits from software**: set BLBSET+SELFPRGEN in SPMCSR, then **LPM within 3 CPU cycles**; Z-pointer selects what is read: 0x0001→lock bits (Rd bits 2..0), 0x0000→fuse low byte, 0x0002→extended fuse byte, 0x0003→fuse high byte. Bits auto-clear after completion or timeout. Programmed = read as 0, unprogrammed = 1.
- **Reading the signature row** via SIGRD/SPMEN (see §6): Z=0x0000 sig byte1, 0x0002 sig byte2, 0x0004 sig byte3, 0x0001 RC osc calibration byte.
- **Flash corruption protection at low VCC** (any one suffices): keep RESET low during brownout (BOD or external reset IC — a reset during a write still lets the write complete if voltage suffices), or keep the core in power-down sleep during low VCC; (Ch 26 also recommends programming boot lock bits if boot-loader updates aren't needed).
- **SPM programming time** (timed by calibrated RC osc): page erase, page write, write lock bits: **min 3.7 ms / max 4.5 ms** per operation.

### SPMCSR — Store Program Memory Control and Status Register (0x37 in IO space; Ch 26 init value 0x00)

| Bit | 7 | 6 | 5 | 4 | 3 | 2 | 1 | 0 |
|---|---|---|---|---|---|---|---|---|
| Name | SPMIE | RWWSB | – | RWWSRE | BLBSET | PGWRT | PGERS | SELFPRGEN |
| R/W | R/W | R | R | R/W | R/W | R/W | R/W | R/W |
| Init | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |

- **SPMIE (7)**: SPM ready interrupt enable (with global I). Interrupt fires as long as SELFPRGEN is cleared; not generated during EEPROM write or SPM.
- **RWWSB (6)**: RWW section busy — **always reads 0 on ATmega328P** (compatibility bit; in Ch 26 RWW semantics it is set by hardware while RWW section blocked for reading).
- **Bit 5**: reserved, reads 0.
- **RWWSRE (4)**: re-enable RWW section (write 1 together with SELFPRGEN, SPM within 4 cycles). Writing it while the buffer is being filled aborts the fill and loses data. (Ch 26: after programming to RWW, wait for SELFPRGEN clear, then RWWSRE+SPM re-enables RWW reads.)
- **BLBSET (3)**: with SELFPRGEN set, next SPM (within 4 cycles) writes lock bits from R0; an LPM within 3 cycles reads lock/fuse bits instead.
- **PGWRT (2)**: with SELFPRGEN, next SPM within 4 cycles writes the page buffer to flash at PCPAGE. Auto-clears on completion or timeout.
- **PGERS (1)**: with SELFPRGEN, next SPM within 4 cycles erases the page at PCPAGE. Auto-clears on completion or timeout.
- **SELFPRGEN (0)**: enables SPM for the next 4 clock cycles. Alone → page load (R1:R0 into buffer). Stays set during erase/write until done. **Any lower-five-bit combination other than 10001, 01001, 00101, 00011, 00001 has no effect.**

## 3. Boot Loader Support / RWW (Ch 26)

### Sections and protection

- Flash = Application section + Boot Loader section (BLS), sizes set by BOOTSZ fuses (§3.3). SPM runs only from the BLS; the BLS can access (and even modify) the entire flash, including itself.
- Two independent lock-bit sets: **BLB0** (application section), **BLB1** (boot loader section). Boot lock bits can be set by SPM or serial/parallel programming but **cleared only by chip erase**. General write lock (LB mode 2) does not control SPM flash programming; general read/write lock (LB mode 1) does not control LPM/SPM.
- If no boot loader is needed, program BLB11 to "0" so nothing can modify the boot area.

### RWW / NRWW sections (fixed addresses)

| Section | Pages | Address range |
|---|---|---|
| RWW (read-while-write) | 224 | 0x0000 – 0x37FF |
| NRWW (no read-while-write) | 32 | 0x3800 – 0x3FFF |

| Z-pointer addresses… | Section readable during programming | CPU halted? | RWW supported? |
|---|---|---|---|
| RWW section | NRWW only | No | Yes |
| NRWW section | none | **Yes** | No |

While programming RWW: software must never read/call/interrupt-vector into RWW (unknown state); disable interrupts or move vectors to BLS (BLS is always in NRWW). RWWSB (SPMCSR) is set while RWW is blocked; clear by writing RWWSRE after completion (or by initiating a page load).

### Boot Reset fuse (BOOTRST, Table 26-4)

| BOOTRST | Reset address |
|---|---|
| 1 (unprogrammed) | Reset vector = application reset, 0x0000 |
| 0 (programmed) | Reset vector = boot loader reset (start of BLS) |

The boot reset fuse can only be changed via serial/parallel programming, not by the MCU itself. Boot loader entry otherwise via jump/call from the application (e.g. triggered by USART/SPI command).

### Boot size configuration (Table 26-7)

| BOOTSZ1 | BOOTSZ0 | Boot size | Pages | App flash section | Boot loader section | End app addr | Boot reset addr |
|---|---|---|---|---|---|---|---|
| 1 | 1 | 256 words | 4 | 0x0000–0x3EFF | 0x3F00–0x3FFF | 0x3EFF | 0x3F00 |
| 1 | 0 | 512 words | 8 | 0x0000–0x3DFF | 0x3E00–0x3FFF | 0x3DFF | 0x3E00 |
| 0 | 1 | 1024 words | 16 | 0x0000–0x3BFF | 0x3C00–0x3FFF | 0x3BFF | 0x3C00 |
| 0 | 0 | 2048 words | 32 | 0x0000–0x37FF | 0x3800–0x3FFF | 0x37FF | 0x3800 |

### Setting boot lock bits by SPM

Write desired bits to **R0**, write `X0001001` (BLBSET+SELFPRGEN) to SPMCSR, SPM within 4 cycles. Z-pointer is ignored (recommend 0x0001 for compatibility); recommend bits 7:6 of R0 = 1. Lock bits cleared to 0 → programmed. Entire flash readable during this operation.

R0 bit layout: bit7=1, bit6=1, bit5=BLB12, bit4=BLB11, bit3=BLB02, bit2=BLB01, bit1=LB2, bit0=LB1.

### SPM interrupt

With SPMIE enabled, the SPM-ready interrupt fires whenever SELFPRGEN clears — usable instead of polling SPMCSR. Move interrupt vectors to BLS so interrupts don't hit blocked RWW.

## 4. Memory Programming (Ch 27)

### 4.1 Lock bits (27.1)

Six lock bits; only erased by **chip erase**. Lock bit byte (all default 1 = unprogrammed):

| Bit | Content | Default |
|---|---|---|
| 7, 6 | reserved | 1 |
| 5 | BLB12 | 1 |
| 4 | BLB11 | 1 |
| 3 | BLB02 | 1 |
| 2 | BLB01 | 1 |
| 1 | LB2 | 1 |
| 0 | LB1 | 1 |

**General lock bits (Table 27-2):**

| LB mode | LB2 | LB1 | Protection |
|---|---|---|---|
| 1 | 1 | 1 | No memory lock features enabled |
| 2 | 1 | 0 | Further programming of flash and EEPROM disabled in serial & parallel mode; fuse bits locked |
| 3 | 0 | 0 | Further programming *and verification* disabled; boot lock bits and fuses locked |

Program fuses and boot lock bits **before** LB1/LB2.

**Boot lock bits 0 — application section (Table 26-2 / 27-3):**

| BLB0 mode | BLB02 | BLB01 | Protection |
|---|---|---|---|
| 1 | 1 | 1 | No restrictions for SPM or LPM accessing the application section |
| 2 | 1 | 0 | SPM not allowed to write to the application section |
| 3 | 0 | 0 | SPM write forbidden; LPM from BLS may not read application section; if vectors in BLS, interrupts disabled while executing from app section |
| 4 | 0 | 1 | LPM from BLS may not read application section; if vectors in BLS, interrupts disabled while executing from app section |

**Boot lock bits 1 — boot loader section (Table 26-3 / 27-3):**

| BLB1 mode | BLB12 | BLB11 | Protection |
|---|---|---|---|
| 1 | 1 | 1 | No restrictions for SPM or LPM accessing the boot loader section |
| 2 | 1 | 0 | SPM not allowed to write to the boot loader section |
| 3 | 0 | 0 | SPM write forbidden; LPM from app section may not read BLS; if vectors in app section, interrupts disabled while executing from BLS |
| 4 | 0 | 1 | LPM from app section may not read BLS; if vectors in app section, interrupts disabled while executing from BLS |

Note 27.1 also states: **the SPM instruction is enabled for the whole flash only if the SELFPRGEN fuse is programmed ("0"); otherwise SPM is disabled.**

### 4.2 Fuse bits (27.2)

Three fuse bytes; fuses read as 0 when programmed. **Fuse bits are not affected by chip erase.** Locked if LB1 is programmed. Fuses are latched when entering programming mode (except EESAVE, which takes effect immediately); also latched at power-up in normal mode.

**Extended fuse byte (Table 27-4 / 27-5):** bits 7:4 reserved; bits 3:1 BODLEVEL[2:0]; bit 0 SELFPRGEN.

| Bit | Fuse | Default | Meaning |
|---|---|---|---|
| 3:1 | BODLEVEL2/1/0 | 1,1,1 (all unprogrammed) | Brown-out detector trigger level (decode: Table 28-5, p. 262) |
| 0 | SELFPRGEN | 1 (unprogrammed) | Self-programming enable: 0 = SPM enabled for whole flash |

**Fuse high byte (Table 27-6):**

| Bit | Fuse | Default | Meaning |
|---|---|---|---|
| 7 | RSTDISBL | 1 (unprogrammed) | External reset disable (0 = RESET pin becomes PC6, see alternate Port C functions) |
| 6 | DWEN | 1 (unprogrammed) | debugWIRE enable |
| 5 | SPIEN | **0 (programmed)** | Enable serial program & data downloading (SPIEN not accessible in serial programming mode) |
| 4 | WDTON | 1 (unprogrammed) | Watchdog timer always on (0 = WDT always on, cannot be disabled by software) |
| 3 | EESAVE | 1 (unprogrammed) | EEPROM preserved through chip erase when programmed (0) |
| 2 | BOOTSZ1 | **0 (programmed)** | Select boot size (Table 26-7); default 00 = maximum boot size |
| 1 | BOOTSZ0 | **0 (programmed)** | Select boot size |
| 0 | BOOTRST | 1 (unprogrammed) | Select reset vector: 0 = reset vector points to boot loader start |

**Fuse low byte (Table 27-7):**

| Bit | Fuse | Default | Meaning |
|---|---|---|---|
| 7 | CKDIV8 | **0 (programmed)** | Divide clock by 8 (default: 1 MHz internal RC ÷ 8 = 1 MHz… actually 8 MHz RC ÷ 8) |
| 6 | CKOUT | 1 (unprogrammed) | 0 = system clock output on PORTB0 (PB0) |
| 5 | SUT1 | 1 (unprogrammed) | Start-up time (default SUT1..0 = maximum start-up time for default clock; Table 8-11, p. 30) |
| 4 | SUT0 | **0 (programmed)** | Start-up time |
| 3 | CKSEL3 | **0 (programmed)** | Clock source (default CKSEL3..0 = internal RC oscillator at 8 MHz; Table 8-10, p. 30) |
| 2 | CKSEL2 | **0 (programmed)** | Clock source |
| 1 | CKSEL1 | 1 (unprogrammed) | Clock source |
| 0 | CKSEL0 | **0 (programmed)** | Clock source |

Programmed bits read back as 0, so default fuse bytes as read from the device: low = 0b01100010 (**0x62**), high = 0b11011001 (**0xD9**), extended = 0b11111111 (**0xFF**). Beware programmer-tool conventions invert some bytes (e.g. avrdude shows the 328P extended fuse as 0xFD because bit 0 SELFPRGEN is displayed inverted) — always check your tool's convention before comparing.

### 4.3 Signature bytes (27.3)

Three bytes, separate address space, readable in serial/parallel mode even when locked.

| Address | 0x000 | 0x001 | 0x002 |
|---|---|---|---|
| ATmega328P | **0x1E** | **0x95** | **0x0F** |

### 4.4 Calibration byte (27.4)

Internal-RC-oscillator calibration byte resides in the **high byte of signature address 0x000**. On reset it is automatically loaded into **OSCCAL** to trim the calibrated RC oscillator.

### 4.5 Page size (27.5)

| | Flash | EEPROM |
|---|---|---|
| Size | 16K words (32K bytes) | 1K bytes |
| Page size | 64 words | 4 bytes |
| Word-in-page bits (PCWORD) | PC[5:0] | EEA[1:0] |
| Page bits (PCPAGE) | PC[13:6] | EEA[9:2] |
| MSB (PCMSB / EEAMSB) | 13 | 9 |
| No. of pages | 256 | 256 |

### 4.6 Parallel (high-voltage) programming (27.6–27.7)

Pulses ≥ 250 ns. VCC 4.5–5.5 V, RESET gets **+11.5 to +12.5 V** for programming.

Pin mapping (Table 27-11): RDY/BSY=PD1 (O; 0=busy, 1=ready), OE=PD2 (I, active low), WR=PD3 (I, write pulse active low), BS1=PD4 (I; 0=low byte, 1=high byte), XA0=PD5, XA1=PD6, PAGEL=PD7, BS2=PC2 (0=low byte, 1=2nd high byte), DATA = {PC[1:0], PB[5:0]} bidirectional bus, XTAL1 = clock pulse input.

Programming-enable signature (Table 27-12): Prog_enable[3]=PAGEL, Prog_enable[2]=XA1, Prog_enable[1]=XA0, Prog_enable[0]=BS1 — all four must be held at "0" while RESET voltage is applied.

XA1/XA0 action coding on XTAL1 pulse (Table 27-13): `00` = load address (BS1 selects low/high byte), `01` = load data, `10` = load command, `11` = idle.

Command byte coding (Table 27-14):

| Command byte | Action |
|---|---|
| 1000 0000 | Chip erase (flash+EEPROM+lock bits; EEPROM kept if EESAVE; fuses unchanged) |
| 0100 0000 | Write fuse bits (low: BS1=0; high: BS1=1,BS2=0; extended: BS1=0,BS2=1) |
| 0010 0000 | Write lock bits |
| 0001 0000 | Write flash |
| 0001 0001 | Write EEPROM |
| 0000 1000 | Read signature + calibration byte |
| 0000 0100 | Read fuse & lock bits (BS2/BS1: 00=fuse low, 11=fuse high, 10=ext fuse, 01=lock bits) |
| 0000 0010 | Read flash (word, low then high byte via BS1) |
| 0000 0011 | Read EEPROM |

Flash write sequence (condensed): load cmd "write flash" → load addr low → load data low → load data high → PAGEL pulse (latch) → repeat per word within page → load addr high → WR negative pulse (page programmed, wait RDY/BSY) → repeat per page → end with "no operation" command (0000 0000) to reset internal write signals. EEPROM write analogous with 4-byte pages. Efficiency tips: command loaded once for multiple accesses; skip 0xFF data; load address high byte only per 256-word/256-byte window.

**Enter HVSP mode**: set prog_enable pins all 0, RESET=0V, VCC=0V → apply VCC (must reach ≥1.8 V within 20 µs) → wait 20–60 µs → apply 11.5–12.5 V to RESET → hold prog_enable ≥10 µs → wait ≥300 µs before commands. Exit by powering down or pulling RESET to 0V.

### 4.7 Serial downloading / ISP (27.8)

- Pins (Table 27-15): **MOSI = PB3 (input), MISO = PB4 (output), SCK = PB5 (input)**; RESET pulled low selects programming mode. Data clocked in on rising SCK edge, out on falling edge. A valid clock must be present (internal osc OK — no external clock needed on XTAL1 if CKSEL selects internal RC).
- SCK timing: low and high periods each > 2 CPU clock cycles for fck < 12 MHz, > 3 CPU cycles for fck ≥ 12 MHz.
- **Programming enable sequence**: apply power with RESET and SCK low (if SCK can't be guaranteed low, pulse RESET ≥2 CPU cycles after SCK low) → wait ≥20 ms → send enable instruction **`AC 53 00 00`**; the second byte 0x53 echoes back on the third byte when in sync (all 4 bytes must still be sent); if no echo, pulse RESET and retry.
- Flash: one page at a time — load page (`40` low byte / `48` high byte, 6 LSB of address + data; low byte first), then `4C` + addr MSB/LSB to write page. Without polling RDY/BSY, wait **tWD_FLASH = 4.5 ms** before next page. EEPROM: auto-erase built in (serial mode only), byte write `C0`, page write `C2`; wait **tWD_EEPROM = 3.6 ms**; chip erase waits **tWD_ERASE = 9.0 ms**.
- Instruction set (Table 27-17, hex): programming enable `AC 53 00 00`; chip erase `AC 80 00 00`; poll RDY/BSY `F0 00 00` (byte out, LSB=1 busy); load ext address `4D 00 addr 00`; load flash page high `48 00 addrL byteH`; load flash page low `40 00 addrL byteL`; load EEPROM page `C1 00 0000 00aa data`; read flash high `28 addrM addrL` / low `20 addrM addrL`; read EEPROM `A0 0000 00aa`; read lock `58 00 00`; read signature `30 00 0000 00aa`; read fuse bits `50 00 00`; read fuse high `58 08 00`; read ext fuse `50 08 00`; read calibration `38 00 00`; write flash page `4C addrM addrL 00`; write EEPROM `C0 0000 00aa data`; write EEPROM page `C2 0000 00aa aa00`; write lock bits `AC E0 00 data`; write fuse bits `AC A0 00 data`; write fuse high `AC A8 00 data`; write ext fuse `AC A4 00 data`.
- Notes: bits programmed = 0; unused fuses/lock bits should be unprogrammed (1) for future compatibility; program-memory instructions use word addresses (random within page).

## 5. Quick reference: bench-relevant defaults

- Default clock: **internal 8 MHz RC (CKSEL=0010 programmed pattern), CKDIV8 programmed → 1 MHz**, max start-up time (SUT11).
- SPIEN default programmed → **ISP enabled by default**.
- BOOTSZ default 00 → 2048-word boot section (0x3800–0x3FFF); BOOTRST unprogrammed → app reset vector at 0x0000.
- WDTON default unprogrammed → WDT controllable by software (WDTO bit in WDTCR).
- EESAVE default unprogrammed → chip erase clears EEPROM.
- SELFPRGEN ext fuse default unprogrammed → SPM disabled by default.
- Signature: 1E 95 0F. OSCCAL calibration at signature high byte of 0x000.