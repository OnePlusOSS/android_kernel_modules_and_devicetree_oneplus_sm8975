// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2020-2022 Oplus. All rights reserved.
 * New national standard wireless powerbank (RX) support.
 */

#define pr_fmt(fmt) "[wls_pb] " fmt

#include <linux/delay.h>
#include <linux/string.h>
#include <linux/kobject.h>
#include <linux/mutex.h>
#include <linux/time.h>
#include <oplus_chg.h>
#include <oplus_chg_wls.h>
#include <oplus_chg_wls_powerbank.h>
#include "monitor/oplus_chg_track.h"

struct oplus_chg_wls;

struct oplus_wls_pb_ctx {
	bool supported;
	struct oplus_chg_wls *wls_dev;
	struct oplus_wls_powerbank_info info;
	u8 first_recv_mask;
	/* F2 byte5[2:0], combined with F3 byte2[7:4] to form CHAR4 */
	u8 name_f2_tail3;
	u8 name_f3[4];
	/* last temp_level already reported; default  so first NORMAL 0x4F 85 is not a change */
	int last_track_temp_level;
	bool first_collect_track_done;
	bool session_track_done;
	int (*send_raw)(struct oplus_chg_wls *wls_dev, u8 msg[2], u8 data[3], int wait_time_s);
	int (*send_msg)(struct oplus_chg_wls *wls_dev, u8 msg, u8 data, int wait_time_s);
	int (*send_data)(struct oplus_chg_wls *wls_dev, u8 msg, u8 data[3], int wait_time_s);
};

static DEFINE_MUTEX(g_wls_pb_lock);
static struct oplus_wls_pb_ctx g_wls_pb;

bool oplus_wls_powerbank_is_supported(void)
{
	return g_wls_pb.supported;
}

void oplus_wls_powerbank_info_set_defaults(struct oplus_wls_powerbank_info *info)
{
	info->online = false;
	info->hw_id = WLS_PB_INVALID;
	info->dock_type = WLS_PB_INVALID;
	info->dock_soh = WLS_PB_INVALID;
	info->extended_hw_id = WLS_PB_INVALID;
	info->cycle_count = WLS_PB_INVALID;
	info->nominal_power = WLS_PB_INVALID;
	info->voltage_mv = WLS_PB_INVALID;
	strscpy(info->dock_brand, "-1", sizeof(info->dock_brand));
	strscpy(info->product_name, "-1", sizeof(info->product_name));
	info->temp_c = WLS_PB_INVALID;
	info->temp_level = WLS_PB_INVALID;
	info->soc = WLS_PB_INVALID;
}

static void oplus_wls_powerbank_log_node_update(const char *scene)
{
	const struct oplus_wls_powerbank_info *info = &g_wls_pb.info;

	chg_info("node update[%s]: online=%d hw_id=%d dock=%d extended_hw_id=%d cycle=%d dock_soh=%d nominal=%d voltage=%d temp=%d temp_level=%d soc=%d brand=%s product=%s mask=0x%x\n",
		 scene, info->online, info->hw_id, info->dock_type,
		 info->extended_hw_id, info->cycle_count, info->dock_soh, info->nominal_power,
		 info->voltage_mv, info->temp_c, info->temp_level, info->soc,
		 info->dock_brand, info->product_name, g_wls_pb.first_recv_mask);
}

/* pull model: sysfs show pulls a live snapshot via this getter */
int oplus_wls_powerbank_get_info(struct oplus_wls_powerbank_info *info)
{
	if (!info)
		return -EINVAL;

	mutex_lock(&g_wls_pb_lock);
	if (!g_wls_pb.supported) {
		mutex_unlock(&g_wls_pb_lock);
		return -ENODEV;
	}
	memmove(info, &g_wls_pb.info, sizeof(*info));
	mutex_unlock(&g_wls_pb_lock);

	return 0;
}

static bool oplus_wls_powerbank_rx_link_online(void)
{
	if (!g_wls_pb.wls_dev)
		return false;
	return oplus_chg_wls_pb_rx_link_online(g_wls_pb.wls_dev);
}

