# ATmega328P — Analog Comparator & ADC (condensed)

> **Source PDF:** `~/tmp/Atmel-7810-Automotive-Microcontrollers-ATmega328P_Datasheet.pdf` (Atmel/Microchip ATmega328P datasheet, doc id 7810D–AVR–01/15)

Source: Atmel-7810D–AVR–01/15 ATmega328P datasheet, Ch. 22 "Analog Comparator" (pp. 202–204) and Ch. 23 "Analog-to-Digital Converter" (pp. 205–220).

## 22. Analog Comparator

### Overview
- Compares AIN0 (positive) vs AIN1 (negative). AIN0 > AIN1 → ACO set.
- Output can trigger Timer/Counter1 input capture (ACIC) and a dedicated interrupt (rise/fall/toggle selectable).
- To use the ADC input MUX (ACME feature) the power reduction ADC bit `PRADC` (PRR, §9.10) must be written to zero.

### Analog Comparator Multiplexed Input (§22.2, Table 22-1)
Negative input replaced by an ADC pin when **ACME=1 AND ADC off (ADEN=0)**; otherwise AIN1 is used.

| ACME | ADEN | MUX2..0 | Comparator negative input |
|------|------|---------|---------------------------|
| 0 | x | xxx | AIN1 |
| 1 | 1 | xxx | AIN1 |
| 1 | 0 | 000 | ADC0 |
| 1 | 0 | 001 | ADC1 |
| 1 | 0 | 010 | ADC2 |
| 1 | 0 | 011 | ADC3 |
| 1 | 0 | 100 | ADC4 |
| 1 | 0 | 101 | ADC5 |
| 1 | 0 | 110 | ADC6 |
| 1 | 0 | 111 | ADC7 |

Note: with ACME the ADC must be switched off to use this feature.

### ACSR — Analog Comparator Control and Status Register (I/O 0x20; addr 0x30 in datasheet bit-table notation "(0x30)"; datasheet lists alternate 0x50)

| Bit | 7 | 6 | 5 | 4 | 3 | 2 | 1 | 0 |
|-----|---|---|---|---|---|---|---|---|
| Name | ACD | ACBG | ACO | ACI | ACIE | ACIC | ACIS1 | ACIS0 |
| R/W | R/W | R/W | R | R/W | R/W | R/W | R/W | R/W |
| Init | 0 | 0 | N/A | 0 | 0 | 0 | 0 | 0 |

| Bit | Function |
|-----|----------|
| ACD | Analog Comparator Disable. 1 = power off (saves power in active/idle). Clear ACIE first when changing, else a spurious interrupt can occur. |
| ACBG | Bandgap Select. 1 = fixed bandgap reference replaces positive input (AIN0 disconnected). Needs stabilization time — first conversion after enabling may be wrong (§10.7). |
| ACO | Comparator output (synchronized, 1–2 clock-cycle delay). Read-only. |
| ACI | Interrupt flag. Set by hardware on the event selected by ACIS1/0. Cleared by hardware in ISR or by writing logic 1. |
| ACIE | Interrupt enable (with global I-bit in SREG). |
| ACIC | 1 = comparator output triggers Timer/Counter1 input capture (uses T/C1 noise canceler and edge select; also needs ICIE1 in TIMSK1). |
| ACIS1/0 | Interrupt mode select: |

| ACIS1 | ACIS0 | Interrupt mode |
|-------|-------|----------------|
| 0 | 0 | Output toggle |
| 0 | 1 | Reserved |
| 1 | 0 | Falling output edge |
| 1 | 1 | Rising output edge |

Disable ACIE before changing ACIS1/0 to avoid spurious interrupts.

### DIDR1 — Digital Input Disable Register 1 (0x7F)

| Bit | 7..2 | 1 | 0 |
|-----|------|---|---|
| Name | Res | AIN1D | AIN0D |
| R/W | R | R/W | R/W |
| Init | 0 | 0 | 0 |

