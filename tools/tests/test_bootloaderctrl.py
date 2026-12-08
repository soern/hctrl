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

"""Test suite for tools/bootloaderctrl.py (and a bus_sim.py smoke test).

Layers (PLAN §4):
  1. CRC primitives — known-answer vectors (CRC-8 check "123456789" = 0xF4,
     CRC-16/ARC check = 0xBB3D), an independent table-driven CRC-8, golden
     captures from the real bus, and builder self-consistency.
     (The byte-exact cross-check against host_crc8.c / main.c's _bl_crc16 —
     516 random+golden vectors, 0 mismatches — was run ad hoc during the
     port; re-run it any time with the harness in the PLAN §4 step 1 notes.)
  2. RX parser — streaming, split packets, resync, and the quirk-1 FIX
     (C drops the rest of the read buffer on swstat; Python must not).
  3. Flasher vs MockBootloader over a fake serial — full flows: happy path,
     odd image sizes (0xFF padding), 0xEC retry, crc-mismatch retry,
     target-absent → late target, foreign traffic / garbage injection,
     quirk-2 KEEP (any devinfo re-pushes the page).
  4. C↔Python PTY equivalence — both tools run against the SAME scripted
     responder on a PTY; the normalized host wire captures and stdout must
     be byte-identical. Skipped when gcc is unavailable.

The robustness coverage that the skipped bench checks would have provided
(collision bursts, garbled bytes, foreign-id traffic mid-page) lives here in
layers 3–4, per the operator decision of 2026-12-07 (PLAN §5B).
"""

import collections
import importlib.util
import os
import re
import select
import serial
import shutil
import struct
import subprocess
import sys
import termios
import threading
import time
import tty

import pytest

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(HERE)
REPO = os.path.dirname(TOOLS)
TOOL = os.path.join(TOOLS, "bootloaderctrl.py")
BUS_SIM = os.path.join(TOOLS, "bus_sim.py")
C_TOOL_SRC = os.path.join(REPO, "host", "bootloaderctrl")


def _load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


bl = _load("bootloaderctrl_mod", TOOL)


# --------------------------------------------------------------------------
# helpers: independent CRC, fake serial, mock bootloader, PTY plumbing
# --------------------------------------------------------------------------
def _make_crc8_table():
    tab = []
    for i in range(256):
        c = i
        for _ in range(8):
            c = ((c << 1) ^ 0x07) & 0xFF if c & 0x80 else (c << 1) & 0xFF
        tab.append(c)
    return tab


_CRC8_TAB = _make_crc8_table()


def tbl_crc8(data, crc=0x00):
    """Independent table-driven CRC-8 (poly 0x07, MSB-first) — cross-check
    for bl.crc8_update without sharing code."""
    for b in data:
        crc = _CRC8_TAB[crc ^ b]
    return crc


class FakeClock:
    def __init__(self, t0=1000.0):
        self.t = t0

    def time(self):
        return self.t

    def advance(self, dt):
        self.t += dt


class HostPacketParser:
    """Streaming parser for host→target packets (used by the fakes)."""
    SIZES = {0xC0: 5, 0xBF: 15, 0xBC: 6, 0xB0: 4, 0xB7: 4}

    def __init__(self):
        self.buf = bytearray()

    def feed(self, data):
        self.buf += data
        out = []
        while True:
            if len(self.buf) < 4:
                break
            if self.buf[0] != 0xAA:
                del self.buf[0]
                continue
            sz = self.SIZES.get(self.buf[2])
            if sz is None:
                del self.buf[0]
                continue
            if len(self.buf) < sz:
                break
            out.append(bytes(self.buf[:sz]))
            del self.buf[:sz]
        return out


def ext_swstat(nid=0x7D):
    return bl.finalize(nid, bl.T_SWSTAT, bytes([1]) + b"\xff\xff\xff\xff")


def ext_temp_hum(nid=0x7D):
    return bl.finalize(nid, bl.T_TEMP_HUM, struct.pack("<HHh", 4500, 1013, 215))


def ext_dbg(nid=0x7D, msg=b"hey"):
    return bl.finalize(nid, bl.T_DBG_STR, bytes([len(msg)]) + msg)


def ext_devinfo(nid=0x7D, mode=0):
    return bl.finalize(nid, bl.T_DEVINFO, bytes([0, 1, mode, 3, 0, 0, 0]))


