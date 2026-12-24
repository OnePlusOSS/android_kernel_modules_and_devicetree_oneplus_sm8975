/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef __LINUX_OTS_TP_H__
#define __LINUX_OTS_TP_H__

#include <linux/types.h>
#include <linux/mutex.h>
#include <linux/miscdevice.h>

struct bus_operations;

/*
 * Register map: physical addr = reg_base + offset (ots_board_data_init at probe).
 * Single base keeps offsets non-uniform in source.
 */
#define OTS_REG_MAP_BASE	0xD800U

#define OTS_REG_OFF_DEV_RST	0x0008U
#define OTS_REG_OFF_MODE_SNAP	0x2814U
#define OTS_REG_OFF_ROM_INFO	0x2870U
#define OTS_REG_OFF_CMD		0x2974U
#define OTS_REG_OFF_GEST	0x2B08U
#define OTS_REG_OFF_FRAME	0x2C00U

/* MUX frame header */
#define MUX_HEAD_LEN		16
#define MUX_HDR_MARK_IDX	0
#define FRAME_HEAD_MARK		0x80
#define MUX_LEGACY_CSUM_LEN	14
#define MUX_LEGACY_LEN_LO_IDX	6
#define MUX_LEGACY_LEN_HI_IDX	7
#define MUX_LEGACY_STAT_IDX	9
#define MUX_V2_LEN_LO_IDX	3
#define MUX_V2_LEN_HI_IDX	4
#define MUX_V2_STAT_IDX		7

#define MUX_LEGACY_STAT_UPLINK	0x10
#define MUX_LEGACY_STAT_RESET	0x80
#define MUX_V2_STAT_RESET	0x01

#define DEFAULT_MAX_READ_LEN 4096
enum ots_mux_proto {
	MUX_PROTO_UNDEF = 0,
	MUX_PROTO_LEGACY = 1,
	MUX_PROTO_V2 = 2,
};

enum ots_frame_flag {
	FRAME_FLAG_NONE = 0,
	FRAME_FLAG_RESET = 1,
	FRAME_FLAG_UPLINK = 2,
};

enum ots_csum_mode {
	CSUM_BE = 0,
	CSUM_LE = 1,
};

/* SPI transfer layout */
#define SPI_DIR_TAG_LEN		1
#define SPI_ADDR_LEN		4
#define SPI_READ_PAD_LEN	4
#define SPI_READ_HDR_LEN	(SPI_DIR_TAG_LEN + SPI_ADDR_LEN + SPI_READ_PAD_LEN)
#define SPI_WRITE_HDR_LEN	(SPI_DIR_TAG_LEN + SPI_ADDR_LEN)

enum ots_spi_dir {
	SPI_DIR_WRITE = 0xF0,
	SPI_DIR_READ = 0xF1,
};

#define BUS_PAGE_SIZE		(8 * 1024 + 16)
#define SHIFT_8			8

/* Gesture-mode IRQ status (ges buffer byte0) */
#define GEST_MODE_IRQ_MASK	0x20

/* Reset event packet in ges buffer */
#define RESET_GES_READ_BYTES	8

enum ots_reset_rpt_code {
	RESET_RPT_ERR_FAIL = 0x04,
	RESET_RPT_WDT_FAIL = 0x08,
};

#define RESET_EVT_HDR0		0x40
#define RESET_EVT_CMD		0x06
#define RESET_EVT_SKIP		0x01

/* Gesture packet layout */
#define GEST_HDR_BYTES		8
#define GEST_PKT_BYTES		42
#define GEST_FP_ERR_BYTES	18

enum ots_cmd_ack {
	ACK_UNKNOWN = 0x00,
	ACK_OVERFLOW = 0x01,
	ACK_CSUM_BAD = 0x02,
	ACK_BUSY = 0x04,
	ACK_OK = 0x80,
	ACK_IDLE = 0xFF,
};

#define ACK_DRV_FAIL		(-1)

