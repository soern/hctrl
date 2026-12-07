# ATmega328P — Reset, Interrupts, and External Interrupts

> **Source PDF:** `~/tmp/Atmel-7810-Automotive-Microcontrollers-ATmega328P_Datasheet.pdf` (Atmel/Microchip ATmega328P datasheet, doc id 7810D–AVR–01/15)

Source: Atmel-7810 "ATmega328P Datasheet" complete, 7810D–AVR–01/15 — Chapters 10 (System Control and Reset, pp. 40–48), 11 (Interrupts, pp. 49–52), 12 (External Interrupts, pp. 53–57).

## 1. Reset sources (Ch 10)

Four reset sources:

| Source | Condition | Flag in MCUSR |
|---|---|---|
| Power-on reset (POR) | VCC below power-on reset threshold VPOT | PORF |
| External reset | Low on RESET pin longer than minimum pulse width | EXTRF |
| Watchdog system reset | WDT period expires and WDT in (system) reset mode | WDRF |
| Brown-out reset (BOD) | VCC below VBOT while BOD enabled | BORF |

- During reset all I/O registers get initial values; program starts at reset vector, which must contain an **RJMP** to the reset handler. I/O ports reset immediately (no clock needed). After all reset sources are inactive, a delay counter stretches the internal reset for tTOUT (delay period set by SUT/CKSEL fuses) so power can stabilize.
- **POR**: on-chip detection; delay counter (tTOUT) after VPOT rising. Spec: VPOT rising typ 1.3 V, falling typ 1.4 V (min 1.0 V, max 1.6 V); VPORMIN = 0.4 V, VPORMAX = −0.1 V relative, VCCRR = 0.01 V/ms rise rate.
- **External reset**: pulses longer than minimum pulse width cause reset even without clock. Disabled by **RSTDISBL** fuse. After VRST is reached, delay counter tTOUT runs.
- **BOD**: compares VCC to fixed trigger level selected by **BODLEVEL fuses**; hysteresis VBOT± = VBOT ± VHYST/2. Drop below VBOT− activates BOD reset immediately; rise above VBOT+ starts tTOUT. Detects a drop only if VCC stays below trigger level longer than tBOD.
- **Watchdog system reset**: WDT timeout generates a 1-CK-cycle reset pulse, then delay counter tTOUT.

## 2. Internal voltage reference

- On-chip bandgap reference; used for BOD and available to ADC/analog comparator (ACBG).
- On when: BOD enabled (BODLEVEL fuses), ACBG set in ACSR, or ADC enabled. Otherwise the user must wait for reference start-up time before using comparator/ADC output.

## 3. MCUSR — MCU Status Register (reset source flags)

Address 0x35 (0x55).

| Bit | 7..4 | 3 WDRF | 2 BORF | 1 EXTRF | 0 PORF |
|---|---|---|---|---|---|
| Name | Res | Watchdog Reset Flag | Brown-out Reset Flag | External Reset Flag | Power-on Reset Flag |
| Access | R (reads 0) | R/W | R/W | R/W | R/W |
| Init | 0 | 0 | 0 | 0 | 0 |

- WDRF/BORF/EXTRF: set by respective reset; cleared by power-on reset **or** writing a logic zero.
- PORF: set by power-on reset; cleared **only** by writing a logic zero.
- Read MCUSR as early as possible in program to identify reset cause, then clear it.

## 4. Watchdog Timer (WDT)

- Clocked from separate on-chip **128 kHz** oscillator; counts prescaled cycles.
- 3 operating modes: interrupt, system reset, interrupt then system reset. Timeout selectable 16 ms to 8 s.
- **WDTON fuse** ("watchdog always on", programmed = fuse 0): forces system reset mode, locks WDE=1 / WDIE=0.
- In normal mode the app must execute **WDR** before timeout or an interrupt/reset occurs.

### WDTCSR — Watchdog Timer Control and Status Register

Address (0x60).

| Bit | 7 WDIF | 6 WDIE | 5 WDP3 | 4 WDCE | 3 WDE | 2 WDP2 | 1 WDP1 | 0 WDP0 |
|---|---|---|---|---|---|---|---|---|
| Access | R/W | R/W | R/W | R/W | R/W | R/W | R/W | R/W |
| Init | 0 | 0 | 0 | 0 | X | 0 | 0 | 0 |

