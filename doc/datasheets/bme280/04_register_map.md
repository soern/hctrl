# BME280 — Global memory map and register description

Source: Bosch Sensortec, BME280 Data sheet, document number
**BST-BME280-DS001-23 Revision_1.23_012022**, **Chapter 5 (pp. 26–31)**:
5.1 General remarks, 5.2 Register compatibility to BMP280, 5.3 Memory map,
5.4 Register description. PDF page numbers == printed page numbers.

Related: calibration/trimming parameters are described in section 4.2.2
(p. 24–25, `calib00…calib41` at `0x88…0xA1` and `0xE1…0xE7`).

---

## 1. General remarks (5.1)

- All communication with the device is performed by reading from and writing
  to registers. Registers have a width of **8 bits**.
- Several registers are **reserved**; they should not be written to and no
  specific value is guaranteed when they are read.
- Interface details (I²C / SPI, 4-wire / 3-wire): see datasheet chapter 6.

## 2. Register compatibility to BMP280 (5.2)

The BME280 is **downward register compatible** to the BMP280: pressure and
temperature control and readout are identical. Exceptions (Table 17):

| Register | Bits | Content | BMP280 | BME280 |
|---|---|---|---|---|
| `0xD0` "id" | 7:0 | chip_id | Read value is `0x56` / `0x57` (samples), `0x58` (mass production) | Read value is **`0x60`** |
| `0xF5` "config" | 7:5 | t_sb | `'110'`: 2000 ms, `'111'`: 4000 ms | `'110'`: 10 ms, `'111'`: 20 ms |
| `0xF7…0xF9` "press" | 19:0 | press | Resolution (16…20 bit) depends only on `osrs_p` | Without filter, resolution depends on `osrs_p`; **when using filter, resolution is always 20 bit** |
| `0xFA…0xFC` "temp" | 19:0 | temp | Resolution (16…20 bit) only depends on `osrs_t` | Without filter, resolution depends on `osrs_t`; **when using filter, resolution is always 20 bit** |

## 3. Memory map (5.3, Table 18)

Reserved registers are not shown.

| Register name | Address | Description (bit fields) | Type | Reset state |
|---|---|---|---|---|
| hum_lsb | `0xFE` | `hum_lsb<7:0>` | read only | `0x00` |
| hum_msb | `0xFD` | `hum_msb<7:0>` | read only | `0x00` |
| temp_xlsb | `0xFC` | `temp_xlsb<7:4>` (bits 3:0 reserved/0) | read only | `0x00` |
| temp_lsb | `0xFB` | `temp_lsb<7:0>` | read only | `0x00` |
| temp_msb | `0xFA` | `temp_msb<7:0>` | read only | `0x00` |
| press_xlsb | `0xF9` | `press_xlsb<7:4>` (bits 3:0 reserved/0) | read only | `0x00` |
| press_lsb | `0xF8` | `press_lsb<7:0>` | read only | `0x00` |
| press_msb | `0xF7` | `press_msb<7:0>` | read only | `0x00` |
| config | `0xF5` | bit7:5 `t_sb<2:0>`, bit4:2 `filter<2:0>`, bit1 0, bit0 `spi3w_en<0>` | read / write | `0x00` |
| ctrl_meas | `0xF4` | bit7:5 `osrs_t<2:0>`, bit4:2 `osrs_p<2:0>`, bit1:0 `mode<1:0>` | read / write | `0x00` |
| status | `0xF3` | bit3 `measuring<0>`, bit0 `im_update<0>` | read only | `0x00` |
| ctrl_hum | `0xF2` | bit2:0 `osrs_h<2:0>` | read / write | `0x00` |
| calib26…calib41 | `0xE1…0xF0` | calibration data (humidity trims, see 4.2.2) | read only | individual |
| reset | `0xE0` | `reset<7:0>` | write only | `0x00` |
| id | `0xD0` | `chip_id<7:0>` | read only | `0x60` |
| calib00…calib25 | `0x88…0xA1` | calibration data (temperature/pressure trims, see 4.2.2) | read only | individual |

