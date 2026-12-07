# ATmega328P — USART0 (Condensed)

> **Source PDF:** `~/tmp/Atmel-7810-Automotive-Microcontrollers-ATmega328P_Datasheet.pdf` (Atmel/Microchip ATmega328P datasheet, doc id 7810D–AVR–01/15)

Source: Atmel ATmega328P datasheet 7810D–AVR–01/15, Chapter 19 "USART0" (pp. 143–165).
`n` suffix in datasheet = `0` for USART0 (UCSR0A/B/C, UBRR0H/L, UDR0).

## Features

- Full duplex (separate TX and RX buffers)
- Asynchronous or synchronous operation; master or slave clocked synchronous
- High-resolution baud rate generator (12-bit UBRRn)
- 5/6/7/8/9 data bits, 1 or 2 stop bits, odd/even parity (hardware gen + check)
- Data overrun, framing error, and noise detection (false start bit + digital low-pass)
- Three interrupts: TX complete, TX data register empty, RX complete
- Multi-processor communication mode
- Double speed asynchronous mode (U2Xn)
- USART0 can also work as master SPI (MSPIM, UMSELn1:0 = 11) — see Ch. 20. Power-reduction bit PRUSART0 (MCUCR) must be 0.

## Pins

| Pin | Function |
|---|---|
| PD1 (TXD0) | Transmitter serial output |
| PD0 (RXD0) | Receiver serial input |
| PD4 (XCK0) | Transfer clock — **synchronous mode only** (input on slave, output on master) |

Enabling TXEN0/RXEN0 (UCSR0B) overrides normal port function of these pins.

## Clock generation & baud rate

Modes selected by UMSEL01:0 (UCSR0C) + U2X0 (UCSR0A) + DDR_XCK0:

| UMSEL01:0 | U2X0 | Mode | Baud equation |
|---|---|---|---|
| 00 | 0 | Async normal | BAUD = fosc / (16·(UBRRn+1)) |
| 00 | 1 | Async double speed | BAUD = fosc / (8·(UBRRn+1)) |
| 01 | – | Sync master | BAUD = fosc / (8·(UBRRn+1)) |
| 11 | – | Master SPI (MSPIM) | see Ch. 20 (out of scope here) |

**UBRRn = fosc / (divisor·BAUD) − 1**, divisor = 16 (async normal) or 8 (async 2x / sync master). UBRRn is 12-bit (0–4095), split across UBRR0H (bits 11:8) and UBRR0L (bits 7:0).

- **U2X0** halves the baud divider (16→8), doubling async rate. Transmitter: no downside. Receiver: samples drop from 16 to 8 per bit → needs a more accurate baud rate / clock. Write U2X0 = 0 for synchronous mode.
- **External clock (XCK0)**: used by synchronous *slave* mode. XCK is synchronized + edge-detected (2 CPU-clock delay); max XCK frequency is fosc/4. Synchronous slave baud equations don't apply — rate is set by the master's XCK.
- **UCPOL0** (sync only): 0 = data output changed on rising XCK edge, sampled on falling edge; 1 = reversed. Write 0 for async.
- Writing UBRR0L triggers an immediate baud prescaler update; changing baud while TX/RX active corrupts ongoing transfers.

### Baud rate error guidance

Error % = (closest-match baud / desired baud − 1)·100. Keep error < 0.5% (bold values in datasheet Table 19-9). Recommended **max receiver baud error** (both ends split the total):

| Frame size (data+parity bits) | Normal speed (U2X0=0) | Double speed (U2X0=1) |
|---|---|---|
| 5 | ±3.0% | ±2.5% |
| 6 | ±2.5% | ±2.0% |
| 7 | ±2.0% | ±1.5% |
| 8 | ±2.0% | ±1.5% |
| 9 | ±1.5% | ±1.5% |
| 10 | ±1.5% | ±1.0% |

Error sources: crystal/resonator tolerance (resonators can drift >2%) and integer UBRR rounding.

### Common baud settings (condensed from Tables 19-9…19-12)

U2Xn = 0 (normal async). Datasheet tables cover 1/1.8432/2/3.6864/4/7.3728/8/11.0592/14.7456/16 MHz; 20 MHz is **not** in the datasheet (compute with the formula).

