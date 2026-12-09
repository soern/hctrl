# nakkaloader485 — RS485 bootloader for ATmega328p

Half-duplex bootloader living in the boot flash section. The device talks the
homectrl protocol (preamble `0xAA`, CRC-8 CCITT, device id from EEPROM addr 0)
at 57600 8N1 on the shared RS485 bus — no USB/ISP adapter needed for field
updates.

## How it works

- Linked at the boot-section start (`BOOT_SECTION_START` in the Makefile).
  The reset vector lands there **only if the BOOTRST fuse is programmed**.
- On any reset (power-on, watchdog, `ctrl_rst` packet) the bootloader runs:
  - sends a `devinfo` packet with `mode=1` (bootloader) immediately, then once
    per second while no host has been seen,
  - after `BL_TIMEOUT_S` seconds (default 10, Makefile) without a host, it
    clears IVSEL and jumps to the application at `0x0000`.
- While a host is talking (`ha_bl485_init` or any `ha_bl485_fill_page`), the
  timeout is held off and the devinfo spam stops.
- The app must fit *below* the boot section (e.g. with a 4 Kboot section on a
  32 K chip: app ≤ 0x7000).

## Building

```
make                              # default: BOOT_SECTION_START=0x7000
make BOOT_SECTION_START=0x7800    # other BOOTSZ values (BL does not fit below 0x7000 size 4K)
```

`BOOT_SECTION_START` **must equal the BOOTSZ-defined reset vector** (see
below) or the bootloader never runs on reset. Outputs: `nakkaloader485.hex`
(write this), plus .elf/.bin/.srec.

### BOOTSZ / BOOTRST fuses (HFUSE)

| HFUSE bits 2:1 (BOOTSZ1:0) | boot size   | reset vector (word) | reset vector (byte) |
|----------------------------|-------------|---------------------|---------------------|
| 00                         | 2048 words  | 0x3800              | **0x7000**          |
| 01                         | 1024 words  | 0x3C00              | **0x7800**          |
| 10                         |  512 words  | 0x3E00              | **0x7C00**          |
| 11                         |  256 words  | 0x3F00              | **0x7E00**          |

The bootloader is 2398 bytes, so only BOOTSZ=00 (0x7000) can hold it.
(Earlier revisions of this table were shifted by one row and listed 0x6000;
bench-verified wrong, see below.)

(Datasheet gives word addresses — the Makefile linker address is bytes. That
is the "THE ADDRESS IN THE FUCKING DATASHEET IS A WORD ADDRESS!!!" comment.)

Other HFUSE bits: bit 0 = BOOTRST (0 = programmed = reset vector in boot
section), bit 3 = EESAVE (0 = EEPROM survives chip erase), bit 4 = WDTON,
bit 5 = SPIEN (**keep 0** or you lose ISP and brick the recovery path), bit 6 =
DWEN, bit 7 = RSTDISBL. Handy full bytes (with EESAVE programmed, like the bench
chip): `0xD0` = BOOTSZ 00 + BOOTRST on (vector 0x7000, the only one that holds this
BL), `0xD2` = BOOTSZ 01 (0x7800), `0xD4` = BOOTSZ 10 (0x7C00), `0xD6` = BOOTSZ 11
(0x7E00); `0xD1`/`0xD3`/`0xD5`/`0xD7` = same sizes with BOOTRST off (reset at
0x0000, no bootloader).

Check/set (USBasp):

```
avrdude -c usbasp -p atmega328p -U hfuse:r:-:h
avrdude -c usbasp -p atmega328p -U hfuse:w:0xd0:m    # example: BOOTSZ=00 + BOOTRST
```

Bench note (2026-12-08, re-verified): bench AVR has hfuse `0xD0`. A BL linked at
0x6000 does **not** run on reset (watchdog/DTR reset goes straight to the app: the
reset vector is 0x7000, empty flash executes as NOPs and wraps into the app). The BL
linked at 0x7000 boots (devinfo `mode=1`) and flashes the app fine. The earlier
"0xD4 + BL@0x7000 never produced devinfo" is explained too: 0xD4 is BOOTSZ=10, whose
vector is 0x7C00. Truth table: `tmp/bench/bootsz-truth-table.md`. On any chip, still
verify empirically: write the BL, set the fuse, reset, watch for devinfo `mode=1`.

## Flashing the bootloader (ISP)

```
avrdude -c usbasp -p atmega328p -D -U flash:w:nakkaloader485.hex:i -U flash:v:nakkaloader485.hex:i
```