class MockBootloader:
    """Responder faithful to firmware/rs485boot/nl485_main.c for everything
    the host tool can observe:
      - ctrl_rst with right magic  -> devinfo(mode=1)
      - fill_page                  -> buffered; the 16th fill of a page
        (offset 120) auto-answers crc_page (CRC-16/ARC over the 128 B buffer)
      - crc_page from host         -> crc_page (computed over current page)
      - commit_page                -> bl485_error 0x00
      - bl485_boot                 -> silence (jumps to app)
      - bad crc8 / foreign id      -> ignored (the real target filters both)
    Script hooks:
      wrong_crc_once: pages whose FIRST crc answer is corrupted
      ec_once:        pages whose FIRST full-page answer is error 0xEC
      silent_rsts:    stay mute until this many ctrl_rst have been received
      noise:          callable(page, fill_index) -> list of extra response
                      bytes (foreign traffic / garbage injection)
    """

    def __init__(self, addr, script=None):
        self.addr = addr
        self.script = script or {}
        self.rst_count = 0
        self._reset_state()

    def _reset_state(self):
        self.bufs = {}
        self.fills = {}
        self.current = None
        self.seen_host = False
        self.booted = False
        self.wrong_done = set()
        self.ec_done = set()
        self.flash = {}
        self.ack_dropped = set()

    def devinfo(self, mode=1, up=0):
        return bl.finalize(self.addr, bl.T_DEVINFO,
                           bytes([0, 1, mode, up & 0xFF, (up >> 8) & 0xFF, 0, 0]))

    def on_packet(self, pkt):
        sc = self.script
        if len(pkt) < 4 or pkt[0] != 0xAA:
            return None
        if bl.crc8_packet(pkt) != pkt[3]:
            return None                      # target filters bad crc8
        if pkt[1] != self.addr:
            return None                      # target filters foreign ids

        ptype = pkt[2]
        if ptype == bl.T_CTRL_RST:
            self.rst_count += 1
            if pkt[4] != (self.addr ^ bl.CTRL_RESET_M0):
                return None
            self._reset_state()
            if self.rst_count >= sc.get("silent_rsts", 0):
                return [self.devinfo(1, up=self.rst_count)]
            return None

        self.seen_host = True

        if ptype == bl.T_BL_FILL_PAGE:
            page = pkt[4] | (pkt[5] << 8)
            off = pkt[6]
            buf = self.bufs.setdefault(page, bytearray(b"\xff" * 128))
            buf[off:off + 8] = pkt[7:15]
            self.current = page
            self.fills[page] = self.fills.get(page, 0) + 1
            resps = []
            noise = sc.get("noise")
            if noise:
                resps.extend(noise(page, self.fills[page]) or [])
            if off == 120:                    # page buffer full -> auto crc
                if page in sc.get("ec_once", ()) and page not in self.ec_done:
                    self.ec_done.add(page)
                    resps.append(bl.finalize(self.addr, bl.T_BL_ERROR, b"\xEC"))
                else:
                    crc = bl.crc16_page(bytes(buf))
                    if (page in sc.get("wrong_crc_once", ())
                            and page not in self.wrong_done):
                        self.wrong_done.add(page)
                        crc ^= 0xBEEF
                    resps.append(bl.finalize(self.addr, bl.T_BL_CRC_PAGE,
                                             struct.pack("<H", crc)))
            return resps or None

        if ptype == bl.T_BL_CRC_PAGE:          # host timeout fallback request
            buf = self.bufs.get(self.current)
            crc = bl.crc16_page(bytes(buf)) if buf else 0
            return [bl.finalize(self.addr, bl.T_BL_CRC_PAGE, struct.pack("<H", crc))]

        if ptype == bl.T_BL_COMMIT_PAGE:
            if self.current is None:
                return None
            # faithful to nl485_main.c: program page, then blank the buffer
            self.flash[self.current] = bytes(self.bufs[self.current])
            self.bufs[self.current] = bytearray(b"\xff" * 128)
            if (self.current in sc.get("drop_commit_ack_once", ())
                    and self.current not in self.ack_dropped):
                self.ack_dropped.add(self.current)
                return None
            return [bl.finalize(self.addr, bl.T_BL_ERROR, b"\x00")]

        if ptype == bl.T_BL_BOOT:
            self.booted = True
            return None
        return None


class FakeSerial:
    """In-process serial fake. read() COALESCES everything queued into one
    chunk, mimicking the C tool's read()-returns-a-chunk semantics (which is
    what makes the quirk-1 drop observable in tests)."""

    def __init__(self, mock=None, clock=None, read_advance=0.0, budget=50000):
        self.mock = mock
        self.rx = collections.deque()
        self.tx_log = bytearray()
        self.clock = clock
        self.read_advance = read_advance
        self.budget = budget
        self.reads = 0
        self._parser = HostPacketParser()

    def write(self, b):
        self.tx_log += bytes(b)
        if self.mock is not None:
            for pkt in self._parser.feed(bytes(b)):
                for resp in (self.mock.on_packet(pkt) or []):
                    self.rx.append(resp)

    def flush(self):
        pass

    def read(self, n=4096):
        self.reads += 1
        if self.reads > self.budget:
            raise SerialExceptionStub(
                "test budget exhausted (%d reads) — run() would spin forever"
                % self.budget)
        if self.clock is not None and self.read_advance:
            self.clock.advance(self.read_advance)
        out = b""
        while self.rx:
            out += self.rx.popleft()
        return out

    def close(self):
        pass


class SerialExceptionStub(serial.SerialException):
    """Subclasses pyserial's SerialException so Flasher.run()'s read/write
    guards catch budget exhaustion and return rc=1 instead of a traceback
    (which would mask the real failure mode)."""


def run_flasher(f, timeout=30):
    """Run Flasher.run() in a watchdog thread; fail loudly instead of hanging."""
    result = {}

    def target():
        try:
            result["rc"] = f.run()
        except BaseException as e:  # noqa: BLE001 — test harness
            result["exc"] = e

    t = threading.Thread(target=target, daemon=True)
    t.start()
    t.join(timeout)
    assert not t.is_alive(), "Flasher.run() did not finish within %ss" % timeout
    if "exc" in result:
        raise result["exc"]
    return result["rc"]


def make_flasher(mock, image, clock=None, read_advance=0.0, addr=0x7C):
    ser = FakeSerial(mock, clock=clock, read_advance=read_advance)
    f = bl.Flasher(addr, image, ser,
                   sleep=lambda s: None,
                   now=(clock.time if clock else time.monotonic))
    return f, ser


def tx_packets(ser):
    p = HostPacketParser()
    return p.feed(bytes(ser.tx_log))


