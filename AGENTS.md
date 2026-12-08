# AGENTS.md — onboarding for coding agents (soern/hctrl)

## Project overview

`hctrl` is a home-automation system: **AVR ATmega328p** nodes on a shared **RS485 bus**
speaking the "homectrl" binary protocol. Bare-metal C firmware per node (`switchctrl`,
`relaisctrl`, RS485 bootloader `rs485boot`), host-side C tools, and Python test tooling
(bus logger, RP2040 switch simulator). `switchctrl` reads a BME280 over I²C with a
1-Wire fallback.

## Repo layout

```
common/      shared protocol layer, compiled into firmware AND host tools
firmware/
  switchctrl/   switch-matrix node (+ BME280)
  relaisctrl/   relais/dimmer node — BROKEN, does not build
  rs485boot/    RS485 bootloader (bench/fuse notes inside)
  lib/          drivers: 1wire, uart, twi (submodule), bme280;
                1wire.trash/ and old-uart/ are DEAD — don't build against them
host/        mdrop (RS485→MQTT bridge), bootloaderctrl (C, legacy — superseded
             by tools/bootloaderctrl.py), host_crc8
tools/       rs485_logger.py, rp2040_switch_test.py, rp2040/ (simulator + runbook),
             bootloaderctrl.py (RS485 bootloader flasher) + bus_sim.py + tests/
doc/         datasheets/atmega328p/ and datasheets/bme280/ (condensed markdown), serial-ports.md
```

No top-level Makefile; each firmware/host dir builds standalone.

## Prerequisites

`avr-gcc`/`avrdude`, `python3` + `pyserial` (plus `mpremote` for RP2040 work).
`git submodule update --init` — the only submodule is `firmware/lib/twi/avr-i2c-library`.

## Build / test

- Build: `cd firmware/switchctrl && make`; outputs are gitignored.
- Test tooling: `python3 tools/rs485_logger.py` (bus logger/decoder);
  `python3 -m pytest tools/tests/` (bootloaderctrl port: CRC cross-checks vs C,
  parser fuzz, mock-responder flows, C↔Python PTY equivalence);
  full runbooks (wiring, flash procedure) inside `tools/rp2040/` and `firmware/rs485boot/`.

## Where details live

- Protocol specifics (packets, framing, CRC): `common/protocol.h`, `common/homectrl_common.c`,
  and the `firmware/switchctrl/` sources.
- Chip facts: `doc/datasheets/atmega328p/` and `doc/datasheets/bme280/` — condensed
  datasheet markdown, per topic with an index; use these instead of re-reading PDFs.
- Bench/hardware notes: inside `firmware/rs485boot/` and `tools/rp2040/`
  (wiring, runbooks, fuse/boot-loader setup).
- Serial ports: `doc/serial-ports.md` — identify by role (bus adapter, nano port,
  rp2040), never hardcode `/dev/ttyUSBn`.

## Conventions

- Thread `homectrl_ctx_t *` explicitly through the call chain; no globals for protocol state.
- Packed structs in `common/protocol.h`; multibyte fields are little-endian on the wire.
- Own code is GPL-3.0-or-later with SPDX headers — don't strip them; vendored code keeps its own licenses.
- Comments are terse/blunt and occasionally profane; match the local style.
- Throwaway work goes in `tmp/` (gitignored): one-off tests, temporary build-artifact
  storage, capture comparisons, plan drafts — nothing temporary belongs in the repo
  root or tracked dirs.

## Known-broken

- `firmware/relaisctrl` does not build (missing vendored lib). Pre-existing — don't fix as drive-by work.