Writing 1 disables the digital input buffer on AIN1/AIN0 (PIN bit reads 0); saves power when digital input not needed.

### ADCSRB (shared with ADC; see ADC chapter)
Bit 6 = **ACME** — Analog Comparator Multiplexer Enable (see Table 22-1 above).

## 23. Analog-to-Digital Converter

### Features (§23.1)
- 10-bit resolution; 0.5 LSB INL; ±2 LSB absolute accuracy
- 65 to 260 µs conversion time; up to 15 kSPS
- 6 multiplexed single-ended channels + 2 additional (ADC6/ADC7); temperature sensor channel
- Optional left-adjusted result; 0 to VCC input range; selectable 1.1V reference
- Free running or single conversion; interrupt on complete; sleep-mode noise canceler

### Overview (§23.2)
- 10-bit successive approximation ADC with 8-channel analog MUX (Port A pins ADC7..0), single-ended referenced to GND.
- Sample-and-hold circuit holds input constant during conversion.
- Separate AVCC pin; must not differ more than ±0.3V from VCC.
- Internal references nominally 1.1V or AVCC on-chip; AREF pin can be externally decoupled with a capacitor.
- `PRADC` (PRR, §9.10) must be written to 0 (disabled) to enable the ADC.
- Voltage reference and channel selections don't take effect until ADEN is set. ADC consumes no power when ADEN=0 — switch off before sleep modes.
- Result in ADCH/ADCL. Right adjusted by default (ADLAR=0); left adjust via ADLAR. If ≤8-bit precision needed and left adjusted, read ADCH only; otherwise **read ADCL first, then ADCH** to guarantee same-conversion data. Reading ADCL blocks further ADC updates until ADCH is read (a completed conversion in between is lost, though ADIF still triggers).

### Starting a Conversion (§23.3)
1. Clear PRADC (PRR) and set ADSC=1 (ADCSRA). ADSC stays 1 during conversion, cleared by hardware when done.
2. Changing channel during a conversion: current conversion finishes first.
3. Auto triggering: set ADATE=1 and select trigger via ADTS2:0 (ADCSRB). A positive edge on the trigger resets the prescaler and starts a conversion. If the trigger is still set when conversion completes, no new conversion starts; an edge during conversion is ignored. ADIF is set even with interrupts disabled — but ADIF must be cleared to allow the next trigger event.
4. Using ADIF as trigger source = free running mode: first conversion must still be started by writing ADSC=1; afterwards successive conversions run regardless of whether ADIF is cleared.
5. ADSC reads 1 while any conversion is in progress, regardless of how it started. Writing 0 has no effect.

### Prescaling & Conversion Timing (§23.4)
- Successive approximation needs 50–200 kHz ADC clock for max (10-bit) resolution; higher clock OK if less resolution needed. Prescaler works from any CPU clock >100 kHz; starts counting when ADEN is set, reset continuously when ADEN low.
- Single-ended conversion starts at the following rising ADC clock edge after ADSC is set.
- Normal conversion: **13 ADC clock cycles**. First conversion after ADEN: **25 ADC clock cycles** (initializes analog circuitry).
- Sample-and-hold: 1.5 ADC cycles after start (normal), 13.5 (first), 2 ADC cycles after the trigger edge (auto triggered; +3 CPU clock cycles sync logic).
- With auto triggering the prescaler is reset on each trigger event (fixed trigger-to-conversion delay).
- Bandgap-reference input needs stabilization time; first reading may be wrong.

**Table 23-1 (datasheet):**

| Condition | Sample & hold (cycles from start) | Conversion time (cycles) |
|-----------|-----------------------------------|--------------------------|
| First conversion | 13.5 | 25 |
| Normal conversions, single ended | 1.5 | 13 |
| Auto triggered conversions | 2 | 13.5 |

Conversion time: `t_conv = N_ADCclocks / f_ADC`, with `f_ADC = f_CPU / div` (div from Table 23-5: 2, 4, 8, …, 128). Example at f_CPU = 16 MHz:

