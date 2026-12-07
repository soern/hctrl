# BME280 via I²C — operating notes for agents

Condensed from `doc/datasheets/bst-bme280-ds002.pdf` (Bosch Sensortec, BST-BME280-DS001-23,
rev 1.23). Covers only what you can do over the I²C interface: registers, modes,
measurement flow, calibration data and compensation math. Electrical/pin/package/soldering
chapters intentionally omitted.

Repo context: AVR driver lives in `firmware/lib/bme280/bme280.h` (integer-only
compensation, built on the avr-i2c-library `twi_master` API).

## 1. I²C bus basics

- Slave device, Philips I²C spec v2.1. Standard (100 kHz), Fast (400 kHz) and
  High-Speed modes supported. **No clock stretching** — master may assume the slave
  never holds SCL.
- **7-bit address is `111011x`**: SDO tied to GND → `0x76`; tied to VDDIO → `0x77`.
  SDO must never float (address undefined). `bme280_probe()` in the driver tries both.
- CSB must be tied to VDDIO for I²C mode. Caution: once CSB has been pulled low even
  once, the device locks into SPI mode until the next power-on-reset. If CSB is driven
  by a GPIO, that pin must already be at VDDIO level during POR.
- Supported transactions:
  - **Write**: `START`, slave addr+W, then pairs of (register address, data byte);
    addresses are **not** auto-incremented on writes. `STOP` ends it.
  - **Read**: write the register address first (`START`, addr+W, reg), then repeated
    start `START`, addr+R, then the slave sends bytes with **auto-incremented** address
    until NACK + `STOP`.
  - Multi-byte (burst) read of consecutive registers is the normal way to read data
    (see §5 shadowing).

## 2. Sensor modes (`ctrl_meas` mode[1:0])

| mode[1:0] | Mode | Behaviour |
|---|---|---|
| `00` | Sleep | No measurements, all registers readable. Default after POR. |
| `01`, `10` | Forced | One measurement cycle (T → P → H), results stored, back to sleep. Re-trigger for the next sample. Good for low rate / host-synchronized sampling. |
| `11` | Normal | Perpetual cycle: measurement period + standby period (`t_sb`). Last results always readable from the data registers. Recommended when the IIR filter is used. |

Notes:
- Mode changes while a conversion is running are deferred until the current
  measurement finishes; further writes to `ctrl_hum` are ignored until the mode change
  has been executed.
- After POR the device settles in **sleep mode**.
- **Soft reset**: write `0xB6` to register `0xE0` → full power-on-reset procedure.
  Other values have no effect. (Readback is always 0x00.)

## 3. Register map

All registers are 8-bit. Reserved registers exist and must not be written.

| Reg | Addr | Name | Access | Reset | Purpose |
|---|---|---|---|---|---|
| hum_lsb | 0xFE | hum[7:0] | RO | 0x00 | humidity raw LSB |
| hum_msb | 0xFD | hum[15:8] | RO | 0x80 | humidity raw MSB |
| temp_xlsb | 0xFC | temp[3:0] (bits 7:4) | RO | 0x00 | temp extra-low bits |
| temp_lsb | 0xFB | temp[11:4] | RO | 0x00 | |
| temp_msb | 0xFA | temp[19:12] | RO | 0x80 | |
| press_xlsb | 0xF9 | press[3:0] (bits 7:4) | RO | 0x00 | pressure extra-low bits |
| press_lsb | 0xF8 | press[11:4] | RO | 0x00 | |
| press_msb | 0xF7 | press[19:12] | RO | 0x80 | |
| (reserved) | 0xF6 | — | — | | do not write |
| config | 0xF5 | t_sb[7:5], filter[4:2], spi3w_en[0] | RW | 0x00 | standby time, IIR filter |
| ctrl_meas | 0xF4 | osrs_t[7:5], osrs_p[4:2], mode[1:0] | RW | 0x00 | oversampling + mode |
| status | 0xF3 | measuring[3], im_update[0] | RO | 0x00 | conversion busy / NVM copy busy |
| ctrl_hum | 0xF2 | osrs_h[2:0] | RW | 0x00 | humidity oversampling |
| calib | 0xE1…0xF0 | calibration data | RO | individual | (dig_H2…dig_H6 region) |
| reset | 0xE0 | write 0xB6 = soft reset | WO | 0x00 | |
| id | 0xD0 | chip_id = **0x60** | RO | 0x60 | readable right after POR |
| calib | 0x88…0xA1 | calibration data | RO | individual | (dig_T1…dig_H1) |

