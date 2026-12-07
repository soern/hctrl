# ATmega328P — CPU Core, Memories, and Register/Instruction Summaries

**Source:** Atmel/Microchip ATmega328P datasheet, doc **7810D–AVR–01/15**
(`~/tmp/Atmel-7810-Automotive-Microcontrollers-ATmega328P_Datasheet.pdf`),
chapters covered: **3** (Resources), **4** (Data Retention), **5** (About Code Examples),
**6** (AVR CPU Core, pp. 9–16), **7** (AVR Memories, pp. 17–23),
**30** (Register Summary, pp. 275–280), **31** (Instruction Set Summary, pp. 281–284).
PDF page numbers == printed page numbers.

---

## 3. Resources (p. 8)

Development tools, application notes and datasheets: http://www.atmel.com/avr

## 4. Data Retention (p. 8)

Projected data-retention failure rate much less than 1 PPM over **20 years at 85 °C** or
**100 years at 25 °C**.

## 5. About Code Examples (p. 8)

- Examples assume the part-specific header file is included; bit definitions and C interrupt
  handling are compiler dependent.
- For **extended I/O** registers (0x60–0xFF): `IN`, `OUT`, `SBIS`, `SBIC`, `CBI`, `SBI` do
  **not** work — use `LDS`/`STS` (with `SBRS`, `SBRC`, `SBR`, `CBR`) instead.

---

## 6. AVR CPU Core (pp. 9–16)

### 6.1 Overview

- Harvard architecture: separate memories/buses for program and data; **single-level
  pipelining** — one instruction pre-fetched while another executes → up to **1 MIPS/MHz**.
- Program memory: in-system reprogrammable **flash**, split into boot section and
  application section (separate lock bits). SPM (self-programming) instruction must reside
  in the boot section.
- **32 × 8-bit general purpose registers**, single-cycle access, single-cycle ALU ops.
  Six registers double as 16-bit indirect pointers **X, Y, Z** (Z can also index flash via
  LPM).
- ALU: arithmetic, logic, bit operations; register–register, register–constant, or
  constant–register; some devices add a hardware multiplier (signed/unsigned/fractional).
- Most instructions are single 16-bit word; every program memory address holds a 16- or
  32-bit instruction.
- Stack lives in **data SRAM** (grows down); SP must be initialized by the user before any
  call/interrupt. SP is R/W in I/O space.
- Five data-memory addressing modes: direct, indirect with displacement, indirect,
  indirect with pre-decrement, indirect with post-increment.
- Interrupt module: control regs in I/O space + global enable (I) in SREG; each interrupt
  has its own vector; **lower vector address = higher priority**.
- I/O space: 64 addresses (0x00–0x3F for IN/OUT) = data-space 0x20–0x5F; **extended I/O
  0x60–0xFF** in SRAM, accessible only with LD/LDS/LDD and ST/STS/STD.
- All memory spaces are linear and regular.

### 6.3 Status Register (SREG)

SREG reflects the result of the most recent arithmetic instruction; updated after all ALU
operations. **Not** automatically saved/restored on interrupt entry/exit — software must do
it. I/O address **0x3F (data 0x5F)**, all bits R/W, initial value 0x00.

| Bit | 7 | 6 | 5 | 4 | 3 | 2 | 1 | 0 |
|-----|---|---|---|---|---|---|---|---|
| Name | **I** | **T** | **H** | **S** | **V** | **N** | **Z** | **C** |
| R/W | R/W | R/W | R/W | R/W | R/W | R/W | R/W | R/W |
| Init | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |

| Bit | Flag | Meaning |
|-----|------|---------|
| 7 | I — Global Interrupt Enable | Must be set for any interrupt. Cleared by hardware on interrupt entry; set by `RETI`; app-settable via `SEI`/`CLI`. |
| 6 | T — Bit Copy Storage | Source/destination for `BST` (bit store) / `BLD` (bit load). |
| 5 | H — Half Carry Flag | Half carry in arithmetic; useful for BCD. |
| 4 | S — Sign Bit | S = N ⊕ V (always). |
| 3 | V — Two's Complement Overflow Flag | For two's complement arithmetic. |
| 2 | N — Negative Flag | Negative result of arithmetic/logic op. |
| 1 | Z — Zero Flag | Zero result. |
| 0 | C — Carry Flag | Carry in arithmetic/logic op. |

### 6.4 General Purpose Register File

32 × 8-bit registers R0–R31, mapped into data memory 0x0000–0x001F (not physically SRAM).
Supported operand schemes: 1×8-bit out + 8-bit result; 2×8-bit out + 8-bit result;
2×8-bit out + 16-bit result; 1×16-bit out + 16-bit result. Most register-file instructions
are single cycle.

