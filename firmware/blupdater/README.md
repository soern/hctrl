# blupdater — update the RS485 bootloader over RS485

The BL can't rewrite itself while it executes (SPM only works from the boot section,
and the BL is what's being replaced). So the update goes through an interim app:

| piece | where | job |
|---|---|---|
| `blupdater` (main.c) | 0x0000, normal app section, < 8 KB | same page protocol as nakkaloader485, writes a **staging area** (pages 64..96) in app flash; `copy` moves the verified image into the boot section; reports fuses |
| SPM trampoline (trampoline.S) | **0x7F80**, last flash page (in the BLS for every BOOTSZ) | the only code that executes SPM / fuse reads on behalf of the updater |

Bench-proven (2026-12-08): plain SPM from the application section is **ignored** on
this chip (`tmp/bench/spmtest`, EEPROM proof-of-execution marker set, page unchanged),
so the trampoline is not optional.

## Use

```
make -C firmware/rs485boot            # builds nakkaloader485_0x7000.bin (new BL; check target
                                      #   fails the build if it reaches 0x7F80)
make -C firmware/blupdater            # blupdater.bin + tramp.bin (size/placement asserted)
python3 tools/blupdate.py probe  0x7c <bus-port> --app switchctrl.bin   # inventory/dry run: reports fuses, restores app
python3 tools/blupdate.py update 0x7c <bus-port> --app switchctrl.bin --expect-ver 0.2
python3 tools/blupdate.py restore 0x7c <bus-port> --app switchctrl.bin  # plain app flash
```

Bus port by role, never by `/dev/ttyUSBn` (`doc/serial-ports.md`). `--app` is required: it
is both the rollback target and what gets flashed through the new BL at the end.
`--bl-dir` holds one `nakkaloader485_0xNNNN.bin` per supported boot-section base; the
host picks by the **reported** hfuse, never by an argument.

## What `update` does

1. `ctrl_rst` → installed BL. Pushes the trampoline to page 255 and the updater to
   pages 0.. *through the old BL* (it has no bounds check, so it can write its own
   section) → `boot` → updater announces `devinfo mode=2`.
2. Fuse report (`dbg` 0xFC, tag 0xF0, also on query tag 0xF1; `rs485_logger.py` decodes it):
   lfuse/hfuse/efuse/lock, `bl_base` derived from BOOTSZ, `bls_used_end`, trampoline and
   updater versions. **BOOTSZ = HFUSE bits 2:1.**
3. Refusal rules (`blupdate.decide`), any failure → nothing in the BLS is touched and the
   application is flashed back through the untouched BL:
   BOOTRST not programmed · BLB1 lock bits forbid SPM · reported base ≠ fuse-derived base ·
   boot section looks empty · no BL binary for that BOOTSZ · image not linked for that base
   (vector JMP targets checked) · image reaches the trampoline page · wrong trampoline/updater version.
4. Stage the new BL (pages 64..), verify **each page by flash CRC** (`crc_flash`).
5. `copy`: the device re-checks fuses, BLS start == `dst`, page 255 excluded, staged image
   starts with a JMP into its own range; skips pages that already match (idempotent resume);
   writes the BLS; **wipes the old BL's tail** up to the trampoline page.
6. Verify BLS + blank tail by flash CRC → `boot` → new BL announces `devinfo mode=1` with the
   expected version → application flashed through the new BL.

## Rules that keep it safe

- A BL image must end **below 0x7F80** (rs485boot Makefile `check` target enforces it).
  Page 255 is reserved for the trampoline forever.
- The trampoline ABI is fixed: `0x7F80 tramp_spm(Z=r25:r24, data=r23:r22, spmcsr=r20)`,
  `0x7FC0 tramp_lpm(Z)`, magic `'T' 'R' ver ~ver` at 0x7FFC (**ver 2**). It issues RWWSRE itself
  after every erase/write **and then waits ~48 us before `ret`** (see "Field findings": v1 returned
  into RWW too early). Interrupts stay off for the whole call.
- Plain `commit_page` in the updater only accepts the staging pages; never the updater
  itself, the BLS or the trampoline.

## Risk

The only unrecoverable window is power loss during `copy`: **~0.16 s** measured for a full
17-page rewrite plus tail wipe on the bench (≈0.05 s when one page differs). Recovery then
needs ISP (USBasp): chip erase is *not* needed, `-D` write of the BL hex is. Everything
else is recoverable by simply re-running `update` (bench-tested: aborts after install, after
staging, and after the copy, each followed by a plain re-run).

Do not start a campaign on a node that can't be reached with an ISP programmer if a
power cut during a ~0.2 s window is unacceptable. During `update` the node is without its
application (updater instead) for about a minute.

## Bench results (switchctrl 0x7c, hfuse 0xD0, BL at 0x7000)

