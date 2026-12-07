# ATmega328P — I/O Ports / GPIO Subsystem & Pin Configurations

> **Source PDF:** `~/tmp/Atmel-7810-Automotive-Microcontrollers-ATmega328P_Datasheet.pdf` (Atmel/Microchip ATmega328P datasheet, doc id 7810D–AVR–01/15)

**Source:** Atmel ATmega328P datasheet, doc 7810D (AVR–01/15).
Chapters covered: **Ch 1 "Pin Configurations"** (pp. 3–5), **Ch 13 "I/O-Ports"** (pp. 58–73).

---

## 1. Pin Configurations (Ch 1, pp. 3–5)

### 1.1 Complete pin table (TQFP and 32-pad QFN/MLF — identical numbering, top view)

| Pin | Name | Alternate functions | Notes |
|----:|------|---------------------|-------|
| 1 | PD3 | PCINT19 / OC2B / INT1 | |
| 2 | PD4 | PCINT20 / XCK / T0 | |
| 3 | GND | — | Ground |
| 4 | VCC | — | Digital supply |
| 5 | GND | — | Ground |
| 6 | VCC | — | Digital supply |
| 7 | PB6 | PCINT6 / XTAL1 / TOSC1 | |
| 8 | PB7 | PCINT7 / XTAL2 / TOSC2 | |
| 9 | PD5 | PCINT21 / OC0B / T1 | |
| 10 | PD6 | PCINT22 / OC0A / AIN0 | |
| 11 | PD7 | PCINT23 / AIN1 | |
| 12 | PB0 | PCINT0 / CLKO / ICP1 | |
| 13 | PB1 | PCINT1 / OC1A | |
| 14 | PB2 | PCINT2 / SS / OC1B | |
| 15 | PB3 | PCINT3 / MOSI / OC2A | |
| 16 | PB4 | PCINT4 / MISO | |
| 17 | PB5 | PCINT5 / SCK | |
| 18 | AVCC | — | ADC / PC3:0 / ADC7:6 supply; connect to VCC even if ADC unused (low-pass filter if ADC used) |
| 19 | ADC6 | — | ADC input channel 6 (TQFP/QFN only); analog supply |
| 20 | AREF | — | ADC analog reference |
| 21 | GND | — | Ground |
| 22 | ADC7 | — | ADC input channel 7 (TQFP/QFN only); analog supply |
| 23 | PC0 | PCINT8 / ADC0 | |
| 24 | PC1 | PCINT9 / ADC1 | |
| 25 | PC2 | PCINT10 / ADC2 | |
| 26 | PC3 | PCINT11 / ADC3 | |
| 27 | PC4 | PCINT12 / SDA / ADC4 | |
| 28 | PC5 | PCINT13 / SCL / ADC5 | |
| 29 | PC6 | PCINT14 / RESET | Reset pin unless RSTDISBL fuse programmed |
| 30 | PD0 | PCINT16 / RXD | USART RX |
| 31 | PD1 | PCINT17 / TXD | USART TX |
| 32 | PD2 | PCINT18 / INT0 | External interrupt 0 |

QFN/MLF note: the bottom (exposed) pad should be soldered to ground.

### 1.2 Port characteristics (Section 1.1.3–1.1.6)

- **Port B (PB7:0)**, **Port C (PC5:0, 7-bit; PC6 separate)**, **Port D (PD7:0)**: 8-bit bi-directional I/O, internal pull-ups selectable per bit.
- Output buffers have **symmetrical drive** (both high sink and source capability); strong enough to drive LEDs directly.
- As inputs, pins externally pulled low **source current** through the activated pull-up.
- All port pins are **tri-stated when a reset condition becomes active, even if no clocks are running**.
- PB6: input to inverting oscillator amplifier (chip-clock source, per CKSEL fuses). PB7: output of inverting oscillator amplifier. With internal RC clock + AS2 set, PB7..6 = TOSC2..1 for async Timer/Counter2.
- **PC6/RESET**: RSTDISBL fuse unprogrammed → reset input; low level longer than the minimum pulse length generates a reset even with no clock running. RSTDISBL programmed → PC6 becomes a normal input pin; part relies on POR and BOD only.
- ADC channels 4/5 (PC4/PC5) use **digital** supply; ADC channels 0–3 (PC0–PC3) use analog power (AVCC).

