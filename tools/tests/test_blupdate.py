# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Sören Heisrath <hctrl _47_ ms _d07_ 3dots _d07_ de>
"""blupdate.py campaign tests against the modelled node (tools/node_sim.py). No hardware."""
import os
import random
import struct
import sys

import pytest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
import blupdate as bu  # noqa: E402
import bootloaderctrl as bc  # noqa: E402
import node_sim as ns  # noqa: E402

PAGE = 128
ID = 0x7C


def jmp(target):
    k = target // 2
    return struct.pack("<HH", 0x940C | ((k >> 17) & 1) | (((k >> 16) & 1) << 0) , k & 0xFFFF)


def make_bl(base, size, seed):
    """synthetic BL: 26 JMP vectors into itself, filler without long 0xFF runs"""
    rnd = random.Random(seed)
    img = bytearray()
    for _ in range(26):
        img += jmp(base + 0x68)
    while len(img) < size:
        img.append(rnd.randrange(0, 0xFE))
    return bytes(img)


def make_blob(size, seed, first_target=0x34):
    rnd = random.Random(seed)
    img = bytearray(jmp(first_target))
    while len(img) < size:
        img.append(rnd.randrange(0, 0xFE))
    return bytes(img)


TRAMP = bytes([0x00] * 124) + bytes([ord("T"), ord("R"), 2, 0xFD])
assert len(TRAMP) == 128
APP = make_blob(6000, 1)
UPDATER = make_blob(3330, 2)


class FakeSerial:
    def __init__(self, node):
        self.node = node

    def write(self, data):
        self.node.rx(bytes(data))

    def flush(self):
        pass

    def read(self, n):
        d = bytes(self.node.out[:n])
        del self.node.out[:n]
        return d


class Rig:
    """node + clock + session. old BL sits at the base implied by `hfuse`."""

    def __init__(self, tmp_path, hfuse=0xD0, old_bl_size=2398, new_bls=None, lock=0xFF, start="bl"):
        self.node = ns.SimNode(ID, hfuse=hfuse, lock=lock)
        base = self.node.bl_base()
        self.old_bl = make_bl(base, old_bl_size, 10)
        self.node.burn(base, self.old_bl)
        self.node.burn(0, APP)
        self.node.register("old_bl", "bl", self.old_bl, ver=(0, 1))
        self.node.register("app", "app", APP, ver=(0, 1))
        self.node.register("updater", "updater", UPDATER, ver=(0, 1))
        self.bl_dir = tmp_path
        self.new = {}
        for b, size in (new_bls or {0x7000: 2400}).items():
            img = make_bl(b, size, 20 + b)
            self.new[b] = img
            (tmp_path / ("nakkaloader485_0x%04X.bin" % b)).write_bytes(img)
            self.node.register("new_bl_%x" % b, "bl", img, ver=(0, 2))
        self.clock = ns.Clock([self.node])
        self.node.reset()
        self.s = bu.Session(FakeSerial(self.node), ID, sleep=self.clock.sleep, now=self.clock.now, log=lambda m: None)

    def run(self, **kw):
        return bu.run_update(self.s, APP, UPDATER, TRAMP, str(self.bl_dir), **kw)

    def bls(self):
        return bytes(self.node.flash[self.node.bl_base():ns.TRAMP_ADDR])


# ---------------------------------------------------------------- parser / rules
def test_frame_parser_crc_and_dbg_len():
    p = bu.FrameParser()
    good = bc.finalize(ID, 0xFC, bytes([2, 0xF1, 0x00]))
    bad = good[:3] + bytes([good[3] ^ 1]) + good[4:]
    liar = bc.finalize(ID, 0xFC, bytes([200, 1, 2]))
    out = p.feed(b"\x00\x13" + bad + liar + good)
    assert [t for t, _ in out] == [0xFC] and out[0][1] == good
    assert p.bad_crc >= 1
    # split delivery
    q = bu.FrameParser()
    assert q.feed(good[:3]) == [] and len(q.feed(good[3:])) == 1


def test_bootsz_math():
    assert [bu.base_of_bootsz(i) for i in range(4)] == [0x7000, 0x7800, 0x7C00, 0x7E00]
    assert bu.bootsz_of(0xD0) == 0 and bu.bootsz_of(0xD2) == 1 and bu.bootsz_of(0xD4) == 2 and bu.bootsz_of(0xD6) == 3


@pytest.mark.parametrize("base", [0x7000, 0x7800, 0x7C00])
def test_check_bl_image_accepts_matching_and_refuses_wrong_base(base):
    img = make_bl(base, 600, 5)
    bu.check_bl_image(img, base)
    for other in (0x7000, 0x7800, 0x7C00, 0x6000):
        if other != base:
            with pytest.raises(bu.Refused):
                bu.check_bl_image(img, other)


def test_check_bl_image_trampoline_overlap():
    with pytest.raises(bu.Refused, match="trampoline"):
        bu.check_bl_image(make_bl(0x7800, 2000, 5), 0x7800)   # 0x7800+2000 > 0x7F80
    with pytest.raises(bu.Refused):
        bu.check_bl_image(b"", 0x7000)
    with pytest.raises(bu.Refused, match="not a JMP"):
        bu.check_bl_image(b"\xff" * 400, 0x7000)


