// SPDX-License-Identifier: GPL-2.0-only
#include <linux/module.h>
#include <linux/init.h>
#include <linux/of.h>
#include <linux/of_device.h>
#include <linux/version.h>
#include <linux/vmalloc.h>

#include "ots_tp.h"
#include "../../../hbp_core.h"
#include "../../../hbp_spi.h"
#include "../../../utils/debug.h"
#include "../../chips_healthinfo_report.h"

#define OTS_DRIVER_NAME		"oplus_t_series"
#define OTS_KO_VERSION		"v5.0.0.2"

#define GEST_MODE_TAG		"GEST"
#define GEST_ENT_FP_ERR		0x01

struct ots_gest_entry {
	u8 code;
	enum gesture_type hbp_type;
	const char *health;
	u8 flags;
};

static const struct ots_gest_entry gest_entries[] = {
	{ GEST_RPT_DBL_TAP, DoubleTap, NULL, 0 },
	{ GEST_RPT_VEE_RT, RightVee, NULL, 0 },
	{ GEST_RPT_M, Mgestrue, NULL, 0 },
	{ GEST_RPT_VEE_UP, UpVee, NULL, 0 },
	{ GEST_RPT_VEE_DN, DownVee, NULL, 0 },
	{ GEST_RPT_VEE_LF, LeftVee, NULL, 0 },
	{ GEST_RPT_W, Wgestrue, NULL, 0 },
	{ GEST_RPT_CIRCLE, Circle, NULL, 0 },
	{ GEST_RPT_SWIPE_R2L, Right2LeftSwip, NULL, 0 },
	{ GEST_RPT_SWIPE_L2R, Left2RightSwip, NULL, 0 },
	{ GEST_RPT_SWIPE_D2U, SwipeUp, NULL, 0 },
	{ GEST_RPT_SWIPE_U2D, Up2DownSwip, NULL, 0 },
	{ GEST_RPT_FP_DOWN, FingerprintDown, NULL, 0 },
	{ GEST_RPT_FP_UP, FingerprintUp, NULL, 0 },
	{ GEST_RPT_SGL_TAP, SingleTap, NULL, 0 },
	{ GEST_RPT_DBL_SWIPE, DoubleSwip, NULL, 0 },
	{ FP_RPT_AREA_SMALL, FP_GESTURE_HOLD, FP_GRIP_SMALL_AREA_CNT, 0 },
	{ FP_RPT_AREA_LARGE, FP_GESTURE_HOLD, FP_GRIP_BIG_AREA_CNT, 0 },
	{ FP_RPT_RELEASE_HOLD, FP_GESTURE_RELEASE, FP_GRIP_RELEASE_CNT, 0 },
	{ FP_RPT_EARLY_DOWN, FingerprintEarlyDown, FP_GRIP_RELEASE_CNT, 0 },
	{ FP_RPT_ERR_REPORT, UnknownGesture, NULL, GEST_ENT_FP_ERR },
	{ GEST_RPT_PEN_DET, PenDetect, NULL, 0 },
};

#pragma pack(push, 1)
struct ots_thp_cmd_frame {
	union {
		struct {
			u8 state;
			u8 ack;
			u8 len;
			u8 cmd;
			u8 data[2];
			u16 checksum;
		};
		u8 buf[8];
	};
};

struct ots_chip_rominfo {
	u8 rom_pid[6];
	u8 rom_vid[3];
	u8 rom_vid_reserved;
	u8 patch_pid[8];
	u8 patch_vid[4];
	u8 patch_vid_reserved;
	u8 sensor_id;
	u8 reserved[2];
	u16 checksum;
};
#pragma pack(pop)

static void ots_board_data_init(struct ots_core *ts)
{
	struct ots_board_data *bd = &ts->board_data;

	bd->reg_base = OTS_REG_MAP_BASE;
	bd->dev_rst_addr = bd->reg_base + OTS_REG_OFF_DEV_RST;
	bd->mode_snap_addr = bd->reg_base + OTS_REG_OFF_MODE_SNAP;
	bd->rom_info_addr = bd->reg_base + OTS_REG_OFF_ROM_INFO;
	bd->cmd_addr = bd->reg_base + OTS_REG_OFF_CMD;
	bd->ges_addr = bd->reg_base + OTS_REG_OFF_GEST;
	bd->frame_addr = bd->reg_base + OTS_REG_OFF_FRAME;
}