### 1.3 Automotive grade (Section 1.3)

- Manufactured per ISO-TS-16949; qualified per **AEC-Q100 grade 1**.
- Temperature grade identifier **Z**: full automotive range **−40 °C … +125 °C** (only temperature offered).

---

## 2. I/O Ports — General Digital I/O (Ch 13, pp. 58–63)

### 2.1 Structure

- True **read-modify-write** for all ports (SBI/CBI safe): changing one pin's direction, drive value, or pull-up does not affect other pins.
- Three I/O locations per port: **PORTx** (data, R/W), **DDRx** (direction, R/W), **PINx** (input pins, read-only — but writing a logic 1 to a PINx bit toggles the corresponding PORTx bit).
- Protection diodes to both VCC and GND on every I/O pin.
- **PUD** bit in **MCUCR** (bit 4) disables all pull-ups in all ports when set.
- Notation: `x` = port letter, `n` = bit number (e.g. PORTB3).

### 2.2 DDR/PORT/PIN semantics (Section 13.2.1, Table 13-1)

| DDxn | PORTxn | PUD (MCUCR) | I/O | Pull-up | Comment |
|:---:|:---:|:---:|-------|:---:|---------|
| 0 | 0 | X | Input | No | Tri-state (Hi-Z) |
| 0 | 1 | 0 | Input | Yes | Pin sources current if externally pulled low |
| 0 | 1 | 1 | Input | No | Tri-state (Hi-Z) |
| 1 | 0 | X | Output | No | Output low (sink) |
| 1 | 1 | X | Output | No | Output high (source) |

- DDxn = 1 → output; DDxn = 0 → input.
- PORTxn = 1 on input → pull-up on; pull-up off via PORTxn = 0 or making the pin an output.
- PINxn readable regardless of DDxn; read goes through a synchronizer → pin transitions are delayed between ½ and 1½ system-clock periods (tpd,min/max).
- **Toggle**: write logic 1 to PINxn toggles PORTxn, independent of DDxn.
- Switching tri-state ↔ output high must pass through pull-up-enabled or output-low state (use PUD to suppress pull-up glitches).
- **SLEEP** clamps digital inputs in power-down, power-save, standby to avoid consumption from floating/analog-near-VCC/2 inputs; overridden for external-interrupt pins and various alternate functions. If INTn is not enabled, a high level on such a pin sets the INT flag on wake-up.
- **Unconnected pins**: enable internal pull-up (or use external R); never tie unused pins directly to VCC/GND (excessive current if accidentally configured as output).
- No open-drake/open-drain mode exists for general GPIO; open-drain with slew-rate limiting appears only on TWI pins PC4/PC5 (see §3.2).

---

## 3. Alternate Port Functions (Section 13.3, pp. 63–72)

### 3.1 Override mechanism (Figure 13-5, Table 13-2)

Peripheral alternate functions override port control via internal signals:

| Signal | Meaning |
|--------|---------|
| PUOE / PVOV* / DDOE / PVOE / DIEOE / PTOE | Enable lines: pull-up / pull-up-value / data-direction / port-value / digital-input-enable / toggle override |
| PUOV, DDOV, PVOV, DIEOV | Override values (pull-up, direction, output value, input-enable) |
| DI | Digital input to the peripheral (pre-synchronizer, post-Schmitt) |
| AIO | Analog input/output, connected directly to the pad, bi-directional |

If PUOE clear: pull-up enabled when {DDxn, PORTxn, PUD} = 0b010. If DDOE clear: direction from DDxn. If PVOE clear and driver enabled: output from PORTxn.

### 3.2 Per-pin alternate functions and overrides

**Port B (Tables 13-3 … 13-5):**

