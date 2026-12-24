# seabios-rtsx-boot

A SeaBIOS payload driver that makes the **Realtek RTS5129 USB card reader**
bootable on the Lenovo G580 (and other KB9012/HM76 IdeaPads) running
[coreboot](https://www.coreboot.org/) with a SeaBIOS payload.

> **Status: not started — skeleton only.** This repository currently holds the
> project layout, stubs and notes. No working code yet.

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

1. Enumerate and claim the RTS5129 (SeaBIOS ignores class `0xFF` today).
2. Initialise the chip, bring the SD card to a readable state (CMD0 / CMD8 /
   ACMD41 / CMD2 / CMD3 / CMD7, switch to 4-bit).
3. Register a `struct drive_s` and expose it via `boot_add_hd` so int13h sees it.
4. Translate LBA reads to CMD17 / CMD18 over the rtsx bulk transfer.

Write, format and hot-plug are **out of scope** — the card is inserted before
power-on and only read at boot.

## References (known-good protocol, GPL-2.0 kernel code)

- `drivers/misc/cardreader/rtsx_usb.c` — chip transport: `rtsx_usb_send_cmd`,
  `rtsx_usb_get_rsp`, `rtsx_usb_transfer_data`, register access.
- `drivers/mmc/host/rtsx_usb_sdmmc.c` — SD command layer: `sd_send_cmd_get_rsp`,
  `sd_read_data`, card init.

Model the SeaBIOS side on `src/hw/usb-msc.c` and `src/hw/usb-uas.c`.

## Build / integration

The driver is a SeaBIOS source file, not a standalone binary. It drops into the
SeaBIOS tree that coreboot builds as its payload:

- place `src/usb-rtsx.c` / `usb-rtsx.h` under SeaBIOS `src/hw/`,
- wire it into `src/Kconfig` + `src/Makefile` and the USB enumeration path,
- rebuild coreboot (`make`), which rebuilds SeaBIOS.

See [`NOTES.md`](NOTES.md) for the integration points.

## License

SeaBIOS is LGPLv3; the Linux reference drivers are GPL-2.0. Pick the driver's
license to stay compatible with how it will be distributed (upstream SeaBIOS vs.
your own tree) before the first commit of real code.

## Hardware

Lenovo G580, Intel HM76, EC ENE KB9012QF. Card reader: Realtek RTS5129,
USB `0bda:0129`, USB 2.0 (EHCI on HM76). See the
[ecmon](https://github.com/rockstar177/ecmon) README for the full board notes.