**`-D` disables avrdude's auto chip-erase.** Without it, `flash:w` erases the
*whole* flash first — the application (and anything else) is gone. Only omit
`-D` when you deliberately want a chip erase. A chip erase can also wipe the
EEPROM (which holds the device id at addr 0) depending on the EESAVE fuse —
back it up first with `avrdude ... -U eeprom:r:id.hex:i`. (The bench chip kept
its id at hfuse 0xD0 across a chip erase, but don't count on it.)

Note: this USBasp does *not* reset the target on flash/verify ops (fuse writes
did). If the chip is left in a bad execution state, a fuse write or a physical
power cycle is the only way to get it running again. Also: flash *reads* over
this USBasp are unreliable (truncated/garbled sizes) — verify writes with
`flash:v`, and trust the bootloader's own per-page CRC16 over bus reads.

## Device id (EEPROM)

The bootloader's RS485 address is EEPROM byte 0 (`HOMECTRL_EEP_ADDR`), read at
init. Bench AVR = `0x7c`, written out-of-band:

```
avrdude -c usbasp -p atmega328p -U eeprom:w:id.hex:i    # intel-hex with 0x7c at addr 0
```

Host tool and device must use the same id.

## Bench serial adapters

Bench has RS485 bus adapters (`<bus-port>`) — the count and chips change, re-derive
them per session — plus the nano port (the CH340 on the switchctrl board, 0x7c,
not on the bus). Any bus adapter can TX and RX; flash through one of those.
**Never open the nano port during a flash:** opening it asserts DTR and resets
the AVR, and never send through it — the firmware owns that UART.
Identify ports by role, not by `/dev/ttyUSBn` (names move on re-plug): see
[doc/serial-ports.md](../../doc/serial-ports.md).

## Updating the bootloader itself

See [firmware/blupdater/README.md](../blupdater/README.md) (interim updater app + SPM trampoline; `tools/blupdate.py`). A BL image must end below 0x7F80.

## Programming the app over RS485

Host tool: `tools/bootloaderctrl.py` — Python port of the old C tool
(`host/bootloaderctrl`), nothing to compile. Needs `pyserial`
(`pip install pyserial`). Verified wire-identical to the C original
(`tools/tests/test_bootloaderctrl.py`: CRC cross-checks, mock-responder
suite, and C↔Python PTY + real-bench equivalence runs).

Usage:

```
python3 tools/bootloaderctrl.py <target-id> <app-binary> <bus-port>
# e.g.
python3 tools/bootloaderctrl.py 0x7c firmware/switchctrl/switchctrl.bin <bus-port>
```

The C original still builds manually (its Makefile is a stale mdrop copy),
if you ever need it:

```
cd host/bootloaderctrl
gcc -Wall -O2 -I../common -I../../common -o bootloaderctrl \
    main.c ../common/host_crc8.c ../../common/homectrl_common.c -lm
```

(C gotcha: its `strncpy(portname, …, strlen(…))` does not NUL-terminate
unless the port argument is exactly 12 chars like `/dev/ttyUSB2` — anything
else opens garbage. The Python tool takes any length.)

- The file must be the **raw .bin**, *not* the .hex; it gets padded up to
  128-byte pages with 0xFF.
- Flow: tool sends `ctrl_rst` (magic = id^0x59) → device watchdog-resets into
  the bootloader → tool sees devinfo `mode=1` → pushes the file page by page
  (128 B pages, 16×15-byte `fill_page` packets each) → per page: target answers
  `crc_page` (CRC-16/ARC over the page buffer), tool compares, then
  `commit_page` writes it, target answers `error 0x00` → after the last page
  the tool sends `ha_bl485_boot` and the device jumps into the new app.
- Per-page CRC16 means a corrupted transfer is detected and retried — this is
  also the reliable way to confirm what landed in flash.

## Protocol reference (bootloader packet types)

| type | name            | direction      | payload                          |
|------|-----------------|----------------|----------------------------------|
| 0xd1 | devinfo         | target → host  | ver, mode=1, uptime              |
| 0xb1 | bl485_init      | host → target  | (hdr only; holds off timeout)    |
| 0xbf | bl485_fill_page | host → target  | page(2), offset(1), data[8]      |
| 0xbc | bl485_crc_page  | both           | crc16 of the filled page buffer  |
| 0xb0 | bl485_commit_page | host → target | (hdr only; writes the page)     |
| 0xbe | bl485_error     | target → host  | errornum (0x00 = ok)             |
| 0xb7 | bl485_boot      | host → target  | (hdr only; jump to app)          |

Framing as everywhere else: `AA id type crc ...`, CRC-8 CCITT (poly 0x07,
init 0) over the whole packet with the crc byte treated as 0x00.

## Troubleshooting

- **No devinfo after reset?** HFUSE wrong (BOOTRST off, or BOOTSZ doesn't
  match `BOOT_SECTION_START`). Check the fuse table above; remember fuse
  readback on this bench was once observed inconsistent with actual behavior.
- **Device silent after reflashing?** It may be hung in bad flash — fuse write
  or power cycle (USBasp here doesn't reset the chip on flash ops).
- **Host tool never sees the target?** Wrong serial port. Use a bus adapter, not
  the nano port; see [doc/serial-ports.md](../../doc/serial-ports.md). Opening the
  nano port resets the AVR (DTR), so expect a boot burst before things settle.
- **App no longer boots after "flashing the bootloader"?** avrdude chip-erased
  (missing `-D`). Reflash the app — over RS485 with bootloaderctrl, or via ISP.
- **10 s delay before the app runs after every reset** is by design
  (`BL_TIMEOUT_S`); lower it in the Makefile if you want faster boots.