| Pin | Alternate functions | What overrides the port |
|-----|--------------------|-------------------------|
| PB7 | XTAL2/TOSC2, PCINT7 | Clock pins when used (INTRC·EXTCK+AS2 / INTRC+AS2): pin disconnected from port, DDB7/PORTB7/PINB7 read 0 |
| PB6 | XTAL1/TOSC1, PCINT6 | Same as PB7 (DDB6/PORTB6/PINB6 read 0 when used as clock pin) |
| PB5 | SCK, PCINT5 | SPI enabled as **master** (SPE·MSTR): direction from DDB5; as **slave**: forced input (pull-up still via PORTB5) |
| PB4 | MISO, PCINT4 | SPI master: forced input (pull-up via PORTB4); SPI slave: direction from DDB4 |
| PB3 | MOSI, OC2A, PCINT3 | SPI slave: forced input (pull-up via PORTB3); SPI master: direction from DDB3. OC2A output requires DDB3 = 1 (also PWM output) |
| PB2 | SS, OC1B, PCINT2 | SPI slave: forced input, SPI active when driven low (pull-up via PORTB2); master: direction from DDB2. OC1B requires DDB2 = 1 |
| PB1 | OC1A, PCINT1 | OC1A requires DDB1 = 1 (PWM output) |
| PB0 | ICP1, CLKO, PCINT0 | CLKO output on PB0 if **CKOUT fuse programmed** — regardless of PORTB0/DDB0, and also during reset. ICP1 = TC1 input capture input |

**Port C (Tables 13-6 … 13-8):**

| Pin | Alternate functions | What overrides the port |
|-----|--------------------|-------------------------|
| PC6 | RESET, PCINT14 | RSTDISBL unprogrammed → reset circuitry connected, pin not usable as input; DDC6/PORTC6/PINC6 read 0. RSTDISBL programmed → normal input pin (PUOE = RSTDISBL, PUV = 1) |
| PC5 | SCL (TWI), ADC5, PCINT13 | TWEN = 1 → pin disconnected from port, becomes TWI serial clock I/O: **open-drain driver with slew-rate limitation**, spike filter <50 ns. ADC5 input uses digital power |
| PC4 | SDA (TWI), ADC4, PCINT12 | TWEN = 1 → TWI serial data I/O, open-drain + slew-rate limited, spike filter. ADC4 uses digital power |
| PC3..PC0 | ADC3..0, PCINT11..8 | ADC inputs (AIO, analog power). No digital override; DIEOE = PCINTn·PCIE1 + ADCnD (ADCD disables digital input) |

**Port D (Tables 13-9 … 13-11):**

| Pin | Alternate functions | What overrides the port |
|-----|--------------------|-------------------------|
| PD7 | AIN1, PCINT23 | ACO input: configure as input with pull-up **off** to avoid interference |
| PD6 | AIN0, OC0A, PCINT22 | OC0A requires DDD6 = 1 (PWM). AIN0 input: pull-up off |
| PD5 | T1, OC0B, PCINT21 | OC0B requires DDD5 = 1 (PWM). T1 = TC1 external counter input |
| PD4 | XCK, T0, PCINT20 | XCK override when UMSEL selects USART external clock (PVOE = UMSEL, PVOV = XCK OUTPUT). T0 = TC0 external counter input |
| PD3 | INT1, OC2B, PCINT19 | OC2B requires DDD3 = 1 (PWM). INT1 external interrupt input |
| PD2 | INT0, PCINT18 | INT0 external interrupt input |
| PD1 | TXD, PCINT17 | USART **TXEN = 1** → forced output (DDOE = TXEN, DDOV = 1) regardless of DDD1 |
| PD0 | RXD, PCINT16 | USART **RXEN = 1** → forced input (DDOE = RXEN, DDOV = 0) regardless of DDD0; pull-up still controlled by PORTD0 |

### 3.3 Peripheral-function → pin quick map

| Peripheral | Pins |
|------------|------|
| USART | PD0 = RXD, PD1 = TXD, PD4 = XCK |
| SPI | PB4 = MISO, PB5 = SCK, PB3 = MOSI, PB2 = SS |
| TWI (2-wire) | PC4 = SDA, PC5 = SCL |
| Timer/Counter0 | PD6 = OC0A, PD5 = OC0B, PD4 = T0 |
| Timer/Counter1 | PB1 = OC1A, PB2 = OC1B, PB0 = ICP1, PD5 = T1 |
| Timer/Counter2 | PD3 = OC2B, PB3 = OC2A |
| External interrupts | PD2 = INT0, PD3 = INT1 |
| ADC (8 ch) | PC0..PC5 = ADC0..5, ADC6 (pin 19), ADC7 (pin 22) |
| Analog comparator | PD6 = AIN0 (+), PD7 = AIN1 (−) |
| Clock output | PB0 = CLKO (CKOUT fuse) |
| Crystal/oscillator | PB6 = XTAL1, PB7 = XTAL2; TOSC1/TOSC2 on PB6/PB7 when async TC2 clocked by crystal |

