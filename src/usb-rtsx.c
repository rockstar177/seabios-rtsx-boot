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
    unsigned char ccs;
    unsigned short rca;
    unsigned int sectors;
};

void rtsx_usb_add_cmd(struct rtsxdrive_s *rstx, unsigned char cmd_type, unsigned int reg_addr, unsigned char mask, unsigned char data);
int rtsx_usb_send_cmd(struct rtsxdrive_s *rtsx, unsigned char flag, int timeout);
int rtsx_usb_get_rsp(struct rtsxdrive_s *rtsx, int rsp_len, int timeout);
int rtsx_usb_ep0_write_register(struct rtsxdrive_s *rtsx, unsigned int addr, unsigned char mask, unsigned char data);
int rtsx_usb_ep0_read_register(struct rtsxdrive_s *rtsx, unsigned int addr, unsigned char *data);
static int rtsx_usb_init_chip(struct rtsxdrive_s *rtsx);
static inline void rtsx_usb_init_cmd(struct rtsxdrive_s *rtsx);
int rtsx_usb_write_register(struct rtsxdrive_s *rtsx, unsigned int addr, unsigned char mask, unsigned char data);
int rtsx_usb_read_register(struct rtsxdrive_s *rtsx, unsigned int addr, unsigned char *data);
static int sd_read_block(struct rtsxdrive_s *rtsx, u32 blk, u8 *buf);
int usb_rtsx_process_op(struct disk_op_s *op);
int rtsx_usb_read_ppbuf(struct rtsxdrive_s *rtsx, u8 *buf, int buf_len);
int rtsx_usb_seq_read_register(struct rtsxdrive_s *rtsx, u16 addr, u16 len, u8 *buf);

int rtsx_usb_read_ppbuf(struct rtsxdrive_s *rtsx, u8 *buf, int buf_len)
{
    return rtsx_usb_seq_read_register(rtsx, PPBUF_BASE2, buf_len, buf);
}
int rtsx_usb_seq_read_register(struct rtsxdrive_s *rtsx, u16 addr, u16 len, u8 *buf)
{
    int ret;
    u16 cmd_len = ALIGN(len, 4);

    rtsx_usb_init_cmd(rtsx);                 // пишет 'RTCR', cmd_idx=0
    rtsx->cmd_buf[PACKET_TYPE] = SEQ_READ;   // перебиваем BATCH_CMD
    rtsx->cmd_buf[5] = (u8)(len >> 8);
    rtsx->cmd_buf[6] = (u8)len;
    rtsx->cmd_buf[8] = (u8)(addr >> 8);
    rtsx->cmd_buf[9] = (u8)addr;

    ret = usb_send_bulk(rtsx->bulk_out, USB_DIR_OUT, rtsx->cmd_buf, 12);
    if (ret)
        return ret;
    return usb_send_bulk(rtsx->bulk_in, USB_DIR_IN, buf, cmd_len);
}
/****************************************************************
 * Chip transport (from rtsx_usb.c)
 ****************************************************************/

// TODO: rtsx register read/write and command batches.
// Distil rtsx_usb_send_cmd / rtsx_usb_get_rsp / rtsx_usb_transfer_data.


/****************************************************************
 * SD card init + read (from rtsx_usb_sdmmc.c)
 ****************************************************************/
