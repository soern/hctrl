# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Sören Heisrath <hctrl _47_ ms _d07_ 3dots _d07_ de>
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation, either version 3 of the License, or
# (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program.  If not, see <https://www.gnu.org/licenses/>.

#!/usr/bin/env python3
"""Log and decode RS485 bus traffic (homectrl protocol) from serial ports.

Usage:
  ./rs485_logger.py [-p PORT ...] [-b BAUD] [-o OUTFILE] [--duration N]

Defaults: all /dev/ttyUSB*, 57600 8N1. Bytes are framed into homectrl
packets (preamble 0xAA), CRC-8 checked, and decoded into human-readable
form. Known packet types: swstat, temp, temp_hum, devinfo, relais_stat,
relais_set, dim_set, dbg_str, dbg, echo rq/reply, ctrl_rst, BL485 types.
"""
import argparse
import glob
import sys
import threading
import time
from datetime import datetime

import serial

PREAMBLE = 0xAA
RESET_M0 = 0x59

TYPE_NAMES = {
    0x5A: "SWSTAT", 0xA5: "TEMP", 0xA6: "TEMP_HUM",
    0xB5: "RELAIS_STAT", 0xB2: "RELAIS_SET", 0xBD: "DIM_SET",
    0xF6: "DBG_STR", 0xFC: "DBG", 0xFE: "DBG_ECHO_RQ", 0xFA: "DBG_ECHO_REPLY",
    0xC0: "CTRL_RST", 0xD1: "DEVINFO",
    0xB1: "BL485_INIT", 0xB7: "BL485_BOOT", 0xBE: "BL485_ERROR",
    0xBF: "BL485_FILL_PAGE", 0xBC: "BL485_CRC_PAGE", 0xB0: "BL485_COMMIT_PAGE",
    0xB3: "BL485_CRC_FLASH_RQ", 0xB4: "BL485_CRC_FLASH", 0xB6: "BL485_COPY",
}

# fixed packet lengths from homectrl_pktlen() (hdr=4, pre/id/type/crc)
FIXED_LEN = {
    0x5A: 9, 0xA5: 21, 0xA6: 10, 0xB5: 13, 0xB2: 7, 0xBD: 6,
    0xFE: 12, 0xFA: 12, 0xC0: 5, 0xD1: 11,
    0xB1: 4, 0xB7: 4, 0xBE: 5, 0xBF: 15, 0xBC: 6, 0xB0: 4,
    0xB3: 6, 0xB4: 8, 0xB6: 9,
}
# variable-length types: length = 4 + 1(len byte) + payload
VARIABLE_LEN = {0xF6, 0xFC}


BOOTSZ_BASE = {0: 0x7000, 1: 0x7800, 2: 0x7C00, 3: 0x7E00}  # atmega328p, byte addr


def decode_blinfo(pl):
    """blupdater report: tag lfuse hfuse efuse lock bl_base(u16) used_end(u16) tramp upd stage"""
    lf, hf, ef, lk = pl[1], pl[2], pl[3], pl[4]
    base = pl[5] | (pl[6] << 8)
    used = pl[7] | (pl[8] << 8)
    bootsz = (hf >> 1) & 3  # HFUSE bits 2:1
    return (f"BLINFO lfuse=0x{lf:02x} hfuse=0x{hf:02x} efuse=0x{ef:02x} lock=0x{lk:02x} "
            f"BOOTSZ={bootsz:02b} BOOTRST={'on' if not hf & 1 else 'OFF'} bl_base=0x{base:04x} "
            f"used_end=0x{used:04x} tramp=v{pl[9]} updater=v{pl[10]}"
            + (f" stage_page={pl[11]}" if len(pl) > 11 else ""))


def crc8(data):
    """CRC-8 CCITT as used by homectrl (poly 0x07, init 0x00, MSB first)."""
    c = 0
    for b in data:
        c ^= b
        for _ in range(8):
            c = ((c << 1) ^ 0x07) & 0xFF if c & 0x80 else (c << 1) & 0xFF
    return c


def packet_len(buf):
    """Expected total length of the packet starting at buf[0], or None."""
    t = buf[2]
    if t in FIXED_LEN:
        return FIXED_LEN[t]
    if t in VARIABLE_LEN:
        return 5 + buf[4]
    return None


def bits(byte):
    return "".join("1" if byte & (1 << i) else "." for i in range(7, -1, -1))