def count_type(packets, ptype):
    return sum(1 for p in packets if p[2] == ptype)


def make_image(npages, seed=0):
    return bytes(((i * 7 + seed * 13 + 3) & 0xFF) for i in range(npages * 128))


# --------------------------------------------------------------------------
# 1. CRC primitives
# --------------------------------------------------------------------------
def test_crc8_known_answer():
    c = 0x00
    for b in b"123456789":
        c = bl.crc8_update(c, b)
    assert c == 0xF4                      # CRC-8 (poly 0x07, init 0) check


def test_crc16_known_answer():
    # CRC-16/ARC check value 0xBB3D is defined for init 0x0000
    c = 0x0000
    for b in b"123456789":
        c = bl.crc16_update(c, b)
    assert c == 0xBB3D
    # the tool's page CRC runs with init 0xFFFF (main.c bl_push_page);
    # golden from the C harness (_bl_crc16 verbatim): 0x4B37
    assert bl.crc16_page(b"123456789") == 0x4B37


def test_crc8_matches_independent_table():
    import random as _r
    rng = _r.Random(99)
    for _ in range(200):
        data = bytes(rng.getrandbits(8) for _ in range(rng.randint(0, 300)))
        # incremental crc8_update over the whole buffer == table-driven crc
        c = 0
        for b in data:
            c = bl.crc8_update(c, b)
        assert c == tbl_crc8(data)
        # crc8_packet zeroes the crc slot (offset 3) — same as the table
        # crc over the slot-zeroed copy (no slot to zero on short data)
        zeroed = bytearray(data)
        if len(zeroed) > 3:
            zeroed[3] = 0
        assert bl.crc8_packet(data) == tbl_crc8(bytes(zeroed))


def test_crc16_page_matches_golden_bytes():
    # golden values computed with /tmp/bl_bench/xcheck/crc_ref (main.c
    # _bl_crc16 verbatim, init 0xFFFF) — exact equality, no placeholders
    assert bl.crc16_page(b"\x00" * 128) == 0xFBFE
    assert bl.crc16_page(bytes(range(128))) == 0x02DA


def test_golden_capture_crc_slots():
    devinfo = bytes.fromhex("aa7cd11400010101000000")   # real bus capture
    swstat = bytes.fromhex("aa7c5a5908ffffffff")        # real bus capture
    assert bl.crc8_packet(devinfo) == devinfo[3] == 0x14
    assert bl.crc8_packet(swstat) == swstat[3] == 0x59


def test_builders_golden_bytes():
    # golden wire bytes verified against the C builder output during the port
    assert bl.build_ctrl_rst(0x7C) == bytes.fromhex("aa7cc08225")
    assert bl.build_commit_page(0x7C) == bytes.fromhex("aa7cb0b1")
    assert bl.build_boot(0x7C) == bytes.fromhex("aa7cb7da")
    fp = bl.build_fill_page(0x7C, 3, 8, bytes(range(8)))
    assert len(fp) == 15 and bl.crc8_packet(fp) == fp[3]
    assert fp[:4] == bytes([0xAA, 0x7C, 0xBF, fp[3]])
    assert fp[4:7] == struct.pack("<HB", 3, 8) and fp[7:] == bytes(range(8))
    cp = bl.build_crc_page(0x7C, 0xABCD)
    # golden from the C harness: crc8 (slot-3 zeroed) = 0xee, 6 bytes total
    assert cp == bytes.fromhex("aa7cbceecdab")
    assert len(cp) == 6 and cp[4:] == b"\xcd\xab" and bl.crc8_packet(cp) == cp[3]


def test_crc_crosscheck_vs_c_harness(tmp_path):
    """Reproducible in-repo cross-check of the CRC primitives against the C
    implementations (_crc8_ccitt_update via the slot-3-zeroed packet rule +
    main.c's _bl_crc16). Compiles tools/tests/crc_ref.c and diffs random +
    golden vectors. Skipped without gcc."""
    if not shutil.which("gcc"):
        pytest.skip("gcc not available")
    exe = tmp_path / "crc_ref"
    r = subprocess.run(["gcc", "-Wall", "-O2", "-o", str(exe),
                        os.path.join(HERE, "crc_ref.c")],
                       capture_output=True, timeout=120)
    assert r.returncode == 0, r.stderr.decode()[-400:]
    import random as _r
    rng = _r.Random(20261207)
    vecs = [bytes(rng.getrandbits(8) for _ in range(rng.randint(4, 255)))
            for _ in range(300)]
    vecs += [bytes.fromhex("aa7cd11400010101000000"),
             bytes.fromhex("aa7c5a5908ffffffff"),
             b"\x00" * 128, bytes(range(128))]
    inp = "".join("V " + v.hex(" ") + "\n" for v in vecs)
    out = subprocess.run([str(exe)], input=inp, capture_output=True,
                         text=True, timeout=60).stdout.split()
    assert len(out) == 2 * len(vecs)
    for i, v in enumerate(vecs):
        assert "%02x" % bl.crc8_packet(v) == out[2 * i], v[:12].hex()
        assert "%04x" % bl.crc16_page(v) == out[2 * i + 1], v[:12].hex()


# --------------------------------------------------------------------------
# 2. RX parser
# --------------------------------------------------------------------------
DEVINFO = bytes.fromhex("aa7cd11400010101000000")
SWSTAT = bytes.fromhex("aa7c5a5908ffffffff")


