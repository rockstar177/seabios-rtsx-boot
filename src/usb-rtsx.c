// RTS5129 USB card-reader boot driver for SeaBIOS.
//
// Makes a Realtek RTS5129 USB SD reader bootable: the device is vendor-class
// (not USB Mass Storage), so SeaBIOS needs this driver to init the chip,
// bring up the SD card and read sectors at boot.
//
// This file may be distributed under the terms of the GNU LGPLv3 license.
//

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

#define rtsx_usb_cmd_hdr_tag(drive)		\
do                                     \
{                                      \
        drive->cmd_buf[0] = 'R';		\
        drive->cmd_buf[1] = 'T';		\
        drive->cmd_buf[2] = 'C';		\
        drive->cmd_buf[3] = 'R';		\
} while (0)

// Realtek USB card reader identity (G580).
#define RTSX_VENDOR_ID   0x0bda
#define RTSX_PRODUCT_ID  0x0129

struct rtsxdrive_s
{
    struct drive_s drive;
    struct usb_pipe *bulk_in;
    struct usb_pipe *bulk_out;
    struct usbdevice_s	*pusb_dev;
    unsigned char cmd_buf[IOBUF_SIZE];
    unsigned char rsp_buf[IOBUF_SIZE];
    unsigned int cmd_idx;
    unsigned char ic_version;
    int package;
    unsigned char is_rts5179;
    // TODO: cached SD params (sector count, CSD-derived capacity, RCA, ...).
};

void rtsx_usb_add_cmd(struct rtsxdrive_s *rstx, u8 cmd_type, u16 reg_addr, u8 mask, u8 data);
int rtsx_usb_send_cmd(struct rtsxdrive_s *rtsx, u8 flag, int timeout);
int rtsx_usb_get_rsp(struct rtsxdrive_s *rtsx, int rsp_len, int timeout);
int rtsx_usb_ep0_write_register(struct rtsxdrive_s *rtsx, u16 addr, u8 mask, u8 data);
int rtsx_usb_ep0_read_register(struct rtsxdrive_s *rtsx, u16 addr, u8 *data);
static int rtsx_usb_init_chip(struct rtsxdrive_s *rtsx);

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
    drive->pusb_dev = usbdev;
    drive->bulk_in  = inpipe;
    drive->bulk_out = outpipe;
    //   3. init chip, init SD card, read capacity
    if (rtsx_usb_init_chip(drive))
        goto fail;
    //   4. fill struct rtsxdrive_s, set drive.blksize = 512, drive.sectors
    drive->drive.type = DTYPE_RTSX;
    drive->drive.blksize = 512;
    int prio = bootprio_find_usb(usbdev, 0);
    boot_add_hd(&drive->drive, "RTS5129 SD", prio);
    dprintf(1, "usb_rtsx: hook hit\n");
    return 0;
fail:
    dprintf(1, "Unable to configure RTSX_SYS device.\n");
    free(drive);
    usb_free_pipe(usbdev, inpipe);
    usb_free_pipe(usbdev, outpipe);
    return -1;
}