def info(**kw):
    d = dict(id=ID, lfuse=0xFF, hfuse=0xD0, efuse=0xFD, lock=0xFF, bl_base=0x7000, used_end=0x7960,
             tramp_ver=2, updater_ver=1, stage_page=64)
    d.update(kw)
    return d


def test_decide_refusals(tmp_path):
    (tmp_path / "nakkaloader485_0x7000.bin").write_bytes(make_bl(0x7000, 2400, 1))
    d = str(tmp_path)
    base, img = bu.decide(info(), TRAMP, d)
    assert base == 0x7000 and len(img) == 2400
    cases = [
        (dict(hfuse=0xD1), "BOOTRST"),
        (dict(lock=0xEF), "BLB1"),
        (dict(hfuse=0xD2, bl_base=0x7800, used_end=0x7900), "no BL binary"),
        (dict(hfuse=0xD4, bl_base=0x7C00, used_end=0x7D00), "no BL binary"),
        (dict(hfuse=0xD6, bl_base=0x7E00, used_end=0x7F00), "no BL binary"),
        (dict(bl_base=0x7800), "implies"),
        (dict(used_end=0), "empty"),
        (dict(used_end=0x7FF0), "not inside"),
        (dict(tramp_ver=0), "trampoline"),
        (dict(updater_ver=9), "updater version"),
    ]
    for kw, needle in cases:
        with pytest.raises(bu.Refused, match=needle):
            bu.decide(info(**kw), TRAMP, d)


# ---------------------------------------------------------------- campaigns
def test_full_campaign_bootsz00(tmp_path):
    r = Rig(tmp_path)
    old_page255 = bytes(r.node.flash[255 * PAGE:])
    res = r.run(expect_ver=(0, 2))
    assert res["updated"] and not res["refused"] and res["new_ver"] == (0, 2)
    assert bytes(r.node.flash[0x7000:0x7000 + 2400]) == r.new[0x7000]
    assert bytes(r.node.flash[255 * PAGE:]) == TRAMP and old_page255 != TRAMP
    assert bytes(r.node.flash[0:len(APP)]) == APP        # app flashed through the NEW bl
    assert r.node.mode == "app"
    # the updater never wrote anywhere but staging, the trampoline page (via old BL) and the BLS
    allowed = lambda p: p < 48 or 64 <= p < 97 or 224 <= p <= 255   # app/updater, staging, BLS+trampoline
    assert all(allowed(p) for p in r.node.page_writes)


@pytest.mark.parametrize("hfuse,base,size_old,size_new", [
    (0xD0, 0x7000, 2398, 2400),     # the real world today
    (0xD2, 0x7800, 1500, 1700),     # BOOTSZ=01 (needs a BL <= 1920 B, synthetic here)
    (0xD4, 0x7C00, 700, 880),       # BOOTSZ=10 (<= 896 B: 1024 minus the trampoline page)
])
def test_full_campaign_every_valid_bootsz(tmp_path, hfuse, base, size_old, size_new):
    # host holds one binary per base; the device's own fuses pick the right one
    r = Rig(tmp_path, hfuse=hfuse, old_bl_size=size_old,
            new_bls={0x7000: 2400, 0x7800: 1700, 0x7C00: 880})
    res = r.run(expect_ver=(0, 2))
    assert res["base"] == base and res["updated"]
    assert bytes(r.node.flash[base:base + size_new]) == r.new[base]
    assert r.node.mode == "app"


def test_refusal_unsupported_bootsz_rolls_back(tmp_path):
    # chip is BOOTSZ=01, host only has the 0x7000 binary -> must refuse, BLS untouched, app restored
    r = Rig(tmp_path, hfuse=0xD2, old_bl_size=1500, new_bls={0x7000: 2400})
    bls_before = r.bls()
    res = r.run()
    assert res["refused"] and "no BL binary" in res["refused"] and not res["updated"]
    assert r.bls()[:1500] == bls_before[:1500]
    assert not any(224 <= p < 255 for p in r.node.page_writes)     # not one BLS page written
    assert bytes(r.node.flash[0:len(APP)]) == APP
    assert r.node.mode == "app"


def test_refusal_wrong_binary_for_base(tmp_path):
    # file named for 0x7800 but linked for 0x7000: the vector check must catch it
    r = Rig(tmp_path, hfuse=0xD2, old_bl_size=1500, new_bls={})
    (tmp_path / "nakkaloader485_0x7800.bin").write_bytes(make_bl(0x7000, 1700, 3))
    res = r.run()
    assert res["refused"] and "not linked for base" in res["refused"]
    assert not any(224 <= p < 255 for p in r.node.page_writes)


def test_refusal_bootrst_off_in_updater_state(tmp_path):
    # contrived: no BL reachable (BOOTRST off), updater already running (e.g. ISP-flashed)
    r = Rig(tmp_path, hfuse=0xD1)
    r.node.burn(0, UPDATER + b"\xff" * (len(APP) - len(UPDATER)))
    r.node.burn(ns.TRAMP_ADDR, TRAMP)
    r.node.reset()
    assert r.node.mode == "updater"
    res = r.run(rollback=False)
    assert res["refused"] and "BOOTRST" in res["refused"]
    assert not any(224 <= p < 255 for p in r.node.page_writes)


