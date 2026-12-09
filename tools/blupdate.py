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

"""blupdate.py - update the RS485 *bootloader* of a node, via the installed bootloader.

The BL can't rewrite itself while it runs, so the campaign goes through an
interim app (firmware/blupdater) that reports the chip's fuses first; the host
then picks the BL binary that matches the reported BOOTSZ, or refuses and puts
the normal application back.

    blupdate.py update  <id> <port> --app APP.bin --bl-dir DIR [--updater U] [--tramp T]
    blupdate.py probe   <id> <port> --app APP.bin ...        # inventory: reports fuses, then restores APP
    blupdate.py restore <id> <port> --app APP.bin            # plain app flash through whatever BL is installed

Flow of `update`:
  1. ctrl_rst -> installed BL (mode 1)
  2. push trampoline to page 255 and the updater to page 0.. via the installed BL
     (this is the only step that needs the OLD bl to accept arbitrary pages)
  3. boot -> updater (devinfo mode 2) reports fuses in a dbg(0xF0) packet
  4. REFUSAL CHECKS (any failure -> rollback: restore APP through the untouched BL)
  5. stage new BL image in app flash, verify every page by flash CRC
  6. `copy` staged image -> boot section (the device re-checks fuses/range/image itself)
  7. verify boot section by flash CRC, boot -> NEW BL (devinfo mode 1, expect version)
  8. flash APP through the new BL

All port names are arguments; resolve roles first (doc/serial-ports.md).
"""
import argparse
import os
import re
import struct
import sys
import time

try:
    import serial
except ImportError:  # pragma: no cover
    sys.stderr.write("blupdate: pyserial is required (pip install pyserial)\n")
    sys.exit(1)

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bootloaderctrl as bc  # noqa: E402  (primitives: finalize, crc16_page, builders)

PAGE = 128
BAUD = 57600
PREAMBLE = 0xAA

T_DEVINFO = 0xD1
T_ERROR = 0xBE
T_CRC_PAGE = 0xBC
T_CRC_FLASH_RQ = 0xB3
T_CRC_FLASH = 0xB4
T_COPY = 0xB6
T_DBG = 0xFC
T_DBG_STR = 0xF6

TAG_BLINFO = 0xF0
TAG_BLINFO_RQ = 0xF1

E_OK, E_PROTECTED, E_RANGE, E_FUSE, E_IMAGE, E_NOTRAMP = 0, 1, 2, 3, 4, 5
E_NAMES = {0: "ok", 1: "protected", 2: "range", 3: "fuse", 4: "image", 5: "no-trampoline", 0xEC: "crc"}

TRAMP_PAGE = 255
TRAMP_VER = 2
PAGE_TRIES = 6        # per-page transfer attempts; --page-tries raises it for lossy nodes
UPDATER_VER = 1
BLS_END = 0x7F80  # first byte of the trampoline page: no BL image may reach it

FIXED_LEN = {
    0x5A: 9, 0xA5: 21, 0xA6: 10, 0xB5: 13, 0xB2: 7, 0xBD: 6, 0xFE: 12, 0xFA: 12,
    0xC0: 5, 0xD1: 11, 0xB1: 4, 0xB7: 4, 0xBE: 5, 0xBF: 15, 0xBC: 6, 0xB0: 4,
    0xB3: 6, 0xB4: 8, 0xB6: 9,
}


class CampaignError(Exception):
    pass


class Refused(CampaignError):
    """a safety check said no. nothing dangerous was done; caller rolls back."""


# --------------------------------------------------------------------------
# framing (CRC-8 checked, unlike the legacy tool's parser)
# --------------------------------------------------------------------------
class FrameParser:
    def __init__(self):
        self.buf = bytearray()
        self.bad_crc = 0

    def feed(self, data):
        self.buf += data
        out = []
        while True:
            while self.buf and self.buf[0] != PREAMBLE:
                del self.buf[0]
            if len(self.buf) < 4:
                break
            ptype = self.buf[2]
            if ptype in (T_DBG, T_DBG_STR):
                if len(self.buf) < 5:
                    break
                n = self.buf[4]
                if n > 16:
                    del self.buf[0]
                    continue
                total = 5 + n
            else:
                total = FIXED_LEN.get(ptype)
                if total is None:
                    del self.buf[0]
                    continue
            if len(self.buf) < total:
                break
            pkt = bytes(self.buf[:total])
            if bc.crc8_packet(pkt) != pkt[3]:
                self.bad_crc += 1
                del self.buf[0]
                continue
            del self.buf[:total]
            out.append((ptype, pkt))
        return out


