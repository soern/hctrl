# ATmega328P — System Clock and Power Management

> **Source PDF:** `~/tmp/Atmel-7810-Automotive-Microcontrollers-ATmega328P_Datasheet.pdf` (Atmel/Microchip ATmega328P datasheet, doc id 7810D–AVR–01/15)

Source: Atmel-7810 ATmega328P Datasheet, 7810D–AVR–01/15, Chapters 8 "System Clock and Clock Options" (pp. 24–33) and 9 "Power Management and Sleep Modes" (pp. 34–39).

## 8. Clock systems and distribution

Clock domains (halted selectively by sleep modes to save power):

| Clock | Feeds | Notes |
|---|---|---|
| clkCPU | Register file, status register, stack/data memory | Halting stops core operation |
| clkI/O | Most I/O: Timer/Counters, SPI, USART, external interrupts | Some interrupts detected by asynchronous logic (work even when halted); USI start detection async; TWI address recognition in all sleep modes |
| clkFLASH | Flash interface | Usually active with clkCPU |
| clkASY | Asynchronous Timer/Counter2 | Runs from external clock or 32.768 kHz crystal; real-time counting during sleep |
| clkADC | ADC | Dedicated domain; halting CPU/I/O clocks reduces digital noise |

## Clock sources (selected by CKSEL3..0 fuse; "1" = unprogrammed, "0" = programmed)

| Clock source | CKSEL3..0 | Frequency range | Notes |
|---|---|---|---|
| Low power crystal oscillator | 1111–1000 (CKSEL3..1) | 0.4–0.9 MHz (resonator only), 0.9–3.0 MHz, 3.0–8.0 MHz, 8.0–16.0 MHz | CKSEL3..1 selects range; XTAL1/XTAL2, C1=C2 (12–22 pF for ≥0.9 MHz). Lowest power, reduced XTAL2 swing |
| Full swing crystal oscillator | 0111–0110 | 0.4–16 MHz (preliminary/TBD); C1=C2 12–22 pF | Rail-to-rail XTAL2; drives other clock inputs, noisy environments; only VCC = 2.7–5.5 V; higher current than low power |
| Low frequency crystal oscillator | 0101 / 0100 | 32.768 kHz watch crystal | Shares TOSC pins with XTAL; internal ~6 pF load per TOSC pin; C = 2·CL − CS; max ESR 75 kΩ (6.5 pF CL) / 65 kΩ (9 pF) / 30 kΩ (12.5 pF) |
| Calibrated internal RC oscillator | 0010 | 8.0 MHz nominal (voltage/temp dependent, OSCCAL-trimmable) | **Default factory option**; no external components; watchdog oscillator still used for WDT + reset time-out even when selected |
| 128 kHz internal RC oscillator | 0011 | 128 kHz (nominal at 3 V, 25 °C) | Low power |
| External clock | 0000 | 0–16 MHz | Driven on XTAL1 (XTAL2 unconnected); frequency changes >2% between cycles are unsafe — hold in reset during changes |

Default shipping configuration: CKSEL = 0010 (internal RC 8 MHz), SUT = 10 (max start-up, time-out enabled), CKDIV8 programmed → **1.0 MHz system clock**.

### Clock startup (SUT fuses + CKSEL)

Any source needs sufficient VCC and a minimum number of oscillation cycles before the clock is considered stable.

Reset time-out delay (watchdog-oscillator timed, from reset release), Table 8-2:

| Number of WDT-osc cycles | Typ time @ 5.0 V | Typ time @ 3.0 V | Selected by |
|---|---|---|---|
| 0 | 0 ms | 0 ms | SUT = 11 |
| 512 | 4.1 ms | 4.3 ms | SUT = 01 |
| 8 K (8192) | 65 ms | 69 ms | SUT = 00 |

Recommended oscillator start-up time: 6 cycles (external clock) to 32 K cycles (low frequency crystal). On reset: delay + start-up time. From power-save/power-down: VCC assumed stable, only start-up time. A BOD circuit is recommended if the time-out delay is disabled.

### Start-up time tables per source

Low power & full swing crystal (identical, Tables 8-4 / 8-6; CKSEL0 + SUT1..0):

