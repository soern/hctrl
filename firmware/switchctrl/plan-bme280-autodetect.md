# Plan: BME280 auto-detection on switchctrl

Status: PLAN ONLY — nothing implemented yet.
Date: 2026-12-07

## Goal

Each switchctrl device carries **either** a 1-Wire temp sensor (DS18B20/DS18S20 on PC2)
**or** a BME280 on I2C (PC4=SDA, PC5=SCL). At startup the firmware must auto-detect
which one is present and then poll it on a regular interval, reusing the existing
1-Wire polling cadence/logic.

## Current state (verified)

- `main.c`: calls `ow_temp_init()` + `ow_temp_tick()` every loop iteration; already
  includes `twi_master.h` and calls `tw_init(TW_FREQ_100K, true)` — but the TWI init
  result is unused today.
- `ow_temp.c`: `ow_temp_init()` enumerates up to 8 DS18B20/DS18S20 via 1-Wire search;
  `ow_temp_tick()` counts down in 1 s steps (`time_get_s()`), issues a convert command
  one tick before the interval expires, then reads and TXes a `homectrl_pkt_temp_t`
  (`ha_type_temp`, 0xA5) every `HOMECTRL_TEMP_MEAS_INTERVAL` (= 47 s, homectrl.h).
- `twi_temp.c/h`: stubs (`twi_temp_init()`, `twi_temp_tick()` empty). **Not** in the
  Makefile `SRC` — currently dead code.
- `protocol.h` already defines `ha_type_temp_hum` (0xA6) and `homectrl_pkt_hpt_t`
  {hum u16, pres u16, temp i16}. Nothing in firmware or host uses it yet.
- `lib/twi/avr-i2c-library/twi/`: generic I2C master (`tw_init`,
  `tw_master_transmit`, `tw_master_receive`). No register-read helper yet.
- `lib/bme280/`: empty directory — driver must be written from scratch.
- Flash budget: current build is ~5.4 KB of 32 KB (ATmega328P, -Os). Ample headroom.
- Pin map: no conflicts — 1-Wire = PC2, I2C = PC4/PC5, RS485 DE = PC3, block select
  = PC0/PC1 + PB0..PB4 + PD7.
- Toolchain: `avr-gcc` present on this host; flashing via usbasp
  (`avrdude -c usbasp -p m328p ...`).

## Design

### 1. BME280 driver — `lib/bme280/bme280.h` / `bme280.c` (new)

Bosch integer compensation (no float; AVR has no FPU — follow the official integer
API from the BME280 datasheet/AppNote):

- `bme280_init(uint8_t addr)` → returns 0 on success:
  - probe chip-id register 0xD0; expect `0x60`;
  - read calibration/trimming params (0x88..0xA1, 0xE1..0xE5);
  - write `ctrl_meas` (osrs_t x2? → x2 temp, x2? pressure, mode forced),
    `ctrl_hum` (osrs_h x2? / resolution per poll budget), `config` (standby 0.5 s? / filter off).
- `bme280_trigger()` → write `ctrl_meas` with forced mode (start one conversion).
- `bme280_read(int32_t *temp, uint32_t *hum, uint32_t *pres)` → read 8 raw registers
  (0xF7..0xFE), apply compensation, return scaled values + status.
- I2C address: try `0x76` (SDO→GND) then `0x77` (SDO→VDD); store the one that answered.
- Needs a small `reg_read(addr, reg, buf, len)` helper (write reg addr + repeated-start
  read) — either add to `bme280.c` or extend `lib/twi`.
- `lib/bme280/module.mk` mirroring `lib/twi/module.mk` so the Makefile picks it up.

### 2. Auto-detection — `main.c` (startup)

New small function, e.g. `sensor_mode_detect()` in `twi_temp.c` (or main.c):

1. `tw_init` already runs before detection (keep current order).
2. Probe I2C: for addr in {0x76, 0x77}: read chip ID @0xD0 → `0x60`? → BME280 present.
3. If found → `BME280` mode: `bme280_init()`, skip 1-Wire entirely.
4. Else → `ONEWIRE` mode: existing `ow_temp_init()` path unchanged.
5. Optional (recommended): encode the detected sensor type into the devinfo packet
   (`homectrl_tx_devinfo`) so the host can tell which device is which.