void ots_hw_power_off(struct ots_core *ts)
{
	hbp_dev_power_type_ctrl(ts, POWER_RESET, false);
	msleep(PWR_OFF_RST_MS);
	hbp_dev_power_type_ctrl(ts, POWER_AVDD, false);
	msleep(PWR_OFF_AVDD_MS);
	hbp_dev_power_type_ctrl(ts, POWER_VDDI, false);
	msleep(PWR_OFF_VDDI_MS);
	hbp_dev_power_type_ctrl(ts, POWER_BUS, false);
	msleep(PWR_OFF_BUS_MS);
}

static int ots_chip_enable_hbp_mode(void *priv, bool en)
{
	return 0;
}

static int ots_get_frame_data_offset(struct ots_core *ts, u32 *offset)
{
	u32 ges_addr = ts->board_data.ges_addr;
	u32 frame_addr = ts->board_data.frame_addr;

	if (frame_addr < ges_addr) {
		hbp_err("invalid reg map: frame 0x%x < ges 0x%x\n",
			frame_addr, ges_addr);
		return -EINVAL;
	}

	*offset = frame_addr - ges_addr;
	if (*offset >= sizeof(ts->read_data)) {
		hbp_err("frame offset %u exceeds read buffer %zu\n",
			*offset, sizeof(ts->read_data));
		return -EINVAL;
	}

	return 0;
}

static int ots_chip_get_irq_reason(void *priv, enum irq_reason *reason)
{
	struct ots_core *ts = priv;
	u32 ges_addr = ts->board_data.ges_addr;
	u8 *ges_data;
	u8 *frame_data;
	u32 offset;
	int ret;

	*reason = IRQ_REASON_NORMAL;

	ret = ots_get_frame_data_offset(ts, &offset);
	if (ret < 0)
		return ret;

	if (ts->frame_len == 0) {
		u16 len;
		ret = ots_bus_reg_read(ts, ges_addr, ts->read_data, sizeof(ts->read_data));
		if (ret < 0)
			return ret;
		frame_data = ts->read_data + offset;
		if (frame_data[MUX_HDR_MARK_IDX] != FRAME_HEAD_MARK)
			return -1;
		if (ots_bus_checksum_le(frame_data, MUX_HEAD_LEN, CSUM_LE)) {
			hbp_err("invalid frame head: %*ph\n", MUX_HEAD_LEN, frame_data);
			return -1;
		}
		len = (frame_data[MUX_V2_LEN_HI_IDX] << SHIFT_8) |
				frame_data[MUX_V2_LEN_LO_IDX];
		if (len == 0 || len > sizeof(ts->read_data) - offset) {
			hbp_err("invalid frame len: %u\n", len);
			return -1;
		}
		ts->frame_len = len;
	} else {
		ret = ots_bus_reg_read(ts, ges_addr, ts->read_data, ts->frame_len + offset);
		if (ret < 0)
			return ret;
		ges_data = ts->read_data;
		frame_data = ts->read_data + offset;
		if (ges_data[0] == RESET_EVT_HDR0 && ges_data[2] == RESET_EVT_CMD && ges_data[3] != RESET_EVT_SKIP) {
			u8 val = 0;
			ots_bus_reg_write(ts, ges_addr, &val, 1);

			if (ges_data[3] == RESET_RPT_ERR_FAIL)
				hbp_dev_healthinfo_report(ts, CHIPS_REPORT_RESET_ERROR_FAIL);
			else if (ges_data[3] == RESET_RPT_WDT_FAIL)
				hbp_dev_healthinfo_report(ts, CHIPS_REPORT_RESET_WATCHDOG_FAIL);

			hbp_err("tp reset, type 0x%02x\n", ges_data[3]);
			*reason = IRQ_REASON_RESET_WDT;
			return 0;
		}

		if (frame_data[MUX_HDR_MARK_IDX] == FRAME_HEAD_MARK &&
		    (frame_data[MUX_V2_STAT_IDX] & 0x10)) {
			if ((ges_data[0] & GEST_MODE_IRQ_MASK) == 0)
				*reason = IRQ_REASON_GESTURE_DIFF;
		}
	}

	return 0;
}