def test_refusal_lock_bits(tmp_path):
    r = Rig(tmp_path, lock=0xEF)       # BLB11=0: SPM in BLS blocked
    res = r.run()
    assert res["refused"] and "BLB1" in res["refused"]
    assert r.node.mode == "app" and bytes(r.node.flash[0:len(APP)]) == APP


def test_device_side_checks_independent_of_host(tmp_path):
    r = Rig(tmp_path)
    s = r.s
    s.enter_bl()
    s.push_image(255, TRAMP)
    s.push_image(0, UPDATER)
    s.boot()
    assert s.wait_mode(2, 20)
    img = r.new[0x7000]
    s.push_image(64, img)
    n = len(bu.pad_pages(img)) // PAGE
    assert s.copy(64, 225, n) == bu.E_RANGE              # not exactly at the BLS start
    assert s.copy(64, 224, 32) == bu.E_RANGE             # would run into page 255
    assert s.copy(63, 224, n) == bu.E_RANGE              # src outside staging
    assert s.copy(64, 224, 0) == bu.E_RANGE
    s.push_image(64, b"\xff" * PAGE)                     # junk first page
    assert s.copy(64, 224, 1) == bu.E_IMAGE
    assert not any(p >= 224 for p in r.node.page_writes if p != 255)
    # plain commit refuses anything outside staging: updater itself, BLS, trampoline
    for page in (0, 5, 63, 97, 224, 255):
        with pytest.raises(bu.CampaignError, match="protected"):
            s.push_page(page, b"\x11" * PAGE)


def test_retries_survive_dropped_and_corrupted_replies(tmp_path):
    r = Rig(tmp_path)
    r.node.drop = {0xBE: 1, 0xBC: 1, 0xB4: 1}
    r.node.corrupt = {0xBC: 1, 0xB4: 1, 0xBE: 1}
    res = r.run(expect_ver=(0, 2))
    assert res["updated"] and bytes(r.node.flash[0x7000:0x7000 + 2400]) == r.new[0x7000]


def test_abort_after_staging_leaves_old_bl_intact(tmp_path):
    r = Rig(tmp_path)
    old = r.bls()
    with pytest.raises(bu.CampaignError, match="injected"):
        r.run(fault="after-stage")
    assert r.bls() == old
    r.node.reset()                       # power cycle: updater at 0, BLS = old BL
    assert r.node.mode == "bl" and r.node.ver == (0, 1)


def test_rerun_after_interrupt_is_idempotent(tmp_path):
    r = Rig(tmp_path)
    with pytest.raises(bu.CampaignError):
        r.run(fault="after-stage")
    r.node.reset()                       # back in the old BL
    res = r.run(expect_ver=(0, 2))       # complete re-run from scratch
    assert res["updated"]
    # run copy again on the already-updated node: nothing to write
    r.s.enter_bl()
    r.s.push_image(255, TRAMP)
    r.s.push_image(0, UPDATER)
    r.s.boot()
    r.s.wait_mode(2, 20)
    r.node.page_writes.clear()
    info_ = r.s.query_blinfo()
    base, img = bu.decide(info_, TRAMP, str(r.bl_dir))
    r.s.push_image(64, img)
    assert r.s.copy(64, 224, len(bu.pad_pages(img)) // PAGE) == 0
    assert not any(p >= 224 for p in r.node.page_writes)


def test_power_loss_inside_copy_window_is_the_known_brick(tmp_path):
    # documents the one unrecoverable window: needs ISP. everything else above is recoverable.
    r = Rig(tmp_path)
    r.node.power_loss_after_copy_pages = 5
    with pytest.raises(bu.CampaignError):
        r.run()
    assert r.node.mode == "dead"


def test_silent_bl_that_saw_a_host(tmp_path):
    r = Rig(tmp_path)
    r.s.enter_bl()
    r.s.push_page(10, b"\x00" * PAGE)     # BL now 'seen_host': no more devinfo, ignores ctrl_rst
    # (page 10 is inside the app area: harmless, we overwrite the app again anyway)
    r.node.flash[0:len(APP)] = APP
    r.s.enter_bl(timeout=15)              # must still be reachable (crc_page probe)


def test_shorter_new_bl_wipes_old_tail(tmp_path):
    # new BL (2148 B) shorter than the old one (2398 B): the 2 leftover pages must be erased
    r = Rig(tmp_path, old_bl_size=2398, new_bls={0x7000: 2148})
    res = r.run(expect_ver=(0, 2))
    assert res["updated"]
    assert bytes(r.node.flash[0x7000:0x7000 + 2148]) == r.new[0x7000]
    assert set(r.node.flash[0x7000 + 2176:ns.TRAMP_ADDR]) == {0xFF}
    assert bytes(r.node.flash[ns.TRAMP_ADDR:]) == TRAMP
