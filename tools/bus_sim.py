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

"""bus_sim.py — simulated adjacent RS485 node traffic for bootloaderctrl tests.

Generates the "neighbor node" traffic the bootloader host tool has to tolerate:
foreign-id swstat/temp_hum/dbg_str/devinfo packets, collision-style frame
bursts, and random garbage. Packets are built with the same protocol layer as
the tool itself (bootloaderctrl.py in this directory), so the bytes are
wire-identical to what a real 0x7d switchctrl node would emit.

Usage:
    bus_sim.py --port PORT [--noise] [--collide N,T] [--garbage]
               [--capture FILE] [--duration S] [--neighbor 0x7d] ...

Offline (default way to use it): point --port at a PTY slave that a mock
responder / test harness has the master side of, e.g.

    bus_sim.py --port /dev/pts/5 --noise --collide 5,10 --garbage

On the bench this needs a TX-capable adapter (PLAN §5B: the CH340 taps cannot
transmit; the CP2102 on /dev/ttyUSB2 can). Never point it at the port the
tool under test is flashing through — that's the whole point of a separate
injector interface.

Modes (combinable):
  --noise            periodic neighbor traffic every --interval seconds:
                     swstat + temp_hum, dbg_str every 3rd cycle, and a
                     devinfo(mode=0) per cycle if --devinfo is given
  --collide N,T      burst N frames T milliseconds apart; repeated every
                     --collide-every seconds (single burst at --delay seconds
                     when --collide-every is 0)
  --garbage          random garbage bursts (16–64 bytes, may contain 0xAA —
                     resync stress for the receiver)
  --capture FILE     write everything received on PORT to FILE (raw bytes;
                     feed the result to rs485_logger.py to decode)
  --duration S       run seconds (default 10; 0 = until Ctrl-C)
"""

import argparse
import os
import random
import struct
import sys
import threading
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bootloaderctrl as bl  # same-dir module: protocol builders + crc

try:
    import serial
except ImportError:  # pragma: no cover
    sys.stderr.write("bus_sim: pyserial is required (pip install pyserial)\n")
    sys.exit(1)

BAUD = 57600


# --- neighbor packet builders (wire-identical to real node traffic) ---------
def neighbor_swstat(nid, ser=1, states=0xFFFFFFFF):
    """homectrl_pkt_swstat_t: hdr + ser + sw_stat[4]."""
    return bl.finalize(nid, bl.T_SWSTAT, bytes([ser & 0xFF]) + states.to_bytes(4, "little"))


def neighbor_temp_hum(nid, hum=4500, pres=1013, temp=215):
    """homectrl_pkt_hpt_t: hdr + hum:u16 + pres:u16 + temp:i16."""
    return bl.finalize(nid, bl.T_TEMP_HUM,
                       struct.pack("<HHh", hum & 0xFFFF, pres & 0xFFFF, temp & 0x7FFF))


def neighbor_dbg_str(nid, msg=b"neighbor"):
    """homectrl_pkt_dbg_str_t: hdr + len + data (len <= 16)."""
    msg = msg[:16]
    return bl.finalize(nid, bl.T_DBG_STR, bytes([len(msg)]) + msg)


def neighbor_devinfo(nid, mode=0, up_s=0, up_m=0, up_h=0):
    """homectrl_pkt_devinfo_t: hdr + ver_major + ver_minor + mode + up_s + up_m + up_h:u16."""
    return bl.finalize(nid, bl.T_DEVINFO,
                       bytes([0, 1, mode & 0xFF, up_s & 0xFF, up_m & 0xFF,
                              up_h & 0xFF, (up_h >> 8) & 0xFF]))


def garbage_bytes(rng, n=None):
    n = n or rng.randint(16, 64)
    return bytes(rng.getrandbits(8) for _ in range(n))