/* Clear first-recv mask and product-name F2/F3 assemble cache (re-collect after disconnect) */
static void oplus_wls_powerbank_reset_recv_state_locked(void)
{
	g_wls_pb.first_recv_mask = 0;
	g_wls_pb.name_f2_tail3 = 0;
	memset(g_wls_pb.name_f3, 0, sizeof(g_wls_pb.name_f3));
	g_wls_pb.last_track_temp_level = WLS_PB_INVALID;
	g_wls_pb.first_collect_track_done = false;
	g_wls_pb.session_track_done = false;
}

bool oplus_wls_powerbank_need_first_collect(struct oplus_chg_wls *wls_dev, u8 recv_bit)
{
	bool pending = false;

	if (!g_wls_pb.supported || !wls_dev || !recv_bit)
		return false;

	mutex_lock(&g_wls_pb_lock);
	if (g_wls_pb.wls_dev == wls_dev && oplus_wls_powerbank_rx_link_online())
		pending = ((g_wls_pb.first_recv_mask & recv_bit) != recv_bit);
	mutex_unlock(&g_wls_pb_lock);

	return pending;
}

static int oplus_wls_powerbank_track_dock_id(const struct oplus_wls_powerbank_info *info)
{
	if (!info || info->hw_id < 0 || info->extended_hw_id < 0)
		return WLS_PB_INVALID;

	/* same packing as wls-ext: (hw_id << 8) | extended_hw_id */
	return (info->hw_id << 8) | (info->extended_hw_id & 0xff);
}

static void oplus_wls_powerbank_track_emit_locked(const char *flag_reason)
{
	const struct oplus_wls_powerbank_info *info = &g_wls_pb.info;

	oplus_chg_track_upload_wls_powerbank_stat(
		flag_reason,
		info->product_name, info->dock_brand,
		info->dock_soh, info->cycle_count,
		info->temp_c, info->temp_level, info->soc,
		g_wls_pb.first_recv_mask,
		oplus_wls_powerbank_track_dock_id(info));
}

static void oplus_wls_powerbank_track_temp_locked(void)
{
	int level = g_wls_pb.info.temp_level;
	const char *flag = NULL;

	if (level == g_wls_pb.last_track_temp_level)
		return;
	if (level == WLS_PB_TEMP_LEVEL_LOW)
		flag = "WlsPbTempLow";
	else if (level == WLS_PB_TEMP_LEVEL_HIGH)
		flag = "WlsPbTempHigh";
	else if (level == WLS_PB_TEMP_LEVEL_NORMAL)
		g_wls_pb.last_track_temp_level = level;
	else
		return;

	if (!flag)
		return;

	oplus_wls_powerbank_track_emit_locked(flag);
	g_wls_pb.last_track_temp_level = level;
}

/* First-collect ASK round finished: always report once, distinguish complete vs incomplete. */
void oplus_wls_powerbank_track_first_collect(struct oplus_chg_wls *wls_dev)
{
	bool complete;

	if (!g_wls_pb.supported || !wls_dev)
		return;

	mutex_lock(&g_wls_pb_lock);
	if (g_wls_pb.wls_dev != wls_dev ||
	    g_wls_pb.info.hw_id != WLS_GB_POWERBANK_HW_ID ||
	    g_wls_pb.first_collect_track_done)
		goto out;

	complete = ((g_wls_pb.first_recv_mask & WLS_PB_RECV_ALL_FIRST) ==
		    WLS_PB_RECV_ALL_FIRST);
	if (complete) {
		chg_info("first collect complete, mask=0x%x, report WlsPbFirstCollectComplete\n",
			 g_wls_pb.first_recv_mask);
		oplus_wls_powerbank_track_emit_locked("WlsPbFirstCollectComplete");
	} else {
		chg_info("first collect incomplete, mask=0x%x expect=0x%lx, report WlsPbFirstCollectIncomplete\n",
			 g_wls_pb.first_recv_mask, WLS_PB_RECV_ALL_FIRST);
		oplus_wls_powerbank_track_emit_locked("WlsPbFirstCollectIncomplete");
	}
	g_wls_pb.first_collect_track_done = true;
out:
	mutex_unlock(&g_wls_pb_lock);
}