static int sd_pull_ctl_enable_qfn24(struct rtsxdrive_s *rtsx) { (void)rtsx; return 0; }
static int sd_pull_ctl_enable_lqfp48(struct rtsxdrive_s *rtsx) { (void)rtsx; return 0; }
static int sd_power_on(struct rtsxdrive_s *rtsx)
{
    int err = 0;

    rtsx_usb_init_cmd(rtsx);
    /* Start SD init at 3.3V, like the old rts5139 driver. */
    rtsx_usb_add_cmd(rtsx, WRITE_REG_CMD, SD_PAD_CTL,
                     SD_IO_USING_1V8, SD_IO_USING_3V3);
    rtsx_usb_add_cmd(rtsx, WRITE_REG_CMD, LDO_POWER_CFG,
                     TUNE_SD18_MASK, TUNE_SD18_3V3);
    rtsx_usb_add_cmd(rtsx, WRITE_REG_CMD, CARD_SELECT, 0x07, SD_MOD_SEL);
    rtsx_usb_add_cmd(rtsx, WRITE_REG_CMD, CARD_SHARE_MODE,
                     CARD_SHARE_MASK, CARD_SHARE_SD);
    rtsx_usb_add_cmd(rtsx, WRITE_REG_CMD, CARD_CLK_EN,
                     SD_CLK_EN, SD_CLK_EN);
    err = rtsx_usb_send_cmd(rtsx, MODE_C, 100);
    if (err)
        return err;

    if (CHECK_PKG(rtsx, LQFP48))
        err = sd_pull_ctl_enable_lqfp48(rtsx);
    else
        err = sd_pull_ctl_enable_qfn24(rtsx);
    if (err)
        return err;

    err = rtsx_usb_write_register(rtsx, CARD_PWR_CTL,
                                  POWER_MASK, PARTIAL_POWER_ON);
    if (err)
        return err;

    msleep(1);

    rtsx_usb_init_cmd(rtsx);
    /* WA OCP issue: after OCP, there were problems with reopen card power */
    rtsx_usb_add_cmd(rtsx, WRITE_REG_CMD, CARD_PWR_CTL, POWER_MASK, POWER_ON);
    rtsx_usb_add_cmd(rtsx, WRITE_REG_CMD, FPDCTL, SSC_POWER_MASK, SSC_POWER_DOWN);
    err = rtsx_usb_send_cmd(rtsx, MODE_C, 100);
    if (err)
        return err;
    msleep(20);
    rtsx_usb_write_register(rtsx, FPDCTL, SSC_POWER_MASK, SSC_POWER_ON);
    msleep(1);
    rtsx_usb_init_cmd(rtsx);
    rtsx_usb_add_cmd(rtsx, WRITE_REG_CMD, CARD_PWR_CTL,
                     LDO3318_PWR_MASK, LDO_ON);
    rtsx_usb_add_cmd(rtsx, WRITE_REG_CMD, CARD_OE,
                     SD_OUTPUT_EN, SD_OUTPUT_EN);

    return rtsx_usb_send_cmd(rtsx, MODE_C, 100);
}
static int sd_send_cmd(struct rtsxdrive_s *rtsx, u8 cmd_idx, u32 arg, u8 rsp_type, u8 *rsp)
{
    int err = 0;
    int timeout = 100;
    int i;
    u8 *ptr;
    int stat_idx = 0;
    int len = 2;

    dprintf(1, "%s: SD/MMC CMD %d, arg = 0x%08x\n",
            __func__, cmd_idx, arg);
    if (rsp_type == SD_RSP_TYPE_R1b)
        timeout = 3000;
    rtsx_usb_init_cmd(rtsx);

    rtsx_usb_add_cmd(rtsx, WRITE_REG_CMD, SD_CMD0, 0xFF, 0x40 | cmd_idx);
    rtsx_usb_add_cmd(rtsx, WRITE_REG_CMD, SD_CMD0, 0xFF, 0x40 | 17);
    rtsx_usb_add_cmd(rtsx, WRITE_REG_CMD, SD_CMD1, 0xFF, (u8)(arg >> 24));
    rtsx_usb_add_cmd(rtsx, WRITE_REG_CMD, SD_CMD2, 0xFF, (u8)(arg >> 16));
    rtsx_usb_add_cmd(rtsx, WRITE_REG_CMD, SD_CMD3, 0xFF, (u8)(arg >> 8));
    rtsx_usb_add_cmd(rtsx, WRITE_REG_CMD, SD_CMD4, 0xFF, (u8)arg);

    rtsx_usb_add_cmd(rtsx, WRITE_REG_CMD, SD_CFG2, 0xFF, rsp_type);
    rtsx_usb_add_cmd(rtsx, WRITE_REG_CMD, CARD_DATA_SOURCE,
                     0x01, PINGPONG_BUFFER);
    rtsx_usb_add_cmd(rtsx, WRITE_REG_CMD, SD_TRANSFER,
                     0xFF, SD_TM_CMD_RSP | SD_TRANSFER_START);
    rtsx_usb_add_cmd(rtsx, CHECK_REG_CMD, SD_TRANSFER,
                     SD_TRANSFER_END | SD_STAT_IDLE,
                     SD_TRANSFER_END | SD_STAT_IDLE);

    if (rsp_type == SD_RSP_TYPE_R2)
    {
        /* Read data from ping-pong buffer */
        for (i = PPBUF_BASE2; i < PPBUF_BASE2 + 16; i++)
            rtsx_usb_add_cmd(rtsx, READ_REG_CMD, (u16)i, 0, 0);
        stat_idx = 16;
    }
    else if (rsp_type != SD_RSP_TYPE_R0)
    {
        /* Read data from SD_CMDx registers */
        for (i = SD_CMD0; i <= SD_CMD4; i++)
            rtsx_usb_add_cmd(rtsx, READ_REG_CMD, (u16)i, 0, 0);
        stat_idx = 5;
    }
    len += stat_idx;

    rtsx_usb_add_cmd(rtsx, READ_REG_CMD, SD_STAT1, 0, 0);

    err = rtsx_usb_send_cmd(rtsx, MODE_CR, 100);
    if (err)
    {
        dprintf(1,
                "rtsx_usb_send_cmd error (err = %d)\n", err);
        goto out;
    }

    err = rtsx_usb_get_rsp(rtsx, len, timeout);
    if (err || (rtsx->rsp_buf[0] & SD_TRANSFER_ERR))
        return -1;

    if (rsp_type == SD_RSP_TYPE_R0)
    {
        err = 0;
        goto out;
    }

    /* Skip result of CHECK_REG_CMD */
    ptr = rtsx->rsp_buf + 1;

    /* Check (Start,Transmission) bit of Response */
    if ((ptr[0] & 0xC0) != 0)
    {
        err = -1;
        dprintf(1, "Invalid response bit\n");
        goto out;
    }

    /* Check CRC7 */
    if (!(rsp_type & SD_NO_CHECK_CRC7))
    {
        if (ptr[stat_idx] & SD_CRC7_ERR)
        {
            err = -1;
            dprintf(1, "CRC7 error\n");
            goto out;
        }
    }

    if (rsp_type == SD_RSP_TYPE_R2)
    {
        ptr[16] = 1;
        if (rsp)
            memcpy(rsp, ptr + 1, 16);
    }
    else
    {
        if (rsp)
            memcpy(rsp, ptr + 1, 4);
    }

out:
    return err;
}

