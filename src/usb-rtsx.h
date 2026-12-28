// RTS5129 USB card-reader boot driver for SeaBIOS — header.
//
// This file may be distributed under the terms of the GNU LGPLv3 license.
#ifndef __USB_RTSX_H
#define __USB_RTSX_H
#define IOBUF_SIZE 1024
#define CHECK_PKG(ucr, pkg)	((ucr)->package == (pkg))
#define PACKET_TYPE 4
#define CNT_H 5
#define CNT_L 6
#define STAGE_FLAG 7
#define CMD_OFFSET 8
#define BATCH_CMD 0
#define STAGE_R 0x01
#define MODE_C 0
#define MODE_CR STAGE_R
#define READ_REG_CMD 0
#define WRITE_REG_CMD 1
#define CHECK_REG_CMD 2
#define EP0_OP_SHIFT 14
#define EP0_READ_REG_CMD 2
#define EP0_WRITE_REG_CMD 3
#define RTSX_USB_REQ_REG_OP 0x00
#define SSC_POWER_MASK          0x01
#define SSC_POWER_ON			0x00
#define CLK_CHANGE			0x80
#define HW_VER_MASK			0x0F
#define	CARD_SHARE_QFN24		0x00
#define CARD_SHARE_LQFP_SEL		0x04
#define	CARD_SHARE_XD			0x00
#define	CARD_SHARE_SD			0x01
#define	CARD_SHARE_MS			0x02
#define CARD_SHARE_MASK			0x03
#define RTS5179				0x02
#define NYET_EN				0x01
#define NYET_MSAK			0x01
#define XD_CD_DEGLITCH_EN		0x04
#define SD30_DRIVE_MASK			0x07
#define DRIVER_TYPE_D			0x01
#define SD20_DRIVE_MASK			0x03
#define EXTEND_DMA1_ASYNC_SIGNAL	0x02
#define XD_INT				0x10
#define MS_INT				0x08
#define SD_INT				0x04
#define MS_OCP_DETECT_EN		0x08
#define XTAL_FREE			0x80
#define CLK_MODE_MASK			0x03
#define CLK_MODE_NON_XTAL		0x01
#define LDO3318_PWR_MASK		0x0C
#define LDO_SUSPEND			0x08
#define FORCE_LDO_POWERB		0x60
#define FPDCTL				0xFC00
#define CLK_DIV				0xFC03
#define HW_VERSION			0xFC01
#define CARD_SHARE_MODE			0xFD51
#define CLK_MODE_MASK			0x03
#define CLK_MODE_12M_XTAL		0x00
#define CLK_MODE_NON_XTAL		0x01
#define CLK_MODE_24M_OSC		0x02
#define CLK_MODE_48M_OSC		0x03

/* CFG_MODE_1*/

#define SD30_DRIVE_MASK			0x07
#define SD20_DRIVE_MASK			0x03
#define DISABLE_SD_CD			0x08
#define DISABLE_MS_CD			0x10
#define DISABLE_XD_CD			0x20
#define SD_CD_DEGLITCH_EN		0x01
#define MS_CD_DEGLITCH_EN		0x02
#define XD_CD_DEGLITCH_EN		0x04
#define SYS_DUMMY0             0xFC30
#define CD_DEGLITCH_WIDTH		0xFC20
#define CD_DEGLITCH_EN			0xFC21
#define SD30_DRIVE_SEL			0xFD57
#define CARD_DRIVE_SEL			0xFD52
#define TUNE_SD18_MASK			0x1C
#define TUNE_SD18_1V7			0x00
#define TUNE_SD18_1V8			(0x01 << 2)
#define TUNE_SD18_1V9			(0x02 << 2)
#define TUNE_SD18_2V0			(0x03 << 2)
#define TUNE_SD18_2V7			(0x04 << 2)
#define TUNE_SD18_2V8			(0x05 << 2)
#define TUNE_SD18_2V9			(0x06 << 2)
#define TUNE_SD18_3V3			(0x07 << 2)
#define CARD_DMA1_CTL			0xFD5C
#define CARD_INT_PEND			0xFD71
#define CARD_PWR_CTL			0xFD7A
#define CARD_PULL_CTL1			0xFD60
#define CARD_PULL_CTL5			0xFD64
#define CARD_PULL_CTL6			0xFD65
#define OCPCTL				0xFD80
#define OCPPARA1			0xFD81
#define OCPPARA2			0xFD82
#define HS_VSTAIN			0xFE27
#define HS_VCONTROL			0xFE26
#define HS_VLOADM			0xFE28
#define QFN24			0
#define LQFP48			1
#define LDO_POWER_CFG			0xFD7B
#define CFG_MODE			0xFC0E
#define CFG_MODE_1			0xFC0F
#define SFSM_ED 0xFC04

struct usbdevice_s;
struct disk_op_s;
// Called from the USB enumeration path when an RTS5129 is found.
// Returns 0 on success, -1 if the device is not claimed.
int usb_rtsx_setup(struct usbdevice_s *usbdev);

// Block operation dispatch for an RTS5129-backed drive.
int usb_rtsx_process_op(struct disk_op_s *op);

#endif // __USB_RTSX_H