void rtsx_usb_add_cmd(struct rtsxdrive_s *rstx, u8 cmd_type, u16 reg_addr, u8 mask, u8 data)
{
    int i = 0;
    if (rstx->cmd_idx < (IOBUF_SIZE - CMD_OFFSET) / 4)
    {
        i = CMD_OFFSET + rstx->cmd_idx * 4;
        rstx->cmd_buf[i++] = ((cmd_type & 0x03) << 6) | (u8)((reg_addr >> 8) & 0x3F);
        rstx->cmd_buf[i++] = (u8)reg_addr;
        rstx->cmd_buf[i++] = mask;
        rstx->cmd_buf[i++] = data;
        rstx->cmd_idx++;
    }
}
static inline void rtsx_usb_init_cmd(struct rtsxdrive_s *rtsx)
{
    rtsx_usb_cmd_hdr_tag(rtsx);
    rtsx->cmd_idx = 0;
    rtsx->cmd_buf[PACKET_TYPE] = BATCH_CMD;
}
int rtsx_usb_send_cmd(struct rtsxdrive_s *rtsx, u8 flag, int timeout)
{
    int ret;

    rtsx->cmd_buf[CNT_H] = (u8)(rtsx->cmd_idx >> 8);
    rtsx->cmd_buf[CNT_L] = (u8)(rtsx->cmd_idx);
    rtsx->cmd_buf[STAGE_FLAG] = flag;

    ret = usb_send_bulk(rtsx->bulk_out, USB_DIR_OUT, rtsx->cmd_buf, rtsx->cmd_idx * 4 + CMD_OFFSET);
    if (ret)
    {
        rtsx_usb_ep0_write_register(rtsx, SFSM_ED, 0xf8, 0xf8);
        return ret;
    }
    return 0;
}
int rtsx_usb_get_rsp(struct rtsxdrive_s *rtsx, int rsp_len, int timeout)
{
    if (rsp_len <= 0)
        return -1;
    rsp_len = ALIGN(rsp_len, 4);
    return usb_send_bulk(rtsx->bulk_in, USB_DIR_IN, rtsx->rsp_buf, rsp_len);
}
int rtsx_usb_ep0_write_register(struct rtsxdrive_s *rtsx, u16 addr, u8 mask, u8 data)
{
    struct usb_ctrlrequest req;
    u16 a = addr | (EP0_WRITE_REG_CMD << EP0_OP_SHIFT);
    req.bRequestType = USB_DIR_OUT|USB_TYPE_VENDOR|USB_RECIP_DEVICE;
    req.bRequest = RTSX_USB_REQ_REG_OP;
    req.wValue = (u16)((a << 8) | (a >> 8));
    req.wIndex = mask | (data << 8);
    req.wLength = 0;
    int ret = usb_send_default_control(rtsx->pusb_dev->defpipe, &req, NULL);
    return ret;
}
int rtsx_usb_ep0_read_register(struct rtsxdrive_s *rtsx, u16 addr, u8 *data)
{
    struct usb_ctrlrequest req;
    u16 a = addr | (EP0_READ_REG_CMD << EP0_OP_SHIFT);
    req.bRequestType = USB_DIR_IN|USB_TYPE_VENDOR|USB_RECIP_DEVICE;
    req.bRequest = RTSX_USB_REQ_REG_OP;
    req.wValue = (u16)((a << 8) | (a >> 8));
    req.wIndex = 0;
    req.wLength = 1;
    int ret = usb_send_default_control(rtsx->pusb_dev->defpipe,&req, data);
    return ret;
}
static void rtsx_usb_clear_fsm_err(struct rtsxdrive_s *rtsx)
{
    rtsx_usb_ep0_write_register(rtsx, SFSM_ED, 0xf8, 0xf8);
}
int rtsx_usb_write_register(struct rtsxdrive_s *rtsx, u16 addr, u8 mask, u8 data)
{
    rtsx_usb_init_cmd(rtsx);
    rtsx_usb_add_cmd(rtsx, WRITE_REG_CMD, addr, mask, data);
    return rtsx_usb_send_cmd(rtsx, MODE_C, 100);
}
int rtsx_usb_read_register(struct rtsxdrive_s *rtsx, u16 addr, u8 *data)
{
    int ret;

    if (data != NULL)
        *data = 0;

    rtsx_usb_init_cmd(rtsx);
    rtsx_usb_add_cmd(rtsx, READ_REG_CMD, addr, 0, 0);
    ret = rtsx_usb_send_cmd(rtsx, MODE_CR, 100);
    if (ret)
        return ret;

    ret = rtsx_usb_get_rsp(rtsx, 1, 100);
    if (ret)
        return ret;

    if (data != NULL)
        *data = rtsx->rsp_buf[0];

    return 0;
}
static int rtsx_usb_write_phy_register(struct rtsxdrive_s *rtsx, u8 addr, u8 val)
{
    rtsx_usb_init_cmd(rtsx);

    rtsx_usb_add_cmd(rtsx, WRITE_REG_CMD, HS_VSTAIN, 0xFF, val);
    rtsx_usb_add_cmd(rtsx, WRITE_REG_CMD, HS_VCONTROL, 0xFF, addr & 0x0F);
    rtsx_usb_add_cmd(rtsx, WRITE_REG_CMD, HS_VLOADM, 0xFF, 0x00);
    rtsx_usb_add_cmd(rtsx, WRITE_REG_CMD, HS_VLOADM, 0xFF, 0x00);
    rtsx_usb_add_cmd(rtsx, WRITE_REG_CMD, HS_VLOADM, 0xFF, 0x01);
    rtsx_usb_add_cmd(rtsx, WRITE_REG_CMD, HS_VCONTROL,
                     0xFF, (addr >> 4) & 0x0F);
    rtsx_usb_add_cmd(rtsx, WRITE_REG_CMD, HS_VLOADM, 0xFF, 0x00);
    rtsx_usb_add_cmd(rtsx, WRITE_REG_CMD, HS_VLOADM, 0xFF, 0x00);
    rtsx_usb_add_cmd(rtsx, WRITE_REG_CMD, HS_VLOADM, 0xFF, 0x01);

    return rtsx_usb_send_cmd(rtsx, MODE_C, 100);
}
static int rtsx_usb_reset_chip(struct rtsxdrive_s *rtsx)
{
    int ret;
    u8 val;

    rtsx_usb_init_cmd(rtsx);

    if (CHECK_PKG(rtsx, LQFP48)) {
        rtsx_usb_add_cmd(rtsx, WRITE_REG_CMD, CARD_PWR_CTL,
                         LDO3318_PWR_MASK, LDO_SUSPEND);
        rtsx_usb_add_cmd(rtsx, WRITE_REG_CMD, CARD_PWR_CTL,
                         FORCE_LDO_POWERB, FORCE_LDO_POWERB);
        rtsx_usb_add_cmd(rtsx, WRITE_REG_CMD, CARD_PULL_CTL1,
                         0x30, 0x10);
        rtsx_usb_add_cmd(rtsx, WRITE_REG_CMD, CARD_PULL_CTL5,
                         0x03, 0x01);
        rtsx_usb_add_cmd(rtsx, WRITE_REG_CMD, CARD_PULL_CTL6,
                         0x0C, 0x04);
    }

    rtsx_usb_add_cmd(rtsx, WRITE_REG_CMD, SYS_DUMMY0, NYET_MSAK, NYET_EN);
    rtsx_usb_add_cmd(rtsx, WRITE_REG_CMD, CD_DEGLITCH_WIDTH, 0xFF, 0x08);
    rtsx_usb_add_cmd(rtsx, WRITE_REG_CMD,
                     CD_DEGLITCH_EN, XD_CD_DEGLITCH_EN, 0x0);
    rtsx_usb_add_cmd(rtsx, WRITE_REG_CMD, SD30_DRIVE_SEL,
                     SD30_DRIVE_MASK, DRIVER_TYPE_D);
    rtsx_usb_add_cmd(rtsx, WRITE_REG_CMD,
                     CARD_DRIVE_SEL, SD20_DRIVE_MASK, 0x0);
    rtsx_usb_add_cmd(rtsx, WRITE_REG_CMD, LDO_POWER_CFG, 0xE0, 0x0);

    if (rtsx->is_rts5179)
        rtsx_usb_add_cmd(rtsx, WRITE_REG_CMD,
                         CARD_PULL_CTL5, 0x03, 0x01);

    rtsx_usb_add_cmd(rtsx, WRITE_REG_CMD, CARD_DMA1_CTL,
                     EXTEND_DMA1_ASYNC_SIGNAL, EXTEND_DMA1_ASYNC_SIGNAL);
    rtsx_usb_add_cmd(rtsx, WRITE_REG_CMD, CARD_INT_PEND,
                     XD_INT | MS_INT | SD_INT,
                     XD_INT | MS_INT | SD_INT);

    ret = rtsx_usb_send_cmd(rtsx, MODE_C, 100);
    if (ret)
        return ret;
    /* config OCP */
    rtsx_usb_write_register(rtsx, OCPCTL, MS_OCP_DETECT_EN, MS_OCP_DETECT_EN);
    rtsx_usb_write_register(rtsx, OCPPARA1, 0xF0, 0x50);
    rtsx_usb_write_register(rtsx, OCPPARA2, 0x7, 0x3);

    /* config non-crystal mode */
    rtsx_usb_read_register(rtsx, CFG_MODE, &val);
    if ((val & XTAL_FREE) || ((val & CLK_MODE_MASK) == CLK_MODE_NON_XTAL)) {
        ret = rtsx_usb_write_phy_register(rtsx, 0xC2, 0x7C);
        if (ret)
            return ret;
    }

    return 0;
}