| Reg | Addr | Function | Reg | Addr | Function |
|-----|------|----------|-----|------|----------|
| R0–R25 | 0x00–0x19 | General purpose | R26 | 0x1A | X low (XL) |
| | | | R27 | 0x1B | X high (XH) |
| | | | R28 | 0x1C | Y low (YL) |
| | | | R29 | 0x1D | Y high (YH) |
| | | | R30 | 0x1E | Z low (ZL) |
| | | | R31 | 0x1F | Z high (ZH) |

X/Y/Z are 16-bit indirect address pointers for the data space (fixed displacement, auto
increment, auto decrement addressing modes); Z can additionally point into flash for LPM.

### 6.5 Stack Pointer

Stack grows **from higher to lower** memory addresses; SP always points at the top of the
stack. Must be initialized in the reset routine (initial value = RAMEND = top of SRAM)
before any calls or interrupts. Implemented as two 8-bit I/O registers:

| Register | I/O addr (data addr) | Bits | Initial value |
|----------|---------------------|------|---------------|
| SPH | 0x3E (0x5E) | SP15..SP8 | RAMEND (high byte) |
| SPL | 0x3D (0x5D) | SP7..SP0 | RAMEND (low byte) |

| Instruction | SP effect | Description |
|-------------|-----------|-------------|
| PUSH | −1 | Data pushed onto stack |
| CALL / ICALL / RCALL | −2 | Return address pushed (call or interrupt) |
| POP | +1 | Data popped |
| RET / RETI | +2 | Return address popped |

### 6.6 Instruction Execution Timing

- CPU runs directly from clkCPU, **no internal clock division** → 1 MIPS/MHz.
- Parallel fetch/execute pipeline: while instruction N executes, N+1 is fetched.
- Single-cycle ALU op: register operands fetch, ALU execute, result write-back all within
  one clock cycle.

### 6.7 Reset and Interrupt Handling

- Reset and every interrupt source has its own program vector at the lowest program-memory
  addresses. **Lower vector address = higher priority**; RESET highest, then INT0.
- Each interrupt has an individual enable bit; all enabled interrupts also require the
  global I bit in SREG. Boot lock bits BLB02/BLB12 can auto-disable interrupts depending on
  PC (software security).
- Interrupt vectors can be moved to boot-flash start via `IVSEL` in MCUCR; reset vector can
  be moved via BOOTRST fuse.
- On interrupt: **I is cleared by hardware** (all interrupts disabled until software sets
  I or `RETI` executes → enables nested interrupts). `RETI` sets I.
- Two interrupt types:
  1. **Flag-based**: event sets flag; hardware clears flag when vectored. Flag can also be
     cleared by writing a logic 1. Flags set/remembered while disabled, executed by
     priority order once enabled.
  2. **Level-based**: triggered while condition present; no flag needed; if condition
     disappears before enabling, no interrupt.
- After exit from an interrupt, **one more instruction executes** before a pending interrupt
  is served.
- `CLI`: interrupts disabled **immediately**, even if simultaneous.
- `SEI`: the instruction **following SEI executes** before any pending interrupt (e.g.
  `sei; sleep` enters sleep before pending interrupts are served).
- **SREG is not auto-saved/restored** on interrupt entry/return.

#### 6.7.1 Interrupt Response Time

- Minimum **4 clock cycles** response; PC pushed on stack during that period. The vector is
  normally a jump (3 clocks).
- Interrupt during a multi-cycle instruction: instruction completes first.
- Interrupt while sleeping: +4 clock cycles (plus sleep-mode start-up time).
- Return (`RETI`): 4 clock cycles — PC popped (2 bytes), SP += 2, I set.

---

## 7. AVR Memories (pp. 17–23)

### 7.1 Overview

Two main spaces (data memory, program memory) plus separate EEPROM. All linear and regular.

### 7.2 Flash Program Memory

- **32 Kbytes** in-system reprogrammable flash, organized **16K × 16** (instructions are
  16 or 32 bits).
- Split into **boot loader section** and **application section** (dedicated lock bits).
- Endurance: ≥ **10,000** write/erase cycles.
- Program counter is **14 bits** wide → addresses 16K program memory locations (word
  addressing).
- Constant tables anywhere in program memory (LPM).

Program memory map:

```
0x0000  ┌─────────────────────┐
        │ Application Flash   │
        │ Section             │
        ├─────────────────────┤
        │ Boot Flash Section  │
0x3FFF  └─────────────────────┘
```

### 7.3 SRAM Data Memory

- **2048 bytes** internal data SRAM (0x0100–0x08FF).
- Lower 2304 data-memory locations cover: register file, I/O memory, extended I/O, SRAM.
- Access time: internal SRAM accessed in **2 clkCPU cycles** (address compute T1, valid T2).
- All 32 registers, 64 I/O regs, 160 extended I/O regs, and 2048 SRAM bytes are reachable
  through all five addressing modes.

Data memory map (Figure 7-2):

