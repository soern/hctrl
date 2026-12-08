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

"""bootloaderctrl — Python port of the C host tool (host/bootloaderctrl/main.c).

Flashes a raw .bin image to a homectrl node (ATmega328p + nakkaloader485
bootloader) over the RS485 bus using the homectrl binary protocol.

Usage mirrors the C tool exactly:

    bootloaderctrl <target-id-hex> <file.bin> [serial_device]

    target id       hex, "0x7c" or "7c"
    file.bin        raw flash image; padded up to 128-byte pages with 0xFF
    serial_device   default /dev/ttyUSB1, 57600 8N1, no flow control

Parity notes vs the C original (deliberate deviations marked FIX, kept
behaviors marked KEEP — see PLAN-bootloaderctrl-python.md §3):

  FIX (quirk 1)  C's swstat case returns bytes_processed = -1, so the main
                 loop DROPS the remainder of the current read buffer whenever
                 a swstat is parsed. Python consumes the 9 bytes and keeps
                 going.
  FIX (quirk 3)  C reads at most HOMECTRL_RXBUF_LEN (130) bytes per read()
                 and on any parse error (negative return) drops the rest of
                 that chunk. Python uses an unbounded streaming buffer;
                 incomplete packets wait for the next chunk. Residual risk:
                 a garbage prefix that mimics a packet header can swallow
                 following real bytes up to that type's size — C does the
                 same within a read chunk (and quirk 2 even pushes a page on
                 a bogus devinfo); streams self-heal via resync + timeout
                 recovery, and a bogus crc_page match is a 2^-16 event.
  FIX (tx fail)  C's bl_tx_packet() spin-loops forever if write() fails;
                 Python bails out of run() with rc=1.
  KEEP (C bug)   C's strncpy(portname, av[3], strlen(av[3])) does NOT
                 NUL-terminate unless the port arg is exactly 12 chars
                 ("/dev/ttyUSB1"); other lengths concat garbage and the C
                 tool then fails to open. Python uses the argument as given.
  FIX (empty)    C on a 0-byte file allocates nothing and spins forever in
                 the done-state timeout loop. Python refuses with an error.
  KEEP (quirk 2) ANY devinfo packet — any id, any mode — triggers a page
                 push (bl_push_page in C's ha_type_devinfo case), exactly
                 like the C tool. Only `seen_target` requires id == target
                 && mode == 1.
  KEEP          devinfo hdr CRC is only warned about, never acted on.
  KEEP          unknown / garbled types resync by advancing one byte.
  KEEP          unbounded retry on crc mismatch / 0xEC (C's e_count is
                 never bounded either).
  stderr        C's dbg()/err() prefix every line with file:func:line
                 (host/common/debug.h); that prefix cannot be mirrored from
                 Python. Message bodies are kept where they matter.
  exit codes    C returns -1 / -__LINE__ on errors (meaningless 8-bit
                 truncations). Python normalizes: 0 = success, 1 = error.
                 stdout messages and the usage string are exact.

OPTIONAL (field deviations, off by default; added for the 2026-12-07 live
fleet update):

--no-devinfo-trigger: only devinfo from the TARGET itself (src == addr &&
mode == 1) triggers a page push; all other devinfo packets are logged and
ignored. Needed because a neighbour stuck in its bootloader spams BL devinfo
~1/s and hijacks the flow: its devinfo re-triggered pushes and kept refreshing
last_tx, so the bounded-reset logic never ran and silent targets got ~300
useless pushes instead of the 10-attempt skip.

--max-resets N: bounds the ctrl_rst retry loop (C quirk: unbounded) to N
attempts; on silence prints "target 0xNN did not respond to N reset attempts -
skipping" and exits 2. Devices on ancient firmware never honour ctrl_rst
and need a hand power-cycle instead.

Stall guard (enabled by either flag above): STALL_LIMIT consecutive timeout
cycles with zero page progress (~40 s) => "target 0xNN stalled ... -
skipping", exit 3. C retries forever; the live bus needs the bound.

Exit codes with the fleet flags: 0 = flashed, 1 = error, 2 = target never
answered the reset, 3 = target stalled mid-stream.
"""

