# ATmega328P — SPI and USART in SPI Master Mode (MSPIM)

> **Source PDF:** `~/tmp/Atmel-7810-Automotive-Microcontrollers-ATmega328P_Datasheet.pdf` (Atmel/Microchip ATmega328P datasheet, doc id 7810D–AVR–01/15)

Source: Atmel ATmega328P datasheet, doc 7810D–AVR–01/15 — Chapter 18 "SPI – Serial Peripheral Interface" (pp. 135–142) and Chapter 20 "USART in SPI Mode" (pp. 166–172). Pin mapping from Table 13-3 (p. 65).

## 1. SPI — Serial Peripheral Interface

### 1.1 Features

- Master or slave operation
- LSB first or MSB first data transfer (DORD)
- Seven programmable bit rates (plus double speed)
- End of transmission interrupt flag
- Write collision flag protection (WCOL)
- Wake-up from idle mode
- Double speed (CK/2) master SPI mode (SPI2X)
- Full-duplex, three-wire synchronous data transfer

The SPI enables high-speed synchronous data transfer between the ATmega328P and peripherals or between several AVRs. The USART can also be used in master SPI mode (Ch 20, §2 below). The PRSPI bit (power reduction, §9.10) must be written to zero to enable the SPI module.

### 1.2 Pin mapping (Table 13-3, Port B alternate functions)

| SPI pin | Port pin | Alternate function note |
|---|---|---|
| MOSI | PB3 | Master out / slave in (also OC2A, PCINT3) |
| MISO | PB4 | Master in / slave out (also PCINT4) |
| SCK | PB5 | SPI clock (also PCINT5) |
| SS | PB2 | Slave select input (also OC1B, PCINT2) |

When SPI is enabled, DDRX/DXXX direction of MOSI, MISO, SCK, SS is overridden (Table 18-1):

| Pin | Direction, master SPI | Direction, slave SPI |
|---|---|---|
| MOSI | User defined | Input |
| MISO | Input | User defined |
| SCK | User defined | Input |
| SS | User defined | Input |

### 1.3 Overview / master–slave operation

- Master and slave each have an 8-bit shift register plus a master clock generator. The master initiates a cycle by pulling SS low on the desired slave, then generates clock pulses on SCK. Data shifts master→slave on MOSI and slave→master on MISO.
- **Master mode**: no automatic control of SS (user software must handle it). Writing a byte to SPDR starts the clock generator; after 8 bits the clock stops, SPIF is set, and an interrupt is requested if SPIE=1. The master may write the next byte to SPDR, or end the packet by pulling SS high. The last received byte is kept in a buffer register.
- **Slave mode**: with SS high the SPI sleeps and MISO is tri-stated; SPDR may be written but data is not shifted out until SS goes low. After one byte is shifted, SPIF is set (interrupt if SPIE=1). The slave may load new data into SPDR before reading the received byte; last received byte is kept in buffer.
- System is **single buffered in transmit**, **double buffered in receive**: bytes to transmit cannot be written before the shift cycle completes; a received character must be read from SPDR before the next byte is fully shifted in, or it is lost.
- **Slave clock sampling**: minimum SCK low period > 2 CPU clock cycles, minimum high period > 2 CPU clock cycles.
- As master (SPI2X=1), minimum SCK period is 2 CPU clock periods. As slave, SPI is only guaranteed to work at fosc/4 or lower.
- The SPI interface is also used for serial program memory / EEPROM downloading (§27.8).

### 1.4 SS pin functionality

**Slave mode**: SS is always an input.
- SS low → SPI activated; MISO becomes output (if configured); all other pins inputs.
- SS high → all pins inputs, SPI passive (no incoming data received).
- SS going high **resets the SPI logic**: send/receive logic is reset and any partially received data in the shift register is dropped. SS provides packet/byte synchronization keeping the slave bit counter in sync with the master clock.

