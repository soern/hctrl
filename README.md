# hctrl — home automation over RS485

A wired home-automation system: ATmega328p nodes on a shared half-duplex RS485 bus,
speaking the "homectrl" binary protocol. Nodes read wall switches and sensors; the
`mdrop` bridge forwards bus traffic to MQTT, which is how FHEM, Home Assistant and
similar systems consume it.

```
[switchctrl] [switchctrl] [relaisctrl] ... ── RS485 bus ── [USB adapter] ── mdrop2 ── MQTT
```

Nodes are flashed over the bus itself (`nakkaloader485` bootloader), no ISP adapter
needed after initial setup. The bootloader can be replaced over the bus too.

## Layout

| Path | Contents |
|---|---|
| `common/` | Protocol layer: packed structs, CRC8. Compiled into firmware *and* host tools. `protocol.h` is the spec; multibyte fields are little-endian. |
| `firmware/switchctrl/` | Switch-matrix node, BME280 over I²C with 1-Wire (DS18x20) fallback. |
| `firmware/relaisctrl/` | Relais/dimmer node. **Does not build** (missing `usart.h` from a retired driver). |
| `firmware/rs485boot/` | `nakkaloader485` bootloader. Wiring + fuses in its README. |
| `firmware/blupdater/` | App that replaces the bootloader over RS485. |
| `firmware/lib/` | Drivers: `1wire`, `uart`, `twi` (submodule), `bme280`. `1wire.trash/` and `old-uart/` are dead — do not build against them. |
| `host/mdrop2/` | RS485→MQTT bridge (Python, asyncio). Current implementation. |
| `host/mdrop/` | Original C bridge. Legacy, kept for reference. |
| `host/bootloaderctrl/` | C flasher. Superseded by `tools/bootloaderctrl.py`. |
| `host/common/` | `host_crc8` — CRC reference shared with the tests. |
| `tools/` | `bootloaderctrl.py` (flash a node), `blupdate.py` (flash the bootloader), `rs485_logger.py` (bus decoder), `fwver.py`, `node_sim.py`, `bus_sim.py`, `rp2040/` (switch simulator + runbook), `tests/`. |
| `doc/` | Condensed ATmega328p and BME280 datasheets, `bme280-i2c.md`, `serial-ports.md` (ports by role, never hardcode `/dev/ttyUSBn`). |

## Build and test

There is no top-level Makefile; each firmware and host directory builds standalone.

```sh
git submodule update --init          # firmware/lib/twi/avr-i2c-library
cd firmware/switchctrl && make       # needs avr-gcc
python3 -m pytest tools/tests/       # needs python3, pyserial and a host C compiler
```

## Flashing

```sh
python3 tools/bootloaderctrl.py <node-id> firmware/switchctrl/switchctrl.hex <serial-device>
```

Initial bootloader installation needs an ISP programmer; see
`firmware/rs485boot/README.md` for fuses and procedure.

## MQTT

`mdrop2` publishes under `rs485/{device_id:02x}/...` — `sw/{group}/{id}`,
`temperature/{index}`, `fwver`. Details in `host/mdrop2/README.md`.

```sh
python3 host/mdrop2/mdrop2.py /dev/ttyUSB0 --mqtt-host <broker>
```

## License

GPL-3.0-or-later (see `COPYING`). Vendored code keeps its own licenses — see
`THIRD-PARTY-LICENSES.md`.
