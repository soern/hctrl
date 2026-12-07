# ATmega328P — Electrical Characteristics, Typical Characteristics, Ordering/Packaging, Errata

> **Source PDF:** `~/tmp/Atmel-7810-Automotive-Microcontrollers-ATmega328P_Datasheet.pdf` (Atmel/Microchip ATmega328P datasheet, doc id 7810D–AVR–01/15)

Source: Atmel-7810 ATmega328P Datasheet, 7810D–AVR–01/15, Chapters 28 "Electrical Characteristics" (pp. 258–267), 29 "Typical Characteristics" (pp. 268–274), 32 "Ordering Information" (p. 285), 33 "Packaging Information" (pp. 286–287), 34 "Errata" (p. 288). All characteristics based on automotive-process silicon.

## 28. Electrical characteristics

### 28.1 Absolute maximum ratings

Stress ratings only; functional operation beyond them is not implied.

| Parameter | Min | Max | Unit |
|---|---|---|---|
| Operating temperature | –55 | +125 | °C |
| Storage temperature | –65 | +150 | °C |
| Voltage on any pin except RESET w.r.t. ground | –0.5 | VCC + 0.5 | V |
| Voltage on RESET w.r.t. ground | –0.5 | +13.0 | V |
| Maximum operating voltage | | 6.0 | V |
| DC current per I/O pin | | 40.0 | mA |
| DC current VCC and GND pins | | 200.0 | mA |
| Injection current at VCC = 0V | ±5.0 | | mA |
| Injection current at VCC = 5V | ±1.0 | | mA |

Note: maximum current per port = ±30 mA.

### 28.2 DC characteristics — I/O (TA = –40°C to +125°C, VCC = 2.7–5.5V)

| Parameter | Condition | Symbol | Min | Max | Unit |
|---|---|---|---|---|---|
| Input low, except XTAL1/RESET | VCC = 2.7–5.5V | VIL | –0.5 | 0.3·VCC | V |
| Input high, except XTAL1/RESET | VCC = 2.7–5.5V | VIH | 0.6·VCC | VCC + 0.5 | V |
| Input low, XTAL1 | VCC = 2.7–5.5V | VIL1 | –0.5 | 0.1·VCC | V |
| Input high, XTAL1 | VCC = 2.7–5.5V | VIH1 | 0.7·VCC | VCC + 0.5 | V |
| Input low, RESET | VCC = 2.7–5.5V | VIL2 | –0.5 | 0.1·VCC | V |
| Input high, RESET | VCC = 2.7–5.5V | VIH2 | 0.9·VCC | VCC + 0.5 | V |
| Output low | IOL = 20mA, VCC = 5V | VOL | | 0.8 | V |
| Output low | IOL = 5mA, VCC = 3V | VOL | | 0.5 | V |
| Output high | IOH = –20mA, VCC = 5V | VOH | 4.1 | | V |
| Output high | IOH = –10mA, VCC = 3V | VOH | 2.3 | | V |
| Input leakage, I/O pin low | VCC = 5.5V | IIL | | 1 | µA |
| Input leakage, I/O pin high | VCC = 5.5V | IIH | | 1 | µA |
| Reset pull-up resistor | | RRST | 30 | 60 | kΩ |
| I/O pin pull-up resistor | | RPU | 20 | 50 | kΩ |
| Analog comparator input offset voltage | 0.4V < Vin < Vcc–0.5 (abs value) | VACIO | | 10 | mV |
| Analog comparator input leakage | Vin = VCC/2, VCC = 5V | IACLK | –50 | +50 | nA |

"Max" for VIL = highest value guaranteed read as low; "Min" for VIH = lowest value guaranteed read as high.

Current limits (per-port sums, exceeding test conditions voids VOL/VOH specs):
- Sink: IOL sum ≤ 100 mA per group — {C0–C5}, {B0–B5, D5–D7, XTAL1, XTAL2}, {D0–D4} (test conditions: 20 mA @ 5V, 10 mA @ 3V).
- Source: IOH sum ≤ 150 mA per group — {C0–C5, D0–D4}, {B0–B5, D5–D7, XTAL1, XTAL2} (test conditions: 20 mA @ 5V, 10 mA @ 3V).

