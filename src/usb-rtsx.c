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
    if (!CONFIG_RTSX) return -1;
    // TODO:
    //   1. confirm VID/PID == RTSX_VENDOR_ID/RTSX_PRODUCT_ID
    struct usb_device_descriptor dinfo;
    struct usb_ctrlrequest req;
    req.wLength = sizeof (dinfo);
    req.bRequestType= USB_DIR_IN | USB_TYPE_STANDARD | USB_RECIP_DEVICE;
    req.bRequest = USB_REQ_GET_DESCRIPTOR;
    req.wValue = USB_DT_DEVICE << 8;
    req.wIndex = 0;
    int ret = usb_send_default_control(usbdev->defpipe,&req, &dinfo);
    if(ret)
        return -1;
    if(dinfo.idVendor != RTSX_VENDOR_ID || dinfo.idProduct != RTSX_PRODUCT_ID)
        return -1;
    // Allocate drive structure.
    struct rtsxdrive_s *drive = malloc_fseg(sizeof(*drive));
    if (!drive)
    {
        warn_noalloc();
        return -1;
    }
    memset(drive, 0, sizeof(*drive));
    //   2. find the bulk IN/OUT endpoints
    struct usb_pipe *inpipe = NULL, *outpipe = NULL;
    struct usb_endpoint_descriptor *indesc = usb_find_desc(usbdev, USB_ENDPOINT_XFER_BULK, USB_DIR_IN);
    struct usb_endpoint_descriptor *outdesc = usb_find_desc(usbdev, USB_ENDPOINT_XFER_BULK, USB_DIR_OUT);
    if (!indesc || !outdesc)
        goto fail;
    inpipe = usb_alloc_pipe(usbdev, indesc);
    outpipe = usb_alloc_pipe(usbdev, outdesc);
    if (!inpipe || !outpipe)
        goto fail;
    drive->bulk_in  = inpipe;
    drive->bulk_out = outpipe;
    //   3. init chip, init SD card, read capacity
    //   4. fill struct rtsxdrive_s, set drive.blksize = 512, drive.sectors
    drive->drive.type = DTYPE_RTSX;
    drive->drive.blksize = 512;
    int prio = bootprio_find_usb(usbdev, 0);
    boot_add_hd(&drive->drive, "RTS5129 SD", prio);
    //   5. boot_add_hd(&drv->drive, "RTS5129 SD", bootprio)
    dprintf(1, "usb_rtsx: hook hit\n");
    return 0;
fail:
    dprintf(1, "Unable to configure RTSX_SYS device.\n");
    free(drive);
    usb_free_pipe(usbdev, inpipe);
    usb_free_pipe(usbdev, outpipe);
    return -1;
}