static void ots_gest_fp_err_report(struct ots_core *ts, u8 *data, u32 len)
{
	u8 err_type;

	if (!data) {
		hbp_info("Error: null pointer input\n");
		return;
	}
	if (len < GEST_FP_ERR_BYTES) {
		hbp_info("Error: insufficient data length (%d), need at least GEST_FP_ERR_BYTES bytes\n", len);
		return;
	}

	err_type = data[8];
	switch (err_type) {
	case FP_ERR_AREA_NOT_MATCH:
		hbp_dev_healthinfo_report(ts, CHIPS_REPORT_FP_AREA_NOT_MATCH);
		hbp_info("TP_FP_ERROR_REPORT:area size: 0x%x\n", data[9]);
		hbp_info("TP_FP_ERROR_REPORT:FINGERPRINT_AREA_NOT_MATCH\n");
		break;
	case FP_ERR_FOREIGN_ON_NON_FP_ZONE:
		hbp_dev_healthinfo_report(ts, CHIPS_REPORT_FP_ANOTHER_ON_NON_FP);
		hbp_info("TP_FP_ERROR_REPORT:x:0x%x,y:0x%x\n",
			(data[11] << 8) + data[10], (data[13] << 8) + data[12]);
		hbp_info("TP_FP_ERROR_REPORT:ANOTHER_FINGER_ON_NON_FP_ZONE\n");
		break;
	case FP_ERR_X_Y_NOT_MATCH:
		hbp_dev_healthinfo_report(ts, CHIPS_REPORT_FP_XY_NOT_MATCH);
		hbp_info("TP_FP_ERROR_REPORT:x:0x%x,y:0x%x\n",
			(data[15] << 8) + data[14], (data[17] << 8) + data[16]);
		hbp_info("TP_FP_ERROR_REPORT:FINGERPRINT_X_Y_NOT_MATCH\n");
		break;
	case FP_ERR_OUT_MOVE_IN:
		hbp_dev_healthinfo_report(ts, CHIPS_REPORT_FP_OUT_MOVE_IN);
		hbp_info("TP_FP_ERROR_REPORT:FINGERPRINT_OUT_MOVE_IN\n");
		break;
	default:
		hbp_info("TP_FP_ERROR_REPORT:unknown fingerprint error type: 0x%02x\n",
			err_type);
		break;
	}
}

static bool ots_gest_lookup(struct ots_core *ts, u8 code, u8 *pkt,
			    struct gesture_info *gesture)
{
	unsigned int i;

	for (i = 0; i < ARRAY_SIZE(gest_entries); i++) {
		if (gest_entries[i].code != code)
			continue;

		if (gest_entries[i].flags & GEST_ENT_FP_ERR)
			ots_gest_fp_err_report(ts, pkt, GEST_PKT_BYTES);

		if (gest_entries[i].health)
			hbp_dev_healthinfo_report(ts,
				(char *)gest_entries[i].health);

		gesture->type = gest_entries[i].hbp_type;
		return true;
	}

	hbp_err("unsupported gesture type: 0x%02x\n", code);
	hbp_dev_healthinfo_report(ts, CHIPS_REPORT_GESTURE_UNKNOWN_TYPE);
	return false;
}