### 28.3 Supply current (ICC)

| Mode / condition | Typ | Max | Unit |
|---|---|---|---|
| Active 4MHz, VCC = 3V | 1.5 | 2.4 | mA |
| Active 8MHz, VCC = 5V | 5.2 | 10 | mA |
| Active 16MHz, VCC = 5V | 9.2 | 14 | mA |
| Idle 4MHz, VCC = 3V | 0.25 | 0.6 | mA |
| Idle 8MHz, VCC = 5V | 1.0 | 1.6 | mA |
| Idle 16MHz, VCC = 5V | 1.9 | 2.8 | mA |
| Power-down, WDT enabled, VCC = 3V | | 44 | µA |
| Power-down, WDT enabled, VCC = 5V | | 66 | µA |
| Power-down, WDT disabled, VCC = 3V | | 40 | µA |
| Power-down, WDT disabled, VCC = 5V | | 60 | µA |

Values with "Minimizing Power Consumption" (§9.10) enabled (0xFF). Typ at 25°C. Power-down values include input leakage.

### 28.4 Speed grades

Figure 28-1 (Maximum Frequency): safe operating area up to **16 MHz** at VCC ≥ 4.5V (up to 5.5V); up to **8 MHz** in the 2.7V–4.5V region. (Only the 16 MHz / 2.7–5.5V automotive grade is ordered — see §32.)

### 28.5 Clock characteristics

Calibrated internal 8.0 MHz RC oscillator accuracy (Table 28-1):

| VCC | Temperature | Calibration accuracy |
|---|---|---|
| 3V | 25°C | ±2% |
| 2.7V to 5.5V | –40°C to +125°C | ±14% |

Watchdog oscillator (Table 28-2): Fwdt = 76 / 128 (typ) / 180 kHz at Vcc = 2.7–5.5V.

External clock drive (Table 28-3), VCC = 2.7–5.5V / 4.5–5.5V:

| Parameter | Symbol | 2.7–5.5V min–max | 4.5–5.5V min–max | Unit |
|---|---|---|---|---|
| Oscillator frequency | 1/tCLCL | 0–8 | 0–16 | MHz |
| High time | tCHCX | –50 | –25 | ns |
| Low time | tCLCX | –50 | –25 | ns |
| Rise time | tCLCH | –1.6 | –0.5 | ns |
| Fall time | tCHCL | –1.6 | –0.5 | ns |
| Change in period cycle-to-cycle | tCLCL | 2 | 2 | % |

### 28.6 System and reset characteristics

Table 28-4 (reset, brown-out and internal voltage):

| Parameter | Condition | Symbol | Min | Typ | Max | Unit |
|---|---|---|---|---|---|---|
| Brown-out detector hysteresis | | VHYST | | 80 | | mV |
| Bandgap reference voltage | VCC = 5V | VBG | 1.0 | 1.1 | 1.2 | V |

BODLEVEL fuse coding (Table 28-5):

| BODLEVEL 2:0 | Min VBOT | Typ VBOT | Max VBOT | Unit |
|---|---|---|---|---|
| 111 | BOD disabled | | | |
| 110 | Reserved | | | |
| 101 | 2.5 | 2.7 | 2.9 | V |
| 100 | 4.0 | 4.3 | 4.6 | V |
| 011 / 010 / 001 / 000 | Reserved | | | |

Note: VBOT may be below nominal minimum operating voltage on some devices; such devices are production-tested down to VCC = VBOT (tested with BODLEVEL = 100 and 101), guaranteeing brown-out reset before correct operation is no longer guaranteed.

### 28.7 SPI timing (Table 28-6)