| CKSEL0 | SUT1..0 | Condition | Start-up from Pdown/Psave | Extra delay from reset (5 V) |
|---|---|---|---|---|
| 0 | 00 | Resonator, fast rising power | 258 CK | 14 CK + 4.1 ms |
| 0 | 01 | Resonator, slowly rising power | 258 CK | 14 CK + 65 ms |
| 0 | 10 | Resonator, BOD enabled | 1 K CK | 14 CK |
| 0 | 11 | Resonator, fast rising power | 1 K CK | 14 CK + 4.1 ms |
| 1 | 00 | Resonator, slowly rising power | 1 K CK | 14 CK + 65 ms |
| 1 | 01 | Crystal, BOD enabled | 16 K CK | 14 CK |
| 1 | 10 | Crystal, fast rising power | 16 K CK | 14 CK + 4.1 ms |
| 1 | 11 | Crystal, slowly rising power | 16 K CK | 14 CK + 65 ms |

Low frequency (32.768 kHz) crystal, CKSEL3..0 = 0100, SUT1..0:

| SUT1..0 | Condition | Start-up from Pdown/Psave | Extra delay from reset (5 V) |
|---|---|---|---|
| 00 | Fast rising power or BOD enabled | 1 K CK | 4 CK |
| 01 | Slowly rising power | 32 K CK | 4 CK + 4.1 ms |
| 10 | Stable frequency at start-up | 32 K CK | 4 CK + 65 ms |
| 11 | Reserved | — | — |

Internal calibrated RC, CKSEL3..0 = 0010, SUT1..0:

| SUT1..0 | Condition | Start-up from Pdown/Psave | Extra delay from reset (5 V) |
|---|---|---|---|
| 00 | BOD enabled | 6 CK | 14 CK |
| 01 | Fast rising power | 6 CK | 14 CK + 4.1 ms |
| 10 | Slowly rising power | 6 CK | 14 CK + 65 ms¹ |
| 11 | Reserved | — | — |

¹ With RSTDISBL programmed, increased to 14 CK + 4.1 ms so programming mode can be entered.

128 kHz internal, CKSEL3..0 = 0011, SUT1..0:

| SUT1..0 | Condition | Start-up from Pdown/Psave | Extra delay from reset |
|---|---|---|---|
| 00 | BOD enabled | 6 CK | 14 CK |
| 01 | Fast rising power | 6 CK | 14 CK + 4 ms |
| 10 | Slowly rising power | 6 CK | 14 CK + 64 ms |
| 11 | Reserved | — | — |

External clock, CKSEL3..0 = 0000, SUT1..0:

| SUT1..0 | Condition | Start-up from Pdown/Psave | Extra delay from reset (5 V) |
|---|---|---|---|
| 00 | BOD enabled | 6 CK | 14 CK |
| 01 | Fast rising power | 6 CK | 14 CK + 4.1 ms |
| 10 | Slowly rising power | 6 CK | 14 CK + 65 ms |
| 11 | Reserved | — | — |

## Clock output, Timer/Counter oscillator

- **CKOUT fuse**: outputs the system clock on the CLKO pin (any source, incl. internal RC; output during reset too; overrides normal pin function; divided clock if prescaler used).
- **TOSC1/TOSC2 shared with XTAL1/XTAL2.** Using the low-frequency crystal as Timer/Counter2 async clock requires the system clock to be ≥4× the oscillator frequency — practically, Timer/Counter oscillator only usable when the internal RC is the system clock. An external clock can be applied to TOSC1 by setting EXTCLK in ASSR to 1.

## System clock prescaler (CLKPR)

Divides the system clock (clkI/O, clkADC, clkCPU, clkFLASH) to save power; glitch-free switching; usable with all clock sources. Division factors 1–256 (Table 8-16):

| CLKPS3..0 | Factor | CLKPS3..0 | Factor |
|---|---|---|---|
| 0000 | 1 | 1000 | 256 |
| 0001 | 2 | 1001–1111 | Reserved |
| 0010 | 4 | | |
| 0011 | 8 | | |
| 0100 | 16 | | |
| 0101 | 32 | | |
| 0110 | 64 | | |
| 0111 | 128 | | |

Write procedure (timed sequence): (1) write CLKPCE=1, all other CLKPR bits 0; (2) within 4 cycles write the desired CLKPS value with CLKPCE=0. CLKPCE is cleared by hardware 4 cycles after being written or when CLKPS is written. **Disable interrupts** during the change. CKDIV8 fuse sets the reset value of CLKPS: unprogrammed → 0000 (÷1), programmed → 0011 (÷8).

## Register descriptions (Ch. 8)

### OSCCAL — Oscillator Calibration Register (I/O 0x66)

| Bit | 7 | 6 | 5 | 4 | 3 | 2 | 1 | 0 |
|---|---|---|---|---|---|---|---|---|
| Field | CAL7 | CAL6 | CAL5 | CAL4 | CAL3 | CAL2 | CAL1 | CAL0 |
| R/W | R/W | R/W | R/W | R/W | R/W | R/W | R/W | R/W |
| Initial | device-specific calibration value |