import re
import struct
import sys
import time

try:
    import serial
    from serial import SerialException
except ImportError:  # pragma: no cover
    sys.stderr.write("bootloaderctrl: pyserial is required (pip install pyserial)\n")
    sys.exit(1)

# --------------------------------------------------------------------------
# protocol constants (common/protocol.h)
# --------------------------------------------------------------------------
PREAMBLE = 0xAA
CTRL_RESET_M0 = 0x59          # HOMECTRL_CTRL_RESET_M0
BAUD = 57600                  # B57600 (the C comment claiming 115200 is wrong)
PAGE_SIZE = 128               # hc.page_size = 128; // XXX static
DEFAULT_PORT = "/dev/ttyUSB1"

T_SWSTAT = 0x5A
T_TEMP = 0xA5
T_TEMP_HUM = 0xA6
T_RELAYS_SET = 0xB2
T_RELAYS_STAT = 0xB5
T_DIM_SET = 0xBD
T_CTRL_RST = 0xC0
T_DBG_STR = 0xF6
T_DBG = 0xFC
T_DBG_ECHO_REPLY = 0xFA
T_DBG_ECHO_RQ = 0xFE
T_DEVINFO = 0xD1
T_BL_INIT = 0xB1
T_BL_BOOT = 0xB7
T_BL_ERROR = 0xBE
T_BL_FILL_PAGE = 0xBF
T_BL_CRC_PAGE = 0xBC
T_BL_COMMIT_PAGE = 0xB0

TYPE_NAMES = {
    T_SWSTAT: "swstat",
    T_TEMP: "temp",
    T_TEMP_HUM: "temp_hum",
    T_RELAYS_SET: "relais_set",
    T_RELAYS_STAT: "relais_stat",
    T_DIM_SET: "dim_set",
    T_DBG_STR: "dbg_str",
    T_DBG: "dbg",
    T_DBG_ECHO_REPLY: "dbg_echo_reply",
    T_DBG_ECHO_RQ: "dbg_echo_rq",
    T_CTRL_RST: "ctrl_rst",
    T_DEVINFO: "devinfo",
    T_BL_INIT: "bl485_init",
    T_BL_BOOT: "bl485_boot",
    T_BL_ERROR: "bl485_error",
    T_BL_FILL_PAGE: "bl485_fill_page",
    T_BL_CRC_PAGE: "bl485_crc_page",
    T_BL_COMMIT_PAGE: "bl485_commit_page",
}

# packet sizes as the C parser knows them (packed structs, common/protocol.h)
SZ_HDR = 4
SZ_DEVINFO = 11               # hdr + ver_major + ver_minor + mode + up_s + up_m + up_h:u16
SZ_CRC_PAGE = 6               # hdr + crc16 (bl485_crc_page_t = 4 + 2)
SZ_ERROR = 5                  # hdr + errornum
SZ_SWSTAT = 9                 # hdr + ser + sw_stat[4]
SZ_ECHO = 12                  # hdr + data[8]
SZ_FILL = 15                  # hdr + page:u16 + offset:u8 + data[8]
SZ_COMMIT = 4                 # hdr only (C sends sizeof(homectrl_hdr_t))
SZ_BOOT = 4                   # hdr only
SZ_CTRL_RST = 5               # hdr + magic
DBG_RAW_HDR = 5               # hdr + len (dbg_str: sizeof(pkt) - sizeof(data) = 21 - 16)
DBG_DATA_MAX = 16