Address regions (per the Table 18 figure):
- `0x88…0xA1` — calibration data
- `0xD0` — chip ID (read only)
- `0xE0` — reset (write only)
- `0xE1…0xF0` — calibration data (read only)
- `0xF2…0xF5` — control registers (read/write)
- `0xF3` — status (read only)
- `0xF7…0xFE` — data registers (read only)

---

## 4. Register description (5.4)

### 4.1 `0xD0` — "id" (5.4.1)

Contains the chip identification number `chip_id[7:0]`, which is **`0x60`**.
Can be read as soon as the device finished the power-on-reset.

### 4.2 `0xE0` — "reset" (5.4.2)

Contains the soft reset word `reset[7:0]`. If the value **`0xB6`** is written
to the register, the device is reset using the complete power-on-reset
procedure. Writing other values than `0xB6` has no effect. The readout value
is always `0x00`.

### 4.3 `0xF2` — "ctrl_hum" (5.4.3)

Sets the humidity data acquisition options. Changes to this register **only
become effective after a write operation to "ctrl_meas"** (0xF4).

| Register | Name | Description |
|---|---|---|
| Bit 2, 1, 0 | `osrs_h<2:0>` | Controls oversampling of humidity data. |

**Table 20: register settings `osrs_h`**

| `osrs_h<2:0>` | Humidity oversampling |
|---|---|
| `000` | Skipped (output set to `0x8000`) |
| `001` | oversampling ×1 |
| `010` | oversampling ×2 |
| `011` | oversampling ×4 |
| `100` | oversampling ×8 |
| `101`, others | oversampling ×16 |

### 4.4 `0xF3` — "status" (5.4.4)

Contains two status bits (read only).

| Register | Name | Description |
|---|---|---|
| Bit 3 | `measuring<0>` | Automatically set to `'1'` whenever a conversion is running and back to `'0'` when the results have been transferred to the data registers. |
| Bit 0 | `im_update<0>` | Automatically set to `'1'` when the NVM data are being copied to image registers and back to `'0'` when the copying is done. The data are copied at power-on-reset and **before every conversion**. |

### 4.5 `0xF4` — "ctrl_meas" (5.4.5)

Sets the pressure and temperature data acquisition options. The register
**needs to be written after changing "ctrl_hum" for the changes to become
effective** (this write also latches the config of ctrl_hum).

| Register | Name | Description |
|---|---|---|
| Bit 7, 6, 5 | `osrs_t<2:0>` | Controls oversampling of temperature data. |
| Bit 4, 3, 2 | `osrs_p<2:0>` | Controls oversampling of pressure data. |
| Bit 1, 0 | `mode<1:0>` | Controls the sensor mode of the device. |

**Table 23: register settings `osrs_p`**

| `osrs_p<2:0>` | Pressure oversampling |
|---|---|
| `000` | Skipped (output set to `0x80000`) |
| `001` | oversampling ×1 |
| `010` | oversampling ×2 |
| `011` | oversampling ×4 |
| `100` | oversampling ×8 |
| `101`, others | oversampling ×16 |

**Table 24: register settings `osrs_t`**

| `osrs_t<2:0>` | Temperature oversampling |
|---|---|
| `000` | Skipped (output set to `0x80000`) |
| `001` | oversampling ×1 |
| `010` | oversampling ×2 |
| `011` | oversampling ×4 |
| `100` | oversampling ×8 |
| `101`, others | oversampling ×16 |

**Table 25: register settings `mode`**

| `mode<1:0>` | Mode |
|---|---|
| `00` | Sleep mode |
| `01` and `10` | Forced mode |
| `11` | Normal mode |

### 4.6 `0xF5` — "config" (5.4.6)

Sets the rate, filter and interface options. **Writes to the "config" register
in normal mode may be ignored. In sleep mode writes are not ignored.**