| Baud | 1 MHz | 3.6864 MHz | 7.3728 MHz | 11.0592 MHz | 14.7456 MHz | 16 MHz |
|---|---|---|---|---|---|---|
| 2400 | 25 (0.2%) | 95 (0.0%) | 191 (0.0%) | 287 (0.0%) | 383 (0.0%) | 416 (−0.1%) |
| 4800 | 12 (0.2%) | 47 (0.0%) | 95 (0.0%) | 143 (0.0%) | 191 (0.0%) | 207 (0.2%) |
| 9600 | 6 (−7.0%) | 23 (0.0%) | 47 (0.0%) | 71 (0.0%) | 95 (0.0%) | 103 (0.2%) |
| 14.4k | 3 (8.5%) | 15 (0.0%) | 31 (0.0%) | 47 (0.0%) | 63 (0.0%) | 68 (0.6%) |
| 19.2k | 2 (8.5%) | 11 (0.0%) | 23 (0.0%) | 35 (0.0%) | 47 (0.0%) | 51 (0.2%) |
| 38.4k | 1 (−18.6%) | 5 (0.0%) | 11 (0.0%) | 17 (0.0%) | 23 (0.0%) | 25 (0.2%) |
| 57.6k | 0 (8.5%) | 3 (0.0%) | 7 (0.0%) | 11 (0.0%) | 15 (0.0%) | 16 (2.1%) |
| 115.2k | – | 1 (0.0%) | 3 (0.0%) | 5 (0.0%) | 7 (0.0%) | 8 (−3.5%) |
| 230.4k | – | 0 (0.0%) | 1 (0.0%) | 2 (0.0%) | 3 (0.0%) | 3 (8.5%) |
| 250k | – | 0 (−7.8%) | 1 (−7.8%) | 2 (−7.8%) | 3 (−7.8%) | 3 (0.0%) |
| 0.5M | – | – | 0 (−7.8%) | – | 2 (−7.8%) | 1 (0.0%) |
| 1M | – | – | – | – | 0 (−7.8%) | 0 (0.0%)² |

¹ With U2Xn = 1; at 16 MHz max async = 2 Mbps (UBRR0=0, U2X0=1), at 14.7456 MHz max = 1.8432 Mbps.

Values in parentheses = error %. Datasheet marks error < 0.5% as acceptable/bold.

> Practical notes: at 16 MHz, 9600 baud → UBRR0=103 (0.2%); 115200 → UBRR0=8 (−3.5%, marginal) or U2X0=1 → UBRR0=16 (2.1%). The 3.6864/7.3728/11.0592/14.7456 MHz crystals give near-zero error at standard bauds; 16 MHz does not (the classic Arduino case). hctrl's RS485 bus runs 57600 baud: at 16 MHz that's UBRR0=16 (2.1% error) or U2X0=1 → UBRR0=34 (−0.8%).

## Frame formats

30 valid combinations: 1 start bit (low) + 5–9 data bits (LSB first) + optional parity (after last data bit, before stop) + 1 or 2 stop bits (high). Idle line = high.

Config bits:

| Bit(s) | Register | Setting |
|---|---|---|
| UCSZ02:0 | UCSR0B/UCSR0C | Character size: 000=5b, 001=6b, 010=7b, 011=8b, 111=9b |
| UPM01:0 | UCSR0C | 00=disabled, 10=even parity, 11=odd parity (01 reserved) |
| USBS0 | UCSR0C | 0=1 stop bit, 1=2 stop bits (transmitter only; receiver ignores 2nd stop bit) |

- Parity: even = XOR of data bits; odd = inverted XOR.
- Frame error (FE) is only checked on the **first** stop bit.
- Changing UCSZ/UPM/USBS while operating corrupts ongoing communication.
- Receiver ignores unused MSBs; bits read from UDR0 for <8-bit frames are masked to zero.

## Initialization sequence (polling, async)

Datasheet C example (8N2 at 9600 on 1843200 Hz; for 8N1 use `(3<<UCSZ00)` without USBS0):

```c
#define FOSC 1843200
#define BAUD 9600
#define MYUBRR FOSC/16/BAUD-1

void USART_Init(unsigned int ubrr) {
    UBRR0H = (unsigned char)(ubrr >> 8);
    UBRR0L = (unsigned char)ubrr;
    UCSR0B = (1 << RXEN0) | (1 << TXEN0);   /* enable RX and TX */
    UCSR0C = (1 << USBS0) | (3 << UCSZ00);  /* 8 data, 2 stop bits */
}
```

