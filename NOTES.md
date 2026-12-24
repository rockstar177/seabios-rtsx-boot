# Integration notes

Scratch notes for wiring the driver into SeaBIOS. Fill in as you go.

## SeaBIOS side (model on usb-msc.c)

- **Enumeration hook.** SeaBIOS walks USB configs in `src/hw/usb.c`
  (`usb_set_configuration` / per-interface setup). Mass storage and UAS are
  dispatched by interface class there. Add a branch that recognises the RTS5129
  (match VID/PID, since class is the generic `0xFF`) and calls `usb_rtsx_setup()`.
- **Per-device state.** Allocate a struct like `usb-msc.c`'s `usbdrive_s`: holds
  the two bulk endpoints (`bulk_in` / `bulk_out`), block size (512) and sector
  count, plus a `struct drive_s drive`.
- **Register the disk.** Set `drive.type`, `drive.blksize = 512`,
  `drive.sectors`, then `boot_add_hd(&drive, desc, prio)` so it appears in the
  boot menu and int13h.
- **Block op dispatch.** `block.c` calls the per-type handler with a
  `struct disk_op_s` (`op->drive_fl`, `op->lba`, `op->count`, `op->buf_fl`,
  `op->command`). Implement `usb_rtsx_process_op()` → handle `CMD_READ`
  (and `CMD_VERIFY` as a no-op), return `DISK_RET_SUCCESS` / `DISK_RET_EPARAM`.

> Signatures above mirror a recent SeaBIOS; verify names against the exact tree
> coreboot pulls (`coreboot/payloads/external/SeaBIOS` or 3rdparty).

## RTS5129 transport (from rtsx_usb.c)

- Register read/write and command batches go through EP0 control + bulk.
  Distil `rtsx_usb_send_cmd` / `rtsx_usb_get_rsp` / `rtsx_usb_transfer_data`.
- Chip init: card-detect, power the SD slot, set clock/bus width.

## SD card init + read (from rtsx_usb_sdmmc.c)

- Init sequence: CMD0 → CMD8 → ACMD41 (poll until ready) → CMD2 → CMD3 →
  CMD9 (CSD, for capacity) → CMD7 (select) → 4-bit bus.
- Read: CMD17 (single) / CMD18 (multi), data in via the rtsx transfer path.
- Compute sector count from CSD for `drive.sectors`.

## Proof-of-concept first

Before touching SeaBIOS, confirm the read path end-to-end:

1. Read **sector 0** of the card through the rtsx protocol (userspace on Linux
   where `rtsx_usb` already works, or a standalone SeaBIOS debug build).
2. Compare the 512 bytes against `dd if=/dev/mmcblk0 bs=512 count=1 | xxd`.

Once sector 0 matches, the rest is wiring it as a `drive_s`.

## Open questions

- [ ] Exact VID/PID list to match (G580 is `0bda:0129`; siblings?).
- [ ] Does the EHCI init in coreboot/SeaBIOS bring the port up early enough?
- [ ] License choice (see README).