/* UI keep end / real disconnect: one session snapshot. */
static void oplus_wls_powerbank_track_session_locked(void)
{
	if (!g_wls_pb.info.online || g_wls_pb.session_track_done)
		return;

	oplus_wls_powerbank_track_emit_locked("WlsPbSession");
	g_wls_pb.session_track_done = true;
}

/* disconnect/deinit: clear cached data only; sysfs show pulls live snapshot on demand */
static void oplus_wls_powerbank_stop_locked(void)
{
	oplus_wls_powerbank_reset_recv_state_locked();
	oplus_wls_powerbank_info_set_defaults(&g_wls_pb.info);
}

/* §3.2 #1,#2: 0x4F F1 → hw_id, dock_type, extended_hw_id(byte2) */
static void pb_apply_dock_identify_values(struct oplus_wls_powerbank_info *info,
					  u8 hw_id, u8 dock_type, u8 extended_hw_id)
{
	info->hw_id = hw_id;
	info->dock_type = dock_type;
	info->extended_hw_id = extended_hw_id;
}

/* §3.2 #3,#4: 0x5F F1 → dock_soh(byte2), cycle_count(byte3~4) */
static void pb_apply_basic_info_fields(struct oplus_wls_powerbank_info *info, u8 data[3])
{
	info->dock_soh = data[0];
	info->cycle_count = (data[1] << 8) | data[2];
}

/* §3.2 #5: 0x48 A1 → 0x4F F1 payload byte3 */
static void pb_apply_nominal_power_field(struct oplus_wls_powerbank_info *info, u8 nominal_power)
{
	info->nominal_power = nominal_power;
}

/* §3.2 #6: 0x19 A4 → 0x3F F4 byte2~3 */
static void pb_apply_voltage_field(struct oplus_wls_powerbank_info *info, u16 voltage_mv)
{
	info->voltage_mv = voltage_mv;
}

/* §3.2 #7,#8: 0x4F 85 → temp_c (14-bit two's complement 0.1°C), temp_level([7:6]), soc */
static void pb_apply_temp_soc_values(struct oplus_wls_powerbank_info *info,
				     int temp_raw, u8 temp_level, u8 soc)
{
	info->temp_c = temp_raw / 10;
	info->temp_level = temp_level & 0x03;
	info->soc = soc;
}

/*
 * Spec §3.2 #10: product_name spans 0x5F F2 + 0x5F F3 (7-bit ASCII parts)
 *
 * F2 (19B2): data[0..3]=byte2..byte5
 *   byte2 Vendor_Name: raw 0x01/0x02/0x03 exposed as "1"/"2"/"3"; brand map in userspace
 *   CHAR1: byte3[7:1]
 *   CHAR2: byte3[0] + byte4[7:2]
 *   CHAR3: byte4[1:0] + byte5[7:3]
 *   CHAR4 high 3 bits: byte5[2:0] (combine with F3)
 *
 * F3 (19B3): data[0..3]=byte2..byte5
 *   CHAR4: F2.byte5[2:0] + F3.byte2[7:4]
 *   CHAR5: byte2[3:0] + byte3[7:5]
 *   CHAR6: byte3[4:0] + byte4[7:6]
 *   CHAR7: byte4[5:0] + byte5[7]
 *   CHAR8: byte5[6:0]
 */
static void pb_apply_dock_brand_from_byte2(struct oplus_wls_powerbank_info *info, u8 byte2)
{
	/* Kernel exposes Vendor_Name as digit string; brand mapping is done in userspace. */
	if (byte2 >= WLS_PB_VENDOR_ID_MIN && byte2 <= WLS_PB_VENDOR_ID_MAX) {
		info->dock_brand[0] = '0' + byte2;
		info->dock_brand[1] = '\0';
	} else {
		strscpy(info->dock_brand, "-1", sizeof(info->dock_brand));
	}
}

/*
 * BANKNAME is 7-bit ASCII; TX pads unused slots with 0xFF which unpack to 0x7F
 * (DEL). Drop DEL so product_name stays printable (e.g. "MPBV11" not "MPBV11??").
 */
static char pb_name_char_from_7bit(u8 c)
{
	if (c == 0x7F)
		return '\0';
	return (char)c;
}

