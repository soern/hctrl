# ATmega328P — 2-wire Serial Interface (TWI / I²C)

> Source: Atmel-7810-Automotive-Microcontrollers-ATmega328P_Datasheet.pdf (7810D–AVR–01/15), Chapter 21 "2-wire Serial Interface", pp. 173–201. Electrical characteristics in §28.8 (p. 264, not covered here).

## 1. Features (§21.1)

- Two bus lines only (SCL clock, SDA data); master and slave operation; device can be transmitter or receiver
- 7-bit address space → up to 128 slaves
- Multi-master arbitration support
- Up to 400 kHz data transfer
- Slew-rate limited output drivers; spike-suppression (noise suppression) circuitry
- Fully programmable slave address, general call support
- Address recognition wakes the AVR from sleep
- Compatible with Philips' I²C protocol
- Requires PRTWI bit (PRR, §9.10) = 0 to be enabled
- External hardware needed: one pull-up resistor per bus line

## 2. Pins (§21.5.1)

| Pin | Function | Notes |
|-----|----------|-------|
| PC4 | SDA (data) | Also ADC4 / PCINT12. Disconnected from I/O when TWEN=1 |
| PC5 | SCL (clock) | Also ADC5 / PCINT13. Disconnected from I/O when TWEN=1 |

Electrical notes:
- Bus drivers are **open-drain / open-collector** → wired-AND: a line goes low when any device pulls low; high only when all tri-state and the pull-ups pull it up. Internal pull-ups can be enabled via PORTC bits, may eliminate external pull-ups in some systems.
- Output drivers contain a **slew-rate limiter**; input stages contain a **spike suppression unit removing spikes shorter than 50 ns**.
- All devices on the bus must be powered. Bus limit: 400 pF bus capacitance, 7-bit address space.
- Two spec sets in §28.8: <100 kHz and ≤400 kHz. Pull-up values per §28-7 (p. 264).

## 3. Bus protocol essentials (§21.3–21.4)

- Each data bit is accompanied by an SCL pulse; SDA must be stable while SCL is high (exception: START/STOP generation).
- **START**: SDA falls while SCL high. **STOP**: SDA rises while SCL high. Between START and STOP the bus is busy. **REPEATED START**: new START without a preceding STOP; bus stays busy until STOP.
- **Address packet**: 9 bits = 7 address bits + R/W + ACK bit. MSB first. R/W=1 → read. Slave pulls SDA low for ACK. Reserved addresses: `0000 000` = general call; `1111 xxx` reserved for future use.
- **General call**: all slaves should ACK address 0x00; all ACKing slaves receive the following data bytes. GCA + read bit is meaningless (contention).
- **Data packet**: 9 bits = 8 data + ACK. Receiver ACKs each byte; ends with NACK after the last byte. MSB first.
- Transmission = START + SLA+R/W + one or more data packets + STOP. Empty message (START immediately followed by STOP) is illegal.
- Slave clock stretching: slave can hold SCL low (not high) to slow the transfer or get processing time.

### Multi-master arbitration & synchronization (§21.4, §21.8)

- SCL is wired-ANDed: combined high period = shortest master high, combined low period = longest master low; all masters start counting from the combined line edges.
- Arbitration: masters continuously monitor SDA while transmitting; a master that outputs high while another outputs low loses arbitration, immediately switches to (not addressed) slave mode, leaves SDA high, may finish the current byte.
- Arbitration is **illegal** between: REPEATED START and a data bit, STOP and a data bit, REPEATED START and STOP. Software must guarantee this (all masters must use same number of data packets per transfer).
- Losing scenarios (§21.8):
  - Identical communication to same slave → no one notices contention.
  - Same slave, different data/R-W → arbitration in R/W or data bits; loser switches to slave mode or retries START later.
  - Different slaves → arbitration in SLA bits; loser checks if the winner addresses it (states 0x68/0x78/0xB0 apply).

## 4. TWI module overview (§21.5)

Sub-units: bus interface (TWDR shift register, START/STOP controller, arbitration detection), bit rate generator (TWBR + prescaler), address match unit (TWAR, address comparator, general call), control unit (TWCR, TWSR, state machine), spike filters and slew-rate control on both pins.

- **TWINT** is set by hardware after: transmission of START/REPEATED START; transmission of an address byte; lost arbitration; being addressed (own SLA or general call); receiving a data byte; receiving STOP/REPEATED START while addressed as slave; bus error (illegal START/STOP). While TWINT=1, **SCL is held low** until software clears TWINT (write 1).
- TWINT is not auto-cleared by the ISR; clearing TWINT starts the operation, so TWDR/TWAR/TWSR accesses must be complete first.
- START/STOP detection and address match also work in sleep modes (wake-up). Caveat: if another interrupt (e.g. INT0) wakes the CPU during power-down address match, the TWI aborts and returns to idle — make TWI address match the only enabled interrupt when entering power-down.
- Slave CPU clock must be ≥ 16× SCL frequency.