# C's usleep() values, seconds — mirrored exactly so wire pacing matches.
US_DEVINFO = 0.250            # after devinfo, before push_page
US_FILL_PRE = 0.005           # before each fill_page
US_FILL_POST = 0.005          # after each fill_page
US_PAGE_END = 0.055           # end of bl_push_page (after 16 fills)
US_CRC_OK = 0.105             # crc OK -> before commit
US_COMMIT_POST = 0.555        # after commit (wait for flash write)
US_CRC_WRONG = 0.555          # crc mismatch -> before re-push
US_E_NONE_NEXT = 0.055        # E_NONE -> before next page push
US_DONE_PRE = 0.015           # "all done!" -> before boot pkt
US_DONE_POST = 0.015          # after boot pkt
US_RESET_SETTLE = 0.0672      # after ctrl_rst: (3+25)*200*sizeof(pkt) us. C's
                              # pkt is homectrl_pkt_dbg_echo_t = 12 B → 67.2 ms
TIMEOUT_S = 2                 # bl_check_timeout: int seconds since last TX
STALL_LIMIT = 20              # fleet flags: ~40 s of zero page progress => rc 3

# host states (main.c bl_host_state_e)
ST_WAIT_FOR_TARGET = 0
ST_EXPECT_CRC = 1
ST_EXPECT_E_NONE = 2
ST_FLASH_PAGE = 3
ST_DONE = 4
ST_NAME = {
    ST_WAIT_FOR_TARGET: "wait_for_target",
    ST_EXPECT_CRC: "expect_crc",
    ST_EXPECT_E_NONE: "expect_e_none",
    ST_FLASH_PAGE: "flash_page",
    ST_DONE: "done",
}


def dbg(msg):
    """stderr debug line (C: dbg() -> dprintf(_dbg_file=2, ...))."""
    print(msg, file=sys.stderr, flush=True)


def err(msg):
    """stderr error line (C: err() -> fprintf(stderr, ...))."""
    print(msg, file=sys.stderr, flush=True)


def hexdump(pkt):
    """hctrl_dump_pkt body: '%02x ' per byte, trailing space included."""
    return "".join("%02x " % b for b in pkt)


# --------------------------------------------------------------------------
# CRC primitives — cross-checked against host/common/host_crc8.c and the
# _bl_crc16() in main.c by tools/tests/test_bootloaderctrl.py
# --------------------------------------------------------------------------
def crc8_update(crc, data):
    """_crc8_ccitt_update(): CRC-8, poly 0x07, init 0x00, MSB-first."""
    data = (crc ^ data) & 0xFF
    for _ in range(8):
        if data & 0x80:
            data = ((data << 1) ^ 0x07) & 0xFF
        else:
            data = (data << 1) & 0xFF
    return data


def crc8_packet(pkt):
    """homectrl_crc_packet(): CRC over the packet with the crc byte slot
    (offset 3) treated as 0x00 — same rule as tools/rs485_logger.py."""
    c = 0x00
    for i, b in enumerate(pkt):
        c = crc8_update(c, 0x00 if i == 3 else b)
    return c


def crc16_update(crc, data):
    """main.c _bl_crc16() == CRC-16/ARC (reflected poly 0xA001, init 0xFFFF)."""
    crc = (crc ^ data) & 0xFFFF
    for _ in range(8):
        if crc & 0x0001:
            crc = (crc >> 1) ^ 0xA001
        else:
            crc >>= 1
    return crc & 0xFFFF


def crc16_page(data):
    """CRC-16/ARC over a full 128-byte page buffer (init 0xFFFF)."""
    crc = 0xFFFF
    for b in data:
        crc = crc16_update(crc, b)
    return crc


# --------------------------------------------------------------------------
# packet builders (host -> target)
# --------------------------------------------------------------------------
def finalize(addr, ptype, body=b""):
    """AA id type crc8(…with crc slot zeroed…) body — homectrl_finalize_packet()."""
    pkt = bytearray([PREAMBLE, addr & 0xFF, ptype, 0x00])
    pkt += body
    pkt[3] = crc8_packet(bytes(pkt))
    return bytes(pkt)


def build_ctrl_rst(addr):
    """homectrl_gen_reset(): 5 bytes, magic = addr ^ 0x59."""
    return finalize(addr, T_CTRL_RST, bytes([(addr & 0xFF) ^ CTRL_RESET_M0]))