| ADPS2:0 | Div | f_ADC | t (13 cycles) |
|---------|-----|-------|----------------|
| 000 | 2 | 8 MHz | 1.6 µs (too fast for 10-bit) |
| 001 | 2 | 8 MHz | 1.6 µs |
| 010 | 4 | 4 MHz | 3.25 µs |
| 011 | 8 | 2 MHz | 6.5 µs |
| 100 | 16 | 1 MHz | 13 µs |
| 101 | 32 | 500 kHz | 26 µs |
| 110 | 64 | 250 kHz | 52 µs |
| 111 | 128 | 125 kHz | 104 µs |

(The µs values above are derived: 13/f_ADC. Datasheet-stated range 65–260 µs = 13 cycles at 200–50 kHz ADC clock; keep f_ADC ≤ 200 kHz for full resolution.)

### Changing Channel or Reference Selection (§23.5)
- MUXn and REFS1:0 are single buffered; changes only take effect at a safe point. Once conversion starts, selection is locked; updating resumes in the last ADC clock cycle before completion (ADIF set). Conversion starts on the rising ADC clock edge after ADSC is written — don't write new ADMUX values until one ADC clock cycle after writing ADSC.
- With auto triggering, the trigger time can be indeterministic. ADMUX can be safely updated: (a) when ADATE or ADEN is cleared; (b) during conversion, ≥1 ADC clock cycle after the trigger; (c) after a conversion, before the trigger interrupt flag is cleared.
- Single conversion mode: select channel before starting. Free running mode: select channel before first conversion; the next (already started) result reflects the previous channel, subsequent results the new one.

### Voltage Reference (§23.5.2)
- VREF defines conversion range; single-ended inputs above VREF give codes close to 0x3FF.
- Options: AVCC (via passive switch), internal 1.1V (from bandgap through internal amplifier), external AREF pin.
- AREF is directly connected to the ADC: add a capacitor AREF→GND for noise immunity; only capacitive load allowed (VREF is high impedance).
- If a fixed external voltage is on AREF, internal reference options must not be used (they would short to it). With no external voltage, switching between AVCC and 1.1V is allowed; **discard the first result after switching reference**.

### Table 23-3: Voltage reference selections (REFS1:0 in ADMUX)

| REFS1 | REFS0 | Voltage reference |
|-------|-------|-------------------|
| 0 | 0 | AREF, internal VREF turned off |
| 0 | 1 | AVCC with external capacitor at AREF pin |
| 1 | 0 | Reserved |
| 1 | 1 | Internal 1.1V voltage reference with external capacitor at AREF pin |

### Table 23-4: Input channel selections (MUX3:0 in ADMUX)

| MUX3..0 | Single ended input |
|---------|--------------------|
| 0000 | ADC0 |
| 0001 | ADC1 |
| 0010 | ADC2 |
| 0011 | ADC3 |
| 0100 | ADC4 |
| 0101 | ADC5 |
| 0110 | ADC6 |
| 0111 | ADC7 |
| 1000 | ADC8 (ATmega328P only has ADC0..7 — unused) |
| 1001–1100 | reserved |
| 1101 | reserved |
| 1110 | 1.1V (VBG) |
| 1111 | 0V (GND) — for temperature sensor |

Note: the ATmega328P has **no differential channels or gain options** — single-ended inputs only (differential/gain tables exist only on other AVR parts, not 7810D).

### ADC Noise Canceler (§23.6)
Enables conversion during sleep to reduce CPU/I/O noise; works with ADC Noise Reduction and Idle modes:
1. ADC enabled, not busy; Single Conversion mode; conversion-complete interrupt enabled.
2. Enter ADC Noise Reduction (or Idle) mode; ADC starts a conversion once CPU is halted.
3. If no other interrupt occurs, the ADC interrupt wakes the CPU. Another interrupt wakes it first → that ISR runs; ADC interrupt still fires when conversion completes; CPU stays active until a new sleep command.
- ADC is NOT automatically turned off in other sleep modes — write ADEN=0 before entering them to avoid excess power.