static int sd_card_init(struct rtsxdrive_s *rtsx)
{
    u8 rsp[16];
    u32 ocr = 0, hcs = 0;
    int i, ret;

    ret = sd_power_on(rtsx);
    if (ret) return ret;
    rtsx_usb_write_register(rtsx, SD_CFG1, SD_CLK_DIVIDE_MASK, SD_CLK_DIVIDE_128);

    sd_send_cmd(rtsx, 0, 0, SD_RSP_TYPE_R0, NULL);               // CMD0 idle

    ret = sd_send_cmd(rtsx, 8, 0x1AA, SD_RSP_TYPE_R7, rsp);      // CMD8
    if (ret == 0 && rsp[3] == 0xAA)                              // паттерн эхнулся → SDv2
        hcs = (1u << 30);
    for (i = 0; i < 1000; i++)
    {                                 // ACMD41
        sd_send_cmd(rtsx, 55, 0, SD_RSP_TYPE_R1, rsp);           // CMD55
        ret = sd_send_cmd(rtsx, 41, hcs | 0x00FF8000, SD_RSP_TYPE_R3, rsp);
        if (ret) return ret;
        ocr = (rsp[0]<<24)|(rsp[1]<<16)|(rsp[2]<<8)|rsp[3];
        if (ocr & (1u << 31)) break;                            // карта готова
        msleep(5);
    }
    if (!(ocr & (1u << 31))) return -1;                         // таймаут
    rtsx->ccs = (ocr & (1u << 30)) ? 1 : 0;                     // SDHC?

    sd_send_cmd(rtsx, 2, 0, SD_RSP_TYPE_R2, rsp);               // CMD2 CID

    ret = sd_send_cmd(rtsx, 3, 0, SD_RSP_TYPE_R6, rsp);         // CMD3
    if (ret) return ret;
    rtsx->rca = (rsp[0] << 8) | rsp[1];                        // RCA в старших 16 битах

    sd_send_cmd(rtsx, 9, (u32)rtsx->rca << 16, SD_RSP_TYPE_R2, rsp); // CMD9 CSD
    u8 csd_struct = (rsp[0] >> 6) & 0x03;

    if (csd_struct == 1)
    {
        /* CSD v2 — SDHC/SDXC, адресация блоками */
        u32 c_size = ((u32)(rsp[7] & 0x3F) << 16) | ((u32)rsp[8] << 8) | rsp[9];
        rtsx->sectors = (c_size + 1) * 1024;      /* (C_SIZE+1) * 512КБ / 512Б */
    }
    else
    {
        /* CSD v1 — SDSC, адресация байтами */
        u8  read_bl_len = rsp[5] & 0x0F;
        u32 c_size      = ((u32)(rsp[6] & 0x03) << 10) | ((u32)rsp[7] << 2) | (rsp[8] >> 6);
        u8  c_size_mult = ((rsp[9] & 0x03) << 1) | (rsp[10] >> 7);
        u32 blocknr = (c_size + 1) << (c_size_mult + 2);
        u32 block_len = 1u << read_bl_len;
        rtsx->sectors = (blocknr * block_len) >> 9;   /* байты / 512 */
    }
    dprintf(1, "rtsx: SD %u sectors (%u MiB)\n", rtsx->sectors, rtsx->sectors >> 11);

    sd_send_cmd(rtsx, 7, (u32)rtsx->rca << 16, SD_RSP_TYPE_R1b, rsp); // CMD7 select
    return 0;
}
static int sd_read_block(struct rtsxdrive_s *rtsx, u32 blk, u8 * buf)
{
    int err = 0;
    u32 byte_cnt = 512;
    int timeout = 1000;
    u32 addr = rtsx->ccs ? blk : blk * 512;
    rtsx_usb_init_cmd(rtsx);
    rtsx_usb_add_cmd(rtsx, WRITE_REG_CMD,SD_CMD1, 0xFF, (u8)(addr >> 24));
    rtsx_usb_add_cmd(rtsx, WRITE_REG_CMD, SD_CMD2, 0xFF, (u8)(addr >> 16));
    rtsx_usb_add_cmd(rtsx, WRITE_REG_CMD, SD_CMD3, 0xFF, (u8)(addr >> 8));
    rtsx_usb_add_cmd(rtsx, WRITE_REG_CMD, SD_CMD4, 0xFF, (u8)addr);

    rtsx_usb_add_cmd(rtsx, WRITE_REG_CMD, SD_BYTE_CNT_L, 0xFF, (u8)byte_cnt);
    rtsx_usb_add_cmd(rtsx, WRITE_REG_CMD, SD_BYTE_CNT_H, 0xFF, (u8)(byte_cnt >> 8));
    rtsx_usb_add_cmd(rtsx, WRITE_REG_CMD, SD_BLOCK_CNT_L, 0xFF, 1);
    rtsx_usb_add_cmd(rtsx, WRITE_REG_CMD, SD_BLOCK_CNT_H, 0xFF, 0);
    rtsx_usb_add_cmd(rtsx, WRITE_REG_CMD, SD_CFG2, 0xFF,
                     SD_CALCULATE_CRC7 | SD_CHECK_CRC16 |
                         SD_NO_WAIT_BUSY_END | SD_CHECK_CRC7 | SD_RSP_LEN_6);
    rtsx_usb_add_cmd(rtsx, WRITE_REG_CMD, SD_TRANSFER, 0xFF,
                     SD_TM_NORMAL_READ | SD_TRANSFER_START);
    rtsx_usb_add_cmd(rtsx, CHECK_REG_CMD, SD_TRANSFER,
                     SD_TRANSFER_END, SD_TRANSFER_END);
    err = rtsx_usb_send_cmd(rtsx, MODE_CR, timeout);
    if (err)
        return err;
    err = rtsx_usb_get_rsp(rtsx, 1, timeout);
    if (err || (rtsx->rsp_buf[0] & SD_TRANSFER_ERR))
        return -1;

    return rtsx_usb_read_ppbuf(rtsx, buf, byte_cnt);
    return 0;
}
int usb_rtsx_process_op(struct disk_op_s *op)
{
    struct rtsxdrive_s *drive = container_of(op->drive_fl, struct rtsxdrive_s, drive);
    switch (op->command) {
    case CMD_READ: {
        u8 *buf = op->buf_fl;
        u16 i;
        for (i = 0; i < op->count; i++) {
            if (sd_read_block(drive, op->lba + i, buf + i * 512))
                return DISK_RET_EBADTRACK;
        }
        return DISK_RET_SUCCESS;
    }
    case CMD_VERIFY:
        return DISK_RET_SUCCESS;        // no-op
    default:
        return DISK_RET_EPARAM;
    }
}
/****************************************************************
 * SeaBIOS block interface
 ****************************************************************/

