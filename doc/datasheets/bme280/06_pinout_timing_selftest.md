# BME280 — Pin-out, Mechanical, Measurement Timing & Self Test

Source: Bosch Sensortec BME280 datasheet, BST-BME280-DS001-23 Revision_1.23_012022 —
Ch. 7 (pp. 38–48), Ch. 9 Appendix B (pp. 51–52), Ch. 10 (pp. 53–57).

---

## 7. Pin-out and connection diagram

### 7.1 Pin-out (Figure 16, p. 38)

LGA package, bottom view (pads visible): pins numbered **counter-clockwise** in bottom
view (clockwise in top view). Pin 1 marked by a marker dot; vent hole on the lid.

Pad positions (bottom view): pin 1 GND, pin 2 CSB, pin 3 SDI, pin 4 SCK (one side);
pin 5 SDO, pin 6 VDDIO, pin 7 GND, pin 8 VDD (other side).

**Table 35: Pin description**

| Pin | Name | I/O type | Description | SPI 4W | SPI 3W | I²C |
|-----|------|----------|-------------|--------|--------|-----|
| 1 | GND | Supply | Ground | GND | GND | GND |
| 2 | CSB | In | Chip select (low = SPI active; high = I²C mode) | CSB | CSB | VDDIO |
| 3 | SDI | In/Out | Serial data input | SDI | SDI/SDO | SDA |
| 4 | SCK | In | Serial clock input | SCK | SCK | SCL |
| 5 | SDO | In/Out | Serial data output | SDO | DNC | GND for default address |
| 6 | VDDIO | Supply | Digital / interface supply | VDDIO | VDDIO | VDDIO |
| 7 | GND | Supply | Ground | GND | GND | GND |
| 8 | VDD | Supply | Analog supply | VDD | VDD | VDD |

### 7.2 Connection diagram I²C (Figure 17, p. 39)

Top view: VDD and VDDIO tied together to pin 8/pin 6; GND pins 1 and 7.
CSB (pin 2) tied to **VDDIO** (direct connection required for I²C).
SDI (pin 3) → SDA bus line with pull-up R1; SCK (pin 4) → SCL bus line with pull-up R2.
SDO (pin 5) → **GND** (sets I²C address bit 0: GND = '0', VDDIO = '1').
Decoupling capacitors C1, C2 on both supply pins.

- C1, C2: 100 nF recommended.
- R1, R2: value from interface timing and bus load; typical 4.7 kΩ.
- CSB ↔ VDDIO direct connection is required in I²C mode.

### 7.3 Connection diagram 4-wire SPI (Figure 18, p. 40)

VDD and VDDIO tied; pins 1/7 GND. CSB → host CS, SDI → host MOSI, SCK → host SCLK,
SDO → host MISO (each signal on its own dedicated pin). C1, C2 = 100 nF recommended.

### 7.4 Connection diagram 3-wire SPI (Figure 19, p. 41)

Same as 4-wire except pin 3 SDI becomes the bidirectional **SDI/SDO** line; pin 5 SDO
is left **DNC** (do not connect). C1, C2 = 100 nF recommended.

### 7.5–7.6 Package dimensions and landing pattern (pp. 42–43)

Package: metal-lid LGA, **2.5 × 2.5 × 0.93 mm** (values from key-features page, p. 1;
section 7.5 shows top/bottom/side dimension drawings only). Landing pattern: use SMMD
(solder-mask-defined, land sized by mask opening) or NSMD (land sized in metal, mask
opening larger) per Figure 21; red areas in the figure are exposed PCB metal pads.

### 7.7 Marking (p. 44)

Mass production (Table 36): marking like `CCC T L` on lid — CCC = lot counter (3
alphanumeric digits, trace-code); T = product number, fixed "U" (identifies BME280, part
no. 0 273 141 185); L = sub-contractor ID, fixed "P"; pin-1 marker, vent hole symbol.
Engineering samples (Table 37): `XX N CC` — XX = sample ID, N = eng.-sample marker
("*", "e" or "E"), CC = counter ID.