| # | Description | Mode | Min | Typ | Max |
|---|---|---|---|---|---|
| 1 | SCK period | Master | See Table 18-5 (p. 141) | | |
| 2 | SCK high/low | Master | | 50% duty cycle | |
| 3 | Rise/fall time | Master | | | 3.6 ns |
| 4 | Setup | Master | | | 10 ns |
| 5 | Hold | Master | | | 10 ns |
| 6 | Out to SCK | Master | | | 0.5·tsck |
| 7 | SCK to out | Master | | | 10 ns |
| 8 | SCK to out high | Master | | | 10 ns |
| 9 | SS low to out | Slave | | | 15 ns |
| 10 | SCK period | Slave | 4·tck | | |
| 11 | SCK high/low | Slave | 2·tck | | |
| 12 | Rise/fall time | Slave | | | 1600 ns |
| 13 | Setup | Slave | 10 | | |
| 14 | Hold | Slave | tck | | |
| 15 | SCK to out | Slave | | | 15 ns |
| 16 | SCK to SS high | Slave | | 20 | |
| 17 | SS high to tri-state | Slave | | | 10 ns |
| 18 | SS low to SCK | Slave | 20 | | |

Note: in SPI programming mode the minimum SCK high/low period is 2·tCLCL for fCK < 12 MHz, 3·tCLCL for fCK > 12 MHz.

### 28.8 2-wire (TWI/I²C) interface (Table 28-7)

The ATmega328P TWI meets or exceeds these bus requirements; marked (1) params are characterized, not 100% tested.

| Parameter | Condition | Symbol | Min | Max | Unit |
|---|---|---|---|---|---|
| Input low voltage | | VIL | –0.5 | 0.3·VCC | V |
| Input high voltage | | VIH | 0.7·VCC | VCC + 0.5 | V |
| Schmitt trigger hysteresis | | Vhys | 0.05·VCC | | V |
| Output low voltage | 3mA sink | VOL | 0 | 0.4 | V |
| Rise time, SDA and SCL | 10pF < Cb < 400pF | tr | 20 + 0.1·Cb | 300 | ns |
| Fall time VIHmin→VILmax | 10pF < Cb < 400pF | tof | 20 + 0.1·Cb | 250 | ns |
| Spike suppression | required for fSCL > 100kHz | tSP | 0 | 50 | ns |
| Input current per I/O pin | 0.1VCC < Vi < 0.9VCC | Ii | –10 | 10 | µA |
| Capacitance per I/O pin | | Ci | | 10 | pF |
| SCL clock frequency | fCK > max(16·fSCL, 250kHz) | fSCL | 0 | 400 | kHz |

Bus timing (Rp = pull-up resistor value, Cb = bus line capacitance in pF):

| Parameter | Symbol | fSCL ≤ 100kHz | fSCL > 100kHz | Unit |
|---|---|---|---|---|
| Pull-up resistor value | Rp | (VCC–0.4)/3mA × 1000ns/Cb | (VCC–0.4)/3mA × 300ns/Cb | Ω |
| Hold time (repeated) START | tHD;STA | 4.0 | 0.6 | µs |
| Low period of SCL | tLOW | 4.7 | 1.3 | µs |
| High period of SCL | tHIGH | 4.0 | 0.6 | µs |
| Setup time repeated START | tSU;STA | 4.7 | 0.6 | µs |
| Data hold time | tHD;DAT | 0 (min), 3.45 max | 0 (min), 0.9 max | µs |
| Data setup time | tSU;DAT | 250 | 100 | ns |
| Setup time STOP | tSU;STO | 4.0 | 0.6 | µs |
| Bus free time STOP→START | tBUF | 4.7 | 1.3 | µs |

### 28.9 ADC characteristics (Table 28-8)