Register-compatibility caveats vs. BMP280 (BME280 is otherwise register-compatible):
- `id` reads **0x60** (BMP280 reads 0x56/0x57/0x58).
- `config` t_sb values 110/111 mean 10 ms / 20 ms (BMP280: 2000/4000 ms).
- With the IIR filter enabled, temp/pressure resolution is always 20 bit regardless of
  osrs_t/osrs_p.

### ctrl_hum (0xF2) — osrs_h[2:0]

| osrs_h | humidity oversampling |
|---|---|
| 000 | skipped (output forced to 0x8000) |
| 001 | ×1 |
| 010 | ×2 |
| 011 | ×4 |
| 100 | ×8 |
| 101…111 | ×16 |

**Changes to `ctrl_hum` only take effect after the next write to `ctrl_meas`.**

### status (0xF3)

- bit 3 `measuring`: 1 while a conversion is running (poll this instead of delaying blind).
- bit 0 `im_update`: 1 while NVM (calibration) data is being copied to image registers
  (at POR and before every conversion).

### ctrl_meas (0xF4) — osrs_t[7:5], osrs_p[4:2], mode[1:0]

osrs_t / osrs_p use the same encoding as osrs_h above (000 skipped → output forced to
0x80000; 001…100 = ×1/×2/×4/×8; 101…111 = ×16). mode: `00` sleep, `01`/`10` forced,
`11` normal. Skipping temperature is useful to get pressure extremely fast; skipping
humidity saves power.

### config (0xF5) — t_sb[7:5], filter[4:2], spi3w_en[0]

**Writes to `config` in normal mode may be ignored** (sleep mode: always honored).

t_sb (standby time in normal mode):

| t_sb | t_standby |
|---|---|
| 000 | 0.5 ms |
| 001 | 62.5 ms |
| 010 | 125 ms |
| 011 | 250 ms |
| 100 | 500 ms |
| 101 | 1000 ms |
| 110 | 10 ms (BME280 only) |
| 111 | 20 ms (BME280 only) |

filter (IIR filter coefficient, see §6):

| filter | coefficient |
|---|---|
| 000 | off |
| 001 | 2 |
| 010 | 4 |
| 011 | 8 |
| 100…111 | 16 |

spi3w_en: irrelevant for I²C — keep 0.

### Raw data registers

- `press` = press_msb:lsb:xlsb[3:0] → 20-bit unsigned `adc_P`.
- `temp` = temp_msb:lsb:xlsb[3:0] → 20-bit unsigned `adc_T`.
- `hum` = hum_msb:lsb → 16-bit unsigned `adc_H`.
- These are raw ADC values; physical units require the compensation in §7.

## 4. Startup / init sequence

1. Wait for POR to finish (both VDD and VDDIO up); device boots in sleep mode.
2. Read `id` (0xD0) — must be **0x60**.
3. Read all calibration registers (0x88…0xA1, 0xE1…0xE7) — see §7. Must be done
   **before** the first measurement (NVM image is copied at POR anyway; reading early
   is safest).
4. Write `ctrl_hum` (0xF2) if you want humidity.
5. Write `ctrl_meas` (0xF4) last — it commits the ctrl_hum setting and selects mode +
   oversampling.
6. Optionally write `config` (0xF5) for standby time / filter **while still in sleep
   mode** (writes may be ignored in normal mode).