// Block operation dispatch — called by block.c for this drive type.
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
    if(sd_card_init(drive))
        goto fail;
    //   4. fill struct rtsxdrive_s, set drive.blksize = 512, drive.sectors
    drive->drive.type = DTYPE_RTSX;
    drive->drive.blksize = 512;
    drive->drive.sectors = drive->sectors;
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

void rtsx_usb_add_cmd(struct rtsxdrive_s *rstx, unsigned char cmd_type, unsigned int reg_addr, unsigned char mask, unsigned char data)
{
    int i = 0;
    if (rstx->cmd_idx < (IOBUF_SIZE - CMD_OFFSET) / 4)
    {
        i = CMD_OFFSET + rstx->cmd_idx * 4;
        rstx->cmd_buf[i++] = ((cmd_type & 0x03) << 6) | (unsigned char)((reg_addr >> 8) & 0x3F);
        rstx->cmd_buf[i++] = (unsigned char)reg_addr;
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
int rtsx_usb_send_cmd(struct rtsxdrive_s *rtsx, unsigned char flag, int timeout)
{
    int ret;

    rtsx->cmd_buf[CNT_H] = (unsigned char)(rtsx->cmd_idx >> 8);
    rtsx->cmd_buf[CNT_L] = (unsigned char)(rtsx->cmd_idx);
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
int rtsx_usb_ep0_write_register(struct rtsxdrive_s *rtsx, unsigned int addr, unsigned char mask, unsigned char data)
{
    struct usb_ctrlrequest req;
    unsigned int a = addr | (EP0_WRITE_REG_CMD << EP0_OP_SHIFT);
    req.bRequestType = USB_DIR_OUT|USB_TYPE_VENDOR|USB_RECIP_DEVICE;
    req.bRequest = RTSX_USB_REQ_REG_OP;
    req.wValue = (unsigned int)((a << 8) | (a >> 8));
    req.wIndex = mask | (data << 8);
    req.wLength = 0;
    int ret = usb_send_default_control(rtsx->pusb_dev->defpipe, &req, NULL);
    return ret;
}
int rtsx_usb_ep0_read_register(struct rtsxdrive_s *rtsx, unsigned int addr, unsigned char *data)
{
    struct usb_ctrlrequest req;
    unsigned int a = addr | (EP0_READ_REG_CMD << EP0_OP_SHIFT);
    req.bRequestType = USB_DIR_IN|USB_TYPE_VENDOR|USB_RECIP_DEVICE;
    req.bRequest = RTSX_USB_REQ_REG_OP;
    req.wValue = (unsigned int)((a << 8) | (a >> 8));
    req.wIndex = 0;
    req.wLength = 1;
    int ret = usb_send_default_control(rtsx->pusb_dev->defpipe,&req, data);
    return ret;
}
static void rtsx_usb_clear_fsm_err(struct rtsxdrive_s *rtsx)
{
    rtsx_usb_ep0_write_register(rtsx, SFSM_ED, 0xf8, 0xf8);
}
int rtsx_usb_write_register(struct rtsxdrive_s *rtsx, unsigned int addr, unsigned char mask, unsigned char data)
{
    rtsx_usb_init_cmd(rtsx);
    rtsx_usb_add_cmd(rtsx, WRITE_REG_CMD, addr, mask, data);
    return rtsx_usb_send_cmd(rtsx, MODE_C, 100);
}
int rtsx_usb_read_register(struct rtsxdrive_s *rtsx, unsigned int addr, unsigned char *data)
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
static int rtsx_usb_write_phy_register(struct rtsxdrive_s *rtsx, unsigned char addr, unsigned char val)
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
    unsigned char val;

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
    unsigned char val;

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