- Factory calibration auto-loaded at reset. CAL7 selects frequency range (0 = lowest, 1 = highest; ranges overlap — 0x7F > 0x80); CAL6..0 tune within range (0x00 lowest … 0x7F highest).
- Trim range per Table 28-1 (p. 260); calibration beyond it not guaranteed.
- This oscillator times EEPROM/flash writes: if writing EEPROM/flash, do not calibrate above 8.8 MHz or writes may fail.

### CLKPR — Clock Prescale Register (I/O 0x61)

| Bit | 7 | 6 | 5 | 4 | 3 | 2 | 1 | 0 |
|---|---|---|---|---|---|---|---|---|
| Field | CLKPCE | – | – | – | CLKPS3 | CLKPS2 | CLKPS1 | CLKPS0 |
| R/W | R/W | R | R | R | R/W | R/W | R/W | R/W |
| Initial | 0 | 0 | 0 | 0 | CLKPR-dependent (reset value from CKDIV8 fuse) |

---

## 9. Power management and sleep modes

Enter any sleep mode: set SE in SMCR and execute `SLEEP`; SM2..0 in SMCR selects the mode. On interrupt wake-up: halted 4 cycles + start-up time, interrupt routine runs, execution resumes after the SLEEP instruction; register file/SRAM unaltered. Reset during sleep wakes MCU to reset vector.

### Sleep mode comparison (Table 9-1)

Clock domains (✓ = running, ✗ = halted):

| Mode | clkCPU | clkFLASH | clkI/O | clkADC | clkASY | Timer2 (async) | Main osc. | Timer osc. |
|---|---|---|---|---|---|---|---|---|
| Idle | ✗ | ✗ | ✓ | ✓ | ✓² | ✓² | ✓ | ✓ |
| ADC Noise Reduction | ✗ | ✗ | ✗ | ✓ | ✓² | ✓² | ✓ | ✓ |
| Power-down | ✗ | ✗ | ✗ | ✗ | ✓² | ✓² | ✗ | ✗ |
| Power-save | ✗ | ✗ | ✗ | ✗ | ✓² | ✓² or ✓ (sync or async) | ✗ | ✗³ |
| Standby¹ | ✗ | ✗ | ✗ | ✗ | ✓² | ✓² | ✓ | ✓ |
| Extended Standby¹ | ✗ | ✗ | ✗ | ✗ | ✓² | ✓² or ✓ | ✓ | ✓ |

¹ Standby/Extended Standby only recommended with external crystal/resonator. ² Only if Timer/Counter2 runs in asynchronous mode. ³ If Timer/Counter2 uses synchronous clock in power-save, that clock runs (Timer2 only).

Wake-up sources and peripheral activity:

| Mode | INT1/INT0/pin change | TWI address match | SPM/EEPROM ready | ADC | WDT | Notes |
|---|---|---|---|---|---|---|
| Idle | ✓ | ✓ | ✓ | ✓ | ✓ | SPI, USART, analog comparator, 2-wire interface, all Timers, interrupt system keep running; ADC conversion auto-starts if enabled; comparator can be powered down via ACD bit (ACSR) |
| ADC Noise Reduction | level interrupts only | ✓ | ✓ | ✓ | ✓ | clkI/O halted → better ADC noise environment; higher resolution; conversion auto-starts |
| Power-down | level interrupts only (level must be held) | ✓ | ✓ | ✗ | ✓ | All generated clocks stopped; wake-up delay lets clock restart/stabilize (per CKSEL/SUT start-up times) |
| Power-save | level interrupts only | ✓ | ✓ | ✗ | ✓ | Same as power-down plus Timer/Counter2 wake-up (overflow/compare via TIMSK2 + SREG-I); prefer power-down if Timer2 unused |
| Standby | level interrupts only | ✓ | ✓ | ✗ | ✓ | Oscillator kept running; wakes in **6 clock cycles** |
| Extended Standby | level interrupts only | ✓ | ✓ | ✗ | ✓ | Same as power-save + oscillator kept running; wakes in **6 clock cycles** |

Waking also possible from external reset, watchdog system reset, brown-out reset in all modes. BOD disable ability: disabled by software in sleep modes (see BODS/BODSE below) — see Table 9-1 in the datasheet for the per-mode disable flags.

### BOD disable (MCUCR: BODS bit 6, BODSE bit 5)

