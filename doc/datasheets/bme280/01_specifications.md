# BME280 — Specifications & Absolute Maximum Ratings

Source: Bosch Sensortec BME280 datasheet, doc. BST-BME280-DS001-23 Revision_1.23_012022,
Chapters 1–2, pages 8–13.

Spec conditions (unless stated otherwise): values valid over full voltage range; min/max
given for full-accuracy temperature range; drift/offset/TC min/max are ±3σ over lifetime,
typ are ±1σ; currents and state-machine timings typical at 25 °C; current min/max from
corner lots over full temp range; timing min/max from corner lots over 0…+65 °C.

## 1.1 General electrical specification (Table 1, p. 8)

| Parameter | Symbol | Condition | Min | Typ | Max | Unit |
|---|---|---|---|---|---|---|
| Supply voltage, internal domains | VDD | ripple max. 50 mVpp | 1.71 | 1.8 | 3.6 | V |
| Supply voltage, I/O domain | VDDIO | | 1.2 | | 3.6 | V |
| Sleep current | IDDSL | | | 0.1 | 0.3 | µA |
| Standby current (inactive period of normal mode) | IDDSB | | | 0.2 | 0.5 | µA |
| Current during humidity measurement | IDDH | max value at 85 °C | | | 340 | µA |
| Current during pressure measurement | IDDP | max value at −40 °C | | | 714 | µA |
| Current during temperature measurement | IDDT | max value at 85 °C | | | 350 | µA |
| Start-up time | t_startup | time to first communication after both VDD > 1.58 V and VDDIO > 0.65 V | | | 2 | ms |
| PSRR (DC), full VDD range | PSRR | | ±0.01 | | ±5 | %RH/V and Pa/V |
| Standby time accuracy | Δt_standby | | | | ±25 | % |

## 1.2 Humidity parameter specification (Table 2, p. 9)

| Parameter | Symbol | Condition | Min | Typ | Max | Unit |
|---|---|---|---|---|---|---|
| Operating range | RH | outside 0…60 °C see Figure 1 (p. 10) | −40 | 25 | 85 | °C |
| Operating range, upper | RH | | | | 100 | %RH |
| Supply current | IDD,H | 1 Hz forced mode, humidity and temperature | | 2.8 | | µA |
| Absolute accuracy tolerance | AH | 20…80 %RH | | | ±3 | %RH |
| Hysteresis | HH | 10→30→50→70→90 %RH cycle, 25 °C | | | ±1 | %RH |
| Nonlinearity | NLH | 10→90 %RH, 25 °C | | | 1 | %RH |
| Response time (63 % of step) | τ_63% | 0→90 or 90→0 %RH, 25 °C, ~1 m/s airflow | | | 1 | s |
| Noise in humidity (RMS) | NH | highest oversampling | | 0.008 | 0.02 | %RH |
| Long term stability | ΔH_stab | 10…90 %RH, 25 °C | | | 0.5 | %RH/year |
| Resolution | RH | 25 °C, including hysteresis | | | 0 | %RH |

Notes: operating range is for non-condensing environment only; exceeding it (e.g. during
soldering) temporarily degrades performance — reconditioning recommended (section 7.8).
Air flow toward the vent hole of ~1 m/s is needed to observe response-time effects.

## 1.3 Pressure sensor specification (Table 3, pp. 10–11)

| Parameter | Symbol | Condition | Min | Typ | Max | Unit |
|---|---|---|---|---|---|---|
| Operating temperature range | TA | operational | −40 | 25 | +85 | °C |
| Operating temperature range | TA | full accuracy | 0 | | +65 | °C |
| Operating pressure range | P | full accuracy | 300 | 1100 | | hPa |
| Supply current | IDD,LP | 1 Hz forced mode, pressure and temperature, lowest power | | 4.2 | | µA |
| Temperature coefficient of offset | TCOP | 25…65 °C, 900 hPa | | ±1.5 | | Pa/K (±12.6 cm/K) |
| Absolute accuracy (ext.) | AP_ext | 300…1100 hPa, −20…0 °C | | | ±1.7 | hPa |
| Absolute accuracy (full) | AP,full | 300…1100 hPa, 0…65 °C | | | ±1.0 | hPa |
| Absolute accuracy (other) | AP | 1100…1250 hPa | | | ±1.5 | hPa |
| Relative accuracy | A_rel | 700…900 hPa, 25…40 °C | | | ±0.12 | hPa |
| Resolution of pressure output | RP | highest oversampling | | | 0.18 | Pa |
| Noise, full bandwidth | NP,fullBW | highest oversampling | | | 1.3 | Pa (11 cm) |
| Noise, reduced bandwidth | NP,filtered | highest oversampling | | | 0.2 | Pa (1.7 cm) |
| Solder drift | | minimum solder height 50 µm | | | ±1.0 | hPa |
| Long term stability | ΔP_stab | per year, full-accuracy range 0…65 °C | −0.5 | | +2.0 | hPa |
| Possible sampling rate | fsample_P | lowest oversampling (see ch. 9.2) | | 157 | 182 | Hz |

Note: changing temperature by e.g. 10 °C at constant pressure/altitude changes measured
pressure/altitude by 10 × TCOP.

## 1.4 Temperature sensor specification (Table 4, pp. 11–12)

| Parameter | Symbol | Condition | Min | Typ | Max | Unit |
|---|---|---|---|---|---|---|
| Operating range | T | operational | −40 | 25 | 85 | °C |
| Operating range | T | full accuracy | 0 | | 65 | °C |
| Supply current | IDD,T | 1 Hz forced mode, temperature measurement only | | 1.0 | | µA |
| Absolute accuracy @25 °C | AT,25 | | | | ±0.5 | °C |
| Absolute accuracy (full) | AT,full | 0…65 °C | | | ±0.5 | °C |
| Absolute accuracy (ext.) | AT,ext | −20…0 °C (target, not guaranteed) | | | ±1.25 | °C |
| Absolute accuracy (ext.) | AT,ext | −40…−20 °C (target, not guaranteed) | | | ±1.5 | °C |
| Output resolution (API) | RT | | | | 0.01 | °C |
| RMS noise | NT | lowest oversampling | | | 0.005 | °C |

Note: reported temperature is from the internal sensor; it is affected by PCB temperature
and self-heating and is typically above ambient.

## 2. Absolute maximum ratings (Table 5, p. 13)

Determined over the complete temperature range using corner lots.

| Parameter | Condition | Min | Max | Unit |
|---|---|---|---|---|
| Voltage at any supply pin | VDD and VDDIO pin | −0.3 | 4.25 | V |
| Voltage at any interface pin | | −0.3 | VDDIO + 0.3 | V |
| Storage temperature | ≤ 65 % RH | −45 | +85 | °C |
| Pressure | | 0 | 20 000 | hPa |
| ESD — HBM, at any pin | | ±2 | | kV |
| ESD — CDM | | ±500 | | V |
| ESD — machine model | | ±200 | | V |

Power-management related limits (from ch. 3.2, p. 14, for context): never drive interface
pins (SDI, SDO, SCK, CSB) high while VDDIO is off (ESD-diode current can destroy the
device). With VDDIO on but VDD off, interface pins are high-Z.