static void pb_assemble_product_name_locked(struct oplus_wls_powerbank_info *info)
{
	u8 *f3 = g_wls_pb.name_f3;
	u8 c4, c5, c6, c7, c8;

	if ((g_wls_pb.first_recv_mask & WLS_PB_RECV_PRODUCT_NAME) != WLS_PB_RECV_PRODUCT_NAME)
		return;

	c4 = ((g_wls_pb.name_f2_tail3 & 0x07) << 4) | ((f3[0] >> 4) & 0x0f);
	c5 = ((f3[0] & 0x0f) << 3) | ((f3[1] >> 5) & 0x07);
	c6 = ((f3[1] & 0x1f) << 2) | ((f3[2] >> 6) & 0x03);
	c7 = ((f3[2] & 0x3f) << 1) | ((f3[3] >> 7) & 0x01);
	c8 = f3[3] & 0x7f;

	info->product_name[3] = pb_name_char_from_7bit(c4);
	info->product_name[4] = pb_name_char_from_7bit(c5);
	info->product_name[5] = pb_name_char_from_7bit(c6);
	info->product_name[6] = pb_name_char_from_7bit(c7);
	info->product_name[7] = pb_name_char_from_7bit(c8);
	info->product_name[8] = '\0';
}

static void pb_apply_product_name_f2(struct oplus_wls_powerbank_info *info, const u8 data[4])
{
	u8 b2 = data[0], b3 = data[1], b4 = data[2], b5 = data[3];
	u8 c1 = (b3 >> 1) & 0x7f;
	u8 c2 = ((b3 & 0x01) << 6) | ((b4 >> 2) & 0x3f);
	u8 c3 = ((b4 & 0x03) << 5) | ((b5 >> 3) & 0x1f);

	pb_apply_dock_brand_from_byte2(info, b2);
	g_wls_pb.name_f2_tail3 = b5 & 0x07;
	info->product_name[0] = pb_name_char_from_7bit(c1);
	info->product_name[1] = pb_name_char_from_7bit(c2);
	info->product_name[2] = pb_name_char_from_7bit(c3);
	/* CHAR4~8 pending F3; truncate to visible prefix until F3 arrives */
	if ((g_wls_pb.first_recv_mask & WLS_PB_RECV_PRODUCT_NAME_F3) == 0) {
		info->product_name[3] = '\0';
	} else {
		pb_assemble_product_name_locked(info);
	}
}

static void pb_apply_product_name_f3(struct oplus_wls_powerbank_info *info, const u8 data[4])
{
	memmove(g_wls_pb.name_f3, data, 4);
	pb_assemble_product_name_locked(info);
}

/* ---------- Protocol collect (active ASK) ---------- */
/* Use caller wls_dev for send; do not re-read g_wls_pb.wls_dev (may be NULL after deinit). */

void oplus_wls_powerbank_collect_model_cycle_count_info(struct oplus_chg_wls *wls_dev)
{
	u8 msg[2] = { WLS_CMD_HEAD_0X19, WLS_CMD_GET_ENCRYPT_DATA1 };
	u8 buf[3] = { 0 };

	if (!g_wls_pb.supported || !wls_dev ||
	    !oplus_wls_powerbank_need_first_collect(wls_dev, WLS_PB_RECV_BASIC))
		return;
	if (!g_wls_pb.send_raw || !oplus_chg_wls_pb_rx_link_online(wls_dev))
		return;

	(void)g_wls_pb.send_raw(wls_dev, msg, buf, 2);
}

void oplus_wls_powerbank_collect_product_name_info(struct oplus_chg_wls *wls_dev)
{
	u8 msg[2];
	u8 buf[3] = { 0 };
	u8 first_recv_mask;

	if (!g_wls_pb.supported || !wls_dev ||
	    !oplus_wls_powerbank_need_first_collect(wls_dev, WLS_PB_RECV_PRODUCT_NAME))
		return;
	if (!g_wls_pb.send_raw || !oplus_chg_wls_pb_rx_link_online(wls_dev))
		return;

	first_recv_mask = g_wls_pb.first_recv_mask;
	if ((first_recv_mask & WLS_PB_RECV_PRODUCT_NAME_F2) == 0) {
		msg[0] = WLS_CMD_HEAD_0X19;
		msg[1] = WLS_CMD_GET_ENCRYPT_DATA2;
		(void)g_wls_pb.send_raw(wls_dev, msg, buf, 2);
	}
	if ((first_recv_mask & WLS_PB_RECV_PRODUCT_NAME_F3) == 0) {
		msg[0] = WLS_CMD_HEAD_0X19;
		msg[1] = WLS_CMD_GET_ENCRYPT_DATA3;
		(void)g_wls_pb.send_raw(wls_dev, msg, buf, 2);
	}
}