Before re-initializing with a new baud/format: make sure no transmission is ongoing (check TXC0) and RX buffer empty (RXC0 clear). For interrupt-driven init, keep global interrupts disabled during setup.

## Transmitter

- Enabled by TXEN0 (UCSR0B). TXEN0=0 takes effect only after ongoing/pending transmissions complete; then TxD0 pin function returns.
- **Single write buffer**: write UDR0 when **UDRE0** is set (buffer ready). Data written while UDRE0=0 is ignored. Buffer moves to shift register when idle or right after the last stop bit → gapless frames.
- 9-bit frames: write 9th bit to **TXB80** (UCSR0B) *before* writing UDR0.

Polling TX:

```c
void USART_Transmit(unsigned char data) {
    while (!(UCSR0A & (1 << UDRE0)))
        ;
    UDR0 = data;
}
```

### TX flags

- **UDRE0** (UCSR0A bit 5): set = transmit buffer empty, ready for new data. Set after reset. Cleared when buffer holds untransmitted data; cleared again by writing UDR0. With UDRIE0 interrupt enabled, the ISR must write UDR0 (or disable the interrupt) or it will re-fire immediately.
- **TXC0** (UCSR0A bit 6): set when entire frame shifted out and buffer empty. Cleared automatically when TX-complete ISR runs, or by writing a logic 1 to it. **Useful for RS-485 half-duplex**: wait for TXC0 before switching the transceiver to receive so the last stop bit isn't truncated.
- Clear TXC0 before each transmission if using it to check "idle".

## Receiver

- Enabled by RXEN0 (UCSR0B); overrides RxD0 pin. **Disabling the receiver flushes the RX FIFO immediately** (data lost, RXC0/FE/DOR/UPE invalidated).
- **Two-level RX FIFO** (buffer + shift register): RXC0 set when ≥1 unread character. RX-complete ISR must read UDR0 or it re-fires.
- Receiver samples at 16× (normal) or 8× (2x) baud; majority vote (3 center samples) on start, data, parity, and stop bits = low-pass noise filter. Start bit rejected if 2+ of 3 center samples high. Only the first stop bit is used.

Polling RX:

```c
unsigned char USART_Receive(void) {
    while (!(UCSR0A & (1 << RXC0)))
        ;
    return UDR0;
}
```

**Read order for 9-bit / error handling: read UCSR0A (and UCSR0B), THEN UDR0.** Reading UDR0 advances the FIFO, which changes RXB80/FE0/DOR0/UPE0. Never use read-modify-write (SBI/CBI/SBIC/SBIS) on UDR0 — they pop the FIFO.

Flush RX buffer on error: read UDR0 repeatedly until RXC0 clears.

### RX error flags (UCSR0A, buffered per-frame in the RX FIFO)

All three are read-only; can't be cleared by writing; **valid until UDR0 is read**; no interrupts are generated for them; write 0 to them when writing UCSR0A for compatibility.

| Flag | Bit | Meaning |
|---|---|---|
| FE0 | 4 | **Frame error**: first stop bit of next readable frame was 0 (out-of-sync, break). Unaffected by USBS0. |
| DOR0 | 3 | **Data overrun**: RX buffer full (2 chars), new char waiting in shift register, and a new start bit detected → ≥1 frame lost. Cleared when a frame is successfully moved shift reg → buffer. |
| UPE0 | 2 | **Parity error**: next frame in buffer had wrong parity (only meaningful if UPM01=1; reads 0 if parity check disabled). |

Typical RX with error check (datasheet 9-bit example, trimmed):

```c
unsigned int USART_Receive(void) {
    unsigned char status, resl;
    while (!(UCSR0A & (1 << RXC0)))
        ;
    status = UCSR0A;          /* status FIRST */
    unsigned char resh = UCSR0B;
    resl = UDR0;              /* data LAST */
    if (status & ((1 << FE0) | (1 << DOR0) | (1 << UPE0)))
        return -1;
    return ((resh & 0x01) << 8) | resl;
}
```

## Multi-processor communication mode (MPCM0)