```
Data Memory
0x0000 ┌──────────────────────┐
       │ 32 Registers         │  0x0000 – 0x001F
0x0020 ├──────────────────────┤
       │ 64 I/O Registers     │  0x0020 – 0x005F
0x0060 ├──────────────────────┤
       │ 160 Ext I/O Registers│  0x0060 – 0x00FF
0x0100 ├──────────────────────┤
       │ Internal SRAM        │
       │ (2048 × 8)           │  0x0100 – 0x08FF
0x08FF └──────────────────────┘
```

### 7.4 EEPROM Data Memory

- **1 Kbyte** separate data EEPROM space; single bytes readable/writable; linear
  addressing 0–1023 via EEAR (9 bits, EEAR8 unused, write 0).
- Endurance: ≥ **100,000** write/erase cycles.
- **Read**: CPU halted 4 clock cycles before next instruction. **Write**: CPU halted 2
  clock cycles.
- Self-timing: EEPE cleared by hardware when write done; poll for 0.
- Timed write sequence: set EEMPE while writing 0 to EEPE, then set EEPE within **4 clock
  cycles**; an interrupt between the two steps makes the write fail (master write enable
  times out) → disable interrupts (CLI) around the sequence (save/restore SREG).
- Corruption prevention: keep RESET low at insufficient VCC (enable internal BOD).

#### 7.6 Register descriptions (Ch. 7 registers)

**EEARH/EEARL — EEPROM Address Register** (0x22/0x21 I/O; 0x42/0x41 data)

| Bits | Field | Notes |
|------|-------|-------|
| 15..9 | Res | Reserved, always read zero |
| 8 | EEAR8 | Unused on ATmega328P, must be written 0 |
| 7..0 | EEAR7..0 | EEPROM address (EEARH:EEARL → 0–1023); init undefined |

**EEDR — EEPROM Data Register** (0x20/0x40): bits 7..0 EEPROM data, R/W, init 0. Data
written to (or read from) address in EEAR.

**EECR — EEPROM Control Register** (0x1F/0x3F): bits 7..6 reserved (read 0);
EEPM1/EEPM0 (bits 5/4) programming mode; EERIE (3) EEPROM Ready Interrupt Enable;
EEMPE (2) EEPROM Master Write Enable; EEPE (1) EEPROM Program Enable; EERE (0) EEPROM Read
Enable.

### 7.5 I/O Memory — access rules

- All I/Os/peripherals in I/O space; transfer between register file and I/O space via
  LD/LDS/LDD and ST/STS/STD.
- **IN/OUT**: only I/O addresses **0x00–0x3F** usable (opcode limitation).
- **LD/ST as data space**: add **0x20** to I/O addresses (I/O 0x00 ↔ data 0x20).
- **SBI/CBI/SBIS/SBIC**: only registers **0x00–0x1F**; operate on the single specified
  bit → safe on registers with write-1-to-clear status flags.
- **Extended I/O 0x60–0xFF** (in SRAM): only ST/STS/STD and LD/LDS/LDD.
- Reserved bits: write 0. Reserved I/O addresses: never write.
- Three general purpose I/O registers: **GPIOR0 (0x1E), GPIOR1 (0x2A), GPIOR2 (0x2B)**.

---

## 30. Register Summary (pp. 275–280)

I/O address shown first; data-space address = I/O address + 0x20. Reserved addresses/rows
are collapsed; never write reserved I/O addresses.

