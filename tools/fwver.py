#!/usr/bin/env python3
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

"""fwver — ask a node which firmware it runs (version + git short hash).

usage: fwver.py <target-id-hex> <serial_device> [--timeout S] [--tries N]

Sends a FWVER report request (dbg tag HA_DBG_TAG_FWVER_RQ) addressed to the
node; the node answers with a FWVER report (dbg tag HA_DBG_TAG_FWVER):
[len, tag, ver_major, ver_minor, hash[4] LE]. Output: "major.minor-<hash>",
where the hash is the 8-hex-char `git rev-parse --short=8 HEAD` value; a low
nibble 0xC in the first (LE) byte is the dirty-tree marker, rendered '+'.
0xFFFFFFFF = unknown (built outside a git checkout).

Only switchctrl and blupdater answer; the real bootloader does not (no debug
command there, by design). Works regardless of what the node is doing: the
query is one addressed dbg packet, no session needed.
"""

import argparse
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
try:
    import serial
except ImportError:
    sys.stderr.write("fwver: pyserial is required (pip install pyserial)\n")
    sys.exit(1)

import blupdate as bu  # noqa: E402  (FrameParser, BAUD, parse_id)
import bootloaderctrl as bc  # noqa: E402

T_DBG = bu.T_DBG
TAG_FWVER = 0xFE
TAG_FWVER_RQ = 0xFF


def parse_fwver(pkt):
    """dbg packet -> (major, minor, hash32) or None if not a FWVER report."""
    if len(pkt) < 12 or pkt[2] != T_DBG or pkt[4] != 7 or pkt[5] != TAG_FWVER:
        return None
    h = pkt[8] | (pkt[9] << 8) | (pkt[10] << 16) | (pkt[11] << 24)
    return pkt[6], pkt[7], h


def render(major, minor, h):
    if h == 0xFFFFFFFF:
        return "%d.%d-unknown" % (major, minor)
    s = "%08x" % h
    if h & 0xF == 0xC:  # dirty-tree sentinel: last hex char shown as '+'
        s = s[:-1] + "+"
    return "%d.%d-%s" % (major, minor, s)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("id", help="target node id, hex (e.g. 0x47 or 47)")
    ap.add_argument("port")
    ap.add_argument("--timeout", type=float, default=3.0, help="total wait for the report, s")
    ap.add_argument("--tries", type=int, default=3, help="report requests to send")
    args = ap.parse_args(argv)

    addr = bu.parse_id(args.id)
    ser = serial.Serial(args.port, bu.BAUD, timeout=0.05)
    parser = bu.FrameParser()
    req = bc.finalize(addr, T_DBG, bytes([1, TAG_FWVER_RQ]))
    try:
        end = time.monotonic() + args.timeout
        for i in range(args.tries):
            ser.write(req)
            while time.monotonic() < end:
                for t, pkt in parser.feed(ser.read(256)):
                    fv = parse_fwver(pkt) if t == T_DBG else None
                    if fv:
                        print(render(*fv))
                        return 0
                time.sleep(0.01)
    finally:
        ser.close()
    sys.stderr.write("no FWVER report from node 0x%02x (app or updater expected, "
                     "not the bootloader)\n" % addr)
    return 2


if __name__ == "__main__":
    sys.exit(main())