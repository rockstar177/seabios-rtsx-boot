# seabios-rtsx-boot

A SeaBIOS payload driver that makes the **Realtek RTS5129 USB card reader**
bootable on the Lenovo G580 (and other HM76 IdeaPads) running
[coreboot](https://www.coreboot.org/) with a SeaBIOS payload.

> **Status: skeleton builds.** Enumeration and drive registration are
> implemented and compile into SeaBIOS. The chip transport, SD-card init and
> the read path are still stubs — they need the real board to bring up, so the
> driver does not boot a card yet.

### What works
- Claims the vendor-class RTS5129 during USB enumeration (SeaBIOS ignores
  class `0xFF` out of the box).
- VID/PID guard (`0bda:0129`) via the full device descriptor.
- Finds the bulk IN/OUT endpoints and allocates the pipes.
- Registers a `struct drive_s` (`DTYPE_RTSX`) through `boot_add_hd`, and wires
  `block.c` dispatch to the driver's `process_op`.
- Builds cleanly into SeaBIOS; the firmware boots in QEMU (the RTSX path itself
  can't be exercised there — QEMU has no RTS5129 — so it is verified on real
  hardware).

### Not done yet (needs the board)
- RTS5129 chip transport (register read/write, command batches).
- SD-card init (CMD0 / CMD8 / ACMD41 / CMD2 / CMD3 / CMD9 / CMD7, 4-bit bus)
  and capacity (`drive.sectors`).
- The `CMD_READ` body in `usb_rtsx_process_op` (CMD17 / CMD18).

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
   ACMD41 / CMD2 / CMD3 / CMD7, switch to 4-bit). *(todo — hardware)*
3. Register a `struct drive_s` and expose it via `boot_add_hd` so int13h sees
   it. *(done)*
4. Translate LBA reads to CMD17 / CMD18 over the rtsx bulk transfer.
   *(todo — hardware)*

Write, format and hot-plug are **out of scope** — the card is inserted before
power-on and only read at boot.

## References (known-good protocol, GPL-2.0 kernel code)

- `drivers/misc/cardreader/rtsx_usb.c` — chip transport: `rtsx_usb_send_cmd`,
  `rtsx_usb_get_rsp`, `rtsx_usb_transfer_data`, register access.
- `drivers/mmc/host/rtsx_usb_sdmmc.c` — SD command layer: `sd_send_cmd_get_rsp`,
  `sd_read_data`, card init.

Used as protocol reference only — no kernel code is copied. The SeaBIOS side is
modelled on `src/hw/usb-msc.c` and `src/hw/usb-uas.c`.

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

LGPL-3.0, to stay consistent with SeaBIOS (also LGPLv3) — see
[`COPYING`](COPYING) (GPLv3) and [`COPYING.LESSER`](COPYING.LESSER) (LGPLv3).
The Linux reference drivers are GPL-2.0 and are used only to understand the
protocol; no kernel code is reproduced here.

## Hardware

Lenovo G580, Intel HM76, EC ENE KB9012QF. Card reader: Realtek RTS5129,
USB `0bda:0129`, USB 2.0 (EHCI on HM76). See the
[ecmon](https://github.com/rockstar177/ecmon) README for the full board notes.
