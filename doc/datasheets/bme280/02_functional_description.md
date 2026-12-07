# BME280 Functional Description (condensed)

Source: Bosch Sensortec BME280 datasheet, doc **BST-BME280-DS001-23**, Revision 1.23 (01/2022), **Chapter 3 "Functional description", pp. 14–22** (PDF page numbers == printed page numbers). Original: `~/tmp/bst-bme280-ds002.pdf`.

## 3.1 Block diagram (p. 14, Figure 2)

Simplified block diagram: three sensing elements (pressure, humidity, temperature), each with a front-end, feeding an ADC. Analog & digital voltage regulator (VDD), voltage reference, and OSC/POR/NVM blocks support the logic and interface. Interface pins: SDI, SDO, SCK, CSB. Separate supplies: VDD (sensor), VDDIO (digital interface).

## 3.2 Power management (p. 14)

- **VDD**: main supply for all internal analog/digital blocks. **VDDIO**: supply for the digital interface only.
- Built-in **power-on reset (POR)**: resets logic + register values once both VDD and VDDIO reach minimum levels. No constraints on ramp slope or sequence of VDD/VDDIO. After power-up the sensor is in **sleep mode**.
- **Prohibited**: any interface pin (SDI/SDO/SCK/CSB) held high while VDDIO = 0 — excessive current through ESD diodes can destroy the device.
- If VDDIO is supplied but VDD is not, interface pins are high-Z — the bus can be used freely before VDD is applied.
- Reset options: cycle VDD, or soft-reset command. Cycling VDDIO alone does **not** reset the sensor.

## 3.3 Sensor modes (pp. 14–16)

Selected via `ctrl_meas.mode[1:0]` (datasheet §5.4.5):

| Mode | mode[1:0] | Behavior |
|---|---|---|
| Sleep | `00` | No operation; lowest power; **default after POR**; all registers accessible (incl. chip ID and trim/compensation coefficients); no interface-timing restrictions. |
| Forced | `01` | Exactly **one** measurement per selection (per configured oversampling/filter options), results stored in data registers, then automatic return to sleep. Must re-select forced mode for the next measurement. Recommended for low sample rate or host-synchronized readout. |
| Normal | `11` | Perpetual cycling: active measurement period + standby period. Standby time set by `t_sb[2:0]`, 0.5 ms … 1000 ms. Cycle time = measurement time + standby time. Standby current IDDSB is slightly above sleep current. Last results always readable without extra writes. Recommended when using the IIR filter (filters short-term disturbances, e.g. blowing into the sensor). |

### 3.3.1 Mode transitions (p. 15)

- Power off = VDD or VDDIO = 0. VDD+VDDIO supplied → sleep mode. Sleep → forced/normal via mode[1:0]; forced → sleep after one measurement; normal cycles (measurement ↔ standby).
- While a measurement is running, a mode-switch command is **delayed until the measurement ends**. Further mode-change or `ctrl_hum` register writes are **ignored** until the pending mode change executes.
- Transitions other than the drawn ones are stability-tested but not recommended.

## 3.4 Measurement flow (pp. 17–19)

Per measurement cycle (Figure 6, p. 17):

1. **Measure temperature** (oversampling `osrs_t`; skipped if `osrs_t = 0`)
2. **Measure pressure** (oversampling `osrs_p`; skipped if `osrs_p = 0`)
3. **Measure humidity** (oversampling `osrs_h`; skipped if `osrs_h = 0`)
4. **IIR filter** pressure/temperature outputs (if enabled); humidity never filtered.
5. Copy (filtered) values to output registers.

ADC order within a cycle: **temperature → pressure → humidity**. Temperature is measured first because it is used to compensate pressure and humidity. Oversampling (`osrs_t/p/h`, settings in §5.4.3/§5.4.5) reduces noise; each measurement can be enabled or skipped (`×0`).

### 3.4.1 Humidity (p. 17)

- Oversampling optional (`osrs_h`), fixed **16-bit ADC output** resolution.

### 3.4.2 Pressure (p. 17)

- Oversampling optional (`osrs_p`). Resolution depends on IIR filter:
  - IIR **on**: 20 bit
  - IIR **off**: 16 + (osrs_p − 1) bit (e.g. 18 bit at osrs_p = 3)

### 3.4.3 Temperature (p. 17–18)

- Oversampling optional (`osrs_t`); skipping allows very fast pressure-only measurement. Resolution:
  - IIR **on**: 20 bit
  - IIR **off**: 16 + (osrs_t − 1) bit (e.g. 18 bit at osrs_t = 3)

### 3.4.4 IIR filter (pp. 18–19)

