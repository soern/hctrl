# Third-Party Licenses

This repository uses the following third-party libraries. This file
acknowledges their licenses; the authoritative license texts live in the
referenced files/URLs.

---

## 1. avr-i2c-library (I2C/TWI master driver)

- **Location:** `firmware/lib/twi/avr-i2c-library/` (git submodule,
  <https://github.com/Sovichea/avr-i2c-library>)
- **Used by:** `firmware/switchctrl` (`twi_temp.c`, via
  `firmware/lib/twi/module.mk` compiling `twi/twi_master.c`), and the
  BME280 driver `firmware/lib/bme280/`.
- **Copyright:** (c) 2019 Sovichea Tep
- **License:** MIT License (full text in
  `firmware/lib/twi/avr-i2c-library/LICENSE`)

> MIT License
>
> Permission is hereby granted, free of charge, to any person obtaining a
> copy of this software and associated documentation files (the "Software"),
> to deal in the Software without restriction, including without limitation
> the rights to use, copy, modify, merge, publish, distribute, sublicense,
> and/or sell copies of the Software, and to permit persons to whom the
> Software is furnished to do so, subject to the following conditions:
>
> The above copyright notice and this permission notice shall be included in
> all copies or substantial portions of the Software.
>
> THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
> IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
> FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
> AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
> LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
> FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
> DEALINGS IN THE SOFTWARE.

---

## 2. OneWire library (Falk Brunner)

- **Location:** `firmware/lib/1wire/` (`onewire.c/h`, `ds18x20.c/h`)
- **Used by:** `firmware/switchctrl` (`ow_temp.c`, via
  `firmware/lib/1wire/module.mk`).
- **Copyright:** (C) 2016 Falk Brunner <Falk.Brunner@gmx.de>
- **License:** "THE BEER-WARE LICENSE" (Revision 42)

> "THE BEER-WARE LICENSE" (Revision 42):
> <Falk.Brunner@gmx.de> wrote this file. As long as you retain this notice
> you can do whatever you want with this stuff. If we meet some day, and you
> think this stuff is worth it, you can buy me a beer in return. Falk Brunner

---

## 3. Interrupt UART library (Peter Fleury)

- **Location:** `firmware/lib/uart/` (`uart.c/h`)
- **Used by:** `firmware/switchctrl` (`main.c`, `debug.h`, via
  `firmware/lib/uart/module.mk`).
- **Copyright:** (C) 2006 Peter Fleury <pfleury@gmx.ch>
- **License:** GNU General Public License, version 2 or any later version
  (<https://www.gnu.org/licenses/old-licenses/gpl-2.0.html>)
- **Note:** The `uart_available` / `uart_flush` functions were adapted from
  the Arduino HardwareSerial library by Tim Sharpe (2009); that portion is
  licensed under the GNU Lesser General Public License, version 2.1 or any
  later version
  (<https://www.gnu.org/licenses/lgpl-2.1.html>). See the header comments in
  `firmware/lib/uart/uart.h` for details.

---

## 4. mosquitto client library (libmosquitto)

- **Location:** external system dependency, not vendored in this repo.
- **Used by:** `host/mdrop` (RS485→MQTT bridge; `main.c` includes
  `<mosquitto.h>`, Makefile links `-lmosquitto`).
- **Copyright:** Eclipse Mosquitto contributors
- **License:** dual-licensed — Eclipse Public License 2.0 (EPL-2.0) **or**
  Eclipse Distribution License 1.0 (EDL-1.0)
  (<https://mosquitto.org/licensing/>)

---

## Toolchain / platform components (not third-party libraries)

- **avr-libc** and **GCC** (`<avr/io.h>`, `<util/delay.h>`, `<util/twi.h>`,
  `<util/crc16.h>`, `<avr/wdt.h>`, …) are part of the AVR toolchain and are
  covered by their respective licenses (avr-libc: BSD-2-Clause; GCC:
  GPL-3.0-with-runtime-exception). They are used as-is, not redistributed
  here.
- The host-side CRC-8 clone (`host/common/host_crc8.c`) reimplements
  avr-libc's `_crc8_ccitt_update` and follows avr-libc's BSD license.