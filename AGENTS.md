# AGENTS.md — onboarding for coding agents (soern/hctrl)

## Project overview

`hctrl` is a home-automation system built around **AVR ATmega328p** nodes (Arduino Nano
class) talking over a shared **RS485 bus** using the "homectrl" binary protocol. Each node
runs bare-metal C firmware (`switchctrl`, `relaisctrl`, plus an RS485 bootloader `rs485boot`),
reports sensor/switch state as packets, and reacts to commands. Host-side C tools and Python
test tooling (bus logger, RP2040 switch simulator) live alongside.

## Repo layout

```
common/                  shared protocol layer (compiled into firmware AND host tools)
  protocol.h             packet types, homectrl_hdr_t, packed structs, #pragma pack(push,1)
  homectrl_common.c/.h   rx/tx framing, CRC, device id from EEPROM; homectrl_ctx_t
  module.mk              module file: adds homectrl_common.c + include path
firmware/
  switchctrl/            switch-matrix node (the actively maintained target)
  relaisctrl/            relais/dimmer node — KNOWN BROKEN, does not build (see below)
  rs485boot/             RS485 bootloader ("nakkaloader485"), .text at 0x7000
  lib/1wire/             1-Wire / DS18x20 driver (module.mk)
  lib/uart/              manual software UART (module.mk) — used for RS485
  lib/twi/               TWI master submodule: avr-i2c-library (module.mk)
  lib/AVR-UART-BULLSHIT-lib/   empty dir; historical, do not use
host/
  mdrop/                 RS485→MQTT bridge (needs libmosquitto)
  bootloaderctrl/        RS485 bootloader host tool
  common/host_crc8.c     host-side CRC-8 clone of avr-libc's _crc8_ccitt_update
tools/
  rs485_logger.py        RS485 bus logger + homectrl protocol decoder
  rp2040_switch_test.py  automated switch-press test runner (RP2040 + bus logger)
  rp2040/                RP2040-Zero MicroPython switch simulator + README runbook
.gitmodules              submodules: AVR-UART-lib (top-level, empty/broken), bme280, twi
```

There is **no top-level Makefile** and no root README/AGENTS.md besides this file.
Each firmware/host dir builds standalone with its own Makefile.

## Prerequisites / toolchain

- `avr-gcc`, `avr-objcopy`, `avr-objdump`, `avrdude` (verified: avr-gcc 16.2.0 works)
- `python3` + `pyserial` (for tools/), `mpremote` (for RP2040 work)
- Submodules: `git submodule update --init` — only **`firmware/lib/twi/avr-i2c-library`**
  is actually needed (switchctrl includes `twi_master.h`). The `AVR-UART-lib` submodule
  (url `./switchctrl/lib/AVR-UART-lib/`) is a self-referential dead end; its dir is empty.
- `host/mdrop` additionally needs `libmosquitto` headers (not present on this box).

## Build

```
cd firmware/switchctrl && make        # verified: builds .elf/.hex/.bin/.srec + _eeprom images
cd firmware/switchctrl && make clean
```

- Toolchain flags come from the Makefile: `-mmcu=atmega328p -Os -Wall -Winline
  -DF_CPU=16000000 -DHWREV=0 -DUART_RX_BUFFER_SIZE=16 -DUART_TX_BUFFER_SIZE=32`.
- Sources are pulled in via **module.mk** files (`MODULES := ../../common ../lib/1wire
  ../lib/uart ../lib/twi`); each module.mk appends its `.c` files to `SRC` and its dir
  to `LIBS` (include paths). Edit those, not the OBJ list.
- Build outputs (`*.elf/.hex/.o/...`) are **not gitignored** except `__pycache__/`;
  don't commit them casually.
- `firmware/rs485boot` and `firmware/relaisctrl` currently **fail to build** (see
  Known-broken below).

## Flash / deploy

- The `flash` target in the Makefiles defaults to a **bootloader** path:
  `avrdude -c arduino -b 57600 -p atmega328p -P /dev/ttyUSB1 -U flash:w:switchctrl.hex`.
- Direct **ISP via USBasp** (used for this bench hardware):
  ```
  avrdude -c usbasp -p atmega328p -U flash:w:firmware/switchctrl/switchctrl.hex:i
  ```
- **EEPROM** must be written as Intel Hex (`-U eeprom:w:..._eeprom.hex:i`). The built
  `switchctrl_eeprom.hex` contains only `:00000001FF` — i.e. default `0xFF` at addr 0.
- **Device id**: read from EEPROM address 0 (`HOMECTRL_EEP_ADDR = 0x00`,
  `common/homectrl_common.h`) at init and re-read on every finalize. The bench AVR is
  programmed to **`0x7c`** (per `tools/rp2040/README.md`), written out-of-band via
  avrdude — `0x7c` appears nowhere in the repo source or built images. Broadcast addr:
  `HOMECTRL_ADDR_BCAST 0xff`.

## Test

- **Bus logger / decoder**:
  ```
  python3 tools/rs485_logger.py                 # defaults: all /dev/ttyUSB*, 57600 8N1
  python3 tools/rs485_logger.py -p /dev/ttyUSB0 -o log.txt --duration 10
  ```
  Frames on preamble `0xAA`, checks CRC-8, decodes all known packet types.
- **RP2040 switch test**: see **`tools/rp2040/README.md`** — it is a complete runbook
  (hardware wiring, mpremote install, pass criteria). Summary: RP2040-Zero drives the AVR
  switch rows push-pull (GP15=PD3, GP14=PD4, GP8=PD5, GP7=PD6; 1=open, 0=pressed),
  `python3 tools/rp2040_switch_test.py` correlates patterns against `swstat` packets.
  Expected for row pattern P: `stat[4] == [P*0x11]*4`.