def build_fill_page(addr, page, offset, data8):
    assert len(data8) == 8
    return finalize(addr, T_BL_FILL_PAGE, struct.pack("<HB", page, offset) + data8)


def build_crc_page(addr, crc16):
    """bl_request_crc(): the host sends its EXPECTED crc16 in a crc_page pkt
    (C parity — the target answers with its own computed crc)."""
    return finalize(addr, T_BL_CRC_PAGE, struct.pack("<H", crc16 & 0xFFFF))


def build_commit_page(addr):
    return finalize(addr, T_BL_COMMIT_PAGE)


def build_boot(addr):
    return finalize(addr, T_BL_BOOT)


# --------------------------------------------------------------------------
# RX parser — streaming, with the C parser's resync semantics
# --------------------------------------------------------------------------
class RXParser:
    """Feeds bytes in, yields (kind, pkt) for every complete packet.

    kind is one of: devinfo, crc_page, error, swstat, dbg, echo.
    Resync rules mirror hctrl_parse_pkt():
      - byte != 0xAA preamble  -> drop 1 byte, retry
      - unknown packet type    -> drop 1 byte, retry (C: bytes_processed = 1)
      - known type             -> consume exactly the C struct size
    FIX (quirk 3): incomplete packets stay buffered until the rest arrives;
    C would drop the remainder of the current read chunk instead.
    A dbg length field > 16 (struct data[] is 16 B) is a lying length: C
    skips 5+len bytes forward; we consume what is buffered and resync on
    the next byte rather than stalling forever.
    """

    def __init__(self):
        self.buf = bytearray()

    def feed(self, data):
        self.buf += data
        out = []
        while True:
            n = len(self.buf)
            if n < SZ_HDR:
                # C: "not a hctrl message." (drops the chunk); FIX: keep
                # waiting — the rest may arrive in the next chunk.
                break
            if self.buf[0] != PREAMBLE:
                dbg("invalid preamble: %02x %02x %02x %02x."
                    % tuple(self.buf[:4]))
                del self.buf[0]
                continue
            ptype = self.buf[2]
            if ptype == T_DEVINFO:
                if n < SZ_DEVINFO:
                    break
                out.append(("devinfo", bytes(self.buf[:SZ_DEVINFO])))
                del self.buf[:SZ_DEVINFO]
            elif ptype == T_BL_CRC_PAGE:
                if n < SZ_CRC_PAGE:
                    break
                out.append(("crc_page", bytes(self.buf[:SZ_CRC_PAGE])))
                del self.buf[:SZ_CRC_PAGE]
            elif ptype == T_BL_ERROR:
                if n < SZ_ERROR:
                    break
                out.append(("error", bytes(self.buf[:SZ_ERROR])))
                del self.buf[:SZ_ERROR]
            elif ptype == T_SWSTAT:
                if n < SZ_SWSTAT:
                    break
                out.append(("swstat", bytes(self.buf[:SZ_SWSTAT])))
                del self.buf[:SZ_SWSTAT]
            elif ptype in (T_DBG_STR, T_DBG):
                if n < DBG_RAW_HDR:
                    break
                plen = self.buf[4]
                total = DBG_RAW_HDR + plen
                if plen > DBG_DATA_MAX:
                    # lying length: C skips 5+len bytes forward (reading past
                    # the chunk = dropping the rest). We skip what is buffered
                    # and resync on the next byte rather than stalling forever.
                    total = min(total, n)
                elif total > n:
                    break  # legit but split across reads: wait for the rest
                out.append(("dbg", bytes(self.buf[:total])))
                del self.buf[:total]
            elif ptype in (T_DBG_ECHO_RQ, T_DBG_ECHO_REPLY):
                if n < SZ_ECHO:
                    break
                out.append(("echo", bytes(self.buf[:SZ_ECHO])))
                del self.buf[:SZ_ECHO]
            else:
                dbg("received unknown packet type %02x, resyncing 1 byte."
                    % ptype)
                del self.buf[0]
                continue
        return out