7. In forced mode: write mode=forced in ctrl_meas, wait for `measuring` bit to clear
   (or fixed delay), then burst-read the data registers.

## 5. Data readout & shadowing

In normal mode a new conversion can finish while the master is still reading the
previous result. The device **shadows** this: new results go to shadow registers and are
transferred into the user-visible data registers when the burst read ends (STOP
condition on I²C). Therefore:

- **Always read all data registers you need in a single burst read** (e.g. 8 bytes from
  0xF7 to 0xFE covers press+temp+hum). Multiple independent reads can give
  inconsistent data.
- If you read fewer registers, the shadow copy is still applied at the end of the burst.

## 6. IIR filter (pressure/temperature only)

- Reduces short-term pressure/temperature noise, raises effective resolution to 20 bit.
- No humidity filtering (not needed).
- Recursion: `data_filtered = (data_filtered_old * (coeff − 1) + data_ADC) / coeff`.
- Writing the filter setting **resets the filter** (next ADC values pass through
  unchanged and become the initial memory). If a skipped measurement is re-enabled, the
  old filter memory is reused unless you re-write the config.
- Response time (75 % of step): `1000 * samples_to_75% / ODR`. Samples to 75 %:
  coeff 2→2, 4→5, 8→11, 16→22.
- In normal mode the last measurement is always available without a new trigger.

## 7. Calibration ("trimming") parameters & compensation

Programmed into NVM at production, read-only, 16-bit two's-complement words stored
little-endian (low byte at the lower address) across the 8-bit registers:

| Address | Word | Type |
|---|---|---|
| 0x88/0x89 | dig_T1 | unsigned short |
| 0x8A/0x8B | dig_T2 | signed short |
| 0x8C/0x8D | dig_T3 | signed short |
| 0x8E/0x8F | dig_P1 | unsigned short |
| 0x90/0x91 | dig_P2 | signed short |
| 0x92/0x93 | dig_P3 | signed short |
| 0x94/0x95 | dig_P4 | signed short |
| 0x96/0x97 | dig_P5 | signed short |
| 0x98/0x99 | dig_P6 | signed short |
| 0x9A/0x9B | dig_P7 | signed short |
| 0x9C/0x9D | dig_P8 | signed short |
| 0x9E/0x9F | dig_P9 | signed short |
| 0xA1 | dig_H1 | unsigned char |
| 0xE1/0xE2 | dig_H2 | signed short |
| 0xE3 | dig_H3 | unsigned char |
| 0xE4/0xE5[3:0] | dig_H4[11:4]/[3:0] | signed short |
| 0xE5[7:4]/0xE6 | dig_H5[3:0]/[11:4] | signed short |
| 0xE7 | dig_H6 | signed char |

Order matters: **compute temperature first** — it produces `t_fine` (s32) used by both
the pressure and the humidity formulas.

### Temperature (returns 0.01 °C units, e.g. 5123 = 51.23 °C)

```c
s32 compensate_T(s32 adc_T) {           /* adc_T: 20-bit raw */
    s32 var1 = (((adc_T >> 3) - ((s32)dig_T1 << 1)) * (s32)dig_T2) >> 11;
    s32 var2 = (((((adc_T >> 4) - (s32)dig_T1) *
                  ((adc_T >> 4) - (s32)dig_T1)) >> 12) * (s32)dig_T3) >> 14;
    t_fine = var1 + var2;
    return (t_fine * 5 + 128) >> 8;
}
```

### Pressure — 32-bit fixed point (for 8-bit MCUs like the AVR; ~1 Pa accuracy)