def decode(pkt):
    """Return a human-readable description of a complete packet."""
    pre, pid, ptype, pcrc = pkt[0], pkt[1], pkt[2], pkt[3]
    body = pkt[4:]
    name = TYPE_NAMES.get(ptype, f"UNKNOWN(0x{ptype:02x})")
    parts = [f"id=0x{pid:02x}", f"type=0x{ptype:02x} {name}"]

    if ptype == 0x5A:  # swstat: ser + sw_stat[4]
        ser = body[0]
        stat = body[1:5]
        swbits = "".join(bits(b) for b in stat)
        parts += [f"ser={ser}", f"sw=[{swbits}]", f"stat={stat.hex(' ')}"]
    elif ptype == 0xA5:  # temp: len + int16[8] (0.1 degC units, see ds18x20.c)
        n = body[0]
        vals = []
        for i in range(min(n, 8)):
            v = body[1 + 2 * i] | (body[2 + 2 * i] << 8)
            sv = v - 65536 if v > 32767 else v
            # 1-Wire already arrives in 0.1 degC (ds18x20.c: (temp * 10) >> 4),
            # unlike 0xA6/BME280 which is 1/16 degC. Dividing by 16 here read
            # every 1-Wire temperature 1.6x low.
            vals.append(f"{sv / 10.0:+.2f}C")
        parts += [f"sensors={n}", " ".join(vals) if vals else "(no data)"]
    elif ptype == 0xA6:  # temp_hum: hum(u16) pres(u16) temp(i16)
        hum = body[0] | (body[1] << 8)
        pres = body[2] | (body[3] << 8)
        t = body[4] | (body[5] << 8)
        st = t - 65536 if t > 32767 else t
        parts += [f"hum={hum}", f"pres={pres}", f"temp={st / 16.0:+.2f}C"]
    elif ptype == 0xD1:  # devinfo: ver_major ver_minor mode up_s up_m up_h(u16)
        parts += [f"fw={body[0]}.{body[1]}", f"mode={body[2]}",
                  f"uptime={body[5] | (body[6] << 8)}h{body[4]:02d}m{body[3]:02d}s"]
    elif ptype == 0xF6:  # dbg_str: len + chars
        n = body[0]
        parts.append("str=" + repr(body[1:1 + n].decode("ascii", "replace")))
    elif ptype == 0xFC:  # dbg: len + raw payload
        n = body[0]
        pl = body[1:1 + n]
        if n >= 11 and pl[0] == 0xF0:  # blupdater fuse/boot report (homectrl_blinfo_t)
            parts.append(decode_blinfo(pl))
        elif n >= 1 and pl[0] == 0xF1:
            parts += ["BLINFO query"]
        else:
            parts += [f"len={n}", pl.hex(" ")]
    elif ptype in (0xFE, 0xFA):  # echo rq/reply: data[8]
        parts.append(f"data={body[:8].hex(' ')}")
    elif ptype == 0xC0:  # ctrl_rst: magic byte
        magic = body[0]
        tgt = "MATCHES id" if magic == (pid ^ RESET_M0) else f"id^{RESET_M0:#x}={pid ^ RESET_M0:#04x}"
        parts += [f"magic=0x{magic:02x} ({tgt})"]
    elif ptype == 0xB5:  # relais_stat: ser + relais_stat[4] + dim_stat[4]
        parts += [f"ser={body[0]}", f"relais=[{''.join(bits(b) for b in body[1:5])}]",
                  f"dim=[{''.join(bits(b) for b in body[5:9])}]"]
    elif ptype == 0xB2:  # relais_set: ser + id0/id1 nibbles + cmd bitfield
        b = body[1]
        cmd = body[3]
        parts += [f"ser={body[0]}", f"id0={b & 0xF}", f"id1={b >> 4}",
                  f"cmd={cmd & 1}", f"do_set={(cmd >> 2) & 1}", f"r1cmd={(cmd >> 1) & 1}", f"r1do={(cmd >> 3) & 1}"]
    elif ptype == 0xBD:  # dim_set: channel + dim_relative:1/dim_value:7
        b = body[5]
        parts += [f"ch={body[4]}", f"rel={(b >> 7) & 1}", f"val={b & 0x7F}"]
    elif ptype == 0xBF:  # bl485 fill_page: page(u16) offset data[8]
        parts += [f"page={body[0] | (body[1] << 8)}", f"off={body[2]}", f"data={body[3:11].hex(' ')}"]
    elif ptype == 0xBE:  # bl485 error
        parts.append(f"errornum={body[0]}")
    elif ptype == 0xBC:  # bl485 crc_page
        parts.append(f"crc16=0x{body[0] | (body[1] << 8):04x}")
    elif ptype == 0xB3:  # bl485 crc_flash_rq: page
        parts.append(f"page={body[0] | (body[1] << 8)}")
    elif ptype == 0xB4:  # bl485 crc_flash: page crc16
        parts += [f"page={body[0] | (body[1] << 8)}", f"crc16=0x{body[2] | (body[3] << 8):04x}"]
    elif ptype == 0xB6:  # bl485 copy: src dst count
        parts += [f"src={body[0] | (body[1] << 8)}", f"dst={body[2] | (body[3] << 8)}", f"count={body[4]}"]
    elif ptype in (0xB1, 0xB7, 0xB0):
        pass  # header-only packets

    calc = crc8(pkt[:3] + bytes([0]) + pkt[4:])
    crc_ok = "OK" if calc == pcrc else f"BAD (calc 0x{calc:02x})"
    parts.append(f"crc={crc_ok}")
    return f"  {name}: " + "  ".join(parts)