/* Power-off sequence (ms) */
#define PWR_OFF_RST_MS		5
#define PWR_OFF_AVDD_MS		10
#define PWR_OFF_VDDI_MS		10
#define PWR_OFF_BUS_MS		20

enum ots_gest_cmd {
	GEST_CMD_EN = 0xA6,
	GEST_CMD_DIS = 0xA7,
};

#define GEST_MASK_ALL		0xFFFFFFFFU

/* Gesture report bytes from firmware */
enum ots_gest_rpt {
	GEST_RPT_LETTER_A = 0x40,
	GEST_RPT_DBL_SWIPE = 0x48,
	GEST_RPT_SGL_TAP = 0x4C,
	GEST_RPT_FP_DOWN = 0x46,
	GEST_RPT_FP_UP = 0x55,
	GEST_RPT_VEE_LF = 0x3E,
	GEST_RPT_VEE_RT = 0x63,
	GEST_RPT_LETTER_E = 0x65,
	GEST_RPT_LETTER_F = 0x66,
	GEST_RPT_CIRCLE = 0x6F,
	GEST_RPT_M = 0x6D,
	GEST_RPT_W = 0x77,
	GEST_RPT_VEE_UP = 0x76,
	GEST_RPT_VEE_DN = 0x5E,
	GEST_RPT_SWIPE_U2D = 0xAB,
	GEST_RPT_SWIPE_D2U = 0xBA,
	GEST_RPT_SWIPE_L2R = 0xAA,
	GEST_RPT_SWIPE_R2L = 0xBB,
	GEST_RPT_DBL_TAP = 0xCC,
	GEST_RPT_PEN_DET = 0xDD,
};

enum ots_fp_gest_rpt {
	FP_RPT_AREA_SMALL = 0x41,
	FP_RPT_AREA_LARGE = 0x42,
	FP_RPT_RELEASE_HOLD = 0x44,
	FP_RPT_ERR_REPORT = 0x80,
	FP_RPT_EARLY_DOWN = 0x81,
};

enum ots_fp_err_code {
	FP_ERR_DOWN_BEFORE_FP_ENABLE = 0,
	FP_ERR_AREA_NOT_MATCH = 0x01,
	FP_ERR_FOREIGN_ON_NON_FP_ZONE = 0x02,
	FP_ERR_OUT_MOVE_IN = 0x04,
	FP_ERR_X_Y_NOT_MATCH = 0x08,
};

#define SENS_ID_DEFAULT		255
#define SENS_ID_INVALID		0

struct ots_board_data {
	u32 reg_base;
	u32 frame_addr;
	u32 ges_addr;
	u32 cmd_addr;
	u32 mode_snap_addr;
	u32 rom_info_addr;
	u32 dev_rst_addr;
};

struct ots_core {
	struct mutex bus_mutex;
	u8 *bus_tx_buf;
	u8 *bus_rx_buf;
	struct bus_operations *bus_ops;
	const struct ots_hw_bus_ops *hw_ops;
	struct ots_board_data board_data;
	struct miscdevice tool_misc_dev;
	char tool_misc_dev_name[32];
	u8 protocol_type;
	u32 frame_len;
	u8 read_data[DEFAULT_MAX_READ_LEN];
};

struct ots_hw_bus_ops {
	int (*read)(struct ots_core *ts, u32 addr, u8 *data, u32 len);
	int (*write)(struct ots_core *ts, u32 addr, u8 *data, u32 len);
	int (*send_cmd)(struct ots_core *ts, u8 cmd, u16 data);
	int (*reset)(struct ots_core *ts, u32 delay_ms);
};

int ots_misc_dev_register(struct ots_core *core);
void ots_misc_dev_unregister(struct ots_core *core);

int ots_bus_reg_read(struct ots_core *ts, u32 addr, u8 *data, u32 len);
int ots_bus_reg_write(struct ots_core *ts, u32 addr, u8 *data, u32 len);
u16 ots_bus_checksum_le(u8 *data, u32 size, enum ots_csum_mode mode);

void ots_hw_power_off(struct ots_core *ts);

#endif /* __LINUX_OTS_TP_H__ */