void oplus_wls_powerbank_collect_voltage_info(struct oplus_chg_wls *wls_dev)
{
	u8 msg[2] = { WLS_CMD_HEAD_0X19, WLS_CMD_GET_EXTERN_CMD };
	u8 buf[3] = { 0 };

	if (!g_wls_pb.supported || !wls_dev || !g_wls_pb.send_raw)
		return;
	if (!oplus_chg_wls_pb_rx_link_online(wls_dev))
		return;

	(void)g_wls_pb.send_raw(wls_dev, msg, buf, 2);
}

int oplus_wls_powerbank_register_ops(
	int (*send_raw)(struct oplus_chg_wls *wls_dev, u8 msg[2], u8 data[3], int wait_time_s),
	int (*send_msg)(struct oplus_chg_wls *wls_dev, u8 msg, u8 data, int wait_time_s),
	int (*send_data)(struct oplus_chg_wls *wls_dev, u8 msg, u8 data[3], int wait_time_s))
{
	g_wls_pb.send_raw = send_raw;
	g_wls_pb.send_msg = send_msg;
	g_wls_pb.send_data = send_data;
	return 0;
}

void oplus_wls_powerbank_init(struct oplus_chg_wls *wls_dev, bool support)
{
	int rc;

	mutex_lock(&g_wls_pb_lock);
	g_wls_pb.supported = support;
	g_wls_pb.wls_dev = wls_dev;
	oplus_wls_powerbank_info_set_defaults(&g_wls_pb.info);
	g_wls_pb.last_track_temp_level = WLS_PB_INVALID;
	g_wls_pb.first_collect_track_done = false;
	g_wls_pb.session_track_done = false;
	mutex_unlock(&g_wls_pb_lock);

	if (!support) {
		chg_info("standard powerbank not supported (dts unset)\n");
		return;
	}

	/* sysfs_create may sleep; do not hold g_wls_pb_lock */
	rc = oplus_wls_powerbank_sysfs_create();
	if (rc < 0)
		chg_err("tx_battery_info create fail, rc=%d\n", rc);
}

void oplus_wls_powerbank_deinit(struct oplus_chg_wls *wls_dev)
{
	mutex_lock(&g_wls_pb_lock);
	if (g_wls_pb.supported)
		oplus_wls_powerbank_stop_locked();
	g_wls_pb.wls_dev = NULL;
	g_wls_pb.supported = false;
	mutex_unlock(&g_wls_pb_lock);
}


void oplus_wls_powerbank_handle_dock_identify(struct oplus_chg_wls *wls_dev,
					      u8 hw_id, u8 dock_type, u8 extended_hw_id)
{
	bool online_rising = false;

	if (!g_wls_pb.supported || !wls_dev)
		return;

	mutex_lock(&g_wls_pb_lock);
	g_wls_pb.wls_dev = wls_dev;
	pb_apply_dock_identify_values(&g_wls_pb.info, hw_id, dock_type, extended_hw_id);
	/* online: RX linked + GB powerbank (0x1A); notify upper layer only on online rising */
	if (hw_id == WLS_GB_POWERBANK_HW_ID && oplus_wls_powerbank_rx_link_online()) {
		g_wls_pb.first_recv_mask |= WLS_PB_RECV_DOCK;
		if (!g_wls_pb.info.online) {
			g_wls_pb.info.online = true;
			online_rising = true;
		}
	} else {
		g_wls_pb.info.online = false;
	}
	oplus_wls_powerbank_log_node_update("dock_identify_update");
	chg_info("update dock node: online=%d hw_id=%d dock_type=%d extended_hw_id=%d\n",
		 g_wls_pb.info.online, g_wls_pb.info.hw_id,
		 g_wls_pb.info.dock_type, g_wls_pb.info.extended_hw_id);
	mutex_unlock(&g_wls_pb_lock);

	/* notify after unlock: power_supply_changed may sleep / reenter */
	if (online_rising)
		oplus_chg_wls_pb_notify_power_supply(wls_dev);
}