static int ots_chip_get_gesture(void *priv, struct gesture_info *gesture)
{
	struct ots_core *ts = priv;
	u32 ges_addr = ts->board_data.ges_addr;
	u8 buf[GEST_PKT_BYTES];
	u8 sync_clear = 0;
	u8 *coord;
	u8 type;

	if (!priv || !gesture)
		return -EINVAL;

	memcpy(buf, ts->read_data, sizeof(buf));
	coord = &buf[GEST_HDR_BYTES];

	if (!buf[0]) {
		hbp_err("invalid gesture head[0]\n");
		hbp_dev_healthinfo_report(ts, CHIPS_REPORT_GESTURE_INVALID_HEAD);
		return -EINVAL;
	}

	ots_bus_reg_write(ts, ges_addr, &sync_clear, 1);

	if (ots_bus_checksum_le(buf, GEST_HDR_BYTES, CSUM_LE) ||
	    ots_bus_checksum_le(&buf[GEST_HDR_BYTES],
				GEST_PKT_BYTES - GEST_HDR_BYTES, CSUM_LE)) {
		hbp_err("gesture checksum error: %*ph\n", GEST_PKT_BYTES, buf);
		hbp_dev_healthinfo_report(ts, CHIPS_REPORT_GESTURE_CHECKSUM_FAIL);
		return -EINVAL;
	}

	type = buf[4];
	hbp_info("gesture type: 0x%02x\n", type);
	ots_gest_lookup(ts, type, buf, gesture);

	gesture->Point_start.x = le16_to_cpup((__le16 *)coord);
	gesture->Point_start.y = le16_to_cpup((__le16 *)(coord + 2));
	gesture->Point_end.x = le16_to_cpup((__le16 *)(coord + 4));
	gesture->Point_end.y = le16_to_cpup((__le16 *)(coord + 6));
	gesture->Point_1st.x = le16_to_cpup((__le16 *)(coord + 16));
	gesture->Point_1st.y = le16_to_cpup((__le16 *)(coord + 18));
	gesture->Point_2nd.x = le16_to_cpup((__le16 *)(coord + 20));
	gesture->Point_2nd.y = le16_to_cpup((__le16 *)(coord + 22));
	gesture->Point_3rd.x = le16_to_cpup((__le16 *)(coord + 24));
	gesture->Point_3rd.y = le16_to_cpup((__le16 *)(coord + 26));
	gesture->Point_4th.x = le16_to_cpup((__le16 *)(coord + 28));
	gesture->Point_4th.y = le16_to_cpup((__le16 *)(coord + 30));

	return 0;
}

static int ots_chip_get_touch_points(void *priv, struct point_info *points)
{
	return 0;
}

static int ots_spi_sync(void *priv, char *tx, int32_t tx_len, char *rx, int32_t rx_len)
{
	struct ots_core *ts = priv;

	return ts->bus_ops->spi_sync(ts->bus_ops, tx, tx_len, rx, rx_len);
}

static int ots_chip_get_frame(void *priv, u8 *raw, u32 rawsize)
{
	struct ots_core *ts = priv;
	u32 offset;
	u8 *frame_data;
	int ret;

	if (!raw)
		return -EINVAL;

	ret = ots_get_frame_data_offset(ts, &offset);
	if (ret < 0)
		return ret;

	frame_data = ts->read_data + offset;

	if (!ts->frame_len || ts->frame_len > rawsize) {
		hbp_err("invalid frame len: %u\n", ts->frame_len);
		return -EINVAL;
	}

	if (frame_data[MUX_HDR_MARK_IDX] != FRAME_HEAD_MARK) {
		hbp_err("invalid frame head[0]: 0x%02x\n", frame_data[MUX_HDR_MARK_IDX]);
		return -EINVAL;
	}

	if (ots_bus_checksum_le(frame_data, MUX_HEAD_LEN, CSUM_LE)) {
		hbp_err("frame head checksum error: %*ph\n", MUX_HEAD_LEN, frame_data);
		hbp_dev_healthinfo_report(ts, CHIPS_REPORT_FRAME_CHECKSUM_FAIL);
		return -EINVAL;
	}

	memcpy(raw, frame_data, ts->frame_len);
	return 0;
}

static struct dev_operations ots_ops = {
	.spi_sync = ots_spi_sync,
	.get_frame = ots_chip_get_frame,
	.get_gesture = ots_chip_get_gesture,
	.get_touch_points = ots_chip_get_touch_points,
	.get_irq_reason = ots_chip_get_irq_reason,
	.enable_hbp_mode = ots_chip_enable_hbp_mode,
};