- Filters **temperature and pressure only** (not humidity). Reduces output bandwidth ~10× and raises P/T resolution to 20 bit. Purpose: suppress short-term disturbances (slamming door/window, wind).
- Update formula:

  ```
  data_filtered = (data_filtered_old × (filter_coefficient − 1) + data_ADC) / filter_coefficient
  ```

  where `data_filtered_old` = filter memory, `data_ADC` = current ADC value. Result written to output registers and kept in filter memory.
- **Table 6** — coefficient vs. step response (samples to reach ≥75 % of a step):

  | Filter coefficient | Samples to ≥75 % |
  |---|---|
  | off | 1 |
  | 2 | 2 |
  | 4 | 4 |
  | 8 | 8 |
  | 16 | 16 |

- Larger coefficient = slower response. Actual response time depends on the sample/output rate (known ODR needed); see §9.4 for calculation.
- **Writing the filter register resets the filter**: next ADC values pass through unchanged and become the initial filter-memory values.
- If a measurement (T or P) is skipped, its filter memory is **kept** (even though output registers read 0x80000). Re-enabling the measurement resumes filtering from the old memory value — write to the filter register first to re-initialize if unwanted.
- Note: BME280 does not sample continuously; signals faster than the sensor sampling rate can suffer aliasing. Environmental fluctuations (e.g. windows) are <5 Hz, so ODR = 10 Hz satisfies Nyquist.
- Step response curves for off/2/4/8/16 shown in Figure 7 (p. 19), plotted vs. number of samples.

## 3.5 Recommended modes of operation (pp. 19–21)

| Use case | Mode | Oversampling (P/T/H) | IIR filter | Current | RMS noise | Output rate | Notes |
|---|---|---|---|---|---|---|---|
| Weather monitoring | forced, 1 sample/min | ×1 / ×1 / ×1 | off | 0.16 µA | 3.3 Pa (30 cm), 0.07 %RH | 1/60 Hz | minimal power, all three quantities |
| Humidity sensing | forced, 1 sample/s | ×0 / ×1 / ×1 | off | 2.9 µA | 0.07 %RH | 1 Hz | forced mode for sync + low power; normal mode also possible |
| Indoor navigation | normal, t_sb = 0.5 ms | ×16 / ×2 / ×1 | coeff 16 | 633 µA | 0.2 Pa (1.7 cm) | 25 Hz | bandwidth 0.53 Hz, 75 % response 0.9 s; ≈ Android SENSOR_DELAY_NORMAL/UI |
| Gaming | normal, t_sb = 0.5 ms | ×4 / ×1 / ×0 | coeff 16 | 581 µA | 0.3 Pa (2.5 cm) | 83 Hz | bandwidth 1.75 Hz, 75 % response 0.3 s; ≈ Android SENSOR_DELAY_GAMING/FASTEST |

## 3.6 Noise (pp. 21–22)

- Noise depends on oversampling and (for P/T) the filter setting. Values = average standard deviation of 32 consecutive samples at highest sampling speed (excludes long-term drift). Noise depends on both humidity/pressure oversampling **and** temperature oversampling (temperature is used for compensation). The listed combinations give optimal power-to-noise ratio.
- **Humidity noise (Table 11)**, RMS [%RH] at 25 °C, by H/T oversampling (typ. current at 1 Hz forced mode incl. IDDSM):

  | H/T osrs | Noise [%RH] | Current [µA] |
  |---|---|---|
  | ×1/×1 | 0.07 | 1.8 |
  | ×2/×1 | 0.05 | 2.5 |
  | ×4/×1 | 0.04 | 3.8 |
  | ×8/×1 | 0.03 | 6.5 |
  | ×16/×1 | 0.02 | 11.7 |

- **Pressure noise (Table 12)**, RMS [Pa] at 25 °C, by P/T oversampling × IIR coefficient:

  | P/T osrs | off | 2 | 4 | 8 | 16 | Current [µA] |
  |---|---|---|---|---|---|---|
  | ×1/×1 | 3.3 | 1.9 | 1.2 | 0.9 | 0.4 | 2.8 |
  | ×2/×1 | 2.6 | 1.5 | 1.0 | 0.6 | 0.4 | 4.2 |
  | ×4/×1 | 2.1 | 1.2 | 0.8 | 0.5 | 0.3 | 7.1 |
  | ×8/×1 | 1.6 | 1.0 | 0.6 | 0.4 | 0.2 | 12.8 |
  | ×16/×2 | 1.3 | 0.8 | 0.5 | 0.4 | 0.2 | 24.9 |

- **Temperature dependence of pressure noise (Table 13)**: −10 °C → +25 % vs 25 °C; 25 °C → ±0 %; 75 °C → −5 %.
- **Temperature noise (Table 14)**, RMS [°C] at 25 °C: ×1 → 0.005; ×2 → 0.004; ×4 → 0.003; ×8 → 0.003; ×16 → 0.002.