**Master mode** (MSTR=1): user sets SS pin direction.
- SS as **output**: general output pin, does not affect the SPI system (typically drives the slave's SS).
- SS as **input**: must be held high to guarantee master operation. If SS is driven low externally while MSTR=1, the SPI interprets it as another master selecting this device and does:
  1. **MSTR is cleared** — SPI becomes a slave; MOSI and SCK become inputs.
  2. **SPIF is set** — interrupt executes if SPIE=1 and I-bit in SREG is set.
- With interrupt-driven master transmission, the ISR must check MSTR is still set; if cleared by a slave select, user software must set MSTR again to re-enable master mode.

### 1.5 Data modes (CPOL/CPHA)

Four modes; data bits are shifted out and latched in on **opposite edges** of SCK. CPOL=0 → SCK low when idle; CPOL=1 → SCK high when idle. CPHA=0 → sample on leading edge; CPHA=1 → setup on leading edge.

| SPI Mode | Conditions | Leading edge | Trailing edge |
|---|---|---|---|
| 0 | CPOL=0, CPHA=0 | Sample (rising) | Setup (falling) |
| 1 | CPOL=0, CPHA=1 | Setup (rising) | Sample (falling) |
| 2 | CPOL=1, CPHA=0 | Sample (falling) | Setup (rising) |
| 3 | CPOL=1, CPHA=1 | Setup (falling) | Sample (rising) |

Timing (text description of Figs 18-3/18-4): SS goes low, bit order set by DORD (MSB first → bit 7 first, or LSB first → bit 0 first); SCK idles at CPOL level; each data bit changes on one edge and is sampled by the receiver on the opposite edge; SS high ends the transfer. With CPHA=0 the first edge samples and the last edge (before SS rises) sets up; with CPHA=1 the first edge sets up and subsequent edges sample.

### 1.6 SPI clock rate (SPR1/SPR0, SPI2X) — Table 18-5

| SPI2X | SPR1 | SPR0 | SCK frequency |
|---|---|---|---|
| 0 | 0 | 0 | fosc/4 |
| 0 | 0 | 1 | fosc/16 |
| 0 | 1 | 0 | fosc/64 |
| 0 | 1 | 1 | fosc/128 |
| 1 | 0 | 0 | fosc/2 |
| 1 | 0 | 1 | fosc/8 |
| 1 | 1 | 0 | fosc/32 |
| 1 | 1 | 1 | fosc/64 |

Maximum master clock: fosc/2 (SPI2X=1, SPR1:0=00) — minimum SCK period 2 CPU clocks. At fosc=16 MHz that is 8 MHz max (and still ≤ fosc/2). Slave mode guaranteed only to fosc/4 or lower.

### 1.7 Interrupts

- Single interrupt source: **SPI STC (transfer complete)** — vector `SPI_STC_vect`. Flag **SPIF** in SPSR set when a byte transfer completes (also when SS-input is pulled low in master mode, see §1.4). Interrupt generated if SPCR.SPIE=1 and SREG I-bit set.

### 1.8 Registers

#### SPCR — SPI Control Register (I/O 0x2C, mem 0x4C), initial value 0x00, all bits R/W

| Bit | 7 | 6 | 5 | 4 | 3 | 2 | 1 | 0 |
|---|---|---|---|---|---|---|---|---|
| Name | SPIE | SPE | DORD | MSTR | CPOL | CPHA | SPR1 | SPR0 |
| Init | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |

- **SPIE**: SPI interrupt enable — interrupt executes if SPIF set and global interrupts enabled.
- **SPE**: SPI enable; must be set for any SPI operation.
- **DORD**: 1 = LSB first; 0 = MSB first.
- **MSTR**: 1 = master, 0 = slave. If SS is input and driven low while MSTR=1, MSTR is cleared and SPIF set; user must set MSTR to re-enable master.
- **CPOL**: 1 = SCK high idle; 0 = SCK low idle. (0: leading rising/trailing falling; 1: leading falling/trailing rising.)
- **CPHA**: 0 = sample on leading edge; 1 = setup on leading edge.
- **SPR1:0**: master clock rate select (no effect on slave); see Table in §1.6.

#### SPSR — SPI Status Register (I/O 0x2D, mem 0x4D), initial value 0x00

| Bit | 7 | 6 | 5..1 | 0 |
|---|---|---|---|---|
| Name | SPIF | WCOL | Res | SPI2X |
| R/W | R | R | R | R/W |
| Init | 0 | 0 | 0 | 0 |

- **SPIF** (bit 7): transfer complete flag. Also set if SS (input) is driven low in master mode. Cleared by hardware when executing the interrupt vector, or by reading SPSR with SPIF set, then accessing SPDR.
- **WCOL** (bit 6): write collision — set if SPDR is written during a transfer. Cleared by reading SPSR with WCOL set, then accessing SPDR.
- **Bits 5..1**: reserved, read as zero.
- **SPI2X** (bit 0): double SPI speed in master mode (min SCK period = 2 CPU clocks). No effect in slave mode.

#### SPDR — SPI Data Register (I/O 0x2E, mem 0x4E), initial value undefined (X)

| Bit | 7..0 |
|---|---|
| Name | MSB..LSB |
| R/W | R/W |
| Init | X |

Writing SPDR initiates data transmission; reading SPDR reads the shift-register receive buffer.

## 2. USART in SPI Master Mode (MSPIM)

### 2.1 Features / overview

- Full duplex, three-wire synchronous data transfer; **master operation only**
- Supports all four SPI modes (0–3)
- LSB first or MSB first (UDORDn)
- Queued operation (double buffered) — unlike plain SPI
- High resolution baud rate generator
- High speed operation: fXCKmax = fCK/2
- Flexible interrupt generation

Setting both **UMSELn1:0 = 1:1** enables MSPIM. The SPI master control logic then takes direct control of the USART resources (shift registers/buffers, baud rate generator). The parity generator/checker, data/clock recovery, and RX/TX control logic are disabled and replaced by common SPI transfer control logic. Pin control and interrupt generation logic are identical to normal USART. I/O register locations are the same; some control-register functionality changes. PRUSART0 (§9.10) must be zero. The USART can only operate as SPI **master** — there is no SS pin support.

### 2.2 Clock generation

- Only internal clock generation (master) is supported. **DDR_XCKn must be set to 1 (output)**, preferably before enabling the USART (TXENn/RXENn).
- Baud rate equation is the same as synchronous master mode:
  `BAUD = fOSC / (2·(UBRRn + 1))` → `UBRRn = fOSC/(2·BAUD) − 1` (UBRRn 0–4095).
- XCKn is the SPI clock (SCK equivalent).

### 2.3 Data modes and timing (UCPOLn / UCPHAn)

Four combinations, identical semantics to SPI CPOL/CPHA. Changing UCPOLn/UCPHAn corrupts ongoing communication on both receiver and transmitter.

| SPI Mode | UCPOLn | UCPHAn | Leading edge | Trailing edge |
|---|---|---|---|---|
| 0 | 0 | 0 | Sample (rising) | Setup (falling) |
| 1 | 0 | 1 | Setup (rising) | Sample (falling) |
| 2 | 1 | 0 | Sample (falling) | Setup (rising) |
| 3 | 1 | 1 | Setup (falling) | Sample (rising) |

Timing: data is shifted out on XCKn (TXD) and latched in on the opposite edge (RXD); SS/CS is not part of MSPIM framing — a new frame may follow directly or the line idles high.

### 2.4 Frame formats

- One frame = 8 data bits. Two valid formats: 8-bit MSB first or 8-bit LSB first, selected by **UDORDn** in UCSRnC (RX and TX use the same setting). Changing UDORDn corrupts ongoing communication.
- 16-bit transfer: write two bytes to UDRn; the transmit complete interrupt then signals the 16-bit value has been shifted out.

### 2.5 Initialization notes

1. Set baud rate register to 0 (or just after reset — UBRRn resets to 0).
2. Set DDR_XCKn = 1 (master mode).
3. Set frame format: UMSELn1:0=1:1, UCPHAn/UCPOLn (UDORDn optional in same write).
4. Enable transmitter and receiver: TXENn=1, RXENn=1 (RXENn optional; TXENn required — only TXENn=1/RXENn=0 is meaningless since the transmitter controls the clock).
5. **Write the desired baud rate to UBRRn AFTER enabling the transmitter, before the first transmission** (UBRRn must be 0 when TXENn is set to guarantee immediate XCKn output initialization).
- Before re-initializing (baud rate/data mode/frame format), wait for no ongoing transmission: check TXCn (clear it before each transmission if used) and RXCn (no unread data). For interrupt-driven init, keep global interrupts disabled until initialization completes.

### 2.6 Data transfer

- Requires TXENn=1: TxDn becomes SPI output (MOSI). RXENn optional: RxDn becomes SPI input (MISO). XCKn is the clock.
- Transfer initiated by **writing to UDRn** (both send and receive — transmitter controls the clock). Data moves from transmit buffer to shift register when ready.
- **UDRn must be read once for every byte transmitted** to keep the receive buffer in sync. On overflow the *last* received character is lost (buffer ordering identical to normal USART: e.g. 4 bytes transferred with no reads → byte 3 lost, not byte 1).
- Polling pattern: wait UDREn → write UDRn → wait RXCn → read UDRn.

### 2.7 Flags and interrupts

- RXCn, TXCn, UDREn flags and their interrupts (RXCIEn, TXCIEn, UDRIE in UCSRnB) are identical in function to normal USART operation. Vectors: RXC, UDRE, TX (USARTn RX complete / Data register empty / Transmit complete).
- Receiver error status flags **FE, DOR, PE are not in use and always read as zero** in MSPIM.
- Disabling transmitter or receiver behaves identically to normal USART (TX disable takes effect after ongoing/pending transmissions complete).

### 2.8 MSPIM vs plain SPI

Fully compatible in: master mode timing diagram; UCPOLn ≡ CPOL; UCPHAn ≡ CPHA; UDORDn ≡ DORD.

Differences:

| Feature | SPI | USART MSPIM |
|---|---|---|
| Role | master or slave | master only |
| SS pin | supported | **not supported** |
| Transmit buffering | no buffer (single) | (double) buffered transmitter |
| Receive buffering | double buffered | additional buffer level (deeper queue) |
| WCOL write-collision flag | present | **not included** |
| SPI2X double speed | present | **not included**; same effect via UBRRn setting |
| Interrupt timing | SPIF-based | not compatible with SPI interrupts |
| Pin control | master/slave DDR overrides | differs (master only) |

Pin comparison (Table 20-3):

| USART_MSPIM | SPI | Comment |
|---|---|---|
| TxDn | MOSI | master out only |
| RxDn | MISO | master in only |
| XCKn | SCK | functionally identical |
| — | SS | not supported by USART in MSPIM |

For the ATmega328P: TxDn=PD3, RxDn=PD2, XCKn=PD4 (USART0, Table 13-x port mappings).

### 2.9 Registers (MSPIM)

#### UDRn — USART I/O Data Register

Function/bit description identical to normal USART (8-bit data, bits 7:0).

#### UCSRnA — USART Control and Status Register n A

| Bit | 7 | 6 | 5 | 4..0 |
|---|---|---|---|---|
| Name | RXCn | TXCn | UDREn | Reserved |
| R/W | R | R/W | R | R |
| Init | 0 | 0 | 0 | 0, 0, 1, 1, 0 |

(Initial values as printed in the datasheet bit layout; bits 4:0 are reserved in MSPIM and must be written zero.)

- **RXCn**: set when unread data in receive buffer; cleared when buffer empty. Receiver disabled → buffer flushed, RXCn=0. Generates RX complete interrupt (via RXCIEn).
- **TXCn**: set when entire frame shifted out and no new data in transmit buffer. Auto-cleared by TX complete interrupt, or write a one to clear.
- **UDREn**: transmit buffer ready for new data; set after reset.
- **Bits 4:0**: reserved in MSPIM, must be written zero.

#### UCSRnB — USART Control and Status Register n B

| Bit | 7 | 6 | 5 | 4 | 3 | 2..0 |
|---|---|---|---|---|---|---|
| Name | RXCIEn | TXCIEn | UDRIE | RXENn | TXENn | Reserved |
| R/W | R/W | R/W | R/W | R/W | R/W | R |
| Init | 0 | 0 | 0 | 0 | 0 | 1,1,0 |

- **RXCIEn / TXCIEn / UDRIE**: interrupt enables for RXCn / TXCn / UDREn (also require global I-bit).
- **RXENn**: enable receiver; overrides RxDn pin. Disabling flushes receive buffer. RXENn=1/TXENn=0 alone is meaningless in MSPIM.
- **TXENn**: enable transmitter; overrides TxDn pin. Disable takes effect after ongoing/pending transfers complete.
- **Bits 2:0**: reserved in MSPIM, write zeros.

#### UCSRnC — USART Control and Status Register n C

| Bit | 7 | 6 | 5..3 | 2 | 1 | 0 |
|---|---|---|---|---|---|---|
| Name | UMSELn1 | UMSELn0 | Reserved | UDORDn | UCPHAn | UCPOLn |
| R/W | R/W | R/W | R | R/W | R/W | R/W |
| Init | 0 | 0 | 0 | 1 | 1 | 0 |

- **UMSELn1:0** (mode select): 00 = asynchronous USART, 01 = synchronous USART, 10 = reserved, **11 = Master SPI (MSPIM)**. UDORDn/UCPHAn/UCPOLn may be set in the same write that enables MSPIM.
- **Bits 5:3**: reserved in MSPIM, write zeros.
- **UDORDn**: 1 = LSB first, 0 = MSB first (≡ SPI DORD).
- **UCPHAn**: clock phase — leading (first) vs trailing (last) edge sampling (≡ SPI CPHA).
- **UCPOLn**: XCKn clock polarity (≡ SPI CPOL).

#### UBRRnL / UBRRnH — Baud Rate Registers

Identical function/bit description to normal USART (§19.10.5). Used to set the MSPIM clock rate; 12-bit UBRRn (0–4095).

### 2.10 U2X / MPCM notes

- **U2Xn (double speed) is not an MSPIM feature**: the USART double-speed bit (U2Xn in UCSRnA normal mode) does not apply — the equivalent speed effect is obtained by writing UBRRn accordingly. In MSPIM the highest clock is fCK/2 (UBRRn=0 with TXENn set).
- **MPCMn (multi-processor communication mode) is not applicable in MSPIM**; UCSRnB bits 2:0 are reserved in MSPIM and must be written zero. The receiver error flags (FE/DOR/PE) are unused.