- If BOD is enabled by BODLEVEL fuses it monitors VCC during sleep. Software can disable it in relevant sleep modes (power consumption then equals fuse-globally-disabled BOD).
- Timed sequence: set BODS=1 and BODSE=1; then within 4 clock cycles set BODS=1 and BODSE=0. BODS is active 3 cycles after being set, auto-cleared after 3 cycles; a SLEEP must be executed while BODS is active.
- BOD turns off immediately after entering sleep; **automatically re-enabled on wake-up**.
- Wake-up time with BOD disabled: ~60 µs (ensures BOD is working before code continues). Default: BODS=0 (BOD active).

### Minimizing power consumption

- Use sleep modes as much as possible; select the mode with fewest running functions; disable everything unused.
- **ADC**: stays enabled in all sleep modes if enabled — disable before sleeping (PRADC/ADCSRA). Turning off/on extends the next conversion.
- **Analog comparator**: disable in Idle (if unused) and in ADC Noise Reduction; auto-disabled in other sleep modes — except if it uses the internal voltage reference, which then stays enabled (disable comparator in all sleep modes then).
- **BOD**: if unused, turn off; when fuse-enabled it runs in all sleep modes and dominates deeper-sleep current.
- **Internal voltage reference**: enabled only while needed (BOD, comparator, ADC); allow start-up time before use if kept off.
- **Watchdog**: if unused, turn off; when enabled it always runs and dominates deeper-sleep current.
- **Port pins**: configure for minimum power before sleep; never drive resistive loads; when clkI/O and clkADC are stopped the input buffers are disabled (except pins needed for wake-up detection); floating inputs or inputs near VCC/2 draw excess current — disable digital input buffers for analog pins via DIDR0/DIDR1.
- **On-chip debug (DWEN fuse)**: keeps the main clock source enabled in sleep — significant drain in deep sleep modes.

### PRR — Power Reduction Register (I/O 0x64)

Stops the clock to individual peripherals (state frozen; registers inaccessible; peripheral should be disabled before stopping its clock; waking by clearing the bit restores prior state). Useful in Idle and active mode; in other sleep modes clocks are already stopped.

| Bit | 7 | 6 | 5 | 4 | 3 | 2 | 1 | 0 |
|---|---|---|---|---|---|---|---|---|
| Field | PRTWI | PRTIM2 | PRTIM0 | – | PRTIM1 | PRSPI | PRUSART0 | PRADC |
| R/W | R/W | R/W | R/W | R | R/W | R/W | R/W | R/W |
| Initial | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |

- **PRTWI** (7): shuts down TWI (stop clock); re-initialize TWI on wake-up.
- **PRTIM2** (6): shuts down Timer/Counter2 in synchronous mode (AS2=0); operation resumes like before when enabled again.
- **PRTIM0** (5): shuts down Timer/Counter0.
- **Bit 4**: reserved, reads zero.
- **PRTIM1** (3): shuts down Timer/Counter1.
- **PRSPI** (2): shuts down SPI; do not set when using debugWIRE; re-initialize on wake-up.
- **PRUSART0** (1): shuts down USART0; re-initialize on wake-up.
- **PRADC** (0): shuts down ADC — must be disabled first; analog comparator cannot use the ADC input MUX while ADC is shut down.

### SMCR — Sleep Mode Control Register (I/O 0x33, 0x53 in some revisions)

| Bit | 7 | 6 | 5 | 4 | 3 | 2 | 1 | 0 |
|---|---|---|---|---|---|---|---|---|
| Field | – | – | – | – | SM2 | SM1 | SM0 | SE |
| R/W | R | R | R | R | R/W | R/W | R/W | R/W |
| Initial | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |

| SM2 SM1 SM0 | Sleep mode |
|---|---|
| 0 0 0 | Idle |
| 0 0 1 | ADC Noise Reduction |
| 0 1 0 | Power-down |
| 0 1 1 | Power-save |
| 1 0 0 | Reserved |
| 1 0 1 | Reserved |
| 1 1 0 | Standby (external crystal/resonator recommended) |
| 1 1 1 | External Standby (external crystal/resonator recommended) |

- **SE** (bit 0): must be 1 for SLEEP to take effect. Recommended: set SE just before `SLEEP`, clear immediately after wake-up.
- Bits 7..4 reserved, read zero.

### MCUCR — MCU Control Register (I/O 0x35, 0x55 in some revisions)

| Bit | 7 | 6 | 5 | 4 | 3 | 2 | 1 | 0 |
|---|---|---|---|---|---|---|---|---|
| Field | – | BODS | BODSE | PUD | – | – | IVSEL | IVCE |
| R/W | R | R/W | R/W | R/W | – | – | R/W | R/W |
| Initial | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |

(BODS/BODSE semantics above in "BOD disable".)