### 7.8–7.12 Soldering, reconditioning, tape & reel, mounting, environment (pp. 45–48) — condensed

- **7.8 Soldering**: MSL = JEDEC Level 1 (J-STD-020C / J-STD-033A); lead-free reflow OK
  up to 260 °C peak; solder height after reflow ≥ 50 µm (mechanical decoupling from PCB).
- **7.9 Reconditioning**: after exceeding storage limits the humidity sensor may gain an
  offset; restore calibration via dry-bake 120 °C <5 %rH 2 h + re-hydrate 70 °C 75 %rH 6 h
  (or 25 °C 75 %rH 24 h; or after reflow only: no bake, ~25 °C >40 %rH ambient re-hydration >5 d).
- **7.10 Tape and reel**: 10 kpcs per reel; orientation per Figure 24.
- **7.11 Mounting**: ≥ 0.1 mm clearance above metal lid; provide venting to the ambient;
  no direct liquid contact; avoid strong light exposure (sensor chip is light-sensitive);
  **no vapor-phase soldering** (damages the sensor).
- **7.12 Environmental**: RoHS-compliant (2011/65/EU + 2015/863/EU); halogen-free;
  multiple qualified package sources possible with chemical/structural differences but
  no functional impact.

---

## 9. Appendix B: Measurement time and current calculation (pp. 51–52)

### 9.1 Measurement time

Active measurement time depends on the T/P/H oversampling settings (`*_oss` values, in
times). `[x]` = round up to integer (per datasheet examples):

**Forced mode** (ms):

```
t_measure,forced = 1 + [2·T_oss](T_oss≠0) + [2·P_oss + 0.5](P_oss≠0) + [2·H_oss + 0.5](H_oss≠0)
```

**Normal mode** (ms):

```
t_measure,normal = 1.25 + [2.3·T_oss](T_oss≠0) + [2.3·P_oss + 0.575](P_oss≠0) + [2.3·H_oss + 0.575](H_oss≠0)
```

Example: T ×1, P ×4, H off → forced: 1 + [2·1] + [2·4 + 0.5] = **11.5 ms**;
normal: 1.25 + [2.3·1] + [2.3·4 + 0.575] = **13.325 ms**.

### 9.2 Measurement rate in forced mode

```
ODR_max,forced = 1000 / t_measure,forced   [Hz]
```

If measurements are forced faster than achievable, the rate saturates at this value.
Example: 1000 / 11.5 ms ≈ **87 Hz**.

### 9.3 Measurement rate in normal mode

```
ODR_normal_mode = 1000 / (t_measure + t_standby)   [Hz]
```

with t_standby from the configured standby time (accuracy described by Δt_standby spec).
Example: 1000 / (11.5 + 62.5) ms ≈ **13.51 Hz**.

### 9.4 Response time using IIR filter

Response time depends on the IIR filter coefficient (per Table 6 in Ch. 3) and the data
rate. Number of samples n needed to reach 75 % of a step response:

```
t_response,75% = 1000 · n_samples,75% / ODR   [ms]
```

Example: 13.51 Hz with filter coefficient 8 → n = 11 samples → 1000·11 / 13.51 ≈ **814 ms**.

### 9.5 Current consumption

Depends on oversampling, measurement rate and sensor mode — **not** on the IIR filter
setting. Active-measurement current term:
`I_meas = 205 + I_T·[2·T_oss](T≠0) + I_P·[2·P_oss + 0.5](P≠0) + I_H·[2·H_oss + 0.5](H≠0)` µA,
with worked-example coefficients I_T = 350 µA, I_P = 714 µA, I_H = 6069 µA.

