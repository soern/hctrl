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
  32 K chip: app ≤ 0x6000).

## Building

```
make                              # default: BOOT_SECTION_START=0x7000
make BOOT_SECTION_START=0x6000    # if the fuses say the boot section is at 0x6000
```

`BOOT_SECTION_START` **must equal the BOOTSZ-defined reset vector** (see
below) or the bootloader never runs on reset. Outputs: `nakkaloader485.hex`
(write this), plus .elf/.bin/.srec.

### BOOTSZ / BOOTRST fuses (HFUSE, active low)

| HFUSE bits 2:0 | BOOTSZ (read) | boot size   | reset vector (word) | reset vector (byte) |
|----------------|---------------|-------------|---------------------|---------------------|
| 000            | 00            | 4096 words  | 0x3000              | **0x6000**          |
| 010            | 01            | 2048 words  | 0x3800              | **0x7000**          |
| 100            | 10            | 1024 words  | 0x3C00              | **0x7800**          |
| 110            | 11            |  512 words  | 0x3E00              | **0x7C00**          |

(Datasheet gives word addresses — the Makefile linker address is bytes. That
is the "THE ADDRESS IN THE FUCKING DATASHEET IS A WORD ADDRESS!!!" comment.)

Bit 0 of HFUSE = BOOTRST (0 = programmed = reset vector in boot section).
**Keep bit 5 (SPIEN) = 0** or you lose ISP and brick the recovery path.
Bit 3 = EESAVE: on the bench chip, hfuse `0xD0` (bit3=1) still preserved the
EEPROM across a chip erase — verify on your hardware before trusting it.

Check/set (USBasp):

```
avrdude -c usbasp -p atmega328p -U hfuse:r:-:h
avrdude -c usbasp -p atmega328p -U hfuse:w:0xd0:m    # example: BOOTSZ=00 + BOOTRST
```

Bench note: on the bench AVR, `0xD0` + bootloader@0x6000 was verified working;
`0xD2` + bootloader@0x7000 did *not* trigger on reset (chip may be a clone or
the fuse readback lies — trust observed behavior, verify each candidate by
resetting and watching for devinfo `mode=1` on the bus).

## Flashing the bootloader (ISP)

```
avrdude -c usbasp -p atmega328p -D -U flash:w:nakkaloader485.hex:i -U flash:v:nakkaloader485.hex:i
```

**`-D` disables avrdude's auto chip-erase.** Without it, `flash:w` erases the
*whole* flash first — the application (and anything else) is gone. Only omit
`-D` when you deliberately want a chip erase.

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

## Programming the app over RS485

Host tool: `host/bootloaderctrl` (its Makefile is a stale mdrop copy — build
manually):

```
cd host/bootloaderctrl
gcc -Wall -O2 -I../common -I../../common -o bootloaderctrl \
    main.c ../common/host_crc8.c ../../common/homectrl_common.c -lm
```

Usage:

```
./bootloaderctrl <target-id> <app-binary> <serial-port>
# e.g.
./bootloaderctrl 0x7c ../../firmware/switchctrl/switchctrl.bin /dev/ttyUSB1
```

- The file must be the **raw .bin** (the tool mmaps it), *not* the .hex.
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
- **Host tool never sees the target?** Wrong serial port. On the bench only
  `/dev/ttyUSB1` actually reaches the AVR; `/dev/ttyUSB0` receives but its TX
  never arrives. Also: opening a port can reset the AVR (DTR) — expect a boot
  burst before things settle.
- **App no longer boots after "flashing the bootloader"?** avrdude chip-erased
  (missing `-D`). Reflash the app — over RS485 with bootloaderctrl, or via ISP.
- **10 s delay before the app runs after every reset** is by design
  (`BL_TIMEOUT_S`); lower it in the Makefile if you want faster boots.