### Analog input circuitry (§23.6.1)
- Pin capacitance + leakage apply regardless of selection; source must drive S/H cap (C/S/H = 14 pF) through series resistance.
- Optimized for source impedance ≈10 kΩ or less (negligible sampling time). Higher impedance → longer effective sampling time. Use low-impedance sources with slowly varying signals.
- No signal components above Nyquist f_ADC/2; low-pass filter high-frequency components.

### Noise canceling techniques (§23.6.2)
- Short analog paths over analog ground plane, away from digital tracks.
- Connect AVCC via LC network (Fig 23-9: 100nF + 10µH to GND analog plane).
- Use ADC noise canceler.
- If ADC3..0 pins are digital outputs, they must not switch during conversion (ADC4/5 switching affects only those channels).

### Accuracy definitions (§23.6.3)
Offset (ideal 0 LSB), gain error (ideal 0 LSB), INL, DNL, quantization (±0.5 LSB), absolute accuracy (ideal ±0.5 LSB; datasheet spec ±2 LSB).

### Conversion result (§23.7)
Single ended: `ADC = (VIN × 1024) / VREF`. 0x000 = GND, 0x3FF = VREF − 1 LSB.

### Temperature Measurement (§23.8)
- On-chip sensor coupled to a single-ended ADC input; enabled via MUX[4..0] in ADMUX (MUX 1111 = GND channel with sensor — §23.8 text says "MUX[4..0] bits in ADMUX enables the temperature sensor"; the sensor select code per Table 23-4 is 1111 = 0V (GND), which routes to the sensor).
- **Internal 1.1V reference must be selected.**
- Single conversion mode. Sensitivity ≈ 1 LSB/°C; accuracy ±10°C using manufacturing calibration (TS_GAIN, TS_OFFSET).
- Table 23-2 (typical): −40°C → 0x010D; +25°C → 0x0160; +125°C → 0x01E0. Values are typical; process variation chip-to-chip.
- Calibration values in signature row: TS_GAIN @ 0x0003 (unsigned, 1/128 units), TS_OFFSET @ 0x0002 (signed two's complement). Formula: `T = (((ADCH<<8)+ADCL) − (273+100−TS_OFFSET)) × 128 / TS_GAIN + 25` (°C). Read via SPMCSR SIGRD+SPMEN, LPM within 3 cycles.

### ADCSRA — ADC Control and Status Register A (0x7A)

| Bit | 7 | 6 | 5 | 4 | 3 | 2 | 1 | 0 |
|-----|---|---|---|---|---|---|---|---|
| Name | ADEN | ADSC | ADATE | ADIF | ADIE | ADPS2 | ADPS1 | ADPS0 |
| R/W | R/W | R/W | R/W | R/W | R/W | R/W | R/W | R/W |
| Init | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |

| Bit | Function |
|-----|----------|
| ADEN | ADC Enable. 0 = off (no power). Turning off mid-conversion terminates it. |
| ADSC | Start Conversion. 1 = conversion in progress (read); writing 1 starts one (single mode) or first (free running). First conversion after enabling takes 25 ADC clocks. Writing 0 has no effect. |
| ADATE | Auto Trigger Enable — conversion on positive edge of trigger selected by ADTS2:0. |
| ADIF | Interrupt Flag, set on conversion complete. Cleared by ISR or writing 1. Beware: read-modify-write on ADCSRA (incl. SBI/CBI) can clear a pending ADIF. |
| ADIE | ADC Interrupt Enable (with SREG I-bit). |
| ADPS2:0 | Prescaler select (Table 23-5 below). |

**Table 23-5: Prescaler selections**

| ADPS2 | ADPS1 | ADPS0 | Division factor |
|-------|-------|-------|-----------------|
| 0 | 0 | 0 | 2 |
| 0 | 0 | 1 | 2 |
| 0 | 1 | 0 | 4 |
| 0 | 1 | 1 | 8 |
| 1 | 0 | 0 | 16 |
| 1 | 0 | 1 | 32 |
| 1 | 1 | 0 | 64 |
| 1 | 1 | 1 | 128 |

### ADMUX — ADC Multiplexer Selection Register (0x7C)

| Bit | 7 | 6 | 5 | 4 | 3 | 2 | 1 | 0 |
|-----|---|---|---|---|---|---|---|---|
| Name | REFS1 | REFS0 | ADLAR | – | MUX3 | MUX2 | MUX1 | MUX0 |
| R/W | R/W | R/W | R/W | R | R/W | R/W | R/W | R/W |
| Init | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |

- REFS1:0 → reference (Table 23-3); change takes effect only after current conversion completes (ADIF set). Internal references unusable with external AREF voltage applied.
- ADLAR: 1 = left adjust result. Takes effect immediately, regardless of ongoing conversions.
- MUX3:0 → channel (Table 23-4); change takes effect only after current conversion completes.

### ADCH / ADCL — ADC Data Registers

ADCH @ 0x79, ADCL @ 0x78, both R, init 0x00.

ADLAR=0 (right adjusted):
- ADCH bits 7:0 = – – – – – – ADC9 ADC8
- ADCL bits 7:0 = ADC7 ADC6 ADC5 ADC4 ADC3 ADC2 ADC1 ADC0

ADLAR=1 (left adjusted):
- ADCH bits 7:0 = ADC9 ADC8 ADC7 ADC6 ADC5 ADC4 ADC3 ADC2
- ADCL bits 7:0 = ADC1 ADC0 – – – – – –

Read order: ADCL first, then ADCH, for full 10-bit result. After reading ADCL the data registers are locked until ADCH is read.

### ADCSRB — ADC Control and Status Register B (0x7B)

| Bit | 7 | 6 | 5 | 4 | 3 | 2 | 1 | 0 |
|-----|---|---|---|---|---|---|---|---|
| Name | – | ACME | – | – | – | ADTS2 | ADTS1 | ADTS0 |
| R/W | R | R/W | R | R | R | R/W | R/W | R/W |
| Init | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |

Reserved bits must be written zero. ACME = comparator MUX enable (Ch. 22).

**Table 23-6: ADC auto trigger source (ADTS2:0, effective only when ADATE=1)**

| ADTS2 | ADTS1 | ADTS0 | Trigger source |
|-------|-------|-------|----------------|
| 0 | 0 | 0 | Free running mode |
| 0 | 0 | 1 | Analog comparator |
| 0 | 1 | 0 | External interrupt request 0 |
| 0 | 1 | 1 | Timer/Counter0 compare match A |
| 1 | 0 | 0 | Timer/Counter0 overflow |
| 1 | 0 | 1 | Timer/Counter1 compare match B |
| 1 | 1 | 0 | Timer/Counter1 overflow |
| 1 | 1 | 1 | Timer/Counter1 capture event |

Triggering is by rising edge of the selected interrupt flag. Switching from a cleared to a set trigger source generates a positive edge (may start a conversion if ADEN set). Switching to free running (ADTS=0) does not trigger even if ADIF is set.

### DIDR0 — Digital Input Disable Register 0 (0x7E)

| Bit | 7 | 6 | 5 | 4 | 3 | 2 | 1 | 0 |
|-----|---|---|---|---|---|---|---|---|
| Name | – | – | ADC5D | ADC4D | ADC3D | ADC2D | ADC1D | ADC0D |
| R/W | R | R | R/W | R/W | R/W | R/W | R/W | R/W |
| Init | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |

Write 1 to disable the digital input buffer on ADC5..0 (PIN reads 0) — saves power on analog pins. ADC7/ADC6 have no digital input buffers (no disable bits needed).

### Other ADC-related registers
- **PRR** (Power Reduction Register, §9.10): bit **PRADC** — must be written 0 to use/enable the ADC.
- **SPMCSR**: SIGRD + SPMEN used to read signature row (TS_GAIN/TS_OFFSET) via LPM within 3 cycles.