| I/O addr | Name | Bit 7 | Bit 6 | Bit 5 | Bit 4 | Bit 3 | Bit 2 | Bit 1 | Bit 0 |
|----------|------|-------|-------|-------|-------|-------|-------|-------|-------|
| 0xFF–0xC7 | Reserved | – | – | – | – | – | – | – | – |
| 0xC6 | UDR0 | USART I/O data register (8-bit) | | | | | | | |
| 0xC5 | UBRR0H | USART baud rate register high | | | | | | | |
| 0xC4 | UBRR0L | USART baud rate register low | | | | | | | |
| 0xC3 | Reserved | – | – | – | – | – | – | – | – |
| 0xC2 | UCSR0C | UMSEL01 | UMSEL00 | UPM01/UDORD0 | UPM00/UCPHA0 | USBS0 | UCSZ01 | UCSZ00 | UCPOL0 |
| 0xC1 | UCSR0B | RXCIE0 | TXCIE0 | UDRIE0 | RXEN0 | TXEN0 | UCSZ02 | RXB80 | TXB80 |
| 0xC0 | UCSR0A | RXC0 | TXC0 | UDRE0 | FE0 | DOR0 | UPE0 | U2X0 | MPCM0 |
| 0xBF–0xBE | Reserved | – | – | – | – | – | – | – | – |
| 0xBD | TWAMR | TWAM6 | TWAM5 | TWAM4 | TWAM3 | TWAM2 | TWAM1 | TWAM0 | – |
| 0xBC | TWCR | TWINT | TWEA | TWSTA | TWSTO | TWWC | TWEN | – | TWIE |
| 0xBB | TWDR | 2-wire serial interface data register (8-bit) | | | | | | | |
| 0xBA | TWAR | TWA6 | TWA5 | TWA4 | TWA3 | TWA2 | TWA1 | TWA0 | TWGCE |
| 0xB9 | TWSR | TWS7 | TWS6 | TWS5 | TWS4 | TWS3 | – | TWPS1 | TWPS0 |
| 0xB8 | TWBR | 2-wire serial interface bit rate register (8-bit) | | | | | | | |
| 0xB7 | Reserved | – | – | – | – | – | – | – | – |
| 0xB6 | ASSR | – | EXCLK | AS2 | TCN2UB | OCR2AUB | OCR2BUB | TCR2AUB | TCR2BUB |
| 0xB5 | Reserved | – | – | – | – | – | – | – | – |
| 0xB4 | OCR2B | Timer/Counter2 output compare register B (8-bit) | | | | | | | |
| 0xB3 | OCR2A | Timer/Counter2 output compare register A (8-bit) | | | | | | | |
| 0xB2 | TCNT2 | Timer/Counter2 (8-bit) | | | | | | | |
| 0xB1 | TCCR2B | FOC2A | FOC2B | – | – | WGM22 | CS22 | CS21 | CS20 |
| 0xB0 | TCCR2A | COM2A1 | COM2A0 | COM2B1 | COM2B0 | – | – | WGM21 | WGM20 |
| 0xAF–0x90 | Reserved | – | – | – | – | – | – | – | – |
| 0x8F–0x8C | Reserved | – | – | – | – | – | – | – | – |
| 0x8B | OCR1BH | Timer/Counter1 output compare register B high byte | | | | | | | |
| 0x8A | OCR1BL | Timer/Counter1 output compare register B low byte | | | | | | | |
| 0x89 | OCR1AH | Timer/Counter1 output compare register A high byte | | | | | | | |
| 0x88 | OCR1AL | Timer/Counter1 output compare register A low byte | | | | | | | |
| 0x87 | ICR1H | Timer/Counter1 input capture register high byte | | | | | | | |
| 0x86 | ICR1L | Timer/Counter1 input capture register low byte | | | | | | | |
| 0x85 | TCNT1H | Timer/Counter1 counter register high byte | | | | | | | |
| 0x84 | TCNT1L | Timer/Counter1 counter register low byte | | | | | | | |
| 0x83 | Reserved | – | – | – | – | – | – | – | – |
| 0x82 | TCCR1C | FOC1A | FOC1B | – | – | – | – | – | – |
| 0x81 | TCCR1B | ICNC1 | ICES1 | – | WGM13 | WGM12 | CS12 | CS11 | CS10 |
| 0x80 | TCCR1A | COM1A1 | COM1A0 | COM1B1 | COM1B0 | – | – | WGM11 | WGM10 |
| 0x7F | DIDR1 | – | – | – | – | – | – | AIN1D | AIN0D |
| 0x7E | DIDR0 | – | – | ADC5D | ADC4D | ADC3D | ADC2D | ADC1D | ADC0D |
| 0x7D–0x77 | Reserved | – | – | – | – | – | – | – | – |
| 0x7C | ADMUX | REFS1 | REFS0 | ADLAR | – | MUX3 | MUX2 | MUX1 | MUX0 |
| 0x7B | ADCSRB | – | ACME | – | – | – | ADTS2 | ADTS1 | ADTS0 |
| 0x7A | ADCSRA | ADEN | ADSC | ADATE | ADIF | ADIE | ADPS2 | ADPS1 | ADPS0 |
| 0x79 | ADCH | ADC data register high byte | | | | | | | |
| 0x78 | ADCL | ADC data register low byte | | | | | | | |
| 0x77–0x71 | Reserved | – | – | – | – | – | – | – | – |
| 0x70 | TIMSK2 | – | – | – | – | – | OCIE2B | OCIE2A | TOIE2 |
| 0x6F | TIMSK1 | – | – | ICIE1 | – | – | OCIE1B | OCIE1A | TOIE1 |
| 0x6E | TIMSK0 | – | – | – | – | – | OCIE0B | OCIE0A | TOIE0 |
| 0x6D | PCMSK2 | PCINT23 | PCINT22 | PCINT21 | PCINT20 | PCINT19 | PCINT18 | PCINT17 | PCINT16 |
| 0x6C | PCMSK1 | – | PCINT14 | PCINT13 | PCINT12 | PCINT11 | PCINT10 | PCINT9 | PCINT8 |
| 0x6B | PCMSK0 | PCINT7 | PCINT6 | PCINT5 | PCINT4 | PCINT3 | PCINT2 | PCINT1 | PCINT0 |
| 0x6A | Reserved | – | – | – | – | – | – | – | – |
| 0x69 | EICRA | – | – | – | – | ISC11 | ISC10 | ISC01 | ISC00 |
| 0x68 | PCICR | – | – | – | – | – | PCIE2 | PCIE1 | PCIE0 |
| 0x67 | Reserved | – | – | – | – | – | – | – | – |
| 0x66 | OSCCAL | Oscillator calibration register (8-bit) | | | | | | | |
| 0x65 | Reserved | – | – | – | – | – | – | – | – |
| 0x64 | PRR | PRTWI | PRTIM2 | PRTIM0 | – | PRTIM1 | PRSPI | PRUSART0 | PRADC |
| 0x63–0x62 | Reserved | – | – | – | – | – | – | – | – |
| 0x61 | CLKPR | CLKPCE | – | – | – | CLKPS3 | CLKPS2 | CLKPS1 | CLKPS0 |
| 0x60 | WDTCSR | WDIF | WDIE | WDP3 | WDCE | WDE | WDP2 | WDP1 | WDP0 |
| 0x3F (0x5F) | SREG | I | T | H | S | V | N | Z | C |
| 0x3E (0x5E) | SPH | – | – | – | – | – | (SP10) | SP9 | SP8 |
| 0x3D (0x5D) | SPL | SP7 | SP6 | SP5 | SP4 | SP3 | SP2 | SP1 | SP0 |
| 0x3C–0x38 | Reserved | – | – | – | – | – | – | – | – |
| 0x37 (0x57) | SPMCSR | SPMIE | (RWWSB) | – | (RWWSRE) | BLBSET | PGWRT | PGERS | SELFPRGN |
| 0x36 (0x56) | Reserved | – | – | – | – | – | – | – | – |
| 0x35 (0x55) | MCUCR | – | BODS | BODSE | PUD | – | – | IVSEL | IVCE |
| 0x34 (0x54) | MCUSR | – | – | – | – | WDRF | BORF | EXTRF | PORF |
| 0x33 (0x53) | SMCR | – | – | – | – | SM2 | SM1 | SM0 | SE |
| 0x32–0x31 | Reserved | – | – | – | – | – | – | – | – |
| 0x30 (0x50) | ACSR | ACD | ACBG | ACO | ACI | ACIE | ACIC | ACIS1 | ACIS0 |
| 0x2F (0x4F) | Reserved | – | – | – | – | – | – | – | – |
| 0x2E (0x4E) | SPDR | SPI data register (8-bit) | | | | | | | |
| 0x2D (0x4D) | SPSR | SPIF | WCOL | – | – | – | – | – | SPI2X |
| 0x2C (0x4C) | SPCR | SPIE | SPE | DORD | MSTR | CPOL | CPHA | SPR1 | SPR0 |
| 0x2B (0x4B) | GPIOR2 | General purpose I/O register 2 (8-bit) | | | | | | | |
| 0x2A (0x4A) | GPIOR1 | General purpose I/O register 1 (8-bit) | | | | | | | |
| 0x29 (0x49) | Reserved | – | – | – | – | – | – | – | – |
| 0x28 (0x48) | OCR0B | Timer/Counter0 output compare register B (8-bit) | | | | | | | |
| 0x27 (0x47) | OCR0A | Timer/Counter0 output compare register A (8-bit) | | | | | | | |
| 0x26 (0x46) | TCNT0 | Timer/Counter0 (8-bit) | | | | | | | |
| 0x25 (0x45) | TCCR0B | FOC0A | FOC0B | – | – | WGM02 | CS02 | CS01 | CS00 |
| 0x24 (0x44) | TCCR0A | COM0A1 | COM0A0 | COM0B1 | COM0B0 | – | – | WGM01 | WGM00 |
| 0x23 (0x43) | GTCCR | TSM | – | – | – | – | – | PSRASY | PSRSYNC |
| 0x22 (0x42) | EEARH | EEPROM address register high byte (see 7.6.1) | | | | | | | |
| 0x21 (0x41) | EEARL | EEPROM address register low byte (see 7.6.1) | | | | | | | |
| 0x20 (0x40) | EEDR | EEPROM data register (8-bit) | | | | | | | |
| 0x1F (0x3F) | EECR | – | – | EEPM1 | EEPM0 | EERIE | EEMPE | EEPE | EERE |
| 0x1E (0x3E) | GPIOR0 | General purpose I/O register 0 (8-bit) | | | | | | | |
| 0x1D (0x3D) | EIMSK | – | – | – | – | – | – | INT1 | INT0 |
| 0x1C (0x3C) | EIFR | – | – | – | – | – | – | INTF1 | INTF0 |
| 0x1B (0x3B) | PCIFR | – | – | – | – | – | PCIF2 | PCIF1 | PCIF0 |
| 0x1A–0x18 | Reserved | – | – | – | – | – | – | – | – |
| 0x17 (0x37) | TIFR2 | – | – | – | – | – | OCF2B | OCF2A | TOV2 |
| 0x16 (0x36) | TIFR1 | – | – | ICF1 | – | – | OCF1B | OCF1A | TOV1 |
| 0x15 (0x35) | TIFR0 | – | – | – | – | – | OCF0B | OCF0A | TOV0 |
| 0x14–0x02 | Reserved | – | – | – | – | – | – | – | – |
| 0x0B (0x2B) | PORTD | PORTD7 | PORTD6 | PORTD5 | PORTD4 | PORTD3 | PORTD2 | PORTD1 | PORTD0 |
| 0x0A (0x2A) | DDRD | DDD7 | DDD6 | DDD5 | DDD4 | DDD3 | DDD2 | DDD1 | DDD0 |
| 0x09 (0x29) | PIND | PIND7 | PIND6 | PIND5 | PIND4 | PIND3 | PIND2 | PIND1 | PIND0 |
| 0x08 (0x28) | PORTC | – | PORTC6 | PORTC5 | PORTC4 | PORTC3 | PORTC2 | PORTC1 | PORTC0 |
| 0x07 (0x27) | DDRC | – | DDC6 | DDC5 | DDC4 | DDC3 | DDC2 | DDC1 | DDC0 |
| 0x06 (0x26) | PINC | – | PINC6 | PINC5 | PINC4 | PINC3 | PINC2 | PINC1 | PINC0 |
| 0x05 (0x25) | PORTB | PORTB7 | PORTB6 | PORTB5 | PORTB4 | PORTB3 | PORTB2 | PORTB1 | PORTB0 |
| 0x04 (0x24) | DDRB | DDB7 | DDB6 | DDB5 | DDB4 | DDB3 | DDB2 | DDB1 | DDB0 |
| 0x03 (0x23) | PINB | PINB7 | PINB6 | PINB5 | PINB4 | PINB3 | PINB2 | PINB1 | PINB0 |
| 0x02–0x00 | Reserved | – | – | – | – | – | – | – | – |