def test_parser_whole_packets():
    p = bl.RXParser()
    out = p.feed(DEVINFO + SWSTAT)
    assert [k for k, _ in out] == ["devinfo", "swstat"]
    assert out[0][1] == DEVINFO and out[1][1] == SWSTAT
    assert len(p.buf) == 0


def test_parser_split_every_byte():
    stream = DEVINFO + SWSTAT + ext_dbg()
    p = bl.RXParser()
    out = []
    for i in range(len(stream)):
        out.extend(p.feed(stream[i:i + 1]))
    assert [k for k, _ in out] == ["devinfo", "swstat", "dbg"]


def test_parser_garbage_resync():
    p = bl.RXParser()
    out = p.feed(b"\x00\x11\x22" + DEVINFO)
    assert len(out) == 1 and out[0][0] == "devinfo"


def test_parser_unknown_type_resync_one_byte():
    p = bl.RXParser()
    out = p.feed(b"\xaa\x7d\xa5\x01\x02\x03\x04" + DEVINFO)
    assert len(out) == 1 and out[0][0] == "devinfo"


def test_parser_swstat_does_not_drop_rest():
    """QUIRK-1 FIX: C returns -1 on swstat and the caller drops the rest of
    the chunk; the Python parser must yield the following devinfo too."""
    p = bl.RXParser()
    out = p.feed(SWSTAT + DEVINFO)
    assert [k for k, _ in out] == ["swstat", "devinfo"]


def test_parser_truncated_packet_waits():
    p = bl.RXParser()
    assert p.feed(DEVINFO[:10]) == []
    out = p.feed(DEVINFO[10:])
    assert len(out) == 1 and out[0][0] == "devinfo"


def test_parser_echo():
    echo = bl.finalize(0x7D, bl.T_DBG_ECHO_REPLY, bytes(range(8)))
    p = bl.RXParser()
    out = p.feed(echo)
    assert len(out) == 1 and out[0][0] == "echo"


def test_parser_empty_dbg_consumed():
    """C drops the chunk on an empty dbg pkt; FIX: consume 5 and continue."""
    pkt = bl.finalize(0x7D, bl.T_DBG_STR, b"\x00")
    p = bl.RXParser()
    out = p.feed(pkt + DEVINFO)
    assert [k for k, _ in out] == ["dbg", "devinfo"]


def test_parser_lying_dbg_len_no_stall():
    """len field > 16 (struct data[16]): C skips 5+len forward; Python must
    not stall and must resync to the next valid packet."""
    lying = bl.finalize(0x7D, bl.T_DBG, bytes([200]) + b"z" * 200)
    p = bl.RXParser()
    out = p.feed(lying + DEVINFO)
    assert [k for k, _ in out] == ["dbg", "devinfo"]


def test_parser_preamble_walk_over_interior_aa():
    """A 0xAA inside garbage must not swallow the next real packet."""
    p = bl.RXParser()
    out = p.feed(b"\x01\xaa\x02\x03" + DEVINFO)
    assert len(out) == 1 and out[0][0] == "devinfo"


def test_parser_crc_page_and_error():
    """The 6-byte crc_page answer + 5-byte error must parse back to back
    (regression: SZ_CRC_PAGE was once 8, stalling on every crc answer)."""
    crc = bl.build_crc_page(0x7C, 0x1234)
    errpkt = bl.finalize(0x7C, bl.T_BL_ERROR, b"\x00")
    assert len(crc) == 6 and len(errpkt) == 5
    p = bl.RXParser()
    out = p.feed(crc + errpkt)
    assert [k for k, _ in out] == ["crc_page", "error"]
    assert out[0][1] == crc and out[1][1] == errpkt


def test_parser_garbage_preamble_prefix_no_stall():
    """A short bogus devinfo prefix must not wedge the parser: once enough
    bytes arrive the bogus packet consumes (C would too, given >=11 bytes in
    one chunk — quirk 2), then the stream resolves and later packets parse."""
    p = bl.RXParser()
    out = p.feed(b"\xaa\x7d\xd1\x00\x01")   # bogus prefix, parks < 11 B
    assert out == []
    out += p.feed(DEVINFO)                   # real devinfo arrives
    assert any(k == "devinfo" for k, _ in out)
    out2 = p.feed(SWSTAT)                    # next packet parses cleanly
    assert any(k == "swstat" for k, _ in out2)


# --------------------------------------------------------------------------
# 3. Flasher vs MockBootloader (fake serial)
# --------------------------------------------------------------------------
def test_happy_path_3_pages(capsys):
    image = make_image(3)
    mock = MockBootloader(0x7C)
    f, ser = make_flasher(mock, image)
    rc = run_flasher(f)
    assert rc == 0 and f.done and mock.booted
    assert "all done!" in capsys.readouterr().out

    pkts = tx_packets(ser)
    assert pkts[0] == bl.build_ctrl_rst(0x7C)
    assert pkts[-1] == bl.build_boot(0x7C)
    fills = [p for p in pkts if p[2] == bl.T_BL_FILL_PAGE]
    commits = [p for p in pkts if p[2] == bl.T_BL_COMMIT_PAGE]
    assert len(fills) == 48 and len(commits) == 3
    # no host-side crc_page requests on the happy path (mock auto-answers)
    assert count_type(pkts, bl.T_BL_CRC_PAGE) == 0
    # every host packet well-formed
    assert all(bl.crc8_packet(p) == p[3] for p in pkts)
    # fill payload == padded image, in order
    for fp in fills:
        page = fp[4] | (fp[5] << 8)
        off = fp[6]
        assert fp[7:15] == image[page * 128 + off: page * 128 + off + 8]
    # commit order matches page order
    assert [p[1] for p in commits] == [0x7C] * 3