Field-like start each time: chip erase + app + old BL (HEAD, 0.1), no trampoline, EEPROM id
verified to survive. Verified afterwards over ISP (BLS == new image, blank tail, trampoline,
app, EEPROM). 4 clean runs with a different-everywhere payload (LTO build, 0.3, 17 pages),
1 with the plain build (0.2), 3 interrupted+resumed (after install / staging / copy).
The updater's fuse report followed the real fuse for 0xD0/D3/D5/D7/D1 and matched avrdude.

**Only BOOTSZ=00 (0x7000) can hold today's 2398 B BL** (BOOTSZ=01 leaves 1920 B below the
trampoline page; LTO alone gets to ~2050 B). Other BOOTSZ values are covered by refusal
tests on the bench and by full simulated campaigns for BOOTSZ=00/01/10
(`tools/tests/test_blupdate.py`, `tools/node_sim.py`).

## Field findings (2026-12-09 night run on hc2, nodes 0x2A and 0xB0)

**0x2A: staging writes came out as garbage (trampoline v1).** Root cause: the trampoline returned
into the RWW section right after its RWWSRE. The first instructions the caller fetches from RWW
after the erase call (`ldi r16,0` / `ldi r17,1` in `spm_page`) were mis-fetched on that chip:
`ldi r17,1` ran as `ldi r17,0`, so the fill loop read data space 0x00.. (the register file and I/O)
instead of `pdata`. The flash content was then "register file at commit time", which is why the
garbage had live counters in it. Evidence: raw flash read-back; a RAM dump showing `pdata` intact at
commit; hardware r16/r17 captured inside `spm_page` (`0x0020` instead of `0x0120`); every updater
page and the trampoline matched the image by flash CRC; and the same binary passed on the bench
chip. Builds that happened to put other instructions first (e.g. a debug capture) hid it.
Fix: trampoline v2 waits after the RWWSRE. The failing 3494 B build then passed 3/3 on 0x2A
(and fails 3/3 with v1), and the final build ran the full update on 0x2A with 0 resends.

**0xB0: its historical BL (version "0.2", source lost) zeroes every boot-section page it
commits.** The dump (`tmp/b0/b0_bls_0x7000.bin`) shows it at 0x7000..0x7A73 with a write routine
at 0x7108 guarded by RAM flags (`[0x0122] == 0x93`), no page-range check. On 0xB0 that routine
programs all zeros to any NRWW page (>= 224) while RWW pages are fine. Ruled out: lock bits (0xFF),
fuses (D0/FD/FF, same as the bench), chip type (1E950F), Vcc (4.96 V), bus traffic, a page-255
special case, the commit path (calling the routine from the updater in a quiet context gives the
same zeros). What isolated it: the **same BL image on the bench chip writes boot-section pages
fine**, the **HEAD BL on 0xB0 writes them fine**, a **trampoline on 0xB0 writes them fine**, and
the old routine's **fill+write works on 0xB0 without its erase**. So it is the old routine's
erase-then-fill sequence on that one chip; the exact mechanism was not pinned down.

**Workaround used on 0xB0 (one-off):** build the updater with `-DB0_GADGET`; it can enter the old
BL's own fill+write code (0x7150, no erase) on a **blank** boot-section page. Put the trampoline
in a blank boot-section page (254) that way, with `TRAMP_PAGE=254`, then run the normal staged
update (`blupdate.py update ... --tramp-page 254 --tramp-install gadget`). BL images then must end
below 0x7F00. After the update 0xB0 runs the HEAD BL, which writes the boot section correctly, so
future updates of 0xB0 use the normal path: `--tramp-page 254 --tramp-install bl` (or reflash page 255).

Build recipe for the 0xB0 variant:
```
make TRAMP_PAGE=254 EXTRA_LDFLAGS="-Wl,--section-start=.bss=0x800180" \
     DEFS="-DF_CPU=16000000 -DHWREV=0 -DFW_VER_MINOR=1 -DFW_VER_MAJOR=0 -DSTAGE_PAGE=64 -DSTAGE_PAGES=33 -DTRAMP_PAGE=254 -DB0_GADGET"
```
(the .bss shift keeps RAM 0x100..0x17F free for the old BL's own variables).

**Updater diagnostics (read-only, dbg tags):** `0xF2` raw flash read, `0xF4` chip info (signature,
OSCCAL, WDT, reset cause, Vcc), `0xF6` EEPROM read, `0xF8` RAM/register read. Without a trampoline
the updater now still reports fuses (`boot_lock_fuse_bits_get` works from the app section) with
`tramp_ver=0`, and the host scans flash for where the trampoline went (`locate_tramp`).

**Other changes from that night:** `push_verified` re-sends a staged page whose flash CRC is wrong;
the copy is retried up to 4x (it skips matching pages) until the boot section verifies.
