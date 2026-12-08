# RP2040 switch-press test — runbook

Verifies the `switchctrl` firmware reads its switch inputs correctly: an RP2040-Zero
simulates button presses on the AVR's switch-matrix **rows**; we observe the resulting
`swstat` packets on the RS485 bus.

## Hardware
- **RP2040-Zero** (MicroPython) on `<rp2040-port>`, wired to the AVR switch rows.
- **AVR** atmega328p running `switchctrl` (device id `0x7c`) on the RS485 bus.
- **RS485 bus adapter**, 57600 8N1: `<bus-port>`. Not the nano port (the CH340 on 0x7c).
  Ports are identified by role, see [doc/serial-ports.md](../../doc/serial-ports.md).

Row mapping (RP2040 drives these **push-pull**; `1` = open/HIGH, `0` = pressed/LOW,
active-low):

| swstat bit | AVR row | RP2040 GP |
|-----------|---------|-----------|
| bit0 | PD3 | GP15 |
| bit1 | PD4 | GP14 |
| bit2 | PD5 | GP8 |
| bit3 | PD6 | GP7 |

PD3/PD4/PD6 have 5 V AVR pull-ups. This bench's RP2040 is 5 V tolerant (operator-confirmed);
note the RP2040 datasheet default is *not* 5 V tolerant (abs-max VDD+0.6 V), so re-verify
on other boards. Rows are always driven as outputs (never left Hi-Z).

## One-time RP2040 setup
The board runs `switchsim.py` + a launcher `main.py` (the original SSD1306 `main.py` is
backed up on-board as `main_old.py`). To (re)install:
```
mpremote connect <rp2040-port> cp tools/rp2040/switchsim.py :switchsim.py
mpremote connect <rp2040-port> cp tools/rp2040/main.py     :main.py
```

## Run the automated test
```
python3 tools/rp2040_switch_test.py --bus <bus-port>   # always pass --bus explicitly; add --settle / --timeout to tune
```
`--bus` defaults to a fixed ttyUSB name, which can point at the nano port, so always pass
`--bus <bus-port>` explicitly. The nano port works for this test only because it sees 0x7c's own
`swstat`, but opening it resets the AVR into the rs485boot window (~10 s). Don't use it.
It spawns `tools/rs485_logger.py` on the bus, drives the RP2040 through the sequence over
a persistent REPL, correlates, and prints PASS/FAIL. Expected `stat[4] = [P*0x11]*4`
(P = row pattern): `all_open→ff ff ff ff`, PD3→`ee…`, PD4→`dd…`, PD5→`bb…`, PD6→`77…`,
`0x3→33…`, `0x0→00…`.

## Manual / interactive
```
mpremote connect <rp2040-port> repl
>>> import switchsim
>>> switchsim.press_bit(0)      # PD3 low, others high
>>> switchsim.set_pattern(0x3)  # arbitrary 4-bit pattern
>>> switchsim.all_open()
>>> switchsim.read_rows()       # readback, e.g. 0xf
```
Watch the bus with `python3 tools/rs485_logger.py -p <bus-port>`.

## Pass criteria
- Each commanded pattern yields ≥1 `swstat` packet with `stat[4] == [P*0x11]*4`, `crc=OK`.
- `ser` (sw_tx_serial) advances on each change; a fast burst (~41 ms × ~4) follows each change.

## Notes
- Opening the nano port resets the AVR (DTR) → expect a ~10 s boot window and devinfo first.
  Port roles: [doc/serial-ports.md](../../doc/serial-ports.md).
- Transient `swstat` mid-change is normal (the scan has no setup delay); the runner settles
  before comparing.
- Optional extension — per-block mux check: read the column-select lines (GP1–GP6 =
  PB4/PB3/PB2/PB1/PB0/PD7; blocks 5/6 use PC0/PC1, which are **not** wired) to confirm each
  block's read lands in the right nibble. Derive the expected nibble per column from the
  `switch` cases in `firmware/switchctrl/main.c` (block→column: 0→PB0 … 4→PB4, 5→PC0,
  6→PC1, 7→PD7). Columns are 5 V from the AVR — safe on this board per the operator.
- `TEMP` packets report `sensors=0` (1-Wire sensor absent) — unrelated to this test.