def test_odd_image_size_padding():
    """130-byte image -> 2 pages; page 1 must be 0xFF-padded on the wire and
    the mock's per-page CRC-16 over its receive buffer must match."""
    raw = bytes((i * 31 + 7) & 0xFF for i in range(130))
    padded = raw + b"\xff" * 126
    mock = MockBootloader(0x7C)
    f, ser = make_flasher(mock, padded)
    rc = run_flasher(f)
    assert rc == 0 and f.done
    pkts = tx_packets(ser)
    fills = [p for p in pkts if p[2] == bl.T_BL_FILL_PAGE]
    assert len(fills) == 32
    page1 = [p for p in fills if (p[4] | (p[5] << 8)) == 1]
    assert len(page1) == 16
    got = b"".join(p[7:15] for p in page1)
    assert got == padded[128:256]
    assert got[2:] == b"\xff" * 126          # padding visible on the wire


def test_ec_error_repush():
    """error 0xEC -> host re-pushes the page (unbounded retry preserved)."""
    image = make_image(3)
    mock = MockBootloader(0x7C, {"ec_once": {1}})
    f, ser = make_flasher(mock, image)
    rc = run_flasher(f)
    assert rc == 0 and f.done and mock.booted
    assert mock.fills[1] == 32               # page 1 pushed twice
    assert mock.fills[0] == 16 and mock.fills[2] == 16
    pkts = tx_packets(ser)
    assert count_type(pkts, bl.T_BL_COMMIT_PAGE) == 3
    assert pkts[-1] == bl.build_boot(0x7C)


def test_crc_mismatch_repush():
    image = make_image(2)
    mock = MockBootloader(0x7C, {"wrong_crc_once": {0}})
    f, ser = make_flasher(mock, image)
    rc = run_flasher(f)
    assert rc == 0 and f.done
    assert mock.fills[0] == 32               # page 0 re-pushed after bad crc
    pkts = tx_packets(ser)
    assert count_type(pkts, bl.T_BL_COMMIT_PAGE) == 2


def test_target_absent_then_late():
    """No devinfo until 3 ctrl_rst: the host must keep resetting the target,
    then complete normally once it appears."""
    image = make_image(1)
    clock = FakeClock()
    mock = MockBootloader(0x7C, {"silent_rsts": 3})
    f, ser = make_flasher(mock, image, clock=clock, read_advance=0.05)
    rc = run_flasher(f, timeout=60)
    assert rc == 0 and f.done and mock.booted
    pkts = tx_packets(ser)
    rst = [p for p in pkts if p[2] == bl.T_CTRL_RST]
    assert len(rst) >= 3
    # the first fills only happen after the target appeared
    first_fill = next(i for i, p in enumerate(pkts) if p[2] == bl.T_BL_FILL_PAGE)
    assert rst[2:] == [] or first_fill > 2   # at least 3 resets before fills
    assert count_type([p for p in pkts[:first_fill]], bl.T_BL_FILL_PAGE) == 0


def test_foreign_traffic_and_garbage_midpage(capsys):
    """Neighbor swstat/temp_hum/dbg/devinfo + garbage bytes injected between
    fills: the run must complete; quirk-1 FIX means the swstat must not eat
    the crc answer; quirk-2 KEEP means the foreign devinfo re-pushes."""
    image = make_image(3)

    def noise(page, fill):
        if (page, fill) == (0, 1):
            return [ext_swstat()]            # quirk-1 regression: C would drop
        if (page, fill) == (0, 8):
            return [bl.finalize(0x7D, bl.T_DBG_STR, b"\x00")]   # empty dbg
        if (page, fill) == (1, 4):
            return [b"\xaa\xff\xff\xff"]     # garbage: bogus preamble walk
        if (page, fill) == (1, 10):
            return [ext_temp_hum()]
        if (page, fill) == (2, 2):
            return [ext_devinfo(0x7D, mode=0)]   # quirk-2: foreign devinfo
        return []

    mock = MockBootloader(0x7C, {"noise": noise})
    f, ser = make_flasher(mock, image)
    rc = run_flasher(f, timeout=60)
    assert rc == 0 and f.done and mock.booted
    pkts = tx_packets(ser)
    # quirk-1 FIX: host never needed a crc_page request (it did not drop the
    # crc answer that followed the swstat in the same chunk)
    assert count_type(pkts, bl.T_BL_CRC_PAGE) == 0
    # quirk-2 KEEP: the foreign devinfo re-pushed page 2
    assert mock.fills[2] == 32
    assert mock.fills[0] == 16 and mock.fills[1] == 16
    # 4 commits, not 3: the re-push leaves TWO crc answers for page 2 (the
    # stale one from the first push + the fresh one) — C commits twice for
    # page 2 as well (verified against bootloaderctrl_c over a PTY).
    assert count_type(pkts, bl.T_BL_COMMIT_PAGE) == 4
    assert pkts[-1] == bl.build_boot(0x7C)
    assert "all done!" in capsys.readouterr().out


