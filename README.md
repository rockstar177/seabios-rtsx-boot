# seabios-rtsx-boot

A SeaBIOS payload driver that makes the **Realtek RTS5129 USB card reader**
bootable on the Lenovo G580 (and other HM76 IdeaPads) running
[coreboot](https://www.coreboot.org/) with a SeaBIOS payload.

> **Status: builds; driver logically complete, hardware test pending.**
> Enumeration, drive registration, the RTS5129 chip transport, the full
> SD-card init and the CMD17 read path are all implemented and compile into
> SeaBIOS — and into a working `coreboot.rom`. The one thing left is bring-up
> on the real board: there is no RTS5129 in QEMU, so the card-read path can
> only be verified on hardware.

### What works (compiles into the image)
- Claims the vendor-class RTS5129 during USB enumeration (SeaBIOS ignores
  class `0xFF` out of the box).
- VID/PID guard (`0bda:0129`) via the full device descriptor.
- Finds the bulk IN/OUT endpoints and allocates the pipes.
- **Chip transport:** command batches (`'RTCR'`), `send_cmd` / `get_rsp`,
  EP0 register read/write, and `seq_read_register` + `read_ppbuf` (ping-pong
  buffer read-out).
- **Chip init:** version / package (QFN24 vs LQFP48) / rts5179 detection,
  OCP and non-crystal (PHY) setup, reset sequence.
- **SD-card init:** power-on at 3.3 V, then CMD0 / CMD8 / ACMD41 / CMD2 /
  CMD3 / CMD9 / CMD7, with **CSD v1/v2** capacity parse into `drive.sectors`.
- **Read path:** `sd_read_block` (CMD17, one 512-byte block via normal-read +
  ping-pong buffer) and the `CMD_READ` dispatch in `usb_rtsx_process_op`
  (looped per block).
- Registers a `struct drive_s` (`DTYPE_RTSX`) through `boot_add_hd`, and wires
  `block.c` dispatch to the driver's `process_op`.
- Builds cleanly into SeaBIOS (0 warnings from the driver) and into a working
  `coreboot.rom`; the firmware boots in QEMU (the RTSX path itself can't be
  exercised there — QEMU has no RTS5129).

### Not verified yet (needs the board)
- Everything above is **code-complete but untested on real hardware** — the
  register sequences, timing, and SD bring-up have never talked to a physical
  RTS5129 + card. Bring-up is pending (POST-card / early serial log on the
  G580).

## Why this is needed

The RTS5129 is a **vendor-class** USB device (`0bda:0129`, class `0xFF`,
Linux driver `rtsx_usb`), **not** USB Mass Storage. Generic firmware — the stock
Insyde BIOS, SeaBIOS, PLoP Boot Manager — can only boot from Bulk-Only / UAS
mass-storage devices that speak standard SCSI `READ(10)`. The RTS5129 instead
uses Realtek's own register-and-transfer protocol and requires the host to
initialise the SD card itself. So nothing boots from it out of the box.

With coreboot the **payload is ours**, so the driver can be added to SeaBIOS.

## Scope

Boot only needs the **read path**:

1. Enumerate and claim the RTS5129. *(done)*
2. Initialise the chip, bring the SD card to a readable state (CMD0 / CMD8 /
   ACMD41 / CMD2 / CMD3 / CMD9 / CMD7). *(code done; untested on hw)*
3. Register a `struct drive_s` and expose it via `boot_add_hd` so int13h sees
   it. *(done)*
4. Translate LBA reads to CMD17 over the rtsx bulk transfer, one 512-byte
   block at a time. *(code done; untested on hw)*

Write, format and hot-plug are **out of scope** — the card is inserted before
power-on and only read at boot.

## References (known-good protocol, GPL-2.0 kernel code)

- `drivers/misc/cardreader/rtsx_usb.c` — chip transport: `rtsx_usb_send_cmd`,
  `rtsx_usb_get_rsp`, `rtsx_usb_transfer_data`, register access.
- `drivers/mmc/host/rtsx_usb_sdmmc.c` — SD command layer: `sd_send_cmd_get_rsp`,
  `sd_read_data`, card init.

The transport and SD layers were **ported and adapted** from these GPL-2.0
drivers (register maps, command-packet format and the SD init sequence), then
reshaped for freestanding SeaBIOS C. The SeaBIOS side is modelled on
`src/hw/usb-msc.c` and `src/hw/usb-uas.c`.

## Build / integration

The driver is a SeaBIOS source file, not a standalone binary. It drops into the
SeaBIOS tree that coreboot builds as its payload:

1. Copy or symlink `src/usb-rtsx.c` and `src/usb-rtsx.h` into the SeaBIOS tree
   under `src/hw/`.
2. Apply [`integration.patch`](integration.patch) from the SeaBIOS tree root.
   It wires in the core hooks:
   - `src/block.h` — the `DTYPE_RTSX` drive type,
   - `src/block.c` — dispatch to `usb_rtsx_process_op` in `process_op_32`,
   - `src/hw/usb.c` — claim class `0xFF` in enumeration and call
     `usb_rtsx_setup`,
   - `src/hw/usb.h` — `USB_CLASS_VENDOR_SPEC` (`0xFF`),
   - `src/Kconfig` — the `RTSX` config option,
   - `src/Makefile` — `usb-rtsx.c` added to `SRCBOTH`.
3. Enable it: `make menuconfig` → **RTS5129 USB card reader boot**, or set
   `CONFIG_RTSX=y`.
4. Rebuild coreboot (`make`), which rebuilds SeaBIOS.

Apply the patch with **one** tool only — `git apply` *or* `patch -p1`, never
both (answering `y` to `patch`'s "Assume -R?" reverses it). When SeaBIOS is the
coreboot payload, point `CONFIG_PAYLOAD_FILE` at an **out-of-tree** copy of
`bios.bin.elf` (a symlink is fine), not at a path inside
`payloads/external/SeaBIOS/`, or coreboot tries to re-fetch and rebuild SeaBIOS
itself.

See [`NOTES.md`](NOTES.md) for the integration points in more detail.

### Development (IDE / QEMU)

`CMakeLists.txt` is **index-only** — it is not a real build, it just lets an IDE
(Qt Creator, VS Code, clangd) resolve the SeaBIOS headers and navigate the code.
Point it at your SeaBIOS tree:

```
cmake -B build -DSEABIOS_SRC=/path/to/seabios/src
```

It also defines two convenience targets: `seabios` (runs the SeaBIOS `make`) and
`run_qemu` (boots the result in QEMU with `-serial stdio`).

## License

**GPL-2.0-only.** The chip-transport and SD-init layers are adapted from the
Linux `rtsx_usb` / `rtsx_usb_sdmmc` drivers, which are GPL-2.0-only; a derivative
of them can only be distributed under GPL-2.0, so the whole driver takes that
license. See [`COPYING`](COPYING) for the full text. Provided **as is**, without
warranty.

Note: SeaBIOS itself is LGPLv3, which is not license-compatible with
GPL-2.0-only. This has no effect on using these source files to build your own
image — it only means the driver cannot be merged into the upstream SeaBIOS tree
as-is.

## Hardware

Lenovo G580, Intel HM76, EC ENE KB9012QF. Card reader: Realtek RTS5129,
USB `0bda:0129`, USB 2.0 (EHCI on HM76). See the
[ecmon](https://github.com/rockstar177/ecmon) README for the full board notes.