def parse_blinfo(pkt):
    """dbg(0xF0) report -> dict, or None if pkt is not one"""
    if pkt[2] != T_DBG or pkt[4] < 12 or pkt[5] != TAG_BLINFO:
        return None
    d = pkt[5:5 + pkt[4]]
    return {
        "id": pkt[1], "lfuse": d[1], "hfuse": d[2], "efuse": d[3], "lock": d[4],
        "bl_base": d[5] | (d[6] << 8), "used_end": d[7] | (d[8] << 8),
        "tramp_ver": d[9], "updater_ver": d[10], "stage_page": d[11],
    }


def bootsz_of(hfuse):
    return (hfuse >> 1) & 3  # HFUSE bits 2:1


def base_of_bootsz(bootsz):
    return 0x8000 - (0x1000 >> bootsz)


def pad_pages(data):
    n = -(-len(data) // PAGE)
    return data + b"\xff" * (n * PAGE - len(data))


# --------------------------------------------------------------------------
# BL image sanity (host side, independent of what the device re-checks)
# --------------------------------------------------------------------------
def check_bl_image(img, base):
    """Refuse images that are not linked for `base`. Returns None or raises Refused."""
    if len(img) == 0:
        raise Refused("empty BL image")
    if base + len(img) > TRAMP_PAGE * PAGE:
        raise Refused("BL image 0x%x..0x%x overlaps the trampoline page (0x%x)"
                      % (base, base + len(img), TRAMP_PAGE * PAGE))
    if len(img) < 4:
        raise Refused("BL image too short")
    # vector table: every 4-byte slot of the first 26 vectors (atmega328p) is a JMP
    # whose target must lie inside [base, base+len). A binary linked for another
    # base fails this immediately.
    nvec = min(26, len(img) // 4)
    for v in range(nvec):
        w0 = img[4 * v] | (img[4 * v + 1] << 8)
        k = img[4 * v + 2] | (img[4 * v + 3] << 8)
        if (w0 & 0xFE0E) != 0x940C:
            raise Refused("vector %d of the BL image is not a JMP (0x%04x)" % (v, w0))
        tgt = k * 2
        if not (base <= tgt < base + len(img)):
            raise Refused("vector %d jumps to 0x%x, outside 0x%x..0x%x: image was not linked for base 0x%x"
                          % (v, tgt, base, base + len(img), base))


def decide(info, tramp_bin, bl_dir, expect_tramp_crc_ok=True):
    """The host-side refusal rules. Returns (base, image bytes) or raises Refused."""
    hf, lock = info["hfuse"], info["lock"]
    if info["updater_ver"] != UPDATER_VER:
        raise Refused("unexpected updater version %d" % info["updater_ver"])
    if info["tramp_ver"] != TRAMP_VER:
        raise Refused("trampoline not installed / wrong version (%d)" % info["tramp_ver"])
    if hf & 1:
        raise Refused("BOOTRST is not programmed (hfuse 0x%02x): the chip would never enter the BL after the update" % hf)
    if ((lock >> 4) & 3) != 3:
        raise Refused("boot lock bits BLB1 forbid SPM in the BLS (lock 0x%02x)" % lock)
    base = base_of_bootsz(bootsz_of(hf))
    if info["bl_base"] != base:
        raise Refused("device reports bl_base 0x%04x but hfuse 0x%02x implies 0x%04x" % (info["bl_base"], hf, base))
    if info["used_end"] == 0:
        raise Refused("boot section 0x%04x.. looks empty, yet we got here through a BL: base/fuse mismatch" % base)
    if not (base < info["used_end"] <= BLS_END):
        raise Refused("used_end 0x%04x not inside the boot section" % info["used_end"])
    path = os.path.join(bl_dir, "nakkaloader485_0x%04X.bin" % base)
    alt = os.path.join(bl_dir, "nakkaloader485_0x%04x.bin" % base)
    for p in (path, alt):
        if os.path.exists(p):
            with open(p, "rb") as f:
                img = f.read()
            check_bl_image(img, base)
            return base, img
    raise Refused("no BL binary for BOOTSZ=%s (base 0x%04x) in %s: %s missing"
                  % (format(bootsz_of(hf), "02b"), base, bl_dir, os.path.basename(alt)))


# --------------------------------------------------------------------------
# bus session
# --------------------------------------------------------------------------
class Session:
    def __init__(self, ser, addr, sleep=time.sleep, now=time.monotonic, log=None):
        self.ser, self.addr = ser, addr
        self.sleep, self.now = sleep, now
        self.parser = FrameParser()
        self.log = log or (lambda m: print(m, file=sys.stderr, flush=True))
        self.last_devinfo = None
        self.last_blinfo = None

    # -- io ---------------------------------------------------------------
    def tx(self, pkt):
        self.ser.write(pkt)
        self.ser.flush()

    def pump(self, seconds):
        """read for up to `seconds`; returns frames from our target only"""
        end = self.now() + seconds
        frames = []
        while True:
            data = self.ser.read(4096)
            if data:
                for t, pkt in self.parser.feed(data):
                    if pkt[1] != self.addr:
                        continue
                    if t == T_DEVINFO:
                        self.last_devinfo = {"ver": (pkt[4], pkt[5]), "mode": pkt[6]}
                    bi = parse_blinfo(pkt) if t == T_DBG else None
                    if bi:
                        self.last_blinfo = bi
                    frames.append((t, pkt))
            if frames or self.now() >= end:
                return frames
            if not data:
                self.sleep(0.005)

    def wait_for(self, pred, timeout):
        end = self.now() + timeout
        while self.now() < end:
            for t, pkt in self.pump(min(0.25, max(0.0, end - self.now()))):
                if pred(t, pkt):
                    return pkt
        return None

    # -- mode handling ------------------------------------------------------
    def wait_mode(self, mode, timeout):
        pkt = self.wait_for(lambda t, p: t == T_DEVINFO and p[6] == mode, timeout)
        return None if pkt is None else {"ver": (pkt[4], pkt[5]), "mode": pkt[6]}

    def enter_bl(self, timeout=30):
        """ctrl_rst until the node announces itself in BL mode (devinfo mode=1).

        A BL that has already seen a host stops announcing itself and ignores ctrl_rst
        (IS_BOOTLOADER build), so after two silent attempts we probe it with a crc_page
        request: any BL answers that. (The updater would have reset on ctrl_rst.)"""
        end = self.now() + timeout
        tries = 0
        while self.now() < end:
            self.tx(bc.build_ctrl_rst(self.addr))
            self.sleep(bc.US_RESET_SETTLE)
            di = self.wait_mode(1, 2.5)
            if di:
                self.log("node 0x%02x in bootloader, version %d.%d" % (self.addr, *di["ver"]))
                return di
            tries += 1
            if tries >= 2:
                self.tx(bc.build_crc_page(self.addr, 0))
                if self.wait_for(lambda t, p: t == T_CRC_PAGE, 1.0):
                    self.log("node 0x%02x answers crc_page but is silent: a BL that already saw a host" % self.addr)
                    return {"ver": None, "mode": 1}
        raise CampaignError("node 0x%02x never entered the bootloader" % self.addr)

    def in_updater(self):
        """True if the node answers a BLINFO query, i.e. the updater is running."""
        for _ in range(2):
            self.tx(bc.finalize(self.addr, T_DBG, bytes([1, TAG_BLINFO_RQ])))
            if self.wait_for(lambda t, p: parse_blinfo(p) is not None if t == T_DBG else False, 1.5):
                return True
        return False

    # -- page push (same protocol for the BL and the updater) -------------------
    def push_page(self, page, data, tries=None):
        tries = PAGE_TRIES if tries is None else tries
        assert len(data) == PAGE
        exp = bc.crc16_page(data)
        for attempt in range(tries):
            for off in range(0, PAGE, 8):
                self.sleep(bc.US_FILL_PRE)
                self.tx(bc.build_fill_page(self.addr, page, off, data[off:off + 8]))
                self.sleep(bc.US_FILL_POST)
            pkt = self.wait_for(lambda t, p: t == T_CRC_PAGE, 1.5)
            if pkt is None:
                self.log("page %d: no crc reply (try %d)" % (page, attempt + 1))
                continue
            got = pkt[4] | (pkt[5] << 8)
            if got != exp:
                self.log("page %d: crc mismatch %04x != %04x (try %d)" % (page, got, exp, attempt + 1))
                continue
            self.sleep(0.1)
            self.tx(bc.build_commit_page(self.addr))
            err = self.wait_for(lambda t, p: t == T_ERROR, 3.0)
            if err is None:
                self.log("page %d: no commit ack (try %d)" % (page, attempt + 1))
                continue
            if err[4] == E_OK:
                return
            if err[4] == E_PROTECTED:
                raise CampaignError("node refused to write page %d (protected)" % page)
            self.log("page %d: commit error 0x%02x" % (page, err[4]))
        raise CampaignError("page %d failed after %d tries" % (page, tries))

    def push_image(self, first_page, image, label=""):
        image = pad_pages(image)
        n = len(image) // PAGE
        for i in range(n):
            self.push_page(first_page + i, image[i * PAGE:(i + 1) * PAGE])
        self.log("pushed %s: %d pages @ page %d" % (label or "image", n, first_page))
        return n

    def push_verified(self, first_page, image, label="", rounds=8):
        """push + flash-CRC every page; a page whose flash content is wrong (collision
        garbage, lost ack...) is retransmitted, per page, up to `rounds` times.
        Needs the updater (crc_flash)."""
        image = pad_pages(image)
        n = len(image) // PAGE
        resent = 0
        for i in range(n):
            pg = first_page + i
            data = image[i * PAGE:(i + 1) * PAGE]
            want = bc.crc16_page(data)
            for rnd in range(rounds):
                self.push_page(pg, data)
                got = self.crc_flash(pg)
                if got == want:
                    break
                resent += 1
                self.log("page %d: flash crc %04x != %04x after commit, resending (round %d)" % (pg, got, want, rnd + 1))
            else:
                raise CampaignError("%s: page %d still wrong in flash after %d rounds" % (label, pg, rounds))
        self.log("pushed+verified %s: %d pages @ page %d (%d resent)" % (label or "image", n, first_page, resent))

    def fill_only(self, page, data, tries=6):
        """send the 16 fill frames and return only once the device's crc of its RAM buffer matches
        (no commit). used by the B0 gadget path."""
        exp = bc.crc16_page(data)
        for attempt in range(tries):
            for off in range(0, PAGE, 8):
                self.sleep(bc.US_FILL_PRE)
                self.tx(bc.build_fill_page(self.addr, page, off, data[off:off + 8]))
                self.sleep(bc.US_FILL_POST)
            pkt = self.wait_for(lambda t, p: t == T_CRC_PAGE, 1.5)
            if pkt is not None and (pkt[4] | (pkt[5] << 8)) == exp:
                return
            self.log("page %d: fill_only crc %s (try %d)" % (page, "missing" if pkt is None else "mismatch", attempt + 1))
        raise CampaignError("page %d: could not get the page buffer right after %d tries" % (page, tries))

    def install_tramp_gadget(self, page, tramp):
        """node 0xB0 ONLY. its historical BL zeroes any boot-section page it erases, but fill+write into a
        BLANK boot-section page works. the gadget updater (-DB0_GADGET) enters the BL's own write routine
        at 0x7150 (fill + write, no erase) for us (dbg 0xFC). target page must be blank."""
        blank = bc.crc16_page(b"\xff" * PAGE)
        tramp = pad_pages(tramp)
        for i in range(len(tramp) // PAGE):
            pg = page + i
            cur = self.crc_flash(pg)
            if cur == bc.crc16_page(tramp[i * PAGE:(i + 1) * PAGE]):
                self.log("trampoline page %d already holds the right image" % pg)
                continue
            if cur != blank:
                raise CampaignError("trampoline page %d is not blank: the gadget path cannot erase" % pg)
            self.fill_only(pg, tramp[i * PAGE:(i + 1) * PAGE])
            self.tx(bc.finalize(self.addr, T_DBG, bytes([3, 0xFC, pg & 255, pg >> 8])))
            if self.wait_for(lambda t, p: t == T_ERROR, 4.0) is None:
                raise CampaignError("no ack for the gadget write of page %d" % pg)
        self.verify_pages(page, tramp, "trampoline (gadget)")

    def boot(self):
        self.tx(bc.build_boot(self.addr))

    # -- updater commands ---------------------------------------------------
    def crc_flash(self, page, tries=4):
        for _ in range(tries):
            self.tx(bc.finalize(self.addr, T_CRC_FLASH_RQ, struct.pack("<H", page)))
            pkt = self.wait_for(lambda t, p: t == T_CRC_FLASH and (p[4] | (p[5] << 8)) == page, 1.5)
            if pkt:
                return pkt[6] | (pkt[7] << 8)
        raise CampaignError("no crc_flash reply for page %d" % page)

    def verify_pages(self, first_page, image, label):
        image = pad_pages(image)
        for i in range(len(image) // PAGE):
            want = bc.crc16_page(image[i * PAGE:(i + 1) * PAGE])
            got = self.crc_flash(first_page + i)
            if got != want:
                raise CampaignError("%s: flash page %d crc %04x != expected %04x" % (label, first_page + i, got, want))
        self.log("verified %s: %d pages by flash crc" % (label, len(image) // PAGE))

    def query_blinfo(self, timeout=12):
        self.last_blinfo = None
        end = self.now() + timeout
        while self.now() < end:
            self.tx(bc.finalize(self.addr, T_DBG, bytes([1, TAG_BLINFO_RQ])))
            self.wait_for(lambda t, p: parse_blinfo(p) is not None if t == T_DBG else False, 2.0)
            if self.last_blinfo:
                return self.last_blinfo
        raise CampaignError("updater did not report its fuses")

    def copy(self, src, dst, count):
        self.tx(bc.finalize(self.addr, T_COPY, struct.pack("<HHB", src, dst, count)))
        t0 = self.now()
        err = self.wait_for(lambda t, p: t == T_ERROR, 15.0)
        self.log("copy window (bus-silent flash rewrite, power loss here = ISP): ~%.2f s" % (self.now() - t0))
        if err is None:
            raise CampaignError("no reply to copy (device busy or dead: do NOT power-cycle for 20 s, then re-run)")
        return err[4]


# --------------------------------------------------------------------------
# campaign
# --------------------------------------------------------------------------
def locate_tramp(s, tramp):
    """diagnostic when page 255 doesn't hold the trampoline: where did the old BL put it?"""
    want = bc.crc16_page(pad_pages(tramp)[:PAGE])
    blank = bc.crc16_page(b"\xff" * PAGE)
    hits, nonblank_hi = [], []
    for pg in range(64, 256):                      # 0..63: our own updater
        try:
            c = s.crc_flash(pg, tries=2)
        except CampaignError:
            continue
        if c == want:
            hits.append(pg)
        elif c is not None and c != blank and pg >= 97:
            nonblank_hi.append(pg)
    msg = "trampoline image found in flash page(s) %s; other non-blank pages >=97: %s" % (hits or "NONE", nonblank_hi or "none")
    s.log(msg)
    return msg


def restore_app(s, app):
    s.enter_bl()
    s.push_image(0, app, "application")
    s.boot()
    s.log("application restored, node booting it")


def run_update(s, app, updater, tramp, bl_dir, expect_ver=None, dry_run=False, rollback=True,
               fault=None, tramp_install="bl"):
    """returns a result dict. raises CampaignError for failures that need a human."""
    res = {"info": None, "base": None, "refused": None, "updated": False}
    if s.in_updater():
        s.log("node is already running the updater: skipping the install steps")
    else:
        s.enter_bl()
        if tramp_install == "bl":
            s.push_image(TRAMP_PAGE, tramp, "trampoline")      # old BL writes the trampoline page itself
        s.push_image(0, updater, "updater")
        s.boot()
        if s.wait_mode(2, 20) is None:
            raise CampaignError("updater never announced itself (devinfo mode 2)")
        if tramp_install == "gadget":
            s.install_tramp_gadget(TRAMP_PAGE, tramp)
    info = s.query_blinfo()
    res["info"] = info
    s.log("fuse report: lfuse=%02x hfuse=%02x efuse=%02x lock=%02x BOOTSZ=%s base=0x%04x used_end=0x%04x tramp=v%d"
          % (info["lfuse"], info["hfuse"], info["efuse"], info["lock"], format(bootsz_of(info["hfuse"]), "02b"),
             info["bl_base"], info["used_end"], info["tramp_ver"]))
    try:
        # the trampoline is the single thing every later step relies on: prove it landed intact
        try:
            s.verify_pages(TRAMP_PAGE, tramp, "trampoline")
        except CampaignError as e:
            raise Refused("%s -- %s" % (e, locate_tramp(s, tramp)))
        base, img = decide(info, tramp, bl_dir)
        res["base"] = base
        if dry_run:
            raise Refused("dry run requested")
        stage = info["stage_page"]
        npages = len(pad_pages(img)) // PAGE
        s.push_verified(stage, img, "new BL (staging)")
        s.verify_pages(stage, img, "staged BL")
        if fault == "after-stage":
            raise CampaignError("injected fault after staging")
        # the copy skips pages that already match, so re-issuing it repairs any page that came out wrong.
        # a half-written boot section is the one thing we can't roll back: keep trying until it verifies.
        for attempt in range(4):
            rc = s.copy(stage, base // PAGE, npages)
            if rc != E_OK:
                raise Refused("device refused the copy: %s (0x%02x)" % (E_NAMES.get(rc, "?"), rc))
            try:
                s.verify_pages(base // PAGE, img, "boot section")
                break
            except CampaignError as e:
                s.log("boot section verify failed (%s), re-issuing the copy (attempt %d)" % (e, attempt + 1))
        else:
            raise CampaignError("boot section still wrong after 4 copy attempts: node needs ISP. DO NOT reset it.")
        blank = b"\xff" * PAGE
        for pg in range(base // PAGE + npages, TRAMP_PAGE):      # old BL's tail must be wiped
            if s.crc_flash(pg) != bc.crc16_page(blank):
                raise CampaignError("boot section page %d is not blank after the copy" % pg)
        s.log("verified boot section tail blank up to the trampoline page")
        res["updated"] = True
    except Refused as e:
        res["refused"] = str(e)
        s.log("REFUSED: %s" % e)
        if rollback:
            s.log("rolling back: restoring the application through the untouched bootloader")
            restore_app(s, app)
        return res
    s.boot()
    di = s.wait_mode(1, 30)
    if di is None:
        raise CampaignError("new BL did not announce itself after the copy. The boot section verified OK; "
                            "power-cycle the node and watch the bus.")
    res["new_ver"] = di["ver"]
    if expect_ver and di["ver"] != expect_ver:
        raise CampaignError("new BL reports version %d.%d, expected %d.%d" % (di["ver"] + expect_ver))
    s.log("NEW bootloader is running: version %d.%d" % di["ver"])
    s.push_image(0, app, "application")
    s.boot()
    s.log("application flashed through the new bootloader")
    return res


def parse_id(a):
    return int(a, 16) if a.lower().startswith("0x") else int(a, 16)


def main(argv=None):
    global TRAMP_PAGE, PAGE_TRIES
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("cmd", choices=["update", "probe", "restore"])
    ap.add_argument("id")
    ap.add_argument("port")
    ap.add_argument("--app", required=True, help="application .bin to (re)flash: rollback target and final app")
    here = os.path.dirname(os.path.abspath(__file__))
    root = os.path.dirname(here)
    ap.add_argument("--updater", default=os.path.join(root, "firmware/blupdater/blupdater.bin"))
    ap.add_argument("--tramp", default=os.path.join(root, "firmware/blupdater/tramp.bin"))
    ap.add_argument("--bl-dir", default=os.path.join(root, "firmware/rs485boot"),
                    help="dir with nakkaloader485_0xNNNN.bin, one per supported BOOTSZ base")
    ap.add_argument("--expect-ver", help="expected new BL version, e.g. 0.2")
    ap.add_argument("--no-rollback", action="store_true")
    ap.add_argument("--page-tries", type=int, default=PAGE_TRIES,
                    help="transfer attempts per page before giving up (raise for a lossy node, default %d)" % PAGE_TRIES)
    ap.add_argument("--tramp-page", type=int, default=TRAMP_PAGE,
                    help="flash page holding the trampoline (default 255; per-node workaround otherwise)")
    ap.add_argument("--tramp-install", choices=["bl", "gadget"], default="bl",
                    help="'gadget' = node 0xB0 only: write the trampoline through the old BL's own fill+write "
                         "routine (needs the -DB0_GADGET updater and a blank target page)")
    args = ap.parse_args(argv)
    TRAMP_PAGE = args.tramp_page
    PAGE_TRIES = args.page_tries

    addr = parse_id(args.id)
    ser = serial.Serial(args.port, BAUD, timeout=0.05)
    s = Session(ser, addr)
    rd = lambda p: open(p, "rb").read()
    try:
        if args.cmd == "restore":
            restore_app(s, rd(args.app))
            return 0
        ev = tuple(int(x) for x in args.expect_ver.split(".")) if args.expect_ver else None
        res = run_update(s, rd(args.app), rd(args.updater), rd(args.tramp), args.bl_dir,
                         expect_ver=ev, dry_run=(args.cmd == "probe"), rollback=not args.no_rollback,
                         tramp_install=args.tramp_install)
    except CampaignError as e:
        print("FAILED: %s" % e, file=sys.stderr)
        return 2
    finally:
        ser.close()
    if res["refused"] and args.cmd != "probe":
        print("not updated: %s" % res["refused"])
        return 3
    print("result: %s" % {k: v for k, v in res.items() if k != "info"})
    return 0


if __name__ == "__main__":
    sys.exit(main())