```c
/* Returns pressure in Pa as u32 (96386 = 963.86 hPa). */
u32 compensate_P(s32 adc_P) {
    s32 var1, var2;
    u32 p;
    var1 = (((s32)t_fine) >> 1) - (s32)64000;
    var2 = (((var1 >> 2) * (var1 >> 2)) >> 11) * (s32)dig_P6;
    var2 = var2 + ((var1 * (s32)dig_P5) << 1);
    var2 = (var2 >> 2) + (((s32)dig_P4) << 16);
    var1 = (((dig_P3 * (((var1 >> 2) * (var1 >> 2)) >> 13)) >> 3) +
            ((((s32)dig_P2) * var1) >> 1)) >> 18;
    var1 = ((((32768 + var1)) * (s32)dig_P1) >> 15);
    if (var1 == 0) return 0;                    /* division by zero guard */
    p = (((u32)(((s32)1048576) - adc_P) - (var2 >> 12))) * 3125;
    if (p < 0x80000000) p = (p << 1) / ((u32)var1);
    else                p = (p / (u32)var1) * 2;
    var1 = (((s32)dig_P9) * ((s32)(((p >> 3) * (p >> 3)) >> 13))) >> 12;
    var2 = (((s32)(p >> 2)) * (s32)dig_P8) >> 13;
    return p + ((var1 + var2 + dig_P7) >> 4);
}
```

A 64-bit variant (datasheet §4.2.3) gives full Q24.8 Pa accuracy but is unnecessary on
8-bit AVR; double-precision floats (§8.1) are for PC use only.

### Humidity (returns Q22.10 %RH; 47445 = 46.333 %RH)

```c
u32 compensate_H(s32 adc_H) {                  /* adc_H: 16-bit raw */
    s32 v = t_fine - (s32)76800;
    v = (((((adc_H << 14) - (((s32)dig_H4) << 20) - (((s32)dig_H5) * v)) + 16384) >> 15) *
         (((((((v * ((s32)dig_H6)) >> 10) * (((v * ((s32)dig_H3)) >> 11) + 32768)) >> 10) +
              2097152) * ((s32)dig_H2) + 8192) >> 14));
    v = v - ((((v >> 15) * (v >> 15)) >> 7) * ((s32)dig_H1)) >> 4);
    if (v < 0) v = 0;
    if (v > 419430400) v = 419430400;
    return (u32)(v >> 12);
}
```

## 8. Timing

Measurement time (ms), N = oversampling factor (e.g. osrs_x=100 → N=1):

```
t_meas ≈ 1 + [2·N_t]      (if osrs_t ≠ 0)
         + [2·N_p + 0.5]  (if osrs_p ≠ 0)
         + [2·N_h + 0.5]  (if osrs_h ≠ 0)
```

Example: T×1, P×4, H off → 1 + 2 + 8.5 = 11.5 ms.

- Forced mode max rate: 1000 / t_meas Hz (forcing faster just saturates).
- Normal mode rate: 1000 / (t_meas + t_standby) Hz.
- Poll `status.measuring` (bit 3 of 0xF3) to know when a conversion is done, or use a
  fixed delay ≥ t_meas.

## 9. Sanity checks & gotchas summary

- `id` (0xD0) must read **0x60** — this is the BME280 (BMP280 reads 0x56/57/58).
- Don't write reserved registers; **0xF6 is reserved** (do not include it in burst
  writes).
- `ctrl_hum` changes need a following `ctrl_meas` write to take effect.
- `config` writes in normal mode may be silently ignored → configure in sleep mode.
- Never read temp/pressure data registers in separate single-byte reads if you want
  consistent sets — use one burst read (0xF7…0xFE).
- Skipped channels output a constant (0x8000 / 0x80000), not zeros.
- Soft reset: `0xE0 ← 0xB6`; after reset everything (including filter and mode) returns
  to POR state.
- The datasheet also defines a self-test (§10): soft reset, then verify Chip-ID and
  trimming data, then compare measured T/P/H against plausibility limits
  (defaults: 0…40 °C, 900…1100 hPa, 20…80 %RH; return codes 0/10/20/30/31/40/41/42).
  No special register magic beyond normal operation — rarely needed.