Register-summary notes (from datasheet):

1. Reserved bits should be written to zero if accessed; reserved I/O addresses never
   written.
2. Registers 0x00–0x1F are directly bit-accessible (SBI/CBI/SBIS/SBIC).
3. Some status flags are cleared by writing a logical one; SBI/CBI only touch the specified
   bit → safe with such flags; SBI/CBI work on 0x00–0x1F only.
4. IN/OUT use I/O addresses 0x00–0x3F; LD/ST as data space add 0x20; extended I/O
   0x60–0xFF only via LD/LDS/LDD and ST/STS/STD.

---

## 31. Instruction Set Summary (pp. 281–284)

Clock counts as given in datasheet (1 = single cycle).

### Arithmetic and Logic Instructions

| Mnemonic | Operands | Description | Operation | Flags | #Clocks |
|----------|----------|-------------|-----------|-------|---------|
| ADD | Rd, Rr | Add two registers | Rd ← Rd + Rr | Z,C,N,V,H | 1 |
| ADC | Rd, Rr | Add with carry two registers | Rd ← Rd + Rr + C | Z,C,N,V,H | 1 |
| ADIW | Rdl, K | Add immediate to word | Rdh:Rdl ← Rdh:Rdl + K | Z,C,N,V,S | 2 |
| SUB | Rd, Rr | Subtract two registers | Rd ← Rd – Rr | Z,C,N,V,H | 1 |
| SUBI | Rd, K | Subtract constant from register | Rd ← Rd – K | Z,C,N,V,H | 1 |
| SBC | Rd, Rr | Subtract with carry two registers | Rd ← Rd – Rr – C | Z,C,N,V,H | 1 |
| SBCI | Rd, K | Subtract with carry constant from reg. | Rd ← Rd – K – C | Z,C,N,V,H | 1 |
| SBIW | Rdl, K | Subtract immediate from word | Rdh:Rdl ← Rdh:Rdl – K | Z,C,N,V,S | 2 |
| AND | Rd, Rr | Logical AND registers | Rd ← Rd ∧ Rr | Z,N,V | 1 |
| ANDI | Rd, K | Logical AND register and constant | Rd ← Rd ∧ K | Z,N,V | 1 |
| OR | Rd, Rr | Logical OR registers | Rd ← Rd ∨ Rr | Z,N,V | 1 |
| ORI | Rd, K | Logical OR register and constant | Rd ← Rd ∨ K | Z,N,V | 1 |
| EOR | Rd, Rr | Exclusive OR registers | Rd ← Rd ⊕ Rr | Z,N,V | 1 |
| COM | Rd | One's complement | Rd ← 0xFF – Rd | Z,C,N,V | 1 |
| NEG | Rd | Two's complement | Rd ← 0x00 – Rd | Z,C,N,V,H | 1 |
| SBR | Rd, K | Set bit(s) in register | Rd ← Rd ∨ K | Z,N,V | 1 |
| CBR | Rd, K | Clear bit(s) in register | Rd ← Rd ∧ (0xFF – K) | Z,N,V | 1 |
| INC | Rd | Increment | Rd ← Rd + 1 | Z,N,V | 1 |
| DEC | Rd | Decrement | Rd ← Rd – 1 | Z,N,V | 1 |
| TST | Rd | Test for zero or minus | Rd ← Rd ∧ Rd | Z,N,V | 1 |
| CLR | Rd | Clear register | Rd ← Rd ⊕ Rd | Z,N,V | 1 |
| SER | Rd | Set register | Rd ← 0xFF | None | 1 |
| MUL | Rd, Rr | Multiply unsigned | R1:R0 ← Rd × Rr | Z,C | 2 |
| MULS | Rd, Rr | Multiply signed | R1:R0 ← Rd × Rr | Z,C | 2 |
| MULSU | Rd, Rr | Multiply signed with unsigned | R1:R0 ← Rd × Rr | Z,C | 2 |
| FMUL | Rd, Rr | Fractional multiply unsigned | R1:R0 ← (Rd × Rr) << 1 | Z,C | 2 |
| FMULS | Rd, Rr | Fractional multiply signed | R1:R0 ← (Rd × Rr) << 1 | Z,C | 2 |
| FMULSU | Rd, Rr | Fractional multiply signed with unsigned | R1:R0 ← (Rd × Rr) << 1 | Z,C | 2 |

