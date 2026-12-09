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

"""node_sim.py - a modelled ATmega328P node for blupdate.py tests (no hardware).

Models: 32 KB flash, fuses/lock, the reset vector (BOOTRST/BOOTSZ), and three
firmware personalities that mirror the C code: the installed bootloader
(firmware/rs485boot, no bounds checks!), the blupdater (firmware/blupdater) and a
plain application. Which personality runs is decided by *flash content*: images
are registered by the test, and whatever bytes sit at the reset vector decide. A
node whose boot section holds garbage simply goes `dead`, like the real thing.

Virtual time: Clock.sleep() advances time and ticks the node, so a campaign that
takes minutes on the bus runs in milliseconds.
"""
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bootloaderctrl as bc  # noqa: E402
import blupdate as bu  # noqa: E402

PAGE = 128
FLASH = 32768
STAGE_PAGE = 64
STAGE_PAGES = 33
TRAMP_ADDR = 0x7F80


def _crc16_any(data):
    c = 0xFFFF
    for b in data:
        c = bc.crc16_update(c, b)
    return c


class Clock:
    def __init__(self, nodes=()):
        self.t = 0.0
        self.nodes = list(nodes)

    def now(self):
        return self.t

    def sleep(self, dt):
        step = 0.005
        while dt > 1e-9:
            d = min(step, dt)
            self.t += d
            for n in self.nodes:
                n.tick(d)
            dt -= d