| Parameter | Condition | Symbol | Min | Typ | Max | Unit |
|---|---|---|---|---|---|---|
| Resolution | –40°C–+125°C, 2.70–5.50V, ADC clock = 200kHz | | | 10 | | bits |
| Absolute accuracy | Vcc = 4.0V, VREF = 4.0V | TUE | | 2.2 | 3.5 | LSB |
| Integral nonlinearity | Vcc = 4.0V, VREF = 4.0V | INL | | 0.6 | 1.5 | LSB |
| Differential nonlinearity | Vcc = 4.0V, VREF = 4.0V | DNL | | 0.3 | 0.7 | LSB |
| Gain error | Vcc = 4.0V, VREF = 4.0V | | –3.5 | | +3.5 | LSB |
| Offset error | Vcc = 4.0V, VREF = 4.0V | | –3.5 | | +3.5 | LSB |
| Clock frequency | | | 50 | | 200 | kHz |
| Analog supply voltage | | AVCC | Vcc – 0.3 | | Vcc + 0.3 | V |
| Reference voltage | | VREF | 1.0 | | AVCC | V |
| Input voltage | | Vin | GND | | VREF | V |
| Internal voltage reference | Vcc = 5V | Vint | 1.0 | 1.1 | 1.2 | V |
| Reference input resistance | | Rref | 22.4 | 32 | 41.6 | kΩ |
| Analog input resistance | | Rain | | 100 | | MΩ |

### 28.10 Parallel programming characteristics (Table 28-9, VCC = 5V ±10%)

| Parameter | Symbol | Min | Typ | Max | Unit |
|---|---|---|---|---|---|
| Programming enable voltage | VPP | 11.5 | | 12.5 | V |
| Programming enable current | IPP | | | 250 | µA |
| Data/control valid before XTAL1 high | tDVXH | | | 67 | ns |
| XTAL1 low to XTAL1 high | tXLXH | | | 200 | ns |
| XTAL1 pulse width high | tXHXL | | | 150 | ns |
| Data/control hold after XTAL1 low | tXLDX | | | 67 | ns |
| XTAL1 low to WR low | tXLWL | 0 | | | ns |
| XTAL1 low to PAGEL high | tXLPH | 0 | | | ns |
| PAGEL low to XTAL1 high | tPLXH | | | 150 | ns |
| BS1 valid before PAGEL high | tBVPH | | | 67 | ns |
| PAGEL pulse width high | tPHPL | | | 150 | ns |
| BS1 hold after PAGEL low | tPLBX | | | 67 | ns |
| BS2/1 hold after WR low | tWLBX | | | 67 | ns |
| PAGEL low to WR low | tPLWL | | | 67 | ns |
| BS1 valid to WR low | tBVWL | | | 67 | ns |
| WR pulse width low | tWLWH | | | 150 | ns |
| WR low to RDY/BSY low | tWLRL | 0 | | 1 | µs |
| WR low to RDY/BSY high (write flash/EEPROM/fuse/lock) | tWLRH | | 3.7 | 4.5 | ms |
| WR low to RDY/BSY high, chip erase | tWLRH_CE | | 7.5 | 9 | ms |
| XTAL1 low to OE low | tXLOL | 0 | | | ns |
| BS1 valid to DATA valid | tBVDV | | | 250 | ns |
| OE low to DATA valid | tOLDV | | | 250 | ns |
| OE high to DATA tri-stated | tOHDZ | | | 250 | ns |

## 29. Typical characteristics (characterized only, not production-tested; –40°C to 125°C unless noted)

Measurement conditions: all I/O pins configured as inputs with internal pull-ups enabled; rail-to-rail square-wave clock; all PRR bits set (I/O modules off) and analog comparator disabled for active/idle current measurements; power-down current is independent of clock selection. Dominating current factors: operating voltage and frequency. Capacitive pin current ≈ CL·VCC·f per pin. Parts are characterized above test limits but only guaranteed at the ordering-code frequency.

Figures 29-1…29-19 cover (trends only):