### Branch Instructions

| Mnemonic | Operands | Description | Condition | Flags | #Clocks |
|----------|----------|-------------|-----------|-------|---------|
| RJMP | k | Relative jump | PC ← PC + k + 1 | None | 2 |
| IJMP | — | Indirect jump to (Z) | PC ← Z | None | 2 |
| JMP | k | Direct jump | PC ← k | None | 3 |
| RCALL | k | Relative subroutine call | PC ← PC + k + 1 | None | 3 |
| ICALL | — | Indirect call to (Z) | PC ← Z | None | 3 |
| CALL | k | Direct subroutine call | PC ← k | None | 4 |
| RET | — | Subroutine return | PC ← STACK | None | 4 |
| RETI | — | Interrupt return | PC ← STACK | I | 4 |
| CPSE | Rd, Rr | Compare, skip if equal | if (Rd = Rr) skip | None | 1/2/3 |
| CP | Rd, Rr | Compare | Rd – Rr | Z,N,V,C,H | 1 |
| CPC | Rd, Rr | Compare with carry | Rd – Rr – C | Z,N,V,C,H | 1 |
| CPI | Rd, K | Compare register with immediate | Rd – K | Z,N,V,C,H | 1 |
| SBRC | Rr, b | Skip if bit in register cleared | if (Rr(b) = 0) skip | None | 1/2/3 |
| SBRS | Rr, b | Skip if bit in register is set | if (Rr(b) = 1) skip | None | 1/2/3 |
| SBIC | P, b | Skip if bit in I/O register cleared | if (P(b) = 0) skip | None | 1/2/3 |
| SBIS | P, b | Skip if bit in I/O register is set | if (P(b) = 1) skip | None | 1/2/3 |