### 3.4 Pin-change interrupt (PCINT)

- Every port pin has a PCINT source: PCINT0–7 (PB0–PB7), PCINT8–14 (PC0–PC6), PCINT16–23 (PD0–PD7). PCINT15 is **not implemented** (gap between ports).
- PCINTs are grouped per port: PCIE0/PCINT0–7, PCIE1/PCINT8–15, PCIE2/PCINT16–23 (see Section 13.3 override tables; interrupts detailed in Ch 11).
- Enabling PCIE[n] enables the digital input on the corresponding pins (DIEOE = PCINTn · PCIE[n]) even if DDxn = 0.
- **PCINT14 = PC6 (RESET pin)**: usable as pin-change interrupt source when RSTDISBL is programmed; while the reset function is active the pin reads 0 and is not an input.

---

## 4. Register Description (Section 13.4, pp. 72–73)

All registers: I/O space addresses (0x00–0x3F data-space equivalent shown in parentheses), initial value 0x00, all bits R/W unless noted.

| Register | I/O addr | Data-space | Bits | Access | Initial | Notes |
|----------|:-------:|:----------:|------|--------|:-------:|-------|
| MCUCR | 0x35 | 0x55 | BODS, BODSE, **PUD**(bit 4), IVSEL, IVCE | see Ch 7 | 0x00 | **PUD = 1 disables all I/O pull-ups** (R/W); BODS/BODSE read-only |
| PORTB | 0x05 | 0x25 | PORTB7..0 | R/W | 0x00 | Output value / pull-up select |
| DDRB | 0x04 | 0x24 | DDB7..0 | R/W | 0x00 | 1 = output |
| PINB | 0x03 | 0x23 | PINB7..0 | R | N/A | Write 1 to a bit toggles PORTB bit |
| PORTC | 0x08 | 0x28 | —, PORTC6..0 | bit 7 R, rest R/W | 0x00 | PORTC7 does not exist (reads 0) |
| DDRC | 0x07 | 0x27 | —, DDC6..0 | bit 7 R, rest R/W | 0x00 | |
| PINC | 0x06 | 0x26 | —, PINC6..0 | R | bit 7: 0, rest N/A | PINC7 reads 0; write toggles PORTC |
| PORTD | 0x0B | 0x2B | PORTD7..0 | R/W | 0x00 | |
| DDRD | 0x0A | 0x2A | DDD7..0 | R/W | 0x00 | |
| PIND | 0x09 | 0x29 | PIND7..0 | R | N/A | Write 1 to a bit toggles PORTD bit |

### Code examples (Section 13.2.4)

Set PB0/PB1 high with pull-ups on PB6/PB7, PB2/PB3 outputs low, then read pins back:

```c
PORTB = (1<<PB7)|(1<<PB6)|(1<<PB1)|(1<<PB0);
DDRB  = (1<<DDB3)|(1<<DDB2)|(1<<DDB1)|(1<<DDB0);
__no_operation();          /* synchronize before reading PINx */
i = PINB;
```

(A nop / `__no_operation()` is required between writing PORTx and reading PINx back — the synchronizer adds 1 clock delay.)

---

## 5. Key takeaways for firmware

1. Reset value of every DDRx/PORTx is 0 → **all pins are inputs with pull-ups disabled** after reset.
2. Writing 1 to a PINx bit is the toggle idiom (PORTx ^= x via PINx).
3. Pull-ups: PORTxn = 1 with DDxn = 0, unless MCUCR.PUD = 1.
4. Peripheral enable bits (SPE, TWEN, TXEN, RXEN, UMSEL, CKOUT fuse) silently override DDR/PORT on the affected pins — consult §3.2 tables before debugging a pin that "won't work".
5. TWI pins PC4/PC5 are open-drain with slew-rate limiting and a <50 ns spike filter when TWEN = 1.
6. RESET (PC6) is only available as GPIO/PCINT14 when the RSTDISBL fuse is programmed.