# --- simulator ---------------------------------------------------------------
def main(argv=None):
    ap = argparse.ArgumentParser(
        prog="bus_sim.py",
        description="simulated adjacent RS485 node traffic (neighbor/injector)")
    ap.add_argument("--port", required=True, help="serial device or PTY slave path")
    ap.add_argument("--neighbor", default="0x7d",
                    help="simulated neighbor id, hex (default 0x7d)")
    ap.add_argument("--baud", type=int, default=BAUD)
    ap.add_argument("--noise", action="store_true",
                    help="periodic neighbor swstat/temp_hum/dbg_str traffic")
    ap.add_argument("--devinfo", action="store_true",
                    help="include a neighbor devinfo(mode=0) in each noise cycle")
    ap.add_argument("--interval", type=float, default=1.0,
                    help="seconds between noise cycles (default 1.0)")
    ap.add_argument("--collide", metavar="N,T",
                    help="burst N frames T ms apart (collision stress)")
    ap.add_argument("--collide-every", type=float, default=0.0,
                    help="repeat the collide burst every N s (0 = single burst at --delay)")
    ap.add_argument("--delay", type=float, default=2.0,
                    help="seconds before the first collide burst (default 2.0)")
    ap.add_argument("--garbage", action="store_true", help="random garbage bursts")
    ap.add_argument("--capture", metavar="FILE", help="write received bytes to FILE")
    ap.add_argument("--duration", type=float, default=10.0,
                    help="run seconds (0 = until Ctrl-C)")
    args = ap.parse_args(argv)

    nid = bl.parse_addr(args.neighbor)
    if nid is None:
        sys.stderr.write("bus_sim: bad --neighbor %r\n" % args.neighbor)
        return 1

    collide_n = collide_ms = None
    if args.collide:
        try:
            n_s, t_s = args.collide.split(",")
            collide_n, collide_ms = int(n_s), float(t_s)
            if collide_n < 1:
                raise ValueError
        except ValueError:
            sys.stderr.write("bus_sim: --collide wants N,T (e.g. 5,10)\n")
            return 1

    ser = serial.Serial(args.port, args.baud, timeout=0.05)
    cap_fh = open(args.capture, "wb") if args.capture else None
    stop = threading.Event()

    if cap_fh is not None:
        def capture_loop():
            while not stop.is_set():
                try:
                    data = ser.read(4096)
                except (OSError, serial.SerialException):
                    break
                if data:
                    cap_fh.write(data)
                    cap_fh.flush()
        threading.Thread(target=capture_loop, daemon=True).start()

    rng = random.Random(0x7D)
    t0 = time.monotonic()
    next_noise = t0 + args.interval if (args.noise or args.devinfo) else None
    next_garbage = t0 + 0.5 if args.garbage else None
    noise_cycle = 0
    sent = 0

    # collide burst schedule
    if collide_n:
        if args.collide_every > 0:
            burst_times = [t0 + args.delay + k * args.collide_every
                           for k in range(10000)]  # effectively unbounded; duration caps it
        else:
            burst_times = [t0 + args.delay]
        burst_idx = 0
    else:
        burst_times, burst_idx = [], 0

    def send(pkt):
        nonlocal sent
        try:
            ser.write(pkt)
            ser.flush()
            sent += 1
        except (OSError, serial.SerialException) as e:
            sys.stderr.write("bus_sim: tx error: %s\n" % e)
            stop.set()

    cycle_frames = [neighbor_swstat(nid, ser=noise_cycle % 250 + 1),
                    neighbor_temp_hum(nid, hum=4000 + (noise_cycle * 37) % 2000,
                                       temp=200 + noise_cycle % 30)]
    if noise_cycle % 3 == 2:
        cycle_frames.append(neighbor_dbg_str(nid, b"cyc%d" % noise_cycle))
    if args.devinfo:
        cycle_frames.append(neighbor_devinfo(nid, mode=0, up_s=noise_cycle % 60))

    try:
        while not stop.is_set():
            now = time.monotonic()
            if args.duration > 0 and now - t0 >= args.duration:
                break

            if next_noise is not None and now >= next_noise:
                for pkt in cycle_frames:
                    send(pkt)
                noise_cycle += 1
                # rebuild next cycle's frames (they carry the cycle number)
                cycle_frames = [neighbor_swstat(nid, ser=noise_cycle % 250 + 1),
                                neighbor_temp_hum(nid, hum=4000 + (noise_cycle * 37) % 2000,
                                                   temp=200 + noise_cycle % 30)]
                if noise_cycle % 3 == 2:
                    cycle_frames.append(neighbor_dbg_str(nid, b"cyc%d" % noise_cycle))
                if args.devinfo:
                    cycle_frames.append(neighbor_devinfo(nid, mode=0, up_s=noise_cycle % 60))
                next_noise += args.interval

            if next_garbage is not None and now >= next_garbage:
                send(garbage_bytes(rng))
                next_garbage += 0.5

            while burst_idx < len(burst_times) and now >= burst_times[burst_idx]:
                for k in range(collide_n):
                    send([neighbor_swstat(nid, ser=k + 1),
                          neighbor_temp_hum(nid, temp=k),
                          neighbor_dbg_str(nid, b"burst%d" % k),
                          neighbor_devinfo(nid, mode=0, up_s=k)][k % 4])
                    time.sleep(collide_ms / 1000.0)
                burst_idx += 1

            time.sleep(0.005)
    except KeyboardInterrupt:
        pass
    finally:
        stop.set()
        time.sleep(0.1)
        if cap_fh is not None:
            cap_fh.close()
        ser.close()

    sys.stderr.write("bus_sim: sent %d packets%s%s%s\n" % (
        sent,
        " (noise)" if args.noise or args.devinfo else "",
        " (collide)" if collide_n else "",
        " (garbage)" if args.garbage else ""))
    return 0


if __name__ == "__main__":
    sys.exit(main())