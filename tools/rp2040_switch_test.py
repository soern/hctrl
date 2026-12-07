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
"""RP2040 switch-press test runner for switchctrl.

Drives the RP2040-Zero (MicroPython, /dev/ttyACM0) to simulate switch presses on the
AVR switch-matrix rows, while rs485_logger.py records the bus (/dev/ttyUSB0). Correlates
commanded patterns against observed swstat packets and reports PASS/FAIL.

Expected swstat for a row pattern P (bit0=PD3..bit3=PD6, 1=open/0=pressed):
every block reads P, so each swstat byte = P|(P<<4) = P*0x11  =>  stat[4] = [P*0x11]*4.

Usage: python3 tools/rp2040_switch_test.py [--rp2040 PORT] [--bus PORT] [--settle S]
"""
import argparse
import re
import subprocess
import sys
import time
from datetime import datetime

import serial

BUS_BAUD = 57600
RP_BAUD = 115200
PREAMBLE = 0xAA


def crc8(data):
    c = 0
    for b in data:
        c ^= b
        for _ in range(8):
            c = ((c << 1) ^ 0x07) & 0xFF if c & 0x80 else (c << 1) & 0xFF
    return c


def expected_stat(p):
    byte = (p | (p << 4)) & 0xFF
    return bytes([byte] * 4)


class RP2040:
    """Persistent MicroPython REPL over serial (state persists between commands)."""

    def __init__(self, port):
        self.ser = serial.Serial(port, RP_BAUD, timeout=0.2)
        time.sleep(0.2)
        self.ser.reset_input_buffer()
        # break into REPL (interrupt anything running)
        for _ in range(2):
            self.ser.write(b"\x03")
            time.sleep(0.1)
        self.drain(0.3)

    def drain(self, t=0.2):
        end = time.time() + t
        buf = b""
        while time.time() < end:
            d = self.ser.read(256)
            if d:
                buf += d
                end = time.time() + 0.05
        return buf

    def cmd(self, line, settle=0.15):
        self.ser.write(line.encode() + b"\r\n")
        time.sleep(settle)
        return self.drain(0.1)

    def close(self):
        try:
            self.ser.close()
        except Exception:
            pass


TS_RE = re.compile(r"^\[(\d\d):(\d\d):(\d\d)\.(\d+)\]")