bool oplus_wls_powerbank_handle_basic_info(struct oplus_chg_wls *wls_dev, u8 data[3])
{
	(void)wls_dev;

	if (!g_wls_pb.supported)
		return false;

	mutex_lock(&g_wls_pb_lock);
	pb_apply_basic_info_fields(&g_wls_pb.info, data);
	g_wls_pb.first_recv_mask |= WLS_PB_RECV_BASIC;
	chg_info("basic: dock_soh=%d cycle=%d extended_hw_id=%d nominal_pwr=%d\n",
		 g_wls_pb.info.dock_soh, g_wls_pb.info.cycle_count,
		 g_wls_pb.info.extended_hw_id, g_wls_pb.info.nominal_power);
	oplus_wls_powerbank_log_node_update("basic_info");
	mutex_unlock(&g_wls_pb_lock);
	return true;
}

bool oplus_wls_powerbank_handle_nominal_power(struct oplus_chg_wls *wls_dev, u8 nominal_power)
{
	(void)wls_dev;

	if (!g_wls_pb.supported)
		return false;

	mutex_lock(&g_wls_pb_lock);
	pb_apply_nominal_power_field(&g_wls_pb.info, nominal_power);
	g_wls_pb.first_recv_mask |= WLS_PB_RECV_NOMINAL_POWER;
	chg_info("nominal_power: %d W raw=0x%02x mask=0x%x\n",
		 g_wls_pb.info.nominal_power, nominal_power, g_wls_pb.first_recv_mask);
	oplus_wls_powerbank_log_node_update("nominal_power");
	mutex_unlock(&g_wls_pb_lock);
	return true;
}

bool oplus_wls_powerbank_handle_voltage(struct oplus_chg_wls *wls_dev, u16 voltage_mv)
{
	(void)wls_dev;

	if (!g_wls_pb.supported)
		return false;

	mutex_lock(&g_wls_pb_lock);
	pb_apply_voltage_field(&g_wls_pb.info, voltage_mv);
	g_wls_pb.first_recv_mask |= WLS_PB_RECV_VOLTAGE;
	chg_info("voltage: %d mV mask=0x%x\n",
		 g_wls_pb.info.voltage_mv, g_wls_pb.first_recv_mask);
	oplus_wls_powerbank_log_node_update("voltage");
	mutex_unlock(&g_wls_pb_lock);
	return true;
}

bool oplus_wls_powerbank_handle_product_name_f2(struct oplus_chg_wls *wls_dev, u8 data[4])
{
	(void)wls_dev;

	if (!g_wls_pb.supported)
		return false;

	mutex_lock(&g_wls_pb_lock);
	g_wls_pb.first_recv_mask |= WLS_PB_RECV_PRODUCT_NAME_F2;
	pb_apply_product_name_f2(&g_wls_pb.info, data);
	chg_info("product_name_f2: brand='%s' name='%s' raw=%02x %02x %02x %02x\n",
		 g_wls_pb.info.dock_brand, g_wls_pb.info.product_name,
		 data[0], data[1], data[2], data[3]);
	oplus_wls_powerbank_log_node_update("product_name_f2");
	mutex_unlock(&g_wls_pb_lock);
	return true;
}

bool oplus_wls_powerbank_handle_product_name_f3(struct oplus_chg_wls *wls_dev, u8 data[4])
{
	(void)wls_dev;

	if (!g_wls_pb.supported)
		return false;

	mutex_lock(&g_wls_pb_lock);
	g_wls_pb.first_recv_mask |= WLS_PB_RECV_PRODUCT_NAME_F3;
	pb_apply_product_name_f3(&g_wls_pb.info, data);
	chg_info("product_name_f3: brand='%s' name='%s' raw=%02x %02x %02x %02x\n",
		 g_wls_pb.info.dock_brand, g_wls_pb.info.product_name,
		 data[0], data[1], data[2], data[3]);
	oplus_wls_powerbank_log_node_update("product_name_f3");
	mutex_unlock(&g_wls_pb_lock);
	return true;
}