static int rtsx_usb_init_chip(struct rtsxdrive_s *rtsx)
{
    int ret;
    u8 val;

    rtsx_usb_clear_fsm_err(rtsx);

    /* power on SSC */
    ret = rtsx_usb_write_register(rtsx, FPDCTL, SSC_POWER_MASK, SSC_POWER_ON);
    if (ret)
        return ret;
    msleep(1);
    ret = rtsx_usb_write_register(rtsx, CLK_DIV, CLK_CHANGE, 0x00);
    if (ret)
        return ret;

    /* determine IC version */
    ret = rtsx_usb_read_register(rtsx, HW_VERSION, &val);
    if (ret)
        return ret;

    rtsx->ic_version = val & HW_VER_MASK;

    /* determine package */
    ret = rtsx_usb_read_register(rtsx, CARD_SHARE_MODE, &val);
    if (ret)
        return ret;

    if (val & CARD_SHARE_LQFP_SEL) {
        rtsx->package = LQFP48;
        dprintf(1, "Package: LQFP48\n");
    } else {
        rtsx->package = QFN24;
        dprintf(1, "Package: QFN24\n");
    }

    /* determine IC variations */
    rtsx_usb_read_register(rtsx, CFG_MODE_1, &val);
    if (val & RTS5179) {
        rtsx->is_rts5179 = 1;
        dprintf(1, "Device is rts5179\n");
    } else {
        rtsx->is_rts5179 = 0;
    }

    return rtsx_usb_reset_chip(rtsx);
}