## 5. Bit rate (§21.5.2, Table 21-8)

```
SCL frequency = f_CPU / (16 + 2 * TWBR * PrescalerValue)
```

| TWPS1 | TWPS0 | Prescaler |
|-------|-------|-----------|
| 0 | 0 | 1 |
| 0 | 1 | 4 |
| 1 | 0 | 16 |
| 1 | 1 | 64 |

Example: 16 MHz CPU, 100 kHz → TWBR=72 with prescaler 1 (16 + 2·72·1 = 160). 400 kHz → TWBR=12 (16 + 2·12 = 40).

## 6. Transmission modes (§21.7)

Four modes: master transmitter (MT), master receiver (MR), slave transmitter (ST), slave receiver (SR). A START condition is always sent first; the following SLA direction bit decides MT (SLA+W) or MR (SLA+R). All status codes below assume prescaler bits are 0 or masked out (`TWSR & 0xF8`).

### General operation loop (polling; use TWIE + SREG-I for interrupt-driven)

1. Write TWCR with TWINT=1 (+TWSTA for START, +TWEN) → hardware sends START when bus is free; TWINT set again; TWSR=0x08.
2. Check TWSR, load SLA+W (or SLA+R) into TWDR, write TWCR = TWINT|TWEN → SLA transmitted, ACK received; TWINT set; status 0x18/0x40 (or NACK/arb-lost codes).
3. Load data byte into TWDR, TWCR = TWINT|TWEN; repeat.
4. End: TWCR = TWINT|TWEN|TWSTO → STOP (TWINT is NOT set after STOP). Or TWINT|TWEN|TWSTA → REPEATED START (state 0x10).
- TWDR may only be written while TWINT=1, otherwise the write is discarded and TWWC is set.

### Master receiver (§21.7.2)

Same start sequence with SLA+R in TWDR. After SLA+R sent and ACK received, status is 0x38, 0x40 or 0x48. Read data from TWDR when TWINT=1. After the last byte the master must send **NACK** (TWEA=0) then STOP or REPEATED START. STOP: `TWCR = (1<<TWINT)|(1<<TWEN)|(1<<TWSTO)`; REPEATED START: `TWCR = (1<<TWINT)|(1<<TWEN)|(1<<TWSTA)`.

### Slave receiver (§21.7.3)

Initialize TWAR (own 7-bit address in bits 7..1; TWGCE=1 → also respond to general call 0x00) and TWCR = `(0<<TWINT)|(1<<TWEA)|(0<<TWSTA)|(0<<TWSTO)|(0<<TWWC)|(1<<TWEN)|(0<<TWIE)`. Wait for own SLA+W (or GCA if TWGCE) → TWINT set, status 0x60/0x70 (or 0x68/0x78 after arb loss). Then read data bytes from TWDR; TWEA controls ACK of each received byte. While TWEA=0 the device NACKs after the next byte and ignores its own address (bus still monitored; can be re-enabled at any time → temporary isolation). In sleep modes ≠ Idle (with TWEA=1) the TWI uses SCL as clock source to wake the part; SCL is held low during wake-up until TWINT is cleared (long start-up time → SCL blocked for a long time). TWDR does not reflect the last bus byte after such wake-up.

### Slave transmitter (§21.7.4)

Same TWAR/TWCR init. Own SLA+R (or GCA) → status 0xA8/0xB0 (or 0xB8 after arb loss). Load data byte into TWDR and clear TWINT; hardware shifts out and receives ACK (state 0xB8) or NACK (state 0xC0). Clearing TWEA mid-transfer: the last byte is sent, then state 0xC0 (master NACKs) or 0xC8 (master still ACKs but slave has no more data) → switch to not-addressed slave mode, master receives all 1s. Same sleep-mode wake-up behavior as SR.

### Combining modes (§21.7.6)

Typical serial-EEPROM read: START → SLA+W → data word (address inside slave) → REPEATED START → SLA+R → data bytes → STOP. REPEATED START keeps bus ownership; required for atomicity in multi-master systems.

### Bus state machine

The datasheet does not use the named states (NoState/Busy/SUSP/SLA/DATA/STP); the TWI state machine is fully enumerated by TWSR status codes: NoState(0xF8), bus error(0x00), master states 0x08–0x38 (MT/MR), slave states 0x60–0xC8, arbitration-lost states 0x68/0x78/0xB0. SCL is held low at every state where TWINT=1.