def test_timeout_recovery_requests_crc():
    """seen_target + silence in expect_crc -> host re-requests the crc
    (timeout path), and the run still completes."""
    image = make_image(1)
    clock = FakeClock()

    class SwallowAutoCrc(MockBootloader):
        """Withhold page 0's auto crc answer ONCE (the off==120 fill), so
        the host must recover via its timeout path (bl_request_crc) — and
        then answer normally, so the run can complete."""
        def __init__(self, *a, **kw):
            super().__init__(*a, **kw)
            self.swallowed = False

        def on_packet(self, pkt):
            resps = super().on_packet(pkt)
            if (resps and not self.swallowed
                    and pkt[2] == bl.T_BL_FILL_PAGE and pkt[6] == 120):
                resps = [r for r in resps if r[2] != bl.T_BL_CRC_PAGE]
                self.swallowed = True
            return resps or None

    mock = SwallowAutoCrc(0x7C)
    # read_advance > 0 so the fake clock marches and the 2 s timeout fires
    ser = FakeSerial(mock, clock=clock, read_advance=0.05)
    f = bl.Flasher(0x7C, image, ser, sleep=lambda s: None, now=clock.time)
    rc = run_flasher(f, timeout=60)
    assert rc == 0 and f.done
    pkts = tx_packets(ser)
    # the host must have re-requested the crc at least once (timeout path)
    assert count_type(pkts, bl.T_BL_CRC_PAGE) >= 1
    assert count_type(pkts, bl.T_BL_COMMIT_PAGE) == 1
    assert pkts[-1] == bl.build_boot(0x7C)


def test_lost_commit_ack_does_not_blank_page():
    """Regression (live fleet, pages 26/55): bootloader blanks its page buffer
    after commit, so a bare commit re-send after a lost E_NONE ack erased the
    page. Host must re-push the page instead."""
    image = make_image(3)
    clock = FakeClock()
    mock = MockBootloader(0x7C, {"drop_commit_ack_once": {0, 1}})
    ser = FakeSerial(mock, clock=clock, read_advance=0.05)
    f = bl.Flasher(0x7C, image, ser, sleep=lambda s: None, now=clock.time)
    rc = run_flasher(f, timeout=60)
    assert rc == 0 and f.done
    for pg in range(3):
        assert mock.flash[pg] == image[pg * 128:(pg + 1) * 128], pg


# --------------------------------------------------------------------------
# CLI surface (subprocess, exact stdout parity)
# --------------------------------------------------------------------------
def run_tool(*args, timeout=30):
    return subprocess.run([sys.executable, TOOL, *args],
                          capture_output=True, text=True, timeout=timeout)


@pytest.mark.parametrize("arg,expect", [
    ("0x7c", 0x7C), ("7c", 0x7C), ("7C", 0x7C), ("12abc", 0x12),
    (" 5", 5), ("ff", 0xFF), ("100", 0x10), ("0x100", 0x10),
    ("zz", None), ("", None), ("0x", None),
])
def test_parse_addr(arg, expect):
    assert bl.parse_addr(arg) == expect


def test_cli_usage():
    r = run_tool()
    assert r.returncode == 1
    assert r.stdout.startswith("usage: ")
    assert r.stdout.endswith("<target> <file> <serial_device>\n")


def test_cli_bad_address():
    r = run_tool("zz", "whatever.bin")
    assert r.returncode == 1
    assert r.stdout == "address not understood. use hex format 0x12 or just 12\n"


def test_cli_missing_file():
    r = run_tool("0x7c", "/nonexistent-xyz.bin")
    assert r.returncode == 1
    assert r.stdout == ("target addr is 0x7c\n"
                        "can't open file '/nonexistent-xyz.bin'\n")


def test_cli_empty_file(tmp_path):
    f = tmp_path / "empty.bin"
    f.write_bytes(b"")
    r = run_tool("0x7c", str(f))
    assert r.returncode == 1
    assert "can't flash empty file" in r.stderr


def test_cli_bad_port(tmp_path):
    img = tmp_path / "i.bin"
    img.write_bytes(bytes(256))
    r = run_tool("0x7c", str(img), "/dev/ttyNOPE0")
    assert r.returncode == 1
    assert r.stdout == ("target addr is 0x7c\n"
                        "using device /dev/ttyNOPE0\n")
    assert "error opening /dev/ttyNOPE0" in r.stderr


# --------------------------------------------------------------------------
# 4. C ↔ Python PTY equivalence
# --------------------------------------------------------------------------
@pytest.fixture(scope="session")
def c_tool(tmp_path_factory):
    if not shutil.which("gcc"):
        pytest.skip("gcc not available")
    out = tmp_path_factory.mktemp("ctool") / "bootloaderctrl_c"
    r = subprocess.run(
        ["gcc", "-Wall", "-O2", "-I../common", "-I../../common",
         "-o", str(out), "main.c", "../common/host_crc8.c",
         "../../common/homectrl_common.c", "-lm"],
        cwd=C_TOOL_SRC, capture_output=True, timeout=120)
    if r.returncode != 0:
        pytest.skip("C tool build failed: %s" % r.stderr.decode()[-400:])
    return str(out)


def _drain(fd_master, port):
    """Consume leftovers on both PTY directions between runs."""
    try:
        while True:
            r, _, _ = select.select([fd_master], [], [], 0.05)
            if not r:
                break
            if not os.read(fd_master, 65536):
                break
    except OSError:
        pass
    try:
        sfd = os.open(port, os.O_RDWR | os.O_NONBLOCK)
        try:
            while True:
                try:
                    if not os.read(sfd, 65536):
                        break
                except BlockingIOError:
                    break
        finally:
            os.close(sfd)
    except OSError:
        pass