Conditional branches (all: 1 clock if not taken, 2 if taken; condition per mnemonic):

| Mnemonic | Branch if | Mnemonic | Branch if |
|----------|-----------|----------|-----------|
| BRBS s, k | SREG(s) = 1 | BRBC s, k | SREG(s) = 0 |
| BREQ k | Z = 1 | BRNE k | Z = 0 |
| BRCS k | C = 1 | BRCC k | C = 0 |
| BRSH k | C = 0 | BRLO k | C = 1 |
| BRMI k | N = 1 | BRPL k | N = 0 |
| BRGE k | N ⊕ V = 0 (signed ≥) | BRLT k | N ⊕ V = 1 (signed <) |
| BRHS k | H = 1 | BRHC k | H = 0 |
| BRTS k | T = 1 | BRTC k | T = 0 |
| BRVS k | V = 1 | BRVC k | V = 0 |
| BRIE k | I = 1 | BRID k | I = 0 |

### Bit and Bit-Test Instructions

| Mnemonic | Operands | Description | Operation | Flags | #Clocks |
|----------|----------|-------------|-----------|-------|---------|
| SBI | P, b | Set bit in I/O register | I/O(P,b) ← 1 | None | 2 |
| CBI | P, b | Clear bit in I/O register | I/O(P,b) ← 0 | None | 2 |
| LSL | Rd | Logical shift left | Rd(n+1) ← Rd(n), Rd(0) ← 0 | Z,C,N,V | 1 |
| LSR | Rd | Logical shift right | Rd(n) ← Rd(n+1), Rd(7) ← 0 | Z,C,N,V | 1 |
| ROL | Rd | Rotate left through carry | Rd(0) ← C, Rd(n+1) ← Rd(n), C ← Rd(7) | Z,C,N,V | 1 |
| ROR | Rd | Rotate right through carry | Rd(7) ← C, Rd(n) ← Rd(n+1), C ← Rd(0) | Z,C,N,V | 1 |
| ASR | Rd | Arithmetic shift right | Rd(n) ← Rd(n+1), n = 0..6 | Z,C,N,V | 1 |
| SWAP | Rd | Swap nibbles | Rd(3..0) ↔ Rd(7..4) | None | 1 |
| BSET | s | Flag set | SREG(s) ← 1 | SREG(s) | 1 |
| BCLR | s | Flag clear | SREG(s) ← 0 | SREG(s) | 1 |
| BST | Rr, b | Bit store from register to T | T ← Rr(b) | T | 1 |
| BLD | Rd, b | Bit load from T to register | Rd(b) ← T | None | 1 |
| SEC / CLC | — | Set / clear carry | C ← 1 / 0 | C | 1 |
| SEN / CLN | — | Set / clear negative flag | N ← 1 / 0 | N | 1 |
| SEZ / CLZ | — | Set / clear zero flag | Z ← 1 / 0 | Z | 1 |
| SEI / CLI | — | Global interrupt enable / disable | I ← 1 / 0 | I | 1 |
| SES / CLS | — | Set / clear signed test flag | S ← 1 / 0 | S | 1 |
| SEV / CLV | — | Set / clear two's complement overflow | V ← 1 / 0 | V | 1 |
| SET / CLT | — | Set / clear T in SREG | T ← 1 / 0 | T | 1 |
| SEH / CLH | — | Set / clear half carry flag | H ← 1 / 0 | H | 1 |