## 7. Status codes (TWSR, prescaler bits masked)

### Master transmitter (§21.7.1, Table 21-3)

| Code | Status | Typical action |
|------|--------|----------------|
| 0x08 | START transmitted | Load SLA+W; TWCR=TWINT\|TWEN |
| 0x10 | REPEATED START transmitted | Load SLA+W or SLA+R |
| 0x18 | SLA+W sent, ACK received | Load data byte |
| 0x20 | SLA+W sent, NACK received | (load data byte or STOP/START) |
| 0x28 | Data byte sent, ACK received | Load next data byte (or STOP/START) |
| 0x30 | Data byte sent, NACK received | STOP or REPEATED START |
| 0x38 | Arbitration lost in SLA+R/W or data bytes | Bus released; go to not-addressed slave mode |

### Master receiver (Table 21-4)

| Code | Status | Typical action |
|------|--------|----------------|
| 0x08 | START transmitted | Load SLA+R |
| 0x10 | REPEATED START transmitted | Load SLA+R or SLA+W |
| 0x38 | Arbitration lost in SLA+R or NACK bit | No TWDR action |
| 0x40 | SLA+R sent, ACK received | Read data from TWDR |
| 0x48 | SLA+R sent, NACK received | No TWDR action |
| 0x50 | Data byte received, ACK returned | Read data from TWDR |
| 0x58 | Data byte received, NACK returned | Read data; then STOP or REPEATED START |

### Slave receiver (Table 21-5)

| Code | Status | Typical action |
|------|--------|----------------|
| 0x60 | Own SLA+W received, ACK returned | Data byte will be received |
| 0x68 | Arbitration lost as master; own SLA+W received, ACK returned | Switched to SR mode |
| 0x70 | General call received, ACK returned | Data byte will be received |
| 0x78 | Arbitration lost as master; GCA received, ACK returned | Switched to SR mode |
| 0x80 | Previously addressed with own SLA+W; data received, ACK returned | Read data from TWDR |
| 0x88 | Previously addressed with own SLA+W; data received, NACK returned | Read data; STOP or REPEATED START |
| 0x90 | Previously addressed with GCA; data received, ACK returned | Read data from TWDR |
| 0x98 | Previously addressed with GCA; data received, NACK returned | Read data; STOP or REPEATED START |
| 0xA0 | STOP or REPEATED START received while still addressed as slave | Switched to not-addressed slave mode |

### Slave transmitter (Table 21-6)

| Code | Status | Typical action |
|------|--------|----------------|
| 0xA8 | Own SLA+R received, ACK returned | Load data byte |
| 0xB0 | Arbitration lost as master; own SLA+R received, ACK returned | Load data byte |
| 0xB8 | Data byte in TWDR transmitted, ACK received | Load next data byte |
| 0xC0 | Data byte transmitted, NACK received | No TWDR action; last byte sent |
| 0xC8 | Last data byte transmitted (TWEA=0), ACK received | No TWDR action |

### Miscellaneous (Table 21-7)

| Code | Status | Action |
|------|--------|--------|
| 0xF8 | No relevant state information; TWINT=0 | Wait or proceed |
| 0x00 | Bus error (illegal START/STOP position) | Set TWSTO and clear TWINT → TWI enters not-addressed slave mode, releases SDA/SCL, **no STOP is sent** |

In the action columns, TWCR bits STA/STO/TWINT/TWEA combinations decide the next hardware action: STA=1 → REPEATED START when bus free; STO=1 → STOP (TWSTO auto-cleared); TWEA=0/1 controls ACK/NACK of the next received byte; combinations produce STOP+START sequences.

## 8. Registers

Addresses: TWBR 0xB8, TWSR 0xB9, TWAR 0xBA, TWDR 0xBB, TWCR 0xBC, TWAMR 0xBD.

### TWBR — TWI Bit Rate Register (0xB8), initial value 0x00, R/W bits 7..0

| 7..0 TWBR | Division factor for the bit rate generator (master mode SCL clock). |
|---|---|

### TWCR — TWI Control Register (0xBC), initial value 0x00

| Bit | 7 | 6 | 5 | 4 | 3 | 2 | 1 | 0 |
|-----|---|---|---|---|---|---|---|---|
| Name | TWINT | TWEA | TWSTA | TWSTO | TWWC | TWEN | Res | TWIE |
| R/W | R/W | R/W | R/W | R/W | R | R/W | R | R/W |
| Init | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |

| Bit | Function |
|-----|----------|
| TWINT | TWI interrupt flag. Set by hardware when TWI finished and awaits software response; stretches SCL low while set. **Cleared by writing a 1**; not auto-cleared by ISR. All TWDR/TWAR/TWSR accesses must complete before clearing. With SREG-I and TWIE set → jump to TWI interrupt vector. |
| TWEA | Enable acknowledge. ACK pulse generated when: own slave address received, GCA received (and TWGCE=1), or data byte received in MR/SR mode. Writing 0 temporarily disconnects the device from the bus (address recognition can resume at any time). |
| TWSTA | Want-to-be-master: hardware checks bus, sends START when free (waits for STOP if busy). Cleared by software once START transmitted. |
| TWSTO | Master: generates STOP; cleared automatically by hardware when executed. Slave: sets TWSTO to recover from bus error → returns to well-defined unaddressed slave mode, releases SCL/SDA (no STOP on the bus). |
| TWWC | Write collision flag. Set when writing TWDR while TWINT=0. Cleared by writing TWDR when TWINT=1. Read-only. |
| TWEN | TWI enable. When 1: TWI takes over SCL/SDA pins, enables slew-rate limiters and spike filters. Writing 0 switches TWI off and terminates all transmissions immediately. |
| Res | Reserved, reads zero. |
| TWIE | TWI interrupt enable. With SREG-I=1, interrupt request active while TWINT=1. |

### TWSR — TWI Status Register (0xB9), initial value 0xF8 (bits 7..3 = 1, bit 2 = 0, TWPS = 0)

| Bit | 7 | 6 | 5 | 4 | 3 | 2 | 1 | 0 |
|-----|---|---|---|---|---|---|---|---|
| Name | TWS7 | TWS6 | TWS5 | TWS4 | TWS3 | Res | TWPS1 | TWPS0 |
| R/W | R | R | R | R | R | R | R/W | R/W |
| Init | 1 | 1 | 1 | 1 | 1 | 0 | 0 | 0 |

- Bits 7..3 (TWS): status of TWI logic and bus; mask with 0xF8 when checking (prescaler-independent).
- Bits 1..0 (TWPS): prescaler (see §5 table). Valid status info only while TWINT=1; otherwise 0xF8.

### TWDR — TWI Data Register (0xBB), initial value 0xFF, R/W bits 7..0

Next byte to transmit (TX) or last byte received (RX). Writable only while TWINT=1 (writing while shifting a byte is discarded and sets TWWC). Data stable while TWINT=1. Cannot be user-initialized before the first interrupt. After wake-up from sleep by TWI address match, contents are undefined. On lost arbitration, no data is lost in the master→slave transition. ACK bit handling is automatic; CPU cannot access the ACK bit.

### TWAR — TWI (Slave) Address Register (0xBA), initial value 0xFE

| Bit | 7 | 6 | 5 | 4 | 3 | 2 | 1 | 0 |
|-----|---|---|---|---|---|---|---|---|
| Name | TWA6 | TWA5 | TWA4 | TWA3 | TWA2 | TWA1 | TWA0 | TWGCE |
| R/W | R/W ×7 | R/W |
| Init | 1 | 1 | 1 | 1 | 1 | 1 | 1 | 0 |

- Bits 7..1 (TWA): 7-bit slave address the TWI responds to (only used in slave modes; in multi-master systems, masters that must also be addressable as slaves need TWAR set).
- Bit 0 (TWGCE): 1 → also recognize general call address 0x00.
- Address comparator match → interrupt request. (Initial value 0xFE ⇒ default address bits all 1, general call disabled.)

### TWAMR — TWI (Slave) Address Mask Register (0xBD), initial value 0x00

| Bit | 7..1 TWAM | 0 Res |
|-----|-----------|-------|
| R/W | R/W | R |
| Init | 0 | 0 |

Each set bit in TWAMR masks (ignores) the corresponding TWAR address bit in the address-compare logic.

## 9. Interrupt

TWI uses the **TWINT** flag: with TWIE=1 and SREG-I=1 the CPU jumps to the TWI interrupt vector. This datasheet PDF (7810D excerpt, 294 pp.) does not include the interrupt-vector chapter, so the vector name/address is not quoted from it; the standard AVR-libc name is `TWI_vect` (IRQ vector address 0x2C, i.e. `ISR(TWI_vect)`).

## Notes for firmware on this project

- switchctrl does not currently use TWI (PRTWI default 0 = peripheral enabled), but the RS485 bootloader lib/twi submodule pulls in `twi_master.h` (avr-i2c-library).
- Typical 16 MHz usage: TWBR=72, TWPS=0 → 100 kHz; for 400 kHz use TWBR=12.