# --------------------------------------------------------------------------
# flasher — the actual host flow (main.c main loop + bl_* functions)
# --------------------------------------------------------------------------
class Flasher:
    def __init__(self, addr, image, ser, sleep=time.sleep, now=time.monotonic,
                 no_devinfo_trigger=False, max_resets=0):
        self.addr = addr
        self.file_size = len(image)   # padded size; done-checks are equivalent
        self.image = image            # 0xFF-padded to a multiple of 128
        self.ser = ser
        self.parser = RXParser()
        self.sleep = sleep            # injectable for tests
        self.now = now                # injectable clock for tests
        self.page_num = 0
        self.state = ST_WAIT_FOR_TARGET
        self.expect_crc16 = 0xFFFF
        self.seen_target = False
        self.last_tx = self.now()
        self.done = False
        self.no_devinfo_trigger = no_devinfo_trigger
        self.max_resets = max_resets    # 0 = unlimited (C parity); >0 = fleet bound
        self.resets_sent = 0
        self.stalls = 0
        self.fleet_mode = bool(no_devinfo_trigger or max_resets)

    # -- TX helpers ---------------------------------------------------------
    def tx(self, pkt):
        self.ser.write(pkt)
        self.ser.flush()
        self.last_tx = self.now()
        dbg("packet dump: %s" % hexdump(pkt))

    def reset_target(self):
        self.resets_sent += 1
        self.tx(build_ctrl_rst(self.addr))

    def request_crc(self):
        self.tx(build_crc_page(self.addr, self.expect_crc16))

    def commit_page(self):
        self.tx(build_commit_page(self.addr))
        self.state = ST_EXPECT_E_NONE
        dbg("sending commit packet...")

    def boot_app(self):
        self.tx(build_boot(self.addr))

    def push_page(self):
        """bl_push_page(): 16 x fill_page for the current page, then expect_crc."""
        f_offset = PAGE_SIZE * self.page_num
        self.state = ST_FLASH_PAGE
        dbg("--- pushing page %d -----" % self.page_num)
        if f_offset >= self.file_size:
            self.state = ST_DONE
            return
        self.expect_crc16 = crc16_page(self.image[f_offset:f_offset + PAGE_SIZE])
        for off in range(0, PAGE_SIZE, 8):
            self.sleep(US_FILL_PRE)
            self.tx(build_fill_page(self.addr, self.page_num, off,
                                    self.image[f_offset + off:f_offset + off + 8]))
            self.sleep(US_FILL_POST)
        self.state = ST_EXPECT_CRC
        self.sleep(US_PAGE_END)

    # -- RX handling --------------------------------------------------------
    def handle(self, kind, pkt):
        if kind == "devinfo":
            # KEEP quirk 2: any devinfo (any id, any mode) pushes a page.
            src = pkt[1]
            ver_major, ver_minor, mode = pkt[4], pkt[5], pkt[6]
            up_s, up_m = pkt[7], pkt[8]
            up_h = pkt[9] | (pkt[10] << 8)
            if src == self.addr and mode == 1:
                self.seen_target = True
            dbg("devinfo packet: src %02x, mode %s, version %d.%d, "
                "uptime %d hr %dm %ds, chk: %02x"
                % (src, "bootloader" if mode == 1 else "normal",
                   ver_major, ver_minor, up_h, up_m, up_s, pkt[3]))
            calc = crc8_packet(pkt)
            if calc != pkt[3]:
                dbg("wrong crc! expected %02x, got %02x" % (calc, pkt[3]))
            self.sleep(US_DEVINFO)
            if self.no_devinfo_trigger and not (src == self.addr and mode == 1):
                # field deviation: only target-own devinfo may push. Stray
                # devinfo (a neighbour in its bootloader spamming ~1/s) used to
                # re-trigger pushes and starve the bounded-reset logic.
                dbg("stray devinfo (src %02x) ignored: no-devinfo-trigger" % src)
            else:
                self.push_page()
        elif kind == "crc_page":
            crc16 = pkt[4] | (pkt[5] << 8)
            dbg("received crc: %04x" % crc16)
            if crc16 == self.expect_crc16:
                dbg("CRC OK")
                self.stalls = 0
                self.sleep(US_CRC_OK)
                self.commit_page()
                self.sleep(US_COMMIT_POST)
            else:
                dbg("CRC WRONG - expected %04x, received %04x"
                    % (self.expect_crc16, crc16))
                self.sleep(US_CRC_WRONG)
                self.push_page()
        elif kind == "error":
            errornum = pkt[4]
            if errornum == 0x00:
                if self.state != ST_EXPECT_E_NONE:
                    dbg("received unexpected E_NONE! expect state = %0x"
                        % self.state)
                    return
                dbg("received E_NONE response.")
                self.stalls = 0
                self.page_num += 1
                if self.page_num * PAGE_SIZE >= self.file_size:
                    print("all done!", flush=True)
                    self.sleep(US_DONE_PRE)
                    self.boot_app()
                    self.sleep(US_DONE_POST)
                    self.done = True
                else:
                    self.sleep(US_E_NONE_NEXT)
                    self.push_page()
            elif errornum == 0xEC:
                dbg("target sent crc error, retransmitting")
                self.push_page()
            else:
                dbg("unknown error code received: %02x" % errornum)
        elif kind == "swstat":
            # FIX quirk 1: C drops the rest of the read buffer here.
            # We just consume the 9 bytes. No log — C's case is empty.
            pass
        elif kind == "dbg":
            plen = pkt[4]
            raw = pkt[DBG_RAW_HDR:DBG_RAW_HDR + min(plen, DBG_DATA_MAX)]
            if plen == 0:
                # C: "received empty debug pkt" + drop chunk. FIX: consume 5.
                dbg("received empty debug pkt")
            else:
                s = raw.split(b"\x00", 1)[0]
                dbg("received dbg msg: '%s'" % s.decode("latin-1"))
        elif kind == "echo":
            calc = crc8_packet(pkt)
            ok = calc == pkt[3]
            data_rev = " ".join("%02x" % b for b in pkt[4:12][::-1])
            green, red, off = "\033[1;32m", "\033[1;31m", "\033[0m"
            dbg("echo packet: src %02x, data %s, ... %02x %02x chk: %02x [%s]"
                % (pkt[1], data_rev, pkt[5], pkt[6], pkt[3],
                   (green + "OK" + off) if ok else (red + "**ERROR**" + off)))

    # -- main loop ----------------------------------------------------------
    def check_timeout(self):
        """bl_check_timeout(): integer-second comparison, like C's gettimeofday."""
        fired = int(self.now()) > int(self.last_tx) + TIMEOUT_S
        if fired:
            dbg("timeout.")
        return fired

    def run(self):
        self.reset_target()
        self.sleep(US_RESET_SETTLE)
        while not self.done:
            try:
                data = self.ser.read(4096)
            except (OSError, SerialException) as e:
                err("serial read failed: %s" % e)
                return 1
            if data:
                try:
                    for kind, pkt in self.parser.feed(data):
                        self.handle(kind, pkt)
                        if self.page_num * PAGE_SIZE >= self.file_size:
                            return 0   # C: post-parse exit check in the main loop
                except (OSError, SerialException) as e:
                    # FIX: C's bl_tx_packet spin-loops on write failure; bail.
                    err("serial write failed: %s" % e)
                    return 1
            if self.check_timeout() and self.seen_target:
                self.stalls += 1
                if self.fleet_mode and self.stalls >= STALL_LIMIT:
                    print("target 0x%02x stalled - no page progress in %d "
                          "timeout cycles - skipping" % (self.addr, self.stalls),
                          flush=True)
                    return 3
                try:
                    if self.state == ST_EXPECT_CRC:
                        self.request_crc()
                    elif self.state == ST_EXPECT_E_NONE:
                        # FIX: C re-sent a bare commit. The bootloader blanks its
                        # page buffer (0xFF) after every commit, so if only the
                        # ack was lost the repeat commit ERASES the page just
                        # written. Re-push the page (fill+crc+commit) instead.
                        self.push_page()
                    else:
                        self.push_page()
                except (OSError, SerialException) as e:
                    # FIX: C's bl_tx_packet spin-loops on write failure; bail.
                    err("serial write failed: %s" % e)
                    return 1
            if self.check_timeout() and not self.seen_target:
                if self.max_resets and self.resets_sent >= self.max_resets:
                    print("target 0x%02x did not respond to %d reset attempts"
                          " - skipping" % (self.addr, self.resets_sent), flush=True)
                    return 2
                try:
                    dbg("resetting target")
                    self.reset_target()
                except (OSError, SerialException) as e:
                    err("serial write failed: %s" % e)
                    return 1
        return 0