def run_pair(c_tool, tmp_path, script, image, tag):
    """Run the C tool and the Python tool, each against the same scripted
    responder on its own PTY; return normalized captures."""
    master, slave = os.openpty()
    port = os.ttyname(slave)
    fd = os.open(port, os.O_RDWR)
    tty.setraw(fd)
    os.close(fd)

    # C quirk: strncpy(portname, av[3], strlen(av[3])) leaves portname
    # unterminated unless the arg is exactly 12 chars ("/dev/ttyUSB1" is);
    # a shorter arg keeps the default's tail ("/dev/pts/4" -> "...4B1") and
    # the C tool then fails to open it. Hand BOTH tools a 12-char symlink to
    # the slave so the C tool can open it and the captures stay comparable.
    link = "/tmp/blpttyA"
    if os.path.lexists(link):
        os.remove(link)
    os.symlink(port, link)

    img_path = tmp_path / ("img_%s.bin" % tag)
    img_path.write_bytes(image)

    state = {"tx": bytearray(), "mock": MockBootloader(0x7C, script),
             "parser": HostPacketParser(), "stop": threading.Event()}

    def responder():
        while not state["stop"].is_set():
            r, _, _ = select.select([master], [], [], 0.05)
            if not r:
                continue
            try:
                data = os.read(master, 65536)
            except OSError:
                continue
            if not data:
                continue
            state["tx"] += data
            for pkt in state["parser"].feed(data):
                for resp in (state["mock"].on_packet(pkt) or []):
                    try:
                        os.write(master, resp)
                    except OSError:
                        return
                    time.sleep(0.002)

    t = threading.Thread(target=responder, daemon=True)
    t.start()

    results = {}
    for name, cmd in (
        ("c", [c_tool, "0x7c", str(img_path), link]),
        ("py", [sys.executable, TOOL, "0x7c", str(img_path), link]),
    ):
        state["tx"] = bytearray()
        state["mock"] = MockBootloader(0x7C, script)
        state["parser"] = HostPacketParser()
        r = subprocess.run(cmd, capture_output=True, timeout=300)
        results[name] = {"rc": r.returncode, "out": r.stdout, "err": r.stderr,
                         "tx": bytes(state["tx"])}
        _drain(master, port)

    state["stop"].set()
    t.join(timeout=2)
    os.close(master)
    os.close(slave)
    try:
        os.remove(link)
    except OSError:
        pass
    return results


EQUIV_IMAGE = make_image(3)


def _equiv_noise(page, fill):
    """Deterministic injection for the equivalence run. NOTE: no foreign
    swstat here on purpose — C's quirk-1 chunk-drop makes swstat timing-
    dependent, and that path is covered offline (test_foreign_traffic...).
    Foreign devinfo IS included: quirk-2 re-push is deterministic."""
    if (page, fill) == (0, 3):
        return [b"\xaa\xff\xff\xff"]                 # bogus preamble walk
    if (page, fill) == (0, 9):
        return [ext_temp_hum()]                      # unknown type -> resync
    if (page, fill) == (1, 5):
        return [ext_dbg(0x7D, b"hey")]               # consumed + logged
    if (page, fill) == (1, 11):
        return [b"\x00\xaa\x5a\x01\x02\x03"]         # walk, no false packet
    if (page, fill) == (2, 9):
        return [ext_devinfo(0x7D, mode=0)]           # quirk-2 re-push
    return []


@pytest.mark.parametrize("tag,script", [
    ("happy", {}),
    ("wrongcrc", {"wrong_crc_once": {0}}),
    ("ec", {"ec_once": {1}}),
    ("noise", {"noise": _equiv_noise}),
])
def test_pty_equivalence(c_tool, tmp_path, tag, script):
    res = run_pair(c_tool, tmp_path, script, EQUIV_IMAGE, tag)
    c, py = res["c"], res["py"]
    assert c["rc"] == 0, c["err"].decode(errors="replace")[-800:]
    assert py["rc"] == 0, py["err"].decode(errors="replace")[-800:]
    # normalized wire captures must be byte-identical
    assert c["tx"] == py["tx"], (
        "wire divergence in scenario %r:\n C: %s\nPY: %s"
        % (tag, c["tx"].hex(), py["tx"].hex()))
    # stdout parity (usage-line messages + "all done!")
    assert c["out"] == py["out"], (c["out"], py["out"])
    assert b"all done!" in c["out"]
    # sanity: the scenario actually exercised its path
    pkts = HostPacketParser().feed(c["tx"])
    if tag == "happy":
        assert count_type(pkts, bl.T_BL_FILL_PAGE) == 48
    elif tag == "wrongcrc" or tag == "ec":
        # one page pushed twice -> 4 pages-worth... (3 pages + 1 re-push)
        assert count_type(pkts, bl.T_BL_FILL_PAGE) == 64
    elif tag == "noise":
        # foreign devinfo re-pushes page 2 -> +16 fills
        assert count_type(pkts, bl.T_BL_FILL_PAGE) == 64