- Set **MPCM0** (UCSR0A bit 0): receiver ignores frames without address info — reduces interrupts for multi-drop serial buses.
- Address frame indicator: 9-bit frames → 9th bit (RXB80/TXB80): 1 = address frame, 0 = data frame. 5–8-bit frames → first stop bit must be 1 for address frames (requires USBS0=1).
- Master sends address frame (TXB80=1) with 9-bit format; slaves with MPCM0=1 all receive it, read UDR0, and clear MPCM0 if addressed. Addressed slave receives subsequent data frames; others keep filtering until the next address frame. When done, addressed slave re-sets MPCM0.
- **Don't use SBI/CBI on MPCM0** — it shares the UCSR0A I/O location with TXC0 and may accidentally clear TXC0.

## Registers

### UDR0 — USART I/O Data Register (I/O 0xC6), reset 0x00

| Bits | 7..0 (read) | 7..0 (write) |
|---|---|---|
| UDR0 | RXB[7:0] (read RX data) | TXB[7:0] (write TX data) |

R/W, 0x00 reset. TX buffer writable only when UDRE0 set (else write ignored).

### UCSR0A — USART Control and Status Register A (0xC0), reset 0x02 (UDRE0=1)

| Bit | 7 | 6 | 5 | 4 | 3 | 2 | 1 | 0 |
|---|---|---|---|---|---|---|---|---|
| Name | RXC0 | TXC0 | UDRE0 | FE0 | DOR0 | UPE0 | U2X0 | MPCM0 |
| R/W | R | R/W | R | R | R | R | R/W | R/W |
| Reset | 0 | 0 | 1 | 0 | 0 | 0 | 0 | 0 |

### UCSR0B — USART Control and Status Register B (0xC1), reset 0x00

| Bit | 7 | 6 | 5 | 4 | 3 | 2 | 1 | 0 |
|---|---|---|---|---|---|---|---|---|
| Name | RXCIEn0 | TXCIEn0 | UDRIEn0 | RXEN0 | TXEN0 | UCSZ02 | RXB80 (R) | TXB80 |
| R/W | R/W | R/W | R/W | R/W | R/W | R/W | R | R/W |
| Reset | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |

### UCSR0C — USART Control and Status Register C (0xC2), reset 0x06

| Bit | 7 | 6 | 5 | 4 | 3 | 2 | 1 | 0 |
|---|---|---|---|---|---|---|---|---|
| Name | UMSEL01 | UMSEL00 | UPM01 | UPM00 | USBS0 | UCSZ01 | UCSZ00 | UCPOL0 |
| R/W | R/W | R/W | R/W | R/W | R/W | R/W | R/W | R/W |
| Reset | 0 | 0 | 0 | 0 | 0 | 1 | 1 | 0 |

### UBRR0H / UBRR0L — Baud Rate Register (0xC5 / 0xC4), reset 0x00

| Bits | 15..12 | 11..8 | 7..0 |
|---|---|---|---|
| UBRR0H | Reserved (write 0) | UBRRn[11:8] | – |
| UBRR0L | – | – | UBRRn[7:0] |

12-bit value 0–4095. Bits 15:12 of UBRR0H reserved, write zero. Writing UBRR0L updates the prescaler immediately.

## Interrupts & vectors (USART0)

| Interrupt | Enable bit | Trigger flag | Vector |
|---|---|---|---|
| RX complete | RXCIEn0 (UCSR0B.7) | RXC0 | `USART_RX` / RXC0 |
| Data register empty | UDRIEn0 (UCSR0B.5) | UDRE0 | `USART_UDRE` |
| TX complete | TXCIEn0 (UCSR0B.6) | TXC0 | `USART_TX` |

All require global interrupts (SREG::I). RXC ISR must read UDR0; UDRE ISR must write UDR0 or disable UDRIEn0; TXC ISR auto-clears TXC0.

## RS-485 notes (relevant to hctrl's bus)

- Wait for **TXC0** before flipping the RS485 direction pin low-to-high-to-low on the bus, or the last stop bit is chopped. Alternatively poll UDRE0 then wait for TXC0.
- The datasheet explicitly calls out TXC0 for "half-duplex communication interfaces (like the RS-485 standard)".
- Firmware lib/uart is a software bit-bang UART; these USART0 facts apply only if hardware USART0 replaces it.