# --------------------------------------------------------------------------
# CLI — stdout messages and usage string are byte-identical to the C tool
# --------------------------------------------------------------------------
def parse_addr(arg):
    """sscanf(arg, "0x%02x") then sscanf(arg, "%02x"): optional 0x prefix,
    at most two hex digits, trailing garbage ignored (C sscanf semantics)."""
    s = arg.lstrip()
    if s[:2].lower() == "0x":
        s = s[2:]
    m = re.match(r"[0-9a-fA-F]{1,2}", s)
    if not m:
        return None
    return int(m.group(0), 16)


def main(argv):
    argv = list(argv)
    # optional extension (not part of the C CLI): see module docstring
    no_devinfo_trigger = "--no-devinfo-trigger" in argv
    argv = [a for a in argv if a != "--no-devinfo-trigger"]
    max_resets = 0
    if "--max-resets" in argv:
        try:
            max_resets = max(0, int(argv[argv.index("--max-resets") + 1]))
        except (IndexError, ValueError):
            err("--max-resets needs an integer argument")
            return 1
        i = argv.index("--max-resets")
        del argv[i:i + 2]
    if len(argv) < 3:
        print("usage: %s <target> <file> <serial_device>" % argv[0], flush=True)
        return 1

    addr = parse_addr(argv[1])
    if addr is None:
        print("address not understood. use hex format 0x12 or just 12", flush=True)
        return 1
    print("target addr is 0x%02x" % addr, flush=True)

    try:
        with open(argv[2], "rb") as f:
            data = f.read()
    except OSError:
        print("can't open file '%s'" % argv[2], flush=True)
        return 1

    if len(data) == 0:
        # FIX: the C tool hangs forever on an empty file (done-state spin).
        err("can't flash empty file '%s'" % argv[2])
        return 1

    n_pages = len(data) // PAGE_SIZE + (1 if len(data) % PAGE_SIZE else 0)
    image = data + b"\xff" * (n_pages * PAGE_SIZE - len(data))

    # C quirk (kept): the port arg is only honored when argc == 4 exactly;
    # extra arguments silently fall back to the default port.
    port = argv[3] if len(argv) == 4 else DEFAULT_PORT
    print("using device %s" % port, flush=True)

    try:
        # raw 8N1, no flow control — set_interface_attribs() parity.
        # pyserial's open() asserts DTR/RTS like the kernel does for the C
        # tool's open(); a DTR glitch can reset the target — the run loop
        # tolerates that (ctrl_rst + reset-retry + devinfo handling).
        ser = serial.Serial(port, BAUD, timeout=0.05)
    except SerialException as e:
        err("error opening %s: %s" % (port, e))
        return 1

    try:
        rc = Flasher(addr, image, ser, no_devinfo_trigger=no_devinfo_trigger,
                     max_resets=max_resets).run()
    finally:
        ser.close()
    return rc


if __name__ == "__main__":
    sys.exit(main(sys.argv))