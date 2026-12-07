# ATmega328P condensed datasheet references

Condensed extracts of the Atmel/Microchip ATmega328P datasheet
(`~/tmp/Atmel-7810-Automotive-Microcontrollers-ATmega328P_Datasheet.pdf`,
doc id **7810D–AVR–01/15**, 294 pages; PDF page numbers == printed page numbers).

These markdown files exist so future coding agents can consult chip facts
(register tables, bit meanings, timing, formulas) without re-reading the PDF.
They are faithful condensations: prose and long code examples are dropped,
register/bit tables and key numbers are kept. Where the datasheet itself is
ambiguous or contradictory, the extract flags it.

| File | Datasheet chapters | Pages |
|---|---|---|
| `01_cpu_core_and_memory.md` | 3–7 (core, SREG, memories, I/O map), 30 (register summary), 31 (instruction set) | 8–23, 275–284 |
| `02_clock_and_power.md` | 8 (clock sources, OSCCAL, CLKPR), 9 (sleep modes, PRR) | 24–39 |
| `03_reset_interrupts.md` | 10 (reset, POR/BOD/WDT), 11 (interrupts, vector table), 12 (EXT int, PCINT) | 40–57 |
| `04_gpio_ports.md` | 1 (pin config/descriptions), 13 (I/O ports, alternate functions) | 3–5, 58–73 |
| `05_timer0_and_timer2.md` | 14 (Timer/Counter0 + PWM), 16 (prescalers), 17 (Timer/Counter2, async) | 74–88, 114–134 |
| `06_timer1.md` | 15 (16-bit Timer/Counter1, input capture, all WGM modes) | 89–113 |
| `07_adc_and_analog_comparator.md` | 22 (analog comparator), 23 (ADC, references, temp sensor) | 202–220 |
| `08_spi.md` | 18 (SPI), 20 (USART in SPI Master Mode / MSPIM) | 135–142, 166–172 |
| `09_usart.md` | 19 (USART0: baud rates, frame formats, TX/RX, errors, MPCM) | 143–165 |
| `10_twi.md` | 21 (2-wire Serial Interface / I²C, full TWSR status codes) | 173–201 |
| `11_fuse_settings_and_programming.md` | 24 (debugWIRE), 25 (SPM self-programming), 26 (boot loader RWW), 27 (lock/fuse bits, signatures, ISP, parallel prog.) | 221–257 |
| `12_electrical_characteristics_and_errata.md` | 28 (electrical characteristics), 29 (typical chars), 32–33 (ordering/packaging), 34 (errata — none for rev D) | 258–274, 285–288 |

Not extracted: Ch 2 (block-diagram overview) — purely visual.