| Register | Name | Description |
|---|---|---|
| Bit 7, 6, 5 | `t_sb<2:0>` | Controls inactive duration t_standby in normal mode. |
| Bit 4, 3, 2 | `filter<2:0>` | Controls the time constant of the IIR filter. |
| Bit 0 | `spi3w_en<0>` | Enables 3-wire SPI interface when set to `'1'`. (Bit 1 is reserved/0.) |

**Table 27: `t_sb` settings**

| `t_sb<2:0>` | t_standby [ms] |
|---|---|
| `000` | 0.5 |
| `001` | 62.5 |
| `010` | 125 |
| `011` | 250 |
| `100` | 500 |
| `101` | 1000 |
| `110` | 10 |
| `111` | 20 |

**Table 28: `filter` settings**

| `filter<2:0>` | Filter coefficient |
|---|---|
| `000` | Filter off |
| `001` | 2 |
| `010` | 4 |
| `011` | 8 |
| `100`, others | 16 |

### 4.7 `0xF7…0xF9` — "press" (5.4.7)

Raw pressure measurement output data `up<19:0>` (20 bit, MSB-first across
registers; read 0xF7 first — burst reads auto-increment).

| Register | Name | Description |
|---|---|---|
| `0xF7` | `press_msb<7:0>` | MSB part `up<19:12>` of the raw pressure measurement output data. |
| `0xF8` | `press_lsb<7:0>` | LSB part `up<11:4>` of the raw pressure measurement output data. |
| `0xF9` (bits 7, 6, 5, 4) | `press_xlsb<3:0>` | XLSB part `up<3:0>` of the raw pressure measurement output data. Contents depend on temperature resolution. |

### 4.8 `0xFA…0xFC` — "temp" (5.4.8)

Raw temperature measurement output data `ut<19:0>` (20 bit).

| Register | Name | Description |
|---|---|---|
| `0xFA` | `temp_msb<7:0>` | MSB part `ut<19:12>` of the raw temperature measurement output data. |
| `0xFB` | `temp_lsb<7:0>` | LSB part `ut<11:4>` of the raw temperature measurement output data. |
| `0xFC` (bits 7, 6, 5, 4) | `temp_xlsb<3:0>` | XLSB part `ut<3:0>` of the raw temperature measurement output data. Contents depend on pressure resolution. |

### 4.9 `0xFD…0xFE` — "hum" (5.4.9)

Raw humidity measurement output data `uh<15:8>` / `uh<7:0>` (16 bit).

| Register | Name | Description |
|---|---|---|
| `0xFD` | `hum_msb<7:0>` | MSB part `uh<15:8>` of the raw humidity measurement output data. |
| `0xFE` | `hum_lsb<7:0>` | LSB part `uh<7:0>` of the raw humidity measurement output data. |

Note: the datasheet text for 5.4.9 says "The 'temp' register contains the raw
temperature measurement output data ut<19:0>" — this is an apparent copy/paste
error in the datasheet; the register table itself (Table 31) and the memory
map confirm 0xFD/0xFE hold the raw humidity data.

---

## Driver-author notes (derived from the above, not verbatim datasheet text)

- Read order for full data: burst-read from `0xF7` through `0xFE` (8 bytes:
  press msb/lsb/xlsb, temp msb/lsb/xlsb, hum msb/lsb).
- `id` (`0x60`) can be polled after power-on to detect device readiness.
- Init sequence: write `ctrl_hum` (0xF2) **then** `ctrl_meas` (0xF4);
  write `config` (0xF5) **while in sleep mode** (writes in normal mode may be
  ignored).
- `osrs_x` = `101…111` all mean ×16; "skipped" channels produce the placeholder
  value (`0x8000` humidity, `0x80000` pressure/temperature) — do not feed those
  into compensation formulas.
- All control/status data registers are little-endian-ish per field above:
  MSB first, raw values are left-justified (pressure/temp 20 bit stored in
  24/24/16 bit spaces).