- **WDIF**: set on timeout when WDT in interrupt mode. Cleared by hardware when executing the interrupt vector, or by writing a logic one. Executed when SREG I-bit and WDIE set.
- **WDIE** (interrupt enable):
  - WDE=0 + WDIE=1 → interrupt mode: interrupt on timeout.
  - WDE=1 + WDIE=1 → interrupt and system reset mode: first timeout sets WDIF and executes interrupt; hardware clears WDIE and WDIF → WDT then goes to system reset mode. Re-set WDIE after each interrupt (not inside the ISR) to stay in interrupt+reset mode. If interrupt not executed before next timeout → system reset.
- **WDE**: overridden by WDRF in MCUSR — WDE always set while WDRF is set; clear WDRF first.
- **WDCE**: used in timed sequences to change WDE/prescaler; hardware clears it after 4 clock cycles.

### WDT mode configuration

| WDTON (1 = unprogrammed) | WDE | WDIE | Mode | Action on timeout |
|---|---|---|---|---|
| 1 | 0 | 0 | Stopped | None |
| 1 | 0 | 1 | Interrupt mode | Interrupt |
| 1 | 1 | 0 | System reset mode | Reset |
| 1 | 1 | 1 | Interrupt + system reset | Interrupt, then system reset mode |
| 0 | x | x | System reset mode | Reset |

### WDT timeout table (WDP3..0)

| WDP3 | WDP2 | WDP1 | WDP0 | Cycles | Typ. timeout @ 5.0 V |
|---|---|---|---|---|---|
| 0 | 0 | 0 | 0 | 2K (2048) | 16 ms |
| 0 | 0 | 0 | 1 | 4K | 32 ms |
| 0 | 0 | 1 | 0 | 8K | 64 ms |
| 0 | 0 | 1 | 1 | 16K | 0.125 s |
| 0 | 1 | 0 | 0 | 32K | 0.25 s |
| 0 | 1 | 0 | 1 | 64K | 0.5 s |
| 0 | 1 | 1 | 0 | 128K | 1.0 s |
| 0 | 1 | 1 | 1 | 256K | 2.0 s |
| 1 | 0 | 0 | 0 | 512K | 4.0 s |
| 1 | 0 | 0 | 1 | 1024K | 8.0 s |
| all others | | | | — | Reserved |

### Timed sequence to change WDE / prescaler (safe config)

1. In one operation, write logic one to **WDCE and WDE** (WDE=1 regardless of old value).
2. Within the next **4 clock cycles**, write the desired WDE and WDP values with WDCE cleared, in one operation.

Notes:
- Always clear WDRF and WDE in the init routine even if the WDT is unused (avoids eternal reset loop if WDT was accidentally enabled).
- Reset the watchdog (WDR) before changing WDP bits — switching to a shorter timeout can immediately time out.
- Turning off WDT: `cli; wdr; MCUSR &= ~(1<<WDRF); WDTCSR |= (1<<WDCE)|(1<<WDE); WDTCSR = 0; sei;` (interrupts disabled during sequence).

## 5. Interrupts (Ch 11)

- Each interrupt vector occupies **2 instruction words** (a `jmp`).
- Reset vector location is affected by BOOTRST fuse; interrupt vector start is affected by **IVSEL** in MCUCR.
- Global enable = SREG I-bit (`sei`/`cli`).

### Reset and interrupt vectors (default placement, BOOTRST=0, IVSEL=0)