def parse_swstat_log(path):
    """Return list of (datetime, ser, stat_bytes, crc_ok) for swstat packets."""
    pkts = []
    hex_re = re.compile(r"\]\s*/dev/ttyUSB\d+:\s*\[9B\]\s+((?:[0-9a-f]{2}\s*){9})")
    with open(path) as f:
        for line in f:
            m = TS_RE.match(line)
            if not m:
                continue
            h, mi, s, frac = m.groups()
            ts = datetime.now().replace(hour=int(h), minute=int(mi), second=int(s),
                                        microsecond=int(frac.ljust(6, "0")[:6]))
            hm = hex_re.search(line)
            if not hm:
                continue
            b = bytes.fromhex(hm.group(1).replace(" ", ""))
            if len(b) != 9 or b[0] != PREAMBLE or b[2] != 0x5A:
                continue
            calc = crc8(b[:3] + bytes([0]) + b[4:])
            pkts.append((ts, b[4], b[5:9], calc == b[3]))
    return pkts


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--rp2040", default="/dev/ttyACM0")
    ap.add_argument("--bus", default="/dev/ttyUSB0")
    ap.add_argument("--settle", type=float, default=0.9,
                    help="min observe time per step (captures the change burst)")
    ap.add_argument("--timeout", type=float, default=5.5,
                    help="max observe time per step (steady cadence is ~3.7s)")
    ap.add_argument("--buslog", default="/tmp/rp2040-test-bus.log")
    args = ap.parse_args()

    # Test sequence: (label, command, pattern P)
    steps = [
        ("all_open (baseline)", "switchsim.all_open()", 0xF),
        ("PD3 pressed", "switchsim.press_bit(0)", 0xE),
        ("PD4 pressed", "switchsim.press_bit(1)", 0xD),
        ("PD5 pressed", "switchsim.press_bit(2)", 0xB),
        ("PD6 pressed", "switchsim.press_bit(3)", 0x7),
        ("pattern 0x3", "switchsim.set_pattern(0x3)", 0x3),
        ("pattern 0x0 (all pressed)", "switchsim.set_pattern(0x0)", 0x0),
        ("back to all_open", "switchsim.all_open()", 0xF),
    ]

    print("=== RP2040 setup ===")
    rp = RP2040(args.rp2040)
    rp.cmd("import switchsim")
    rows = rp.cmd("switchsim.read_rows()")
    print(f"switchsim imported; last REPL output: {rows!r}")
    rp.cmd("switchsim.all_open()")

    print(f"=== starting bus logger on {args.bus} -> {args.buslog} ===")
    logf = open(args.buslog, "w")
    proc = subprocess.Popen(
        [sys.executable, "tools/rs485_logger.py", "--duration", "60",
         "-o", args.buslog, "-p", args.bus],
        stdout=subprocess.DEVNULL, stderr=subprocess.STDOUT)
    time.sleep(2.0)  # AVR resets on port open; let it boot + reach steady state

    print("=== running test sequence ===")
    results = []
    for label, command, p in steps:
        exp = expected_stat(p)
        cmd_time = datetime.now()
        rp.cmd(command)
        # Observe this step's window until a matching packet is seen (and at least
        # `settle` elapsed to capture the burst), up to `timeout`. Steps are processed
        # sequentially, so every packet with t >= cmd_time now belongs to this step.
        start = time.time()
        deadline = start + args.timeout
        seen, matched = [], 0
        while time.time() < deadline:
            time.sleep(0.15)
            seen = [pk for pk in parse_swstat_log(args.buslog) if pk[0] >= cmd_time]
            matched = len([pk for pk in seen if pk[2] == exp and pk[3]])
            if matched and (time.time() - start) >= args.settle:
                break
        burst = len([pk for pk in seen if (pk[0] - cmd_time).total_seconds() < 0.7])
        ser = seen[0][1] if seen else None
        results.append(dict(label=label, p=p, exp=exp, matched=matched,
                            seen=seen, burst=burst, ser=ser))
        print(f"  sent: {label:28s} P=0x{p:X}  expected stat={exp.hex(' ')}")

    # cleanup + stop logger
    rp.cmd("switchsim.all_open()")
    time.sleep(0.3)
    rp.close()
    proc.terminate()
    try:
        proc.wait(timeout=3)
    except subprocess.TimeoutExpired:
        proc.kill()
    logf.close()
    time.sleep(0.3)

    print("\n=== correlation ===")
    total_pkts = len(parse_swstat_log(args.buslog))
    print(f"bus log contains {total_pkts} swstat packet(s)\n")
    all_pass = True
    prev_ser = None
    for r in results:
        ok = r["matched"] > 0
        all_pass = all_pass and ok
        ser_note = ""
        if prev_ser is not None and r["ser"] is not None:
            ser_note = f" ser {prev_ser}->{r['ser']}"
            if r["ser"] <= prev_ser:
                ser_note += " (WARN ser did not advance)"
        if r["ser"] is not None:
            prev_ser = r["ser"]
        status = "PASS" if ok else "FAIL"
        print(f"  [{status}] {r['label']:28s} matched={r['matched']:2d} "
              f"burst(<0.7s)={r['burst']:2d}{ser_note}")
        if not ok and r["seen"]:
            seenhex = sorted({pk[2].hex(' ') for pk in r['seen']})
            print(f"         expected {r['exp'].hex(' ')}; seen {seenhex[:6]}")

    print(f"\n=== {'ALL PASS' if all_pass else 'SOME FAILURES'} ===")
    sys.exit(0 if all_pass else 2)


if __name__ == "__main__":
    main()