## Architecture / protocol

### Packet framing (`common/protocol.h`, `common/homectrl_common.c`)

- Header: `homectrl_hdr_t` = `pre (0xAA), id, type, crc` (4 bytes), **packed**
  (`#pragma pack(push,1)` around the whole header section).
- **CRC-8 CCITT** over the whole packet (CRC byte position treated as `0x00`): poly
  `0x07`, init `0x00`, MSB-first, no reflection, no final xor (matches avr-libc
  `_crc8_ccitt_update`; host clone in `host/common/host_crc8.c`, Python in the tools).
- RX state machine lives in `homectrl_rx_handler(ctx)`: waits for preamble, filters on
  `id == my_addr`, computes expected length via `homectrl_pktlen()`, verifies CRC, and
  realigns the buffer (`_homectrl_align_rxbuf`) on garbage. Built-in handlers: echo
  rq/reply and `ctrl_rst` (magic = `id ^ 0x59`, triggers watchdog reset).

Packet types (`homectrl_type_e`): `swstat 0x5a`, `temp 0xa5`, `temp_hum 0xa6`,
`relais_stat 0xb5`, `relais_set 0xb2`, `dim_set 0xbd`, `dbg_str 0xf6`, `dbg 0xfc`,
`dbg_echo_rq/reply 0xfe/0xfa`, `ctrl_rst 0xc0`, `devinfo 0xd1`, plus `bl485_*`
bootloader types (`0xb1/0xb7/0xbe/0xbf/0xbc/0xb0`).

### RS485 transport

- UART is a **software/manual UART** (`firmware/lib/uart/uart.c`) at **57600 8N1**
  (`UART_BAUD_SELECT(57600,F_CPU)`, F_CPU=16 MHz).
- TX direction control: **PC3** is the RS485 ~RX/EN line — `homectrl_tx_packet()` drives
  PC3 high, `_delay_ms(5)` before sending, `_delay_ms(8)` after (crude, per code comment).

### switchctrl main loop (`firmware/switchctrl/main.c`, `homectrl.c`)

- Main loop multiplexes: `adc_tick()`, `switch_task(&ctx)`, `swctrl_tick(&ctx)`,
  `ow_temp_tick(&ctx)`, `homectrl_rx_handler(&ctx)`, `wdt_reset()` (WDTO_2S).
- **Switch matrix**: 8 column-select blocks (PB0–PB4, PC0, PC1, PD7 as outputs; PD3–PD6
  as inputs/rows). `switch_task()` steps `select_block` 0→7, then samples PIND and calls
  `swctrl_swstat_set(block, state, ctx)`. Each block yields one nibble; odd blocks land
  in the high nibble.
- **swstat prio/retransmit** (`homectrl.h`/`homectrl.c`): a state change sets
  `sw_prio_state = 3` and increments `sw_tx_serial`; `swctrl_tick()` transmits with
  intervals P0=41 ms, P1=157 ms, P2=421 ms, default P3=3701 ms, `HOMECTRL_NUM_SW_REPEAT`
  =4 packets per priority level, then decays the priority.
- `homectrl_ctx_t` (`my_addr`, rx buffer, lengths) is **threaded through the whole call
  chain** — every swctrl/protocol function takes `homectrl_ctx_t *ctx`. Keep it that way.

## Conventions & gotchas

- **ctx threading**: pass `homectrl_ctx_t *` explicitly; no globals for protocol state.
- **Packed structs everywhere** in `common/protocol.h` (`#pragma pack(push,1)`); bitfields
  are used for command bytes (`homectrl_pkt_relaisset_t`, `dim_set`). Respect endianness
  assumptions: multibyte fields are little-endian on the wire.
- **PD5 has no AVR pull-up** (`main.c` sets PORTD pull-ups on PD3/PD4/PD6 but *not* PD5).
  The RP2040 harness therefore drives rows **push-pull, never Hi-Z** (see
  `tools/rp2040/switchsim.py` safety comment).
- **Opening a serial port resets the AVR** (DTR/RTS on the USB-serial adapter) — a bus
  capture started after the AVR booted will show a fresh boot burst + `devinfo` packet.
  Don't interpret that as a crash.
- 1-Wire temperature packets report **`sensors=0`** on bench hardware (sensor absent) —
  not a bug.
- Last pre-sync `main` commit (`53166dc`) was marked `[BROKEN]`; the sync commit
  `bb3e493` fixed and built switchctrl.
- Comments in this codebase are terse/blunt and occasionally profane; match the local
  style, don't "professionalize" unrelated code.

## Known-broken / caveats (verified)

- **`firmware/relaisctrl` does not build**: `main.c` includes `usart.h` from the
  unmappable `AVR-UART-lib` submodule (empty dir; `.gitmodules` url is a relative
  `./switchctrl/lib/AVR-UART-lib/` that doesn't exist). Its Makefile also references
  `lib/1wire` relative to its own dir, which doesn't exist. Pre-existing — don't try to
  fix it as drive-by work.
- **`firmware/rs485boot` does not build** with current GCC: `nl485_main.c:110` passes
  `(uint8_t *) &pkt` where `homectrl_hdr_t *` is expected — GCC ≥14 makes
  `-Wincompatible-pointer-types` a hard error. Fixable, but out of scope unless asked.
- **`host/mdrop`** needs `libmosquitto` (`-lmosquitto`), absent on this machine;
  `host/bootloaderctrl`/`host_crc8` build with plain gcc (not tested here).
- Build artifacts in `firmware/switchctrl/` (`switchctrl.hex` etc.) are untracked and
  pre-date this doc; regenerate with `make` rather than trusting them.