class SimNode:
    def __init__(self, addr, hfuse=0xD0, lfuse=0xFF, efuse=0xFD, lock=0xFF):
        self.addr = addr
        self.flash = bytearray(b"\xff" * FLASH)
        self.hfuse, self.lfuse, self.efuse, self.lock = hfuse, lfuse, efuse, lock
        self.known = []            # (name, kind, ver, bytes)
        self.out = bytearray()     # bytes the host will read
        self.parser = bu.FrameParser()
        self.mode = "dead"
        self.log = []
        # fault injection
        self.drop = {}             # frame type -> number of replies to swallow
        self.corrupt = {}          # frame type -> number of replies to corrupt (bad crc8)
        self.power_loss_after_copy_pages = None
        self.page_writes = []      # (page) history of SPM page writes, for assertions
        self.tramp_writes = 0

    # -- images ---------------------------------------------------------------
    def register(self, name, kind, data, ver=(0, 1)):
        self.known.append((name, kind, ver, bytes(data)))

    def burn(self, addr, data):
        self.flash[addr:addr + len(data)] = data

    def identify(self, addr):
        for name, kind, ver, data in self.known:
            if bytes(self.flash[addr:addr + len(data)]) == data:
                return kind, ver, name
        return None

    # -- reset / personality ---------------------------------------------------
    def reset(self):
        self.pdata = bytearray(b"\xff" * PAGE)
        self.cur_page = 0
        self.seen_host = False
        self.t = 0.0
        self.last_s = 0
        self.uptime = 0
        self.next_report = 0
        self.quiet_until = 0
        bootrst = (self.hfuse & 1) == 0
        vec = self.bl_base() if bootrst else 0
        if vec and self.flash[vec:vec + 4] == b"\xff" * 4:
            vec = 0                         # erased BLS: NOP-slide wraps into the app
        self._jump(vec, from_reset=True)

    def _jump(self, vec, from_reset=False):
        ident = self.identify(vec)
        if ident is None:
            self.mode, self.ver = "dead", None
            return
        kind, ver, _ = ident
        self.mode, self.ver = kind, ver
        if kind == "app":
            self._tx_devinfo(0)
        elif kind == "bl":
            self._tx_devinfo(1)
        elif kind == "updater":
            self.report_blinfo_due = True

    def bl_base(self):
        return 0x8000 - (0x1000 >> ((self.hfuse >> 1) & 3))

    # -- tx ---------------------------------------------------------------------
    def _send(self, ptype, body=b""):
        if self.drop.get(ptype, 0) > 0:
            self.drop[ptype] -= 1
            return
        pkt = bc.finalize(self.addr, ptype, body)
        if self.corrupt.get(ptype, 0) > 0:
            self.corrupt[ptype] -= 1
            pkt = pkt[:3] + bytes([pkt[3] ^ 0x55]) + pkt[4:]
        self.out += pkt

    def _tx_devinfo(self, mode):
        # ver_major ver_minor mode up_s up_m up_h(u16)
        self._send(0xD1, struct.pack("<BBBBBH", self.ver[0], self.ver[1], mode, int(self.t) % 60, 0, 0))

    def _error(self, code):
        self._send(0xBE, bytes([code]))

    # -- time -------------------------------------------------------------------
    def tick(self, dt):
        if self.mode == "dead":
            return
        self.t += dt
        s = int(self.t)
        if s == self.last_s:
            return
        self.last_s = s
        if self.mode == "bl":
            if not self.seen_host:
                self._tx_devinfo(1)
                if s >= 10:                  # BL_TIMEOUT_S: jump to whatever sits at 0
                    self._jump(0)
        elif self.mode == "updater":
            self.uptime = s
            if s >= self.next_report and s >= self.quiet_until:
                self._tx_devinfo(2)
                self._tx_blinfo()
                self.next_report = s + (1 if s < 10 else 5)

    # -- rx ---------------------------------------------------------------------
    def rx(self, data):
        for t, pkt in self.parser.feed(data):
            if pkt[1] != self.addr or self.mode == "dead":
                continue
            getattr(self, "_h_" + self.mode)(t, pkt)

    def _fill(self, pkt):
        page = pkt[4] | (pkt[5] << 8)
        off = pkt[6]
        o = off
        for b in pkt[7:15]:
            if o >= PAGE:
                return 1, page
            self.pdata[o] = b
            o += 1
        return (2 if o == PAGE else 0), page

    def _crc_reply(self):
        self._send(0xBC, struct.pack("<H", _crc16_any(self.pdata)))

    def _write_page(self, page, data):
        if page >= 256:
            return
        self.flash[page * PAGE:(page + 1) * PAGE] = data
        self.page_writes.append(page)
        if page == 255:
            self.tramp_writes += 1

    # personalities -------------------------------------------------------------
    def _h_app(self, t, pkt):
        if t == 0xC0 and pkt[4] == (self.addr ^ 0x59):
            self.reset()
        elif t == 0xFC and pkt[4] >= 1 and pkt[5] == 0xFF:
            # FWVER report request -> version + fake git hash (clean tree)
            d = bytes([0xFE, 1, 2]) + struct.pack("<I", 0xDEADBEEF)
            self._send(0xFC, bytes([len(d)]) + d)

    def _h_bl(self, t, pkt):
        # firmware/rs485boot/nl485_main.c, incl. its missing bounds checks
        if t == 0xB1:
            self.seen_host = True
        elif t == 0xB7:
            self._jump(0)
        elif t == 0xBF:
            self.seen_host = True
            rv, page = self._fill(pkt)
            if rv == 2:
                self.cur_page = page
                self._crc_reply()
        elif t == 0xBC:
            self._crc_reply()
        elif t == 0xB0:
            self._write_page(self.cur_page, self.pdata)
            self._error(0)
            self.pdata = bytearray(b"\xff" * PAGE)
        # ctrl_rst ignored: IS_BOOTLOADER build

    def _tramp_installed(self):
        m = self.flash[0x7FFC:0x8000]
        return m[2] if (m[0] == ord("T") and m[1] == ord("R") and (m[2] ^ 0xFF) == m[3]) else 0

    def _bls_used_end(self, base):
        for a in range(TRAMP_ADDR, base, -1):
            if self.flash[a - 1] != 0xFF:
                return a
        return 0

    def _tx_blinfo(self):
        base = self.bl_base()
        d = struct.pack("<BBBBBHHBBB", 0xF0, self.lfuse, self.hfuse, self.efuse, self.lock, base,
                        self._bls_used_end(base), self._tramp_installed(), 1, STAGE_PAGE)
        self._send(0xFC, bytes([len(d)]) + d)

    def _h_updater(self, t, pkt):
        self.quiet_until = int(self.t) + 15
        if t == 0xC0:
            if pkt[4] == (self.addr ^ 0x59):
                self.reset()
        elif t == 0xB7:
            self.reset()
        elif t == 0xBF:
            rv, page = self._fill(pkt)
            if rv == 2:
                self.cur_page = page
                self._crc_reply()
        elif t == 0xBC:
            self._crc_reply()
        elif t == 0xB0:
            if STAGE_PAGE <= self.cur_page < STAGE_PAGE + STAGE_PAGES:
                self._write_page(self.cur_page, self.pdata)
                self._error(0)
            else:
                self._error(bu.E_PROTECTED)
            self.pdata = bytearray(b"\xff" * PAGE)
        elif t == 0xB3:
            page = pkt[4] | (pkt[5] << 8)
            c = _crc16_any(self.flash[page * PAGE:(page + 1) * PAGE]) if page < 256 else 0
            self._send(0xB4, struct.pack("<HH", page, c))
        elif t == 0xB6:
            rc = self._copy(*struct.unpack("<HHB", pkt[4:9]))
            if rc is not None:
                self._error(rc)
        elif t == 0xFC and pkt[4] >= 1 and pkt[5] == 0xF1:
            self._tx_blinfo()

    def _copy(self, src, dst, cnt):
        if self._tramp_installed() == 0:
            return bu.E_NOTRAMP
        if (self.hfuse & 1) or (((self.lock >> 4) & 3) != 3):
            return bu.E_FUSE
        base = self.bl_base()
        if cnt == 0 or cnt > STAGE_PAGES:
            return bu.E_RANGE
        if src < STAGE_PAGE or src + cnt > STAGE_PAGE + STAGE_PAGES:
            return bu.E_RANGE
        if dst * PAGE != base or dst + cnt > 255:
            return bu.E_RANGE
        w0 = self.flash[src * PAGE] | (self.flash[src * PAGE + 1] << 8)
        w1 = self.flash[src * PAGE + 2] | (self.flash[src * PAGE + 3] << 8)
        if (w0 & 0xFE0E) != 0x940C:
            return bu.E_IMAGE
        tgt = (w1 << 1) & 0xFFFF
        if tgt < base or tgt >= ((base + cnt * PAGE) & 0xFFFF):
            return bu.E_IMAGE
        written = 0
        for i in range(cnt):
            data = bytes(self.flash[(src + i) * PAGE:(src + i + 1) * PAGE])
            if bytes(self.flash[(dst + i) * PAGE:(dst + i + 1) * PAGE]) != data:
                if self.power_loss_after_copy_pages is not None and written >= self.power_loss_after_copy_pages:
                    self.power_loss_after_copy_pages = None
                    self.reset()                 # power is gone mid-copy; comes back at the vector
                    return None                  # (nobody hears this)
                self._write_page(dst + i, data)
                written += 1
        for pg in range(dst + cnt, 255):         # wipe the old BL's tail
            if self.flash[pg * PAGE:(pg + 1) * PAGE] != b"\xff" * PAGE:
                self._write_page(pg, b"\xff" * PAGE)
        return 0
