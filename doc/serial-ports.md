# Finding the right serial port

`/dev/ttyUSBn` / `/dev/ttyACMn` names are **not persistent**: they change with
plug order, re-plug and reboot. Never hardcode them in docs, scripts or plans.
Refer to ports by **role**. Resolve a role to a device **at the time you need it**,
with the steps below.

## Why there are more serial ports than adapters

The bench powers the Arduino Nano (switchctrl, 0x7c) over USB. That cable also
carries the data lines, so the Nano's **onboard** serial adapter enumerates on
the host and turns up right next to the real bus adapters. It is a serial port
as far as the OS is concerned, but it is not a bus adapter.

Every other adapter on the bench is an RS485 bus adapter and is **RX/TX
capable** — flash, log and drive the bus through any of them.

## Roles

| Role | What it is | Can send? |
|---|---|---|
| **bus adapter** | RS485 adapter on the bus. Any of them — the count and the chips change as the bench changes | **yes** — flashing, logging, mdrop2, simulators |
| **nano port** | the Nano's onboard adapter, enumerated because the board is USB-powered. Wired to the AVR UART, **not the bus** | **no** — see below |
| **rp2040** | RP2040-Zero switch stimulus (MicroPython REPL, ttyACM). Not on the bus | n/a |

**Never send through the nano port.** Bytes go straight into the AVR's RX while
the firmware is using that UART, so you interfere with what the firmware is
doing. Reading is harmless but pointless: it only ever sees 0x7c's own traffic,
never other nodes or the other adapters. Opening it also asserts DTR, which
resets the AVR into rs485boot for ~10 s.

Don't try to pick out the nano port by chip name or VID:PID — the bus adapter
and the nano adapter are both CH340 `1a86:7523` and report identically, and the
adapter inventory changes anyway. Only behavior separates them (step 3).

Remote hosts (e.g. hc2) have their own hardware. Identify there the same way;
don't reuse bench results.

## Procedure

1. **List the candidates:**
   ```
   ls -l /dev/serial/by-path/ /dev/ttyUSB* /dev/ttyACM*
   udevadm info -q property -n /dev/ttyUSBn | grep -E 'ID_VENDOR_ID|ID_MODEL_ID|ID_PATH'
   ```
   - Use `/dev/serial/by-path/…` names for the rest of a session. They're stable
     while nothing is re-plugged.
   - `/dev/serial/by-id/` is useless here because identical CH340s report the
     same serial.
2. **Check nobody holds them:** `fuser /dev/ttyUSB*`. If anything shows up (e.g.
   mdrop2), stop and ask. Don't kill it.
3. **Behavior test** (57600 8N1). Only needed to tell the CH340s apart, or after
   any re-wiring:
   - Open all candidate ports at once, then **read only for 15 s**. Opening the
     nano port asserts DTR, which resets the AVR into rs485boot for about 10 s.
   - Each port in turn sends a few harmless hctrl frames from an unused id:
     devinfo `0xD1` from `0x3f`, built with `finalize()` from
     `tools/bootloaderctrl.py`. Count good-CRC receptions on the *other* ports.
   - Verdict:
     - **bus adapter**: its frames show up on another port.
     - **nano port**: its frames show up nowhere, and it only ever sees 0x7c's
       own traffic, never other nodes or the other adapters.
     - Echo (a port receiving its own frames) was not observed on the bus
       adapters.
   - Never send `ctrl_rst` (`0xC0`) or bootloader types (`0xB*`) to identify
     ports.
4. **Record the result** for the session: role → by-path. Not here, and not in
   other docs.

## Rules

- **Never send through the nano port** — it interferes with the firmware.
- **Never open the nano port during a flash** — opening it asserts DTR and
  resets the target.
- Tools take the port as an argument. Defaults are convenience only; verify
  before relying on one.
- The bench adapter inventory changes. Re-derive the roles; never reuse a
  mapping from an earlier session.