void oplus_wls_powerbank_handle_temp_soc(struct oplus_chg_wls *wls_dev,
					 int temp_raw, u8 temp_level, u8 soc)
{
	(void)wls_dev;

	if (!g_wls_pb.supported)
		return;

	mutex_lock(&g_wls_pb_lock);
	pb_apply_temp_soc_values(&g_wls_pb.info, temp_raw, temp_level, soc);
	g_wls_pb.first_recv_mask |= WLS_PB_RECV_REALTIME;
	chg_info("rt: soc=%d temp=%d temp_level=%d voltage=%d mV\n",
		 g_wls_pb.info.soc, g_wls_pb.info.temp_c, g_wls_pb.info.temp_level,
		 g_wls_pb.info.voltage_mv);
	oplus_wls_powerbank_log_node_update("temp_soc");
	oplus_wls_powerbank_track_temp_locked();
	mutex_unlock(&g_wls_pb_lock);
}

static void oplus_wls_powerbank_send_time(struct oplus_chg_wls *wls_dev, bool date_req)
{
	struct rtc_time tm;
	u8 buf[3] = { 0 };
	struct timespec64 ts;

	if (!g_wls_pb.send_data || !wls_dev)
		return;

	ktime_get_real_ts64(&ts);
	rtc_time64_to_tm(ts.tv_sec, &tm);

	if (date_req) {
		buf[0] = (tm.tm_year + 1900) >> 8;
		buf[1] = (tm.tm_year + 1900) & 0xff;
		buf[2] = ((tm.tm_mon + 1) << 4) | (tm.tm_mday & 0x0f);
		(void)g_wls_pb.send_data(wls_dev, WLS_CMD_SEND_TIME_DATE, buf, 0);
		chg_info("time sync: %04d-%02d-%02d\n",
			 tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday);
	} else {
		buf[0] = tm.tm_hour;
		buf[1] = tm.tm_min;
		buf[2] = tm.tm_sec;
		(void)g_wls_pb.send_data(wls_dev, WLS_CMD_SEND_TIME, buf, 0);
		chg_info("time sync: %02d:%02d:%02d\n", tm.tm_hour, tm.tm_min, tm.tm_sec);
	}
}

/* API retained; not invoked from oplus_chg_wls.c (time sync disabled). */
bool oplus_wls_powerbank_handle_time_sync(struct oplus_chg_wls *wls_dev, u8 fsk_code)
{
	if (!g_wls_pb.supported || !wls_dev)
		return false;
	if (!oplus_chg_wls_pb_rx_link_online(wls_dev))
		return false;

	if (fsk_code == WLS_TX_PB_TIME_DATE_REQ) {
		oplus_wls_powerbank_send_time(wls_dev, true);
		return true;
	}
	if (fsk_code == WLS_TX_PB_TIME_REQ) {
		oplus_wls_powerbank_send_time(wls_dev, false);
		return true;
	}
	return false;
}

/*
 * Clear PB node cache if wireless is still down (no present/online).
 * Caller: status_keep_clean_work (icon keep end).
 * If RX already linked again (EPP->BPP / break-avoid reconnect), keep cache.
 */
void oplus_wls_powerbank_clear_if_offline(struct oplus_chg_wls *wls_dev)
{
	bool cleared = false;

	if (!g_wls_pb.supported || !wls_dev)
		return;
	if (oplus_chg_wls_pb_rx_link_alive(wls_dev))
		return;

	mutex_lock(&g_wls_pb_lock);
	/* Already idle: skip re-entry from ONLINE getProp wake_lock path */
	if (g_wls_pb.wls_dev == wls_dev && g_wls_pb.info.online!= 0) {
		chg_info("clear powerbank online=%d\n", g_wls_pb.info.online);
		oplus_wls_powerbank_track_session_locked();
		oplus_wls_powerbank_stop_locked();
		cleared = true;
	}
	mutex_unlock(&g_wls_pb_lock);

	if (cleared)
		oplus_chg_wls_pb_notify_power_supply(wls_dev);
}