- **29-1 Active supply current vs frequency**: ICC rises roughly linearly with clock frequency, from ~1.5 mA at 1 MHz to ~10–11 mA at 16 MHz; the curve is plotted per VCC (2.7/3.0/3.3/3.6/4.5/5.0/5.5V) — higher VCC gives higher current at the same frequency.
- **29-2 Idle supply current vs frequency**: same trend at ~1/5 of active current (≈0.2–3 mA over 0–16 MHz).
- **29-3/29-4 Power-down supply current vs VCC** (WDT disabled / enabled): a few µA to ~25/35 µA over 2–5.5V; curves for –45/25/85/125°C; WDT adds a roughly constant ~20 µA differential current.
- **29-5/29-6 Pin pull-up / reset pull-up current vs input voltage** (VCC = 5V): pull-up current flows when the pin is pulled low, largest at VIN = 0 (≈140 µA I/O, ≈100 µA RESET) and falls to ~0 as VIN approaches VCC; temperature curves –45/25/85/125°C.
- **29-7…29-10 I/O output voltage vs sink/source current** at VCC = 3V and 5V: VOL rises toward ~0.8–1V at 20 mA sink; VOH sags toward ~4.2V (5V) / ~2V (3V) at 20 mA source; higher temperature → worse drop.
- **29-11…29-14 Input threshold voltage vs VCC** for I/O and RESET pins (VIH read-'1' and VIL read-'0' curves): thresholds track VCC linearly (VIH ≈ 0.6·VCC typical, VIL ≈ 0.3·VCC; RESET ≈ 0.9·VCC), with spread over –45/25/85/125°C.
- **29-15/29-16 BOD threshold vs temperature** for BODLEVEL 2.7V and 4.3V: threshold roughly flat vs temperature, ~2.4–3.0V and ~4.0–4.6V bands over –60 to +140°C.
- **29-17 Watchdog oscillator frequency vs temperature**: ~90–155 kHz over –40 to +120°C; frequency decreases with temperature and increases with VCC (curves 2.7–5.5V).
- **29-18 Calibrated 8MHz RC oscillator frequency vs temperature**: ~7.6–8.4 MHz over –45 to +125°C; mild downward slope with temperature, small VCC dependence.
- **29-19 Calibrated 8MHz RC frequency vs OSCCAL value**: near-linear from ~1 MHz at OSCCAL = 0 to ~16 MHz at OSCCAL = 255; curves per temperature (–45/25/85/125°C).

## 32. Ordering information

| Speed (MHz) | Power supply | Ordering code | Package | Operational range |
|---|---|---|---|---|
| 16 | 2.7 to 5.5V | ATmega328P-15AZ | MA (TQFP) | Automotive (–40°C to +125°C) |
| 16 | 2.7 to 5.5V | ATmega328P-15MZ | PN (QFN) | Automotive (–40°C to +125°C) |

Pb-free packages comply with RoHS; halide-free.

## 33. Packaging

| Code | Package | Description |
|---|---|---|
| MA | TQFP | 32-lead, 7×7mm body, 1.0mm thickness, 0.5mm lead pitch, thin profile plastic quad flat package (JEDEC MS-026 var. ABA). Key dims: body D/E 8.75–9.25mm, D1/E1 6.90–7.10mm, lead pitch e = 0.80mm typ, lead width b 0.30–0.45mm, stand-off A1 0.05–0.15mm, thickness A2 0.95–1.05mm, lead coplanarity ≤ 0.10mm. |
| PN | QFN | 32-lead, 5×5mm body, 0.50mm pitch, quad flat no-lead; laser marking, pin-1 chamfer/notch options. |

## 34. Errata

Complete errata list for ATmega328P (revision letter = device revision):

### Revision D
**No known errata.** (No errata entries, no workarounds — this is the complete content of Chapter 34 in datasheet 7810D.)

### Revision A to Revision C
**Not sampled.** (Revisions A–C were never sampled, so no errata apply.)

### Revision history (Ch. 35, for context)
| Revision | History |
|---|---|
| 7810D-AVR-01/15 | Datasheet put in latest template |
| 7810C-AVR-10/12 | ATmega88P/168P references removed |
| 7810B-AVR-03/12 | MA package updated; PN package updated |
| 7810A-AVR-11/09 | Automotive version created from industrial ATmega48P/88P/168P/328P datasheet 8025F-AVR-08/08; temperature/voltage ranges reflect automotive requirements |