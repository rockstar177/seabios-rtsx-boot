# Integration notes

SeaBIOS integration done (see `integration.patch`); chip transport and SD init
are still pending — they need the real board.

## SeaBIOS side (model on usb-msc.c) — DONE

Implemented and captured in [`integration.patch`](integration.patch). Kept here
as rationale for each hook.

- **Enumeration hook.** SeaBIOS walks USB configs in `src/hw/usb.c`
  (`configure_usb_device`, per-interface class dispatch). Mass storage and UAS are
  dispatched by interface class there. Added a branch that accepts class `0xFF`
  (`USB_CLASS_VENDOR_SPEC`, defined in `src/hw/usb.h`) and calls
  `usb_rtsx_setup()`, which then matches VID/PID (`0bda:0129`) on the full device
  descriptor.
- **Per-device state.** `struct rtsxdrive_s` like `usb-msc.c`'s `usbdrive_s`:
  holds the two bulk endpoints (`bulk_in` / `bulk_out`) and `struct drive_s drive`
  (block size 512; sector count still TODO — comes from the CSD).
- **Register the disk.** Set `drive.type = DTYPE_RTSX`, `drive.blksize = 512`,
  then `boot_add_hd(&drive->drive, desc, prio)` so it appears in the boot menu and
  int13h. `DTYPE_RTSX` is added in `src/block.h`.
- **Block op dispatch.** `block.c` routes `DTYPE_RTSX` to `usb_rtsx_process_op`
  in `process_op_32`. The handler takes a `struct disk_op_s` (`op->drive_fl`,
  `op->lba`, `op->count`, `op->buf_fl`, `op->command`). Currently a stub —
  `CMD_READ` body is TODO; `CMD_VERIFY` → no-op; everything else →
  `DISK_RET_EPARAM`.

> Signatures verified against the SeaBIOS tree coreboot pulls
> (`coreboot/payloads/external/SeaBIOS/seabios`). Note: `boot_add_hd` /
> `bootprio_find_usb` live in `util.h` in this tree.

## RTS5129 transport (from rtsx_usb.c) — TODO (hardware)

- Register read/write and command batches go through EP0 control + bulk.
  Distil `rtsx_usb_send_cmd` / `rtsx_usb_get_rsp` / `rtsx_usb_transfer_data`.
- Chip init: card-detect, power the SD slot, set clock/bus width.

## SD card init + read (from rtsx_usb_sdmmc.c) — TODO (hardware)

- Init sequence: CMD0 → CMD8 → ACMD41 (poll until ready) → CMD2 → CMD3 →
  CMD9 (CSD, for capacity) → CMD7 (select) → 4-bit bus.
- Read: CMD17 (single) / CMD18 (multi), data in via the rtsx transfer path.
- Compute sector count from CSD for `drive.sectors`.

## Proof-of-concept first

Before trusting the SeaBIOS path, confirm the read path end-to-end:

1. Read **sector 0** of the card through the rtsx protocol (userspace on Linux
   where `rtsx_usb` already works, or a standalone SeaBIOS debug build).
2. Compare the 512 bytes against `dd if=/dev/mmcblk0 bs=512 count=1 | xxd`.

Once sector 0 matches, the rest is feeding it through `usb_rtsx_process_op`.

## Open questions

- [ ] VID/PID: guard matches `0bda:0129` (G580). Siblings/other RTS5129 boards?
- [ ] Does the EHCI init in coreboot/SeaBIOS bring the port up early enough at
      boot?
