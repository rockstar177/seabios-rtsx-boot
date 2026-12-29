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


/* CFG_MODE_1*/

#define DISABLE_SD_CD			0x08
#define DISABLE_MS_CD			0x10
#define DISABLE_XD_CD			0x20
#define SD_CD_DEGLITCH_EN		0x01
#define MS_CD_DEGLITCH_EN		0x02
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

#define SD_CMD0				0xFDA9
#define SD_CMD1				0xFDAA
#define SD_CMD2				0xFDAB
#define SD_CMD3				0xFDAC
#define SD_CMD4				0xFDAD
#define SD_CMD5				0xFDAE
#define SD_CFG1				0xFDA0
#define SD_CFG2				0xFDA1
#define SD_CFG3				0xFDA2
#define SD_STAT1			0xFDA3
#define SD_STAT2			0xFDA4
#define SD_BUS_STAT			0xFDA5
#define	SD_CLK_TOGGLE_EN       0x80
#define	SD_CLK_FORCE_STOP	    0x40
#define	SD_DAT3_STATUS		    0x10
#define	SD_DAT2_STATUS		    0x08
#define	SD_DAT1_STATUS		    0x04
#define	SD_DAT0_STATUS		    0x02
#define	SD_CMD_STATUS          0x01
#define	SD_TRANSFER_START		0x80
#define	SD_TRANSFER_END			0x40
#define SD_STAT_IDLE			0x20
#define	SD_TRANSFER_ERR			0x10
#define	SD_TM_CMD_RSP			0x08
#define	SD_TM_NORMAL_READ		0x0C
#define	SD_TM_AUTO_READ_3		0x05
#define	SD_TM_AUTO_READ_4		0x06
#define	SD_TM_AUTO_READ_1		0x0D
#define SD_BYTE_CNT_L			0xFDAF
#define SD_BYTE_CNT_H			0xFDB0
#define SD_BLOCK_CNT_L			0xFDB1
#define SD_BLOCK_CNT_H			0xFDB2
#define	SD_TM_AUTO_READ_2		0x0E
#define CARD_SELECT            0xFD5E
#define SD_MOD_SEL             2
#define CARD_CLK_EN            0xFD79
#define CARD_PWR_CTL			0xFD7A
#define SD_CLK_EN              0x04
#define CARD_OE                0xFD54
#define SD_OUTPUT_EN			0x04
#define CARD_DATA_SOURCE		0xFD5D
#define PINGPONG_BUFFER			0x01
#define POWER_ON               0x00
#define POWER_MASK             0x03
#define PARTIAL_POWER_ON		0x02
#define PPBUF_BASE2            0xFA00
#define	SD_RSP_TYPE_R0			0x04
#define	SD_RSP_TYPE_R1			0x01
#define	SD_RSP_TYPE_R1b			0x09
#define	SD_RSP_TYPE_R2			0x02
#define	SD_RSP_TYPE_R3			0x05
#define	SD_RSP_TYPE_R4			0x05
#define	SD_RSP_TYPE_R5			0x01
#define	SD_RSP_TYPE_R6			0x01
#define	SD_RSP_TYPE_R7			0x01
#define SD_CFG1                0xFDA0
#define	SD_BUS_WIDTH_1BIT		0x00
#define	SD_BUS_WIDTH_4BIT		0x01
#define SD_CLK_DIVIDE_0			0x00
#define	SD_CLK_DIVIDE_256		0xC0
#define	SD_CLK_DIVIDE_128		0x80
#define SD_CLK_DIVIDE_MASK		0xC0
#define SD_TRANSFER            0xFDB3
#define SD_CMD_STATE			0xFDB5
#define SD_DATA_STATE          0xFDB6
#define SSC_POWER_DOWN         0x01
#define LDO_ON                 0x00
#define SFSM_ED                0xFC04
#define SD_PAD_CTL 0xFDA6
#define SD_IO_USING_1V8 0x80
#define SD_IO_USING_3V3 0x7F
#define SD_NO_CHECK_CRC7 0x04
#define SD_CRC7_ERR 0x80
#define SF_HIGHCAPACITY (1<<1)
#define SCB_R48o 0x02
#define SC_APP_SEND_OP_COND ((41<<8) | SCB_R48o)
#define SC_SEND_OP_COND         ((1<<8) | SCB_R48o)
#define SR_OCR_CCS     (1<<30)
#define SR_OCR_NOTBUSY (1<<31)
#define SCB_R48  0x1a
#define SCB_R136 0x09
#define SC_SEND_CSD             ((9<<8) | SCB_R136)
#define SC_ALL_SEND_CID         ((2<<8) | SCB_R136)
#define SC_SEND_RELATIVE_ADDR   ((3<<8) | SCB_R48)
#define STAGE_DI    0x02
#define STAGE_DO    0x04
#define MODE_CDIR   (STAGE_R | STAGE_DI)
#define MODE_CDOR   (STAGE_R | STAGE_DO)
#define	SD_CALCULATE_CRC7		0x00
#define	SD_CHECK_CRC16			0x00
#define	SD_NO_WAIT_BUSY_END		0x00
#define	SD_CHECK_CRC7			0x00
#define	SD_RSP_LEN_6			0x01
#define SEQ_READ		1
#define RING_BUFFER 0x00
struct usbdevice_s;
struct disk_op_s;
// Called from the USB enumeration path when an RTS5129 is found.
// Returns 0 on success, -1 if the device is not claimed.
int usb_rtsx_setup(struct usbdevice_s *usbdev);

// Block operation dispatch for an RTS5129-backed drive.
int usb_rtsx_process_op(struct disk_op_s *op);

#endif // __USB_RTSX_H