### Data Transfer Instructions

| Mnemonic | Operands | Description | Operation | Flags | #Clocks |
|----------|----------|-------------|-----------|-------|---------|
| MOV | Rd, Rr | Move between registers | Rd ← Rr | None | 1 |
| MOVW | Rd, Rr | Copy register word | Rd+1:Rd ← Rr+1:Rr | None | 1 |
| LDI | Rd, K | Load immediate | Rd ← K | None | 1 |
| LD | Rd, X / X+ / –X | Load indirect (post-inc/pre-dec variants) | Rd ← (X), X ±1 | None | 2 |
| LD | Rd, Y / Y+ / –Y | Load indirect (post-inc/pre-dec variants) | Rd ← (Y), Y ±1 | None | 2 |
| LDD | Rd, Y+q | Load indirect with displacement | Rd ← (Y + q) | None | 2 |
| LD | Rd, Z / Z+ / –Z | Load indirect (post-inc/pre-dec variants) | Rd ← (Z), Z ±1 | None | 2 |
| LDD | Rd, Z+q | Load indirect with displacement | Rd ← (Z + q) | None | 2 |
| LDS | Rd, k | Load direct from SRAM (extended I/O) | Rd ← (k) | None | 2 |
| ST | X, Rr / X+, Rr / –X, Rr | Store indirect (post-inc/pre-dec variants) | (X) ← Rr, X ±1 | None | 2 |
| ST | Y, Rr / Y+, Rr / –Y, Rr | Store indirect (post-inc/pre-dec variants) | (Y) ← Rr, Y ±1 | None | 2 |
| STD | Y+q, Rr | Store indirect with displacement | (Y + q) ← Rr | None | 2 |
| ST | Z, Rr / Z+, Rr / –Z, Rr | Store indirect (post-inc/pre-dec variants) | (Z) ← Rr, Z ±1 | None | 2 |
| STD | Z+q, Rr | Store indirect with displacement | (Z + q) ← Rr | None | 2 |
| STS | k, Rr | Store direct to SRAM (extended I/O) | (k) ← Rr | None | 2 |
| LPM | — | Load program memory | R0 ← (Z) | None | 3 |
| LPM | Rd, Z | Load program memory | Rd ← (Z) | None | 3 |
| LPM | Rd, Z+ | Load program memory and post-inc | Rd ← (Z), Z ← Z+1 | None | 3 |
| SPM | — | Store program memory (boot section only) | (Z) ← R1:R0 | None | – |
| IN | Rd, P | In port (I/O 0x00–0x3F) | Rd ← P | None | 1 |
| OUT | P, Rr | Out port (I/O 0x00–0x3F) | P ← Rr | None | 1 |
| PUSH | Rr | Push register on stack | STACK ← Rr | None | 2 |
| POP | Rd | Pop register from stack | Rd ← STACK | None | 2 |

### MCU Control Instructions

| Mnemonic | Description | #Clocks |
|----------|-------------|---------|
| NOP | No operation | 1 |
| SLEEP | Sleep (see specific description for sleep function) | 1 |
| WDR | Watchdog reset (see specific description for WDR/timer) | 1 |