# --------------------------------------------------------------------------
# bus_sim smoke test
# --------------------------------------------------------------------------
def test_bus_sim_noise_garbage_capture(tmp_path):
    master, slave = os.openpty()
    port = os.ttyname(slave)
    fd = os.open(port, os.O_RDWR)
    tty.setraw(fd)
    os.close(fd)

    cap = tmp_path / "cap.bin"
    p = subprocess.Popen(
        [sys.executable, BUS_SIM, "--port", port, "--noise",
         "--interval", "0.2", "--duration", "1.0", "--garbage",
         "--capture", str(cap)],
        stderr=subprocess.PIPE)
    time.sleep(0.3)
    os.write(master, b"\x11\x22\x33\x44")     # captured by bus_sim's RX side

    collected = bytearray()
    end = time.time() + 1.6
    while time.time() < end:
        r, _, _ = select.select([master], [], [], 0.1)
        if r:
            try:
                d = os.read(master, 65536)
            except OSError:
                break
            if not d:
                break
            collected += d
    p.wait(timeout=10)
    os.close(master)
    os.close(slave)

    # count valid neighbor packets (id 0x7d) in what bus_sim emitted
    good = 0
    covered = 0
    i = 0
    while i < len(collected) - 3:
        if collected[i] != 0xAA or collected[i + 1] != 0x7D:
            i += 1
            continue
        t = collected[i + 2]
        sz = {0x5A: 9, 0xA6: 10, 0xF6: None}.get(t)
        if t == 0xF6 and i + 4 < len(collected):
            sz = 5 + collected[i + 4]
        if sz is None or i + sz > len(collected):
            i += 1
            continue
        pkt = bytes(collected[i:i + sz])
        if bl.crc8_packet(pkt) == pkt[3]:
            good += 1
            covered += sz
            i += sz
        else:
            i += 1
    assert good >= 2, "expected neighbor packets, got %d in %s" % (
        good, bytes(collected[:60]).hex())
    # garbage mode emitted something that is NOT a valid neighbor packet:
    # bytes outside the positively-identified packets must remain. A garbage
    # burst is 16-64 random bytes and --garbage fires at t+0.5 s, well inside
    # the 1.0 s duration.
    assert len(collected) - covered >= 16, (
        "no garbage bytes found: %d collected, %d inside valid packets"
        % (len(collected), covered))
    # bus_sim's stderr stats line reports what it actually sent
    errtext = p.stderr.read().decode(errors="replace")
    m = re.search(r"bus_sim: sent (\d+) packets", errtext)
    assert m and int(m.group(1)) > 0, "bus_sim stats line: %r" % errtext
    # capture file got what we wrote into the master side
    assert cap.exists() and b"\x11\x22\x33\x44" in cap.read_bytes()


# ---------------------------------------------------------------------------
# --max-resets (fleet-update extension): bounded ctrl_rst retries, rc=2 skip
# ---------------------------------------------------------------------------
def test_max_resets_bounds_ctrl_rst_and_returns_2():
    """Silent target + --max-resets N: exactly N ctrl_rst packets, then rc=2."""
    clock = FakeClock()
    ser = FakeSerial(None, clock=clock, read_advance=3.0)
    f = bl.Flasher(0x42, b"\x00" * 256, ser, sleep=lambda s: None,
                   now=clock.time, max_resets=3)
    assert run_flasher(f, timeout=10) == 2
    assert count_type(tx_packets(ser), bl.T_CTRL_RST) == 3


def test_max_resets_default_unbounded_parity():
    """Without the flag the C quirk (unbounded ctrl_rst retry) stays — the
    FakeSerial read budget must trip first, proving the loop never stops
    on its own."""
    clock = FakeClock()
    ser = FakeSerial(None, clock=clock, read_advance=3.0, budget=30)
    f = bl.Flasher(0x42, b"\x00" * 256, ser, sleep=lambda s: None,
                   now=clock.time)
    assert run_flasher(f, timeout=10) == 1   # SerialExceptionStub guard -> rc 1
    assert count_type(tx_packets(ser), bl.T_CTRL_RST) > 3


def test_max_resets_cli_bad_value():
    assert bl.main(["bl.py", "--max-resets", "abc", "0x42", "img.bin"]) == 1


def _devinfo_pkt(src, mode=1):
    """Well-formed 11-byte devinfo packet from `src`."""
    p = bytearray([0xAA, src, 0xD1, 0x00, 0x01, 0x01, mode, 0, 0, 0, 0])
    p[3] = bl.crc8_packet(bytes(p))
    return bytes(p)


def test_no_devinfo_trigger_stray_devinfo_cannot_hijack():
    """Flag on: devinfo from OTHER ids must not push; the bounded reset
    logic then runs and exits 2. (On the live bus a neighbour sitting in its
    bootloader spammed stray devinfo ~1/s and starved exactly this logic:
    silent targets got ~300 hijacked pushes instead of the 10-attempt skip.)"""
    clock = FakeClock()
    ser = FakeSerial(None, clock=clock, read_advance=3.0)
    ser.rx.append(_devinfo_pkt(0x99))          # stray devinfo from another id
    f = bl.Flasher(0x42, b"\x00" * 256, ser, sleep=lambda s: None,
                   now=clock.time, no_devinfo_trigger=True, max_resets=2)
    assert run_flasher(f, timeout=10) == 2
    pkts = tx_packets(ser)
    assert count_type(pkts, bl.T_CTRL_RST) == 2
    assert count_type(pkts, bl.T_BL_FILL_PAGE) == 0   # stray never triggered


def test_no_devinfo_trigger_target_devinfo_still_starts_and_stall_guard():
    """Flag on: the TARGET's own devinfo still triggers the first push,
    but a target that goes silent afterwards must die via the stall guard
    (rc=3) instead of retrying forever like C does."""
    clock = FakeClock()
    ser = FakeSerial(None, clock=clock, read_advance=3.0)
    ser.rx.append(_devinfo_pkt(0x42))          # target's own devinfo
    f = bl.Flasher(0x42, b"\x01" * 256, ser, sleep=lambda s: None,
                   now=clock.time, no_devinfo_trigger=True)
    assert run_flasher(f, timeout=10) == 3
    pkts = tx_packets(ser)
    assert count_type(pkts, bl.T_BL_FILL_PAGE) == 16  # first page was pushed