static const struct ots_hw_bus_ops hw_spi_ops = {
	.read = ots_bus_reg_read,
	.write = ots_bus_reg_write,
};

static void ots_dev_free(struct ots_core *ts)
{
	if (!ts)
		return;

	if (ts->bus_rx_buf) {
		vfree(ts->bus_rx_buf);
		ts->bus_rx_buf = NULL;
	}
	if (ts->bus_tx_buf) {
		vfree(ts->bus_tx_buf);
		ts->bus_tx_buf = NULL;
	}
	kfree(ts);
}

static int ots_dev_probe(struct platform_device *pdev)
{
	struct ots_core *ts;
	struct chip_info info;
	int ret;
	bool hbp_registered = false;

	hbp_info("probe start, version %s\n", OTS_KO_VERSION);
	if (!match_from_cmdline(&pdev->dev, &info))
		return -ENODEV;

	ts = kzalloc(sizeof(*ts), GFP_KERNEL);
	if (!ts)
		return -ENOMEM;

	mutex_init(&ts->bus_mutex);
	ts->bus_rx_buf = vzalloc(BUS_PAGE_SIZE);
	ts->bus_tx_buf = vzalloc(BUS_PAGE_SIZE);
	if (!ts->bus_tx_buf || !ts->bus_rx_buf) {
		ret = -ENOMEM;
		goto err_exit;
	}

	ts->hw_ops = &hw_spi_ops;
	ots_board_data_init(ts);
	platform_set_drvdata(pdev, ts);

	ret = hbp_register_devices(ts, &pdev->dev, &ots_ops, &info, &ts->bus_ops);
	if (ret < 0) {
		hbp_err("register device failed: %s, %d\n", info.vendor, ret);
		hbp_dev_healthinfo_report(ts, CHIPS_REPORT_PROBE_REGISTER_FAIL);
		goto err_exit;
	}
	hbp_registered = true;

	ret = ots_misc_dev_register(ts);
	if (ret < 0)
		goto err_exit;

	hbp_info("probe done, ic %s\n", info.ic_name);
	return 0;

err_exit:
	if (hbp_registered)
		hbp_unregister_devices(ts);
	platform_set_drvdata(pdev, NULL);
	ots_dev_free(ts);
	return ret;
}

#if (LINUX_VERSION_CODE >= KERNEL_VERSION(6, 12, 0))
static void ots_dev_remove(struct platform_device *pdev)
#else
static int ots_dev_remove(struct platform_device *pdev)
#endif
{
	hbp_info("%s IN\n", __func__);
#if (LINUX_VERSION_CODE >= KERNEL_VERSION(6, 12, 0))
#else
	return 0;
#endif
}

static void ots_dev_shutdown(struct platform_device *pdev)
{
	struct ots_core *ts = platform_get_drvdata(pdev);

	if (!ts) {
		hbp_err("shutdown: core data is null\n");
		return;
	}

	hbp_info("%s shutdown\n", OTS_DRIVER_NAME);
	ots_hw_power_off(ts);
}

static const struct of_device_id ots_dt_match[] = {
	{.compatible = "oplus,t_series"},
	{ },
};

static struct platform_driver ots_platform_driver = {
	.probe = ots_dev_probe,
	.remove = ots_dev_remove,
	.shutdown = ots_dev_shutdown,
	.driver = {
		.name = OTS_DRIVER_NAME,
		.owner = THIS_MODULE,
		.of_match_table = of_match_ptr(ots_dt_match),
	},
};

static int __init ots_platform_init(void)
{
	return platform_driver_register(&ots_platform_driver);
}

static void __exit ots_platform_exit(void)
{
	platform_driver_unregister(&ots_platform_driver);
}

late_initcall(ots_platform_init);
module_exit(ots_platform_exit);

MODULE_DESCRIPTION("Oplus T-Series touch driver");
MODULE_LICENSE("GPL v2");