```
I_DD,forced = I_DDSL · (1 − t_measure·ODR) + (ODR/1000) · I_meas
I_DD,normal = I_DDSB · (1 − t_measure·ODR) + (ODR/1000) · I_meas
```

Only difference between forced and normal mode: the inactive-time current is I_DDSL
(forced, sleep) vs I_DDSB (normal, standby). Example (T×1, P×4, H off, ODR 13.51 Hz):
(13.51/1000)·(205 + 350·2 + 714·8.5) = (13.51/1000)·(205+700+6069) ≈ 94.2 µA,
plus 0.2 µA·(1 − 0.0115·13.51) ≈ 0.2 µA → **≈ 94.4 µA**.

---

## 10. Self test (pp. 53–57)

### 10.1 Self-test flow (Figure 25)

1. **Soft reset** of the device (erases old settings; can be omitted if the sensor is
   known untouched after power-on).
2. Read and verify **Chip ID** and **trimming data** (NVM: calibration coefficients).
3. Measure **temperature and pressure**; compare compensated values against customisable
   **plausibility limits** (set in `bme280_selftest.h`).

Sub-tests (10.4):
- **Communication test**: read Chip ID; if correct, communication assumed working
  (write functionality not explicitly tested).
- **Bond wire test**: run pressure + temperature measurement, read **uncompensated**
  ADC values; results clipped at min/max ADC values usually indicate defective bond
  wires (or a defective sensing element). Some defect combinations don't clip and are
  only caught by the plausibility test.
- **Measurement plausibility test**: compensate T/P with the read calibration
  parameters, compare against plausibility limits (defaults in the datasheet chapter 3:
  0…40 °C, 900…1100 hPa, 20…80 %rH) which must match the customer production environment.

### 10.2 Function return codes

| Code | Meaning |
|------|---------|
| 0 | Sensor OK |
| 10 | Communication error or wrong device found |
| 20 | Trimming data out of bound |
| 30 | Temperature bond wire failure or MEMS defect |
| 31 | Pressure bond wire failure or MEMS defect |
| 40 | Implausible temperature (default limits: 0…40 °C) |
| 41 | Implausible pressure (default limits: 900…1100 hPa) |
| 42 | Implausible humidity (default limits: 20…80 %rH) |

Error testing runs in **ascending error-code sequence**: the first failing check aborts
the rest — e.g. a trimming-data error (20) means the plausibility checks (40+) are not
performed and only code 20 is returned.

### 10.3 Usage

- Compile `bme280.c` and `bme280_selftest.c`; provide the bus functions via function
  pointers: `bme280.bus_read`, `bme280.bus_write`, `bme280.delay_msec` (sample
  implementations in 10.5).
- Adapt plausibility limits in `bme280_selftest.h` (defaults: 0…40 °C, 900…1100 hPa).
- I²C address: use `BME280_I2C_ADDRESS1` for 0x76, `BME280_I2C_ADDRESS2` for 0x77
  (SDO pin high).
- Call: `testresult = bme280_selftest();` — 0 means no error; other codes per 10.2.

**Test time and interface requirements (10.3.3):**

- Total internal wait time **9 ms** (2 ms soft-reset wait + 7 ms conversion wait); soft
  reset may be omitted for a known-untouched sensor.
- Issues **4 write commands / 6 read commands** (4 bytes written, 34 bytes read).
  With burst reads, communication time incl. overhead:
  - I²C 100 kHz: **6.0 ms**
  - I²C 400 kHz: **1.5 ms**
  - SPI 1 MHz: **0.5 ms**
- Example total run time: 9 ms + 1.5 ms ≈ **10.5 ms** at 400 kHz I²C with burst reads.

### 10.5 Sample read/write/delay functions (p. 57)

Platform-dependent examples (`BME280_I2C_bus_read`, `BME280_I2C_bus_write`,
`BME280_delay_msec`): bus read/write wrap the register address as first byte of the
I²C payload; delay is a simple calibrated busy loop. Use them only as templates.