| Vector # | Address (word) | Source | Definition |
|---|---|---|---|
| 1 | 0x0000 | RESET | External pin, power-on reset, brown-out reset, watchdog system reset |
| 2 | 0x0002 | INT0 | External interrupt request 0 |
| 3 | 0x0004 | INT1 | External interrupt request 1 |
| 4 | 0x0006 | PCINT0 | Pin change interrupt request 0 |
| 5 | 0x0008 | PCINT1 | Pin change interrupt request 1 |
| 6 | 0x000A | PCINT2 | Pin change interrupt request 2 |
| 7 | 0x000C | WDT | Watchdog timeout interrupt |
| 8 | 0x000E | TIMER2 COMPA | Timer/Counter2 compare match A |
| 9 | 0x0010 | TIMER2 COMPB | Timer/Counter2 compare match B |
| 10 | 0x0012 | TIMER2 OVF | Timer/Counter2 overflow |
| 11 | 0x0014 | TIMER1 CAPT | Timer/Counter1 capture event |
| 12 | 0x0016 | TIMER1 COMPA | Timer/Counter1 compare match A |
| 13 | 0x0018 | TIMER1 COMPB | Timer/Counter1 compare match B |
| 14 | 0x001A | TIMER1 OVF | Timer/Counter1 overflow |
| 15 | 0x001C | TIMER0 COMPA | Timer/Counter0 compare match A |
| 16 | 0x001E | TIMER0 COMPB | Timer/Counter0 compare match B |
| 17 | 0x0020 | TIMER0 OVF | Timer/Counter0 overflow |
| 18 | 0x0022 | SPI STC | SPI serial transfer complete |
| 19 | 0x0024 | USART RX | USART Rx complete |
| 20 | 0x0026 | USART UDRE | USART data register empty |
| 21 | 0x0028 | USART TX | USART Tx complete |
| 22 | 0x002A | ADC | ADC conversion complete |
| 23 | 0x002C | EE READY | EEPROM ready |
| 24 | 0x002E | ANALOG COMP | Analog comparator |
| 25 | 0x0030 | TWI | 2-wire serial interface |
| 26 | 0x0032 | SPM READY | Store program memory ready |

### Vector placement vs fuses

| BOOTRST (1 = unprogrammed) | IVSEL | Reset address | Interrupt vector start |
|---|---|---|---|
| 0 | 0 | 0x0000 | 0x0002 |
| 1 | 0 | 0x0000 | boot reset address + 0x0002 (2K-byte boot: 0x3C00) |
| 0 | 1 | 0x0000 | 0x0002 |
| 1 | 1 | boot reset address | boot reset address + 0x0002 |

### MCUCR — MCU Control Register (vector select bits)

Address 0x35 (0x55).

| Bit | 7 | 6 | 5 | 4 | 3 | 2 | 1 IVSEL | 0 IVCE |
|---|---|---|---|---|---|---|---|---|
| Name | Res | BODS* | BODSE* | PUD | Res | Res | Interrupt Vector Select | Interrupt Vector Change Enable |
| Access | R | R* | R* | R/W | R | R | R/W | R/W |
| Init | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |

*Not available on ATmega328P (bits reserved).

- **IVSEL=0**: interrupt vectors at start of flash; **IVSEL=1**: moved to beginning of boot section (start determined by BOOTSZ fuses).
- Changing IVSEL requires the timed sequence: (a) write IVCE=1; (b) within 4 cycles write desired IVSEL while writing IVCE=0. Interrupts are automatically disabled during this sequence (I-bit in SREG unaffected).
- If vectors are in the boot section and BLB02 is programmed, interrupts are disabled while executing from the application section (and vice versa with BLB12).

## 6. External Interrupts (Ch 12)

External interrupts are triggered by the **INT0/INT1** pins or any of the **PCINT23..0** pins. If enabled, they trigger **even when the pins are configured as outputs** (software interrupt feature).

- INT0/INT1: falling edge, rising edge, any logical change, or low level (EICRA sense bits).
- Level-triggered: triggers as long as pin is held low; level must be held until completion of the currently executing instruction.
- Edge detection requires the I/O clock (stopped in all sleep modes except Idle). Low-level interrupts are detected asynchronously → can wake the part from sleep modes other than Idle.
- Level-triggered wake-up from power-down: level must be held long enough for MCU start-up (tTOUT from SUT/CKSEL fuses) or no interrupt is generated.
- Pin-change interrupts are detected **asynchronously** → can wake from any sleep mode.

### Pin change interrupt groups

| Interrupt | Pins | Mask register | Enable bit (PCICR) | Flag (PCIFR) | Vector |
|---|---|---|---|---|---|
| PCI0 | PCINT7..0 | PCMSK0 (0x6B, all 8 bits) | PCIE0 (bit 0) | PCIF0 (bit 0) | PCINT0, 0x0006 |
| PCI1 | PCINT14..8 | PCMSK1 (0x6C, bits 6..0; bit 7 Res) | PCIE1 (bit 1) | PCIF1 (bit 1) | PCINT1, 0x0008 |
| PCI2 | PCINT23..16 | PCMSK2 (0x6D, all 8 bits) | PCIE2 (bit 2) | PCIF2 (bit 2) | PCINT2, 0x000A |