class PortReader(threading.Thread):
    def __init__(self, port, baud, lock, out, stop_evt, max_bytes):
        super().__init__(daemon=True)
        self.port_name = port
        self.baud = baud
        self.lock = lock
        self.out = out
        self.stop_evt = stop_evt
        self.max_bytes = max_bytes
        self.bytes_read = 0
        self.error = None
        self.buf = bytearray()

    def log(self, msg):
        ts = datetime.now().strftime("%H:%M:%S.%f")[:-3]
        line = f"[{ts}] {msg}\n"
        try:
            with self.lock:
                print(line, end="", flush=True)
                if self.out is not None:
                    self.out.write(line)
                    self.out.flush()
        except Exception:
            pass

    def hexline(self, data):
        return data.hex(" ")

    def process(self):
        """Frame and decode packets out of self.buf."""
        while not self.stop_evt.is_set():
            # discard bytes before preamble
            i = self.buf.find(PREAMBLE)
            if i < 0:
                if self.buf:
                    self.log(f"{self.port_name}: discarding {len(self.buf)} non-preamble byte(s): {self.hexline(self.buf[:32])}")
                    self.buf.clear()
                return
            if i > 0:
                self.log(f"{self.port_name}: resync, discarded {i} byte(s): {self.hexline(self.buf[:i])}")
                del self.buf[:i]
            if len(self.buf) < 4:
                return
            plen = packet_len(self.buf)
            if plen is None:
                self.log(f"{self.port_name}: UNKNOWN packet type 0x{self.buf[2]:02x} id=0x{self.buf[1]:02x}: {self.hexline(self.buf[:16])}")
                del self.buf[:1]  # resync: drop this preamble byte
                continue
            if len(self.buf) < plen:
                return  # wait for more bytes
            pkt = bytes(self.buf[:plen])
            del self.buf[:plen]
            calc = crc8(pkt[:3] + bytes([0]) + pkt[4:])
            ok = calc == pkt[3]
            self.log(f"{self.port_name}: [{len(pkt)}B] {self.hexline(pkt)}")
            self.log(decode(pkt).rstrip())
            if not ok:
                self.log(f"{self.port_name}: *** CRC MISMATCH ***")

    def run(self):
        try:
            ser = serial.Serial(self.port_name, self.baud, timeout=0.2)
        except serial.SerialException as e:
            self.log(f"{self.port_name}: OPEN FAILED: {e}")
            return
        self.log(f"{self.port_name}: opened @ {self.baud} 8N1, listening...")
        try:
            while not self.stop_evt.is_set():
                try:
                    data = ser.read(256)
                except serial.SerialException as e:
                    self.log(f"{self.port_name}: READ ERROR: {e}")
                    break
                if data:
                    self.bytes_read += len(data)
                    self.buf.extend(data)
                    if len(self.buf) > 4096:
                        self.log(f"{self.port_name}: buffer overflow, dropping {len(self.buf) - 512} byte(s)")
                        del self.buf[:-512]
                    self.process()
                    if self.max_bytes and self.bytes_read >= self.max_bytes:
                        self.log(f"{self.port_name}: reached max-bytes limit, stopping")
                        self.stop_evt.set()
                        break
                else:
                    # flush any partial packet after 1s of silence
                    if self.buf:
                        time.sleep(0.001)
        finally:
            ser.close()
            if self.buf:
                self.log(f"{self.port_name}: {len(self.buf)} trailing byte(s) never framed: {self.hexline(self.buf[:64])}")
            self.log(f"{self.port_name}: closed ({self.bytes_read} bytes read)")


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("-p", "--port", action="append", dest="ports",
                    help="serial port (repeatable); default: all /dev/ttyUSB*")
    ap.add_argument("-b", "--baud", type=int, default=57600)
    ap.add_argument("-o", "--outfile", default=None, help="also append log to file")
    ap.add_argument("--duration", type=float, default=None,
                    help="stop after N seconds (default: run until Ctrl-C)")
    ap.add_argument("--max-bytes", type=int, default=0, help="stop after N bytes per port (0=unlimited)")
    args = ap.parse_args()

    ports = args.ports or sorted(glob.glob("/dev/ttyUSB*"))
    if not ports:
        print("no serial ports found", file=sys.stderr)
        sys.exit(1)

    lock = threading.Lock()
    outfile = open(args.outfile, "a", buffering=1) if args.outfile else None
    stop_evt = threading.Event()

    readers = [PortReader(p, args.baud, lock, outfile, stop_evt, args.max_bytes) for p in ports]
    for r in readers:
        r.start()

    print(f"logging {len(ports)} port(s): {', '.join(ports)} @ {args.baud} baud — Ctrl-C to stop", flush=True)
    try:
        if args.duration:
            deadline = time.time() + args.duration
            while not stop_evt.is_set() and time.time() < deadline:
                time.sleep(0.1)
        else:
            while not stop_evt.is_set():
                time.sleep(0.2)
    except KeyboardInterrupt:
        pass
    finally:
        stop_evt.set()
        for r in readers:
            r.join(timeout=2)
        if outfile:
            outfile.close()
        total = sum(r.bytes_read for r in readers)
        print(f"\n=== done: {total} total byte(s) ===", flush=True)
        for r in readers:
            print(f"  {r.port_name}: {r.bytes_read} bytes")


if __name__ == "__main__":
    main()