Fallback note: if a device has *neither*, keep today's behavior (ow_num_devs = 0, no
temp packets) and make sure `twi_temp_tick` no-ops when BME280 init failed.

### 3. Polling — `twi_temp.c` implementation

Mirror `ow_temp_tick()` structure exactly so cadence/behavior matches the 1-Wire logic:

- static `next_tx_cnt` seeded at 5 (5 s after boot), `next_s` second-gate via
  `time_get_s()`;
- at `next_tx_cnt == 1`: `bme280_trigger()` (forced-mode conversion);
- at `next_tx_cnt == 0`: `bme280_read()` → fill `homectrl_pkt_hpt_t` →
  `homectrl_finalize_packet(ctx, hdr, ha_type_temp_hum)` + `homectrl_tx_packet()`;
- `next_tx_cnt = HOMECTRL_TEMP_MEAS_INTERVAL` (same 47 s interval; forced-mode
  conversion of a BME280 finishes in « 1 s at x2 oversampling, so the 1-tick gap
  matches the DS18B20 750 ms pattern).
- Scaling decision to pin down: `pkt_hpt.temp` int16 — keep 0.01 °C like the 1-Wire
  packets? `hum` u16 and `pres` u16 need documented units (e.g. hum 0.1 %RH,
  pres 0.1 hPa → fits u16). Document in the header.
- On read failure: send last-known/0xFFFF sentinel like ow_temp does, and retry next
  interval (do **not** re-detect mid-run; detection is startup-only).

### 4. Build wiring — `switchctrl/Makefile`

- `SRC += twi_temp.c`
- `MODULES += ../lib/bme280`
- bump `FW_VER_MINOR` (1 → 2).

### 5. Host-side (follow-up, out of scope unless requested)

`host/mdrop` does not parse 0xA6 yet. Flag for a separate task: add `ha_type_temp_hum`
decoding + display/logging so BME280 data is actually visible.

## Test plan

1. **Build**: `make` clean; check `switchctrl.map`/`avr-size` stays well under 32 KB.
2. **Bench, BME280 device** (this host's switchctrl via usbasp):
   - flash with `avrdude -c usbasp -p m328p -U flash:w:switchctrl.hex`
     (note: Makefile FLASHCMD defaults to `-c arduino /dev/ttyUSB1` — add a usbasp
     target or pass FLASHCMD on the command line);
   - bus-sniff with `tools/rs485_logger.py` (has homectrl protocol decoder) → expect
     0xA6 packets every 47 s, 5 s after boot, plausible temp/hum/pres.
3. **Bench, 1-Wire device**: expect unchanged 0xA5 behavior (regression check).
4. **Neither connected**: no crash, no temp packets, switches/RS485 still work.
5. WDT: verify no 2 s resets (I2C reads are sub-ms; fine, but confirm on hardware).

## Risks / open questions

- **SDO strap unknown** → probe both 0x76/0x77 (handled above).
- **Flash/RAM**: compensation tables are small; watch int64 usage under -Os (avoid
  `long long` where int32 suffices).
- **Packet scaling for 0xA6** not yet defined anywhere — must be agreed before the
  host parser is written (see 5).
- If BME280 init succeeds but reads fail persistently, consider falling back to 1-Wire
  at runtime — **not** planned (hardware guarantees one sensor), keep it simple.

## Files touched (when implemented)

| File | Change |
|---|---|
| `firmware/lib/bme280/bme280.{h,c}` | new driver |
| `firmware/lib/bme280/module.mk` | new |
| `firmware/switchctrl/twi_temp.{h,c}` | implement detection + tick |
| `firmware/switchctrl/main.c` | startup detection, conditional init/tick, devinfo flag |
| `firmware/switchctrl/Makefile` | SRC/MODULES/version |
| `host/mdrop/*` | follow-up: 0xA6 parsing |