- Any enabled pin in the group toggling triggers the group interrupt. PCICR/PCIFR bits are cleared per datasheet bit definitions (PCIF cleared by hardware when the interrupt executes, or by writing a logic one).

### EICRA — External Interrupt Control Register A

Address (0x69).

| Bit | 7..4 | 3 ISC11 | 2 ISC10 | 1 ISC01 | 0 ISC00 |
|---|---|---|---|---|---|
| Access | R (0) | R/W | R/W | R/W | R/W |
| Init | 0 | 0 | 0 | 0 | 0 |

Sense control (identical for INT0 and INT1):

| ISCn1 | ISCn0 | Trigger |
|---|---|---|
| 0 | 0 | Low level |
| 0 | 1 | Any logical change |
| 1 | 0 | Falling edge |
| 1 | 1 | Rising edge |

- Pin value is sampled before edge detection. Edge/toggle: pulses longer than one clock period generate an interrupt; shorter pulses not guaranteed.

### EIMSK — External Interrupt Mask Register

Address 0x1D (0x3D). Bit 1 = INT1 enable, bit 0 = INT0 enable; bits 7..2 reserved (read 0). Enable requires SREG I-bit set.

### EIFR — External Interrupt Flag Register

Address 0x1C (0x3C). Bit 1 = INTF1, bit 0 = INTF0; bits 7..2 reserved. Set by edge/logic change on the pin; cleared by hardware when the interrupt executes, or by writing a logic one. Always cleared when the pin is configured as level interrupt.

### PCICR — Pin Change Interrupt Control Register

Address (0x68).

| Bit | 7..3 | 2 PCIE2 | 1 PCIE1 | 0 PCIE0 |
|---|---|---|---|---|
| Access | R (0) | R/W | R/W | R/W |
| Init | 0 | 0 | 0 | 0 |

PCIE2/1/0 enable pin change interrupt 2/1/0 (with SREG I-bit); the individual pins are selected by PCMSK2/PCMSK1/PCMSK0.

### PCIFR — Pin Change Interrupt Flag Register

Address 0x1B (0x3B). Bit 2 PCIF2, bit 1 PCIF1, bit 0 PCIF0; bits 7..3 reserved. Set when any enabled pin in the group changes; cleared by hardware when the interrupt executes or by writing a logic one.

### PCMSK0/1/2 — Pin Change Mask Registers

| Register | Address | Bits | Mapping |
|---|---|---|---|
| PCMSK0 | (0x6B) | 7..0 = PCINT7..PCINT0 | one enable bit per pin |
| PCMSK1 | (0x6C) | 6..0 = PCINT14..PCINT8; bit 7 reserved | one enable bit per pin |
| PCMSK2 | (0x6D) | 7..0 = PCINT23..PCINT16 | one enable bit per pin |

A pin's change interrupt fires only if its PCMSK bit is set **and** the corresponding PCIE bit in PCICR is set (and SREG I-bit). Initial value 0x00 for all.

### PCINT timing

Pin change detection samples the pin into `pin_lat` on the I/O clock, synchronizes (`pin_sync`, `pcint_sync`), and sets PCIF (`pcint_setflag`) when the synchronized value differs and the pin is enabled in PCMSK(x) — i.e. detection is asynchronous with a 2-clock synchronizer path; the flag is set on a detected change.

## Practical notes for this project

- switchctrl uses WDTO_2S watchdog (`wdt_reset()` in main loop) — 2 s timeout ≈ WDP2..0 = 101 (128K cycles, 2.0 s typ @ 5 V) — plus the WDTON-style safe sequence if reconfiguring.
- Reset source identification: read MCUSR early, then clear; PORF is the only flag not cleared by power-on reset itself.
- RS485 UART receive (if using pin-change-based RX detection): PCINT is asynchronous and works from any sleep mode, unlike edge-triggered INT0/INT1.