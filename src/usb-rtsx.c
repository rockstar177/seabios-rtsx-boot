// RTS5129 USB card-reader boot driver for SeaBIOS.
//
// Makes a Realtek RTS5129 USB SD reader bootable: the device is vendor-class
// (not USB Mass Storage), so SeaBIOS needs this driver to init the chip,
// bring up the SD card and read sectors at boot.
//
// This file may be distributed under the terms of the GNU LGPLv3 license.
//
// SKELETON — nothing implemented yet. See NOTES.md for the plan. The include
// list and signatures mirror src/hw/usb-msc.c; verify against your SeaBIOS tree.

#include "biosvar.h"    // GET_GLOBAL
#include "block.h"      // struct drive_s, DISK_RET_*
#include "blockcmd.h"   // struct disk_op_s, CMD_READ
#include "config.h"     // CONFIG_*
#include "malloc.h"     // malloc_fseg
#include "output.h"     // dprintf
#include "string.h"     // memset
#include "usb.h"        // struct usbdevice_s, usb_send_bulk
#include "usb-rtsx.h"
#include "util.h"       // boot_add_hd

// Realtek USB card reader identity (G580).
#define RTSX_VENDOR_ID   0x0bda
#define RTSX_PRODUCT_ID  0x0129

struct rtsxdrive_s {
    struct drive_s drive;
    struct usb_pipe *bulk_in;
    struct usb_pipe *bulk_out;
    // TODO: cached SD params (sector count, CSD-derived capacity, RCA, ...).
};


/****************************************************************
 * Chip transport (from rtsx_usb.c)
 ****************************************************************/

// TODO: rtsx register read/write and command batches.
// Distil rtsx_usb_send_cmd / rtsx_usb_get_rsp / rtsx_usb_transfer_data.


/****************************************************************
 * SD card init + read (from rtsx_usb_sdmmc.c)
 ****************************************************************/

// TODO: CMD0/CMD8/ACMD41/CMD2/CMD3/CMD9/CMD7, 4-bit bus.
// TODO: block read via CMD17/CMD18.


/****************************************************************
 * SeaBIOS block interface
 ****************************************************************/

// Block operation dispatch — called by block.c for this drive type.
int
usb_rtsx_process_op(struct disk_op_s *op)
{
    // TODO: handle op->command == CMD_READ (op->lba, op->count, op->buf_fl).
    //       Treat CMD_VERIFY as a no-op. Everything else -> DISK_RET_EPARAM.
    (void)op;
    return DISK_RET_EPARAM;
}

// Enumeration entry point — claim the device and register the drive.
int
usb_rtsx_setup(struct usbdevice_s *usbdev)
{
    // TODO:
    //   1. confirm VID/PID == RTSX_VENDOR_ID/RTSX_PRODUCT_ID
    //   2. find the bulk IN/OUT endpoints
    //   3. init chip, init SD card, read capacity
    //   4. fill struct rtsxdrive_s, set drive.blksize = 512, drive.sectors
    //   5. boot_add_hd(&drv->drive, "RTS5129 SD", bootprio)
    (void)usbdev;
    return -1;
}
