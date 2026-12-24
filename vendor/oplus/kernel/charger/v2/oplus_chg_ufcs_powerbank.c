// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2023-2026 Oplus. All rights reserved.
 * UFCS powerbank message interface implementation.
 */

#define pr_fmt(fmt) "[UFCS]([%s][%d]): " fmt, __func__, __LINE__

#include <linux/slab.h>
#include <linux/rtc.h>
#include <linux/string.h>
#include <linux/workqueue.h>

#include <oplus_chg_ufcs_powerbank.h>

/* ---- IC func wrappers (protocol layer message interfaces) ---- */

static int oplus_ufcs_get_powerbank_basic_info(struct oplus_ufcs *chip,
	struct ufcs_powerbank_basic_info *info)
{
	int rc;

	if (chip->ufcs_ic == NULL) {
		chg_err("ufcs_ic is NULL\n");
		return -ENODEV;
	}

	rc = oplus_chg_ic_func(chip->ufcs_ic,
		OPLUS_IC_FUNC_UFCS_GET_POWERBANK_BASIC_INFO, (u8 *)info,
		(int)sizeof(*info));

	return rc;
}

static int oplus_ufcs_get_powerbank_product_info(struct oplus_ufcs *chip,
	struct ufcs_oplus_data_msg_powerbank_product_info *info)
{
	int rc;

	if (chip->ufcs_ic == NULL) {
		chg_err("ufcs_ic is NULL\n");
		return -ENODEV;
	}

	rc = oplus_chg_ic_func(chip->ufcs_ic,
		OPLUS_IC_FUNC_UFCS_GET_POWERBANK_PRODUCT_INFO, (u8 *)info,
		(int)sizeof(*info));

	return rc;
}

static int oplus_ufcs_get_powerbank_battery_info(struct oplus_ufcs *chip,
	u8 info_type, struct ufcs_oplus_powerbank_battery_info *info)
{
	int rc;

	if (chip->ufcs_ic == NULL) {
		chg_err("ufcs_ic is NULL\n");
		return -ENODEV;
	}

	rc = oplus_chg_ic_func(chip->ufcs_ic,
		OPLUS_IC_FUNC_UFCS_GET_POWERBANK_BATTERY_INFO, info_type, (u8 *)info,
		(int)sizeof(*info));

	return rc;
}

static int oplus_ufcs_get_powerbank_realtime_info(struct oplus_ufcs *chip,
	struct ufcs_powerbank_realtime_info *info)
{
	int rc;

	if (chip->ufcs_ic == NULL) {
		chg_err("ufcs_ic is NULL\n");
		return -ENODEV;
	}

	rc = oplus_chg_ic_func(chip->ufcs_ic,
		OPLUS_IC_FUNC_UFCS_GET_POWERBANK_REALTIME_INFO, (u8 *)info,
		(int)sizeof(*info));

	return rc;
}

static int oplus_ufcs_get_powerbank_abnormal_info(struct oplus_ufcs *chip,
	enum ufcs_powerbank_abnormal_event_type event_type,
	struct ufcs_powerbank_abnormal_info *info)
{
	int rc;

	if (chip->ufcs_ic == NULL) {
		chg_err("ufcs_ic is NULL\n");
		return -ENODEV;
	}

	rc = oplus_chg_ic_func(chip->ufcs_ic,
		OPLUS_IC_FUNC_UFCS_GET_POWERBANK_ABNORMAL_INFO,
		event_type, (u8 *)info, (int)sizeof(*info));

	return rc;
}

/* ---- publish helper ---- */

static int oplus_ufcs_publish_powerbank_item(struct oplus_ufcs *chip,
	enum ufcs_topic_item item_id)
{
	struct mms_msg *msg;
	int rc;

	if (!chip->ufcs_topic)
		return -ENODEV;

	msg = oplus_mms_alloc_msg(MSG_TYPE_ITEM, MSG_PRIO_MEDIUM, item_id);
	if (msg == NULL) {
		chg_err("alloc powerbank msg error\n");
		return -ENOMEM;
	}

	rc = oplus_mms_publish_msg(chip->ufcs_topic, msg);
	if (rc < 0) {
		chg_err("publish powerbank item %d error, rc=%d\n", item_id, rc);
		kfree(msg);
	}

	return rc;
}

/* ---- support check ---- */

static bool oplus_ufcs_is_powerbank_iot_supported(struct oplus_ufcs *chip)
{
	return chip->config.ufcs_iot_info_interaction_support;
}

/* ---- clear / status ---- */

static void oplus_ufcs_powerbank_update_status_msg_locked(struct oplus_ufcs *chip)
{
	scnprintf(chip->pb_status_msg, sizeof(chip->pb_status_msg), "%d", chip->pb_type);
}

static bool oplus_ufcs_powerbank_nonresident_active(struct oplus_ufcs *chip)
{
	return READ_ONCE(chip->pb_nonresident_active);
}

static void oplus_ufcs_powerbank_set_nonresident_active(struct oplus_ufcs *chip,
							bool active)
{
	WRITE_ONCE(chip->pb_nonresident_active, active);
}

static void oplus_ufcs_powerbank_refresh_ignore_hw_reset_cancel(
	struct oplus_ufcs *chip)
{
	if (!cancel_delayed_work(&chip->pb_refresh_ignore_hw_reset_work))
		cancel_delayed_work_sync(&chip->pb_refresh_ignore_hw_reset_work);
	WRITE_ONCE(chip->pb_refresh_ignore_hw_reset, false);
}

static void oplus_ufcs_powerbank_refresh_arm_ignore_hw_reset(
	struct oplus_ufcs *chip)
{
	if (READ_ONCE(chip->pb_refresh_ignore_hw_reset))
		return;

	WRITE_ONCE(chip->pb_refresh_ignore_hw_reset, true);
	schedule_delayed_work(&chip->pb_refresh_ignore_hw_reset_work,
		msecs_to_jiffies(UFCS_POWERBANK_REFRESH_IGNORE_HW_RESET_MS));
}

static void oplus_ufcs_powerbank_refresh_ignore_hw_reset_timeout(
	struct work_struct *work)
{
	struct delayed_work *dwork = to_delayed_work(work);
	struct oplus_ufcs *chip = container_of(dwork, struct oplus_ufcs,
					       pb_refresh_ignore_hw_reset_work);

	if (READ_ONCE(chip->pb_refresh_ignore_hw_reset)) {
		chg_info("powerbank refresh ignore hw reset timeout, clear flag\n");
		WRITE_ONCE(chip->pb_refresh_ignore_hw_reset, false);
	}
}

static void oplus_ufcs_powerbank_cancel_pending_clear_work(struct oplus_ufcs *chip)
{
	if (work_busy(&chip->pb_clear_work) & WORK_BUSY_PENDING)
		cancel_work_sync(&chip->pb_clear_work);
}

static void oplus_ufcs_powerbank_clear_impl(struct oplus_ufcs *chip)
{
	oplus_ufcs_powerbank_refresh_ignore_hw_reset_cancel(chip);
	oplus_ufcs_powerbank_set_nonresident_active(chip, false);

	mutex_lock(&chip->pb_msg_lock);
	memset(&chip->pb_basic_info, 0, sizeof(chip->pb_basic_info));
	memset(&chip->pb_realtime_info, 0, sizeof(chip->pb_realtime_info));
	chip->pb_basic_info_valid = false;
	chip->pb_realtime_info_valid = false;
	chip->pb_oplus_info_valid = false;
	memset(chip->pb_abnormal_info, 0, sizeof(chip->pb_abnormal_info));
	chip->pb_abnormal_count = 0;
	memset(&chip->pb_insert_state, 0, sizeof(chip->pb_insert_state));
	chip->pb_type = OPLUS_UFCS_POWERBANK_TYPE_DISCONNECT;
	chip->pb_fw_ver = 0;
	chip->pb_update_jiffies = 0;
	chip->pb_update_call_jiffies = 0;
	oplus_ufcs_powerbank_update_status_msg_locked(chip);
	chip->pb_fixed_msg[0] = '\0';
	chip->pb_dynamic_msg[0] = '\0';
	chip->pb_abnormal_msg[0] = '\0';
	chip->pb_track_msg[0] = '\0';
	chip->pb_temp_abnormal_latched = false;
	chip->pb_track_latched_soh = -1;
	chip->pb_track_latched_temp_level = 0;
	chip->pb_track_insert_published = false;
	chip->pb_abnormal_fetch_rc = 0;
	chip->pb_sn[0] = '\0';
	chip->pb_brand[0] = '\0';
	chip->pb_name[0] = '\0';
	chip->pb_standard_power[0] = '\0';
	chip->pb_nominal_capacity[0] = '\0';
	chip->pb_cell_model[0] = '\0';
	chip->pb_battery_code_count = 0;
	memset(chip->pb_battery_code, 0, sizeof(chip->pb_battery_code));
	mutex_unlock(&chip->pb_msg_lock);

	oplus_ufcs_publish_powerbank_item(chip, UFCS_ITEM_POWERBANK_STATUS);
	oplus_ufcs_publish_powerbank_item(chip, UFCS_ITEM_POWERBANK_FIXED_MSG);
	oplus_ufcs_publish_powerbank_item(chip, UFCS_ITEM_POWERBANK_DYNAMIC_MSG);
	oplus_ufcs_publish_powerbank_item(chip, UFCS_ITEM_POWERBANK_ABNORMAL_MSG);
	oplus_ufcs_publish_powerbank_item(chip, UFCS_ITEM_POWERBANK_TRACK_MSG);
}

void oplus_ufcs_powerbank_clear(struct oplus_ufcs *chip)
{
	oplus_ufcs_powerbank_cancel_pending_clear_work(chip);
	oplus_ufcs_powerbank_clear_impl(chip);
}

/* wired_keep ended */
static void oplus_ufcs_powerbank_clear_work(struct work_struct *work)
{
	struct oplus_ufcs *chip =
		container_of(work, struct oplus_ufcs, pb_clear_work);

	oplus_ufcs_powerbank_clear_impl(chip);
}

void oplus_ufcs_powerbank_schedule_clear(struct oplus_ufcs *chip)
{
	schedule_work(&chip->pb_clear_work);
}

static bool oplus_ufcs_powerbank_should_keep(struct oplus_ufcs *chip)
{
#if IS_ENABLED(CONFIG_OPLUS_CHG_STATE_KEEP)
	return READ_ONCE(chip->wired_keep);
#else
	return false;
#endif
}

void oplus_ufcs_powerbank_clear_if_not_keep(struct oplus_ufcs *chip)
{
	bool wired_keep = oplus_ufcs_powerbank_should_keep(chip);

	oplus_ufcs_powerbank_cancel_pending_clear_work(chip);
	if (wired_keep) {
		chg_info("skip powerbank clear, wired_keep=%d\n", wired_keep);
		return;
	}
	if (work_busy(&chip->pb_clear_work))
		return;
	oplus_ufcs_powerbank_clear(chip);
}

void oplus_ufcs_update_powerbank_status(struct oplus_ufcs *chip)
{
	oplus_ufcs_publish_powerbank_item(chip, UFCS_ITEM_POWERBANK_STATUS);
}

/* ---- abnormal helpers ---- */

static u32 oplus_ufcs_powerbank_abnormal_value(
	struct ufcs_powerbank_abnormal_info *info)
{
	switch (info->abnormal_type) {
	case UFCS_POWERBANK_ABNORMAL_OVER_CHARGE:
		return info->over_charge_vol_mv;
	case UFCS_POWERBANK_ABNORMAL_OVER_TEMP:
		return info->over_temp;
	default:
		return info->detail;
	}
}

static time64_t oplus_ufcs_powerbank_abnormal_time(
	struct ufcs_powerbank_abnormal_info *info)
{
	struct rtc_time tm = { 0 };

	tm.tm_year = info->timestamp_year - 1900;
	tm.tm_mon = info->timestamp_month - 1;
	tm.tm_mday = info->timestamp_day;
	tm.tm_hour = info->timestamp_hour;
	tm.tm_min = info->timestamp_minute;
	tm.tm_sec = info->timestamp_second;

	return rtc_tm_to_time64(&tm);
}

static const char *oplus_ufcs_powerbank_temp_level_str(u8 temp_level)
{
	switch (temp_level) {
	case 0:
		return "normal";
	case 1:
		return "high_temp";
	case 2:
		return "low_temp";
	default:
		return "unknown";
	}
}

/* Map one-shot fetch stage to track status token. */
static const char *oplus_ufcs_powerbank_stage_status(bool fetched, bool ok,
						    const char *unknown,
						    const char *ok_str,
						    const char *fail_str)
{
	if (!fetched)
		return unknown;
	return ok ? ok_str : fail_str;
}

static void oplus_ufcs_powerbank_build_msg_fetch_status(struct oplus_ufcs *chip,
							char *buf, size_t buflen)
{
	const char *basic;
	const char *oplus_info;
	const char *abnormal;

	basic = oplus_ufcs_powerbank_stage_status(
		chip->pb_insert_state.basic_fetched, chip->pb_basic_info_valid,
		"basic_unknown", "basic_ok", "basic_fail");
	if (chip->pb_type != OPLUS_UFCS_POWERBANK_TYPE_OPLUS)
		oplus_info = "oplus_info_skip";
	else
		oplus_info = oplus_ufcs_powerbank_stage_status(
			chip->pb_insert_state.oplus_info_fetched,
			chip->pb_oplus_info_valid,
			"oplus_info_unknown", "oplus_info_ok", "oplus_info_fail");
	abnormal = oplus_ufcs_powerbank_stage_status(
		chip->pb_insert_state.abnormal_fetched,
		chip->pb_abnormal_fetch_rc >= 0,
		"abnormal_unknown", "abnormal_ok", "abnormal_fail");

	/* realtime is periodically refreshed; omit from track fetch-status */
	scnprintf(buf, buflen, "%s|%s|%s", basic, oplus_info, abnormal);
}

/* Track-only: pb_track_msg / UFCS_ITEM_POWERBANK_TRACK_MSG, not used by IoT fixed/dynamic/abnormal. */
static void oplus_ufcs_powerbank_format_track_msg_locked(struct oplus_ufcs *chip)
{
	int soh_val;
	u8 temp_level_val;
	const char *temp_status;
	char msg_fetch_status[128];

	if (chip->pb_temp_abnormal_latched) {
		soh_val = chip->pb_track_latched_soh;
		temp_level_val = chip->pb_track_latched_temp_level;
	} else if (chip->pb_realtime_info_valid) {
		soh_val = chip->pb_realtime_info.soh;
		temp_level_val = chip->pb_realtime_info.temp_level;
	} else {
		soh_val = -1;
		temp_level_val = 0;
	}
	temp_status = oplus_ufcs_powerbank_temp_level_str(temp_level_val);
	oplus_ufcs_powerbank_build_msg_fetch_status(chip, msg_fetch_status,
						    sizeof(msg_fetch_status));
	scnprintf(chip->pb_track_msg, sizeof(chip->pb_track_msg),
		  "{\"pb_product_model\":\"%s\",\"pb_sn\":\"%s\",\"pb_soh\":%d,"
		  "\"pb_temp_status\":\"%s\",\"pb_abnormal_count\":%d,"
		  "\"pb_msg_fetch_status\":\"%s\"}",
		  chip->pb_name, chip->pb_sn, soh_val, temp_status,
		  chip->pb_abnormal_count, msg_fetch_status);
}

static void oplus_ufcs_powerbank_format_track_msg(struct oplus_ufcs *chip,
						 bool publish)
{
	mutex_lock(&chip->pb_msg_lock);
	oplus_ufcs_powerbank_format_track_msg_locked(chip);
	mutex_unlock(&chip->pb_msg_lock);

	if (publish)
		oplus_ufcs_publish_powerbank_item(chip, UFCS_ITEM_POWERBANK_TRACK_MSG);
}

/* Insert-ready: claim once-flag and fill TRACK_MSG under the same lock, then publish. */
static void oplus_ufcs_powerbank_publish_track_insert_ready(struct oplus_ufcs *chip)
{
	mutex_lock(&chip->pb_msg_lock);
	if (chip->pb_track_insert_published) {
		mutex_unlock(&chip->pb_msg_lock);
		return;
	}
	chip->pb_track_insert_published = true;
	oplus_ufcs_powerbank_format_track_msg_locked(chip);
	mutex_unlock(&chip->pb_msg_lock);

	oplus_ufcs_publish_powerbank_item(chip, UFCS_ITEM_POWERBANK_TRACK_MSG);
}

static int oplus_ufcs_powerbank_u8_to_report(u8 val, u8 max)
{
	if (val > max)
		return -1;
	return val;
}

static int oplus_ufcs_powerbank_u16_clamp_report(u16 val, u16 max)
{
	return min_t(int, val, max);
}

/* ---- format / publish message ---- */

static void oplus_ufcs_powerbank_format_fixed_msg(struct oplus_ufcs *chip)
{
	int i;
	int len;
	int soh_val;
	int cycle_count_val;

	mutex_lock(&chip->pb_msg_lock);
	soh_val = chip->pb_realtime_info_valid ?
		oplus_ufcs_powerbank_u8_to_report(chip->pb_realtime_info.soh,
						  UFCS_POWERBANK_SOH_MAX) : -1;
	cycle_count_val = chip->pb_basic_info_valid ?
		oplus_ufcs_powerbank_u16_clamp_report(chip->pb_basic_info.cycle_count,
						      UFCS_POWERBANK_CYCLE_COUNT_MAX) : -1;
	len = scnprintf(chip->pb_fixed_msg, sizeof(chip->pb_fixed_msg),
			"{\"sn\":\"%s\",\"brand\":\"%s\",\"name\":\"%s\",\"standard_power\":\"%s\","
			"\"Nominal_Capacity\":\"%s\",\"soh\":%d,\"cycle_count\":%d,"
			"\"cell_model\":\"%s\",\"battery_code\":[",
			chip->pb_sn, chip->pb_brand, chip->pb_name, chip->pb_standard_power,
			chip->pb_nominal_capacity, soh_val,
			cycle_count_val, chip->pb_cell_model);
	for (i = 0; i < chip->pb_battery_code_count &&
	     i < UFCS_POWERBANK_BATTERY_CODE_MAX &&
	     len < sizeof(chip->pb_fixed_msg); i++) {
		len += scnprintf(chip->pb_fixed_msg + len,
				 sizeof(chip->pb_fixed_msg) - len,
				 "%s\"%s\"", i == 0 ? "" : ",",
				 chip->pb_battery_code[i]);
	}
	if (len < sizeof(chip->pb_fixed_msg))
		scnprintf(chip->pb_fixed_msg + len,
			  sizeof(chip->pb_fixed_msg) - len,
			  "],\"fw_ver\":\"0x%x\"}", chip->pb_fw_ver);
	mutex_unlock(&chip->pb_msg_lock);
	oplus_ufcs_publish_powerbank_item(chip, UFCS_ITEM_POWERBANK_FIXED_MSG);
}

void oplus_ufcs_powerbank_format_insert_fixed_msg(struct oplus_ufcs *chip)
{
	mutex_lock(&chip->pb_msg_lock);
	if (chip->pb_insert_state.fixed_msg_updated ||
	    chip->pb_type != OPLUS_UFCS_POWERBANK_TYPE_OPLUS ||
	    !chip->pb_oplus_info_valid) {
		mutex_unlock(&chip->pb_msg_lock);
		return;
	}
	chip->pb_insert_state.fixed_msg_updated = true;
	mutex_unlock(&chip->pb_msg_lock);

	oplus_ufcs_powerbank_format_fixed_msg(chip);
	oplus_ufcs_update_powerbank_status(chip);
}

static void oplus_ufcs_powerbank_format_abnormal_msg(struct oplus_ufcs *chip)
{
	int i;
	int len;
	unsigned int cell;

	mutex_lock(&chip->pb_msg_lock);
	len = scnprintf(chip->pb_abnormal_msg, sizeof(chip->pb_abnormal_msg),
			"{\"count\":%d,\"records\":[", chip->pb_abnormal_count);
	for (i = 0; i < chip->pb_abnormal_count &&
	     i < UFCS_POWERBANK_ABNORMAL_RECORD_MAX &&
	     len < sizeof(chip->pb_abnormal_msg); i++) {
		cell = 0;
		if (chip->pb_abnormal_info[i].abnormal_type ==
		    UFCS_POWERBANK_ABNORMAL_OVER_CHARGE)
			cell = chip->pb_abnormal_info[i].over_charge_cell_index;
		len += scnprintf(chip->pb_abnormal_msg + len,
				 sizeof(chip->pb_abnormal_msg) - len,
				 "%s{\"type\":%u,\"cell\":%u,\"value\":%u,\"state\":%u,\"time\":%lld}",
				 i == 0 ? "" : ",",
				 chip->pb_abnormal_info[i].abnormal_type, cell,
				 oplus_ufcs_powerbank_abnormal_value(&chip->pb_abnormal_info[i]),
				 chip->pb_abnormal_info[i].charge_state,
				 (long long)oplus_ufcs_powerbank_abnormal_time(&chip->pb_abnormal_info[i]));
	}
	if (len < sizeof(chip->pb_abnormal_msg))
		scnprintf(chip->pb_abnormal_msg + len,
			  sizeof(chip->pb_abnormal_msg) - len, "]}");
	mutex_unlock(&chip->pb_msg_lock);
	oplus_ufcs_publish_powerbank_item(chip, UFCS_ITEM_POWERBANK_ABNORMAL_MSG);
}

static void oplus_ufcs_powerbank_format_dynamic_msg(struct oplus_ufcs *chip)
{
	int i;
	int len;
	int soc_val;
	int temp_val;
	int temp_level_val;
	int pack_vol_val;

	mutex_lock(&chip->pb_msg_lock);
	soc_val = chip->pb_realtime_info_valid ?
		oplus_ufcs_powerbank_u8_to_report(chip->pb_realtime_info.soc,
						  UFCS_POWERBANK_SOC_MAX) : -1;
	temp_val = chip->pb_realtime_info_valid ? chip->pb_realtime_info.temp : -1;
	temp_level_val = chip->pb_realtime_info_valid ?
			     chip->pb_realtime_info.temp_level : -1;
	pack_vol_val = chip->pb_realtime_info_valid ?
		(int)chip->pb_realtime_info.pack_vol_mv : -1;
	len = scnprintf(chip->pb_dynamic_msg, sizeof(chip->pb_dynamic_msg),
			"{\"soc\":%d,\"temp\":%d,\"temp_level\":%d,\"pack_vol\":%d,\"cells\":[",
			soc_val, temp_val, temp_level_val, pack_vol_val);
	for (i = 0; i < chip->pb_realtime_info.cell_num &&
	     i < UFCS_POWERBANK_REALTIME_INFO_CELL_MAX &&
	     len < sizeof(chip->pb_dynamic_msg); i++) {
		int idx_val = chip->pb_realtime_info.cell_index[i];
		int vol_val = chip->pb_realtime_info.cell_vol_mv[i];
		len += scnprintf(chip->pb_dynamic_msg + len,
				 sizeof(chip->pb_dynamic_msg) - len,
				 "%s{\"index\":%d,\"vol\":%d}",
				 i == 0 ? "" : ",",
				 idx_val, vol_val);
	}
	if (len < sizeof(chip->pb_dynamic_msg))
		scnprintf(chip->pb_dynamic_msg + len,
			  sizeof(chip->pb_dynamic_msg) - len, "]}");
	mutex_unlock(&chip->pb_msg_lock);
	oplus_ufcs_publish_powerbank_item(chip, UFCS_ITEM_POWERBANK_DYNAMIC_MSG);
}

/* ---- product name token helper ---- */

static char *oplus_ufcs_powerbank_next_token(char **buf)
{
	char *token;

	token = strsep(buf, " ");
	while (token != NULL) {
		if (*token != '\0')
			return token;
		token = strsep(buf, " ");
	}

	return "";
}

static void oplus_ufcs_powerbank_parse_product_name(struct oplus_ufcs *chip,
	struct ufcs_oplus_data_msg_powerbank_product_info *info)
{
	char product_name[UFCS_OPLUS_VND_POWERBANK_PRODUCT_NAME_SIZE + 1] = { 0 };
	char brand[UFCS_OPLUS_VND_POWERBANK_PRODUCT_NAME_SIZE + 1];
	char standard_power[UFCS_OPLUS_VND_POWERBANK_PRODUCT_NAME_SIZE + 1];
	char name[UFCS_OPLUS_VND_POWERBANK_PRODUCT_NAME_SIZE + 1];
	char nominal_capacity[UFCS_OPLUS_VND_POWERBANK_PRODUCT_NAME_SIZE + 1];
	char *buf = product_name;

	scnprintf(product_name, sizeof(product_name), "%.*s",
		  UFCS_OPLUS_VND_POWERBANK_PRODUCT_NAME_SIZE, info->product_name);
	strscpy(brand, oplus_ufcs_powerbank_next_token(&buf), sizeof(brand));
	strscpy(standard_power, oplus_ufcs_powerbank_next_token(&buf),
		sizeof(standard_power));
	strscpy(name, oplus_ufcs_powerbank_next_token(&buf), sizeof(name));
	strscpy(nominal_capacity, oplus_ufcs_powerbank_next_token(&buf),
		sizeof(nominal_capacity));

	mutex_lock(&chip->pb_msg_lock);
	scnprintf(chip->pb_sn, sizeof(chip->pb_sn), "%.*s",
		  UFCS_OPLUS_VND_POWERBANK_PRODUCT_SN_SIZE, info->sn);
	strscpy(chip->pb_brand, brand, sizeof(chip->pb_brand));
	strscpy(chip->pb_standard_power, standard_power,
		sizeof(chip->pb_standard_power));
	strscpy(chip->pb_name, name, sizeof(chip->pb_name));
	strscpy(chip->pb_nominal_capacity, nominal_capacity,
		sizeof(chip->pb_nominal_capacity));
	mutex_unlock(&chip->pb_msg_lock);

	chg_debug("powerbank product sn=%s, brand=%s, name=%s, standard_power=%s, nominal_capacity=%s\n",
		 chip->pb_sn, chip->pb_brand, chip->pb_name, chip->pb_standard_power,
		 chip->pb_nominal_capacity);
}

/* ---- fetch functions ---- */

static int oplus_ufcs_powerbank_fetch_product_info(struct oplus_ufcs *chip)
{
	struct ufcs_oplus_data_msg_powerbank_product_info info;
	int rc;

	memset(&info, 0, sizeof(info));
	rc = oplus_ufcs_get_powerbank_product_info(chip, &info);
	if (rc < 0) {
		chg_err("get powerbank product info error, rc=%d\n", rc);
		return rc;
	}

	oplus_ufcs_powerbank_parse_product_name(chip, &info);
	return 0;
}

static int oplus_ufcs_powerbank_fetch_battery_info(struct oplus_ufcs *chip)
{
	struct ufcs_oplus_powerbank_battery_info info;
	char cell_model[UFCS_OPLUS_VND_POWERBANK_CELL_MODEL_SIZE + 1];
	char battery_codes[UFCS_POWERBANK_BATTERY_CODE_MAX]
		[UFCS_OPLUS_VND_POWERBANK_BATTERY_CODE_SIZE + 1];
	int rc;
	u8 i;
	u8 cell_count;
	int code_count = 0;

	memset(&info, 0, sizeof(info));
	rc = oplus_ufcs_get_powerbank_battery_info(chip,
		UFCS_OPLUS_VND_POWERBANK_BATTERY_INFO_TYPE_ALL, &info);
	if (rc < 0) {
		chg_err("get powerbank battery summary error, rc=%d\n", rc);
		return rc;
	}

	cell_count = min_t(u8, info.cell_count, UFCS_POWERBANK_BATTERY_CODE_MAX);
	scnprintf(cell_model, sizeof(cell_model), "%.*s",
		  UFCS_OPLUS_VND_POWERBANK_CELL_MODEL_SIZE, info.cell_model);

	for (i = 1; i <= cell_count && code_count < UFCS_POWERBANK_BATTERY_CODE_MAX;
	     i++) {
		memset(&info, 0, sizeof(info));
		rc = oplus_ufcs_get_powerbank_battery_info(chip, i, &info);
		if (rc < 0) {
			chg_err("get powerbank battery code type=%u error, rc=%d\n",
				i, rc);
			continue;
		}
		if (info.battery_code[0] == '\0')
			continue;

		scnprintf(battery_codes[code_count],
			  sizeof(battery_codes[code_count]),
			  "%.*s", UFCS_OPLUS_VND_POWERBANK_BATTERY_CODE_SIZE,
			  info.battery_code);
		code_count++;
	}

	mutex_lock(&chip->pb_msg_lock);
	strscpy(chip->pb_cell_model, cell_model, sizeof(chip->pb_cell_model));
	memset(chip->pb_battery_code, 0, sizeof(chip->pb_battery_code));
	for (i = 0; i < code_count; i++)
		strscpy(chip->pb_battery_code[i], battery_codes[i],
			sizeof(chip->pb_battery_code[i]));
	chip->pb_battery_code_count = code_count;
	mutex_unlock(&chip->pb_msg_lock);

	chg_debug("powerbank cell_model=%s, cell_count=%u\n",
		 cell_model, cell_count);

	return 0;
}

int oplus_ufcs_powerbank_fetch_oplus_info(struct oplus_ufcs *chip)
{
	int rc_product;
	int rc_battery;
	int ret = 0;

	mutex_lock(&chip->pb_msg_lock);
	if (chip->pb_type != OPLUS_UFCS_POWERBANK_TYPE_OPLUS) {
		mutex_unlock(&chip->pb_msg_lock);
		return -ENOTSUPP;
	}
	if (chip->pb_insert_state.oplus_info_fetched) {
		mutex_unlock(&chip->pb_msg_lock);
		return 0;
	}
	chip->pb_insert_state.oplus_info_fetched = true;
	mutex_unlock(&chip->pb_msg_lock);

	rc_product = oplus_ufcs_powerbank_fetch_product_info(chip);
	rc_battery = oplus_ufcs_powerbank_fetch_battery_info(chip);

	if (rc_product < 0)
		ret = rc_product;
	else if (rc_battery < 0)
		ret = rc_battery;

	if (ret < 0)
		return ret;

	mutex_lock(&chip->pb_msg_lock);
	chip->pb_oplus_info_valid = true;
	mutex_unlock(&chip->pb_msg_lock);
	return 0;
}

int oplus_ufcs_powerbank_fetch_basic_info(struct oplus_ufcs *chip)
{
	struct ufcs_powerbank_basic_info info;
	int rc;

	mutex_lock(&chip->pb_msg_lock);
	if (chip->pb_insert_state.basic_fetched) {
		mutex_unlock(&chip->pb_msg_lock);
		return 0;
	}
	chip->pb_insert_state.basic_fetched = true;
	mutex_unlock(&chip->pb_msg_lock);

	if (!oplus_ufcs_is_powerbank_iot_supported(chip))
		return -ENOTSUPP;

	rc = oplus_ufcs_get_powerbank_basic_info(chip, &info);
	if (rc < 0) {
		chg_err("get powerbank basic info error, rc=%d\n", rc);
		return rc;
	}

	mutex_lock(&chip->pb_msg_lock);
	chip->pb_basic_info = info;
	chip->pb_type = OPLUS_UFCS_POWERBANK_TYPE_DISCONNECT;
	chip->pb_fw_ver = UFCS_DEVICE_INFO_SW_VER(chip->dev_info);
	if (UFCS_DEVICE_INFO_DEV_VENDOR(chip->dev_info) == UFCS_OPLUS_DEV_ID)
		chip->pb_type = OPLUS_UFCS_POWERBANK_TYPE_OPLUS;
	chip->pb_basic_info_valid = true;
	oplus_ufcs_powerbank_update_status_msg_locked(chip);
	mutex_unlock(&chip->pb_msg_lock);

	return 0;
}

int oplus_ufcs_powerbank_fetch_realtime_info(struct oplus_ufcs *chip)
{
	struct ufcs_powerbank_realtime_info info;
	int rc;
	bool report_temp_abnormal = false;

	mutex_lock(&chip->pb_msg_lock);
	if (chip->pb_type == OPLUS_UFCS_POWERBANK_TYPE_DISCONNECT) {
		mutex_unlock(&chip->pb_msg_lock);
		return -ENOTSUPP;
	}
	mutex_unlock(&chip->pb_msg_lock);

	rc = oplus_ufcs_get_powerbank_realtime_info(chip, &info);
	if (rc < 0) {
		chg_err("get powerbank realtime info error, rc=%d\n", rc);
		return rc;
	}

	mutex_lock(&chip->pb_msg_lock);
	chip->pb_realtime_info = info;
	chip->pb_realtime_info_valid = true;
	/*
	 * First non-normal temp_level: latch soh/temp and publish TRACK_MSG once.
	 * Normal realtime refresh only updates dynamic IoT msg (no track publish).
	 */
	if (!chip->pb_temp_abnormal_latched &&
	    chip->pb_realtime_info.temp_level != 0) {
		chip->pb_temp_abnormal_latched = true;
		chip->pb_track_latched_soh = chip->pb_realtime_info.soh;
		chip->pb_track_latched_temp_level = chip->pb_realtime_info.temp_level;
		report_temp_abnormal = true;
	}
	mutex_unlock(&chip->pb_msg_lock);

	oplus_ufcs_powerbank_format_dynamic_msg(chip);
	if (report_temp_abnormal)
		oplus_ufcs_powerbank_format_track_msg(chip, true);
	return 0;
}

static void oplus_ufcs_powerbank_fill_abnormal_records(struct oplus_ufcs *chip,
	struct ufcs_powerbank_abnormal_info *info)
{
	int i;
	int rc;
	int count;

	count = min_t(int, info->total_cnt, UFCS_POWERBANK_ABNORMAL_RECORD_MAX);
	if (count == 0) {
		mutex_lock(&chip->pb_msg_lock);
		chip->pb_abnormal_count = 0;
		memset(chip->pb_abnormal_info, 0, sizeof(chip->pb_abnormal_info));
		mutex_unlock(&chip->pb_msg_lock);
		return;
	}

	mutex_lock(&chip->pb_msg_lock);
	chip->pb_abnormal_info[0] = *info;
	chip->pb_abnormal_count = 1;
	mutex_unlock(&chip->pb_msg_lock);

	for (i = 1; i < count; i++) {
		memset(info, 0, sizeof(*info));
		rc = oplus_ufcs_get_powerbank_abnormal_info(chip,
			UFCS_POWERBANK_ABNORMAL_EVENT_ALL, info);
		if (rc < 0) {
			chg_err("get powerbank abnormal record[%d] error, rc=%d\n",
				i, rc);
			mutex_lock(&chip->pb_msg_lock);
			chip->pb_abnormal_count = i;
			mutex_unlock(&chip->pb_msg_lock);
			return;
		}
		mutex_lock(&chip->pb_msg_lock);
		chip->pb_abnormal_info[i] = *info;
		chip->pb_abnormal_count = i + 1;
		mutex_unlock(&chip->pb_msg_lock);
	}
}

static void oplus_ufcs_powerbank_commit_abnormal_info(struct oplus_ufcs *chip)
{
	oplus_ufcs_powerbank_format_abnormal_msg(chip);
	oplus_ufcs_powerbank_publish_track_insert_ready(chip);
}

int oplus_ufcs_powerbank_fetch_abnormal_info(struct oplus_ufcs *chip)
{
	struct ufcs_powerbank_abnormal_info info;
	int rc;

	mutex_lock(&chip->pb_msg_lock);
	if (chip->pb_type == OPLUS_UFCS_POWERBANK_TYPE_DISCONNECT) {
		mutex_unlock(&chip->pb_msg_lock);
		return -ENOTSUPP;
	}
	if (chip->pb_insert_state.abnormal_fetched) {
		mutex_unlock(&chip->pb_msg_lock);
		return 0;
	}
	chip->pb_insert_state.abnormal_fetched = true;
	mutex_unlock(&chip->pb_msg_lock);

	memset(&info, 0, sizeof(info));
	rc = oplus_ufcs_get_powerbank_abnormal_info(chip,
		UFCS_POWERBANK_ABNORMAL_EVENT_ALL, &info);
	chip->pb_abnormal_fetch_rc = rc;
	if (rc < 0) {
		chg_err("get powerbank abnormal info error, rc=%d\n", rc);
		oplus_ufcs_powerbank_publish_track_insert_ready(chip);
		return rc;
	}

	oplus_ufcs_powerbank_fill_abnormal_records(chip, &info);
	oplus_ufcs_powerbank_commit_abnormal_info(chip);
	return 0;
}

/* ---- powerbank IoT refresh (handshake + realtime fetch) ---- */

static int oplus_ufcs_powerbank_refresh_early_init(struct oplus_ufcs *chip)
{
	int rc;

	if (chip->cpa_current_type != CHG_PROTOCOL_UFCS) {
		chg_info("cpa protocol not ufcs, return\n");
		return -EINVAL;
	}

	if (chip->ufcs_ic == NULL)
		return -EINVAL;

	if (chip->prot_crash) {
		chg_info("ufcs protocol core crashed, wait recover\n");
		return -EINVAL;
	}

	if (work_busy(&chip->switch_check_work.work) &
	    (WORK_BUSY_RUNNING | WORK_BUSY_PENDING)) {
		chg_info("switch check busy, abort powerbank refresh\n");
		return -EAGAIN;
	}

	rc = oplus_ufcs_switch_to_ufcs(chip);
	if (rc < 0)
		return rc;

	rc = oplus_ufcs_reset_dpdm(chip);
	if (rc < 0)
		return rc;

	return 0;
}

static int oplus_ufcs_powerbank_refresh_run(struct oplus_ufcs *chip)
{
	int rc;

	rc = oplus_ufcs_powerbank_refresh_early_init(chip);
	if (rc < 0)
		return rc;

	rc = oplus_ufcs_handshake(chip);
	if (rc < 0) {
		chg_err("ufcs handshake error\n");
		oplus_ufcs_powerbank_refresh_arm_ignore_hw_reset(chip);
		return rc;
	}
	chg_info("ufcs handshake success\n");

	rc = oplus_ufcs_config_wd(chip, UFCS_WATCHDOG_TIME_MS);
	if (rc < 0) {
		chg_err("ufcs config watchdog error\n");
		return rc;
	}

	rc = oplus_ufcs_powerbank_fetch_realtime_info(chip);
	if (rc < 0) {
		chg_err("refresh get powerbank realtime info error, rc=%d\n", rc);
		return rc;
	}

	return 0;
}

static void oplus_ufcs_powerbank_refresh_exit(struct oplus_ufcs *chip)
{
	oplus_ufcs_exit_ufcs_mode(chip);
	oplus_ufcs_switch_to_normal(chip);
}

static void oplus_ufcs_powerbank_refresh_work(struct work_struct *work)
{
	struct delayed_work *dwork = to_delayed_work(work);
	struct oplus_ufcs *chip =
		container_of(dwork, struct oplus_ufcs, pb_refresh_work);
	int rc;

	if (READ_ONCE(chip->handshake_ok)) {
		chg_info("handshake_ok is true, skip powerbank refresh\n");
		return;
	}

	if (work_busy(&chip->switch_check_work.work) &
	    (WORK_BUSY_RUNNING | WORK_BUSY_PENDING)) {
		chg_info("switch check busy, skip powerbank refresh\n");
		return;
	}

	if (READ_ONCE(chip->ufcs_exiting)) {
		chg_info("ufcs exiting, skip powerbank refresh\n");
		return;
	}

	chg_info("powerbank refresh work\n");
	oplus_ufcs_powerbank_refresh_ignore_hw_reset_cancel(chip);
	rc = oplus_ufcs_powerbank_refresh_run(chip);
	if (rc == -EAGAIN) {
		chg_info("switch check busy, skip powerbank refresh\n");
		return;
	}
	if (rc < 0) {
		chg_info("refresh failed, keep ufcs state\n");
		oplus_ufcs_powerbank_refresh_arm_ignore_hw_reset(chip);
		oplus_ufcs_exit_ufcs_mode(chip);
		oplus_ufcs_switch_to_normal(chip);
		return;
	}
	oplus_ufcs_powerbank_refresh_exit(chip);
}

void oplus_ufcs_powerbank_cancel_refresh_work(struct oplus_ufcs *chip)
{
	if (!cancel_delayed_work(&chip->pb_refresh_work))
		cancel_delayed_work_sync(&chip->pb_refresh_work);
}

void oplus_ufcs_powerbank_work_init(struct oplus_ufcs *chip)
{
	INIT_WORK(&chip->pb_clear_work, oplus_ufcs_powerbank_clear_work);
	INIT_DELAYED_WORK(&chip->pb_refresh_work, oplus_ufcs_powerbank_refresh_work);
	INIT_DELAYED_WORK(&chip->pb_refresh_ignore_hw_reset_work,
			  oplus_ufcs_powerbank_refresh_ignore_hw_reset_timeout);
}

/* ---- update control ---- */

static int oplus_ufcs_powerbank_update_validate(struct oplus_ufcs *chip,
						int call_name)
{
	if (chip == NULL) {
		chg_err("ufcs chip is NULL\n");
		return -ENODEV;
	}
	if (!oplus_ufcs_is_powerbank_iot_supported(chip)) {
		chg_err("ufcs iot info interaction not support\n");
		return -ENOTSUPP;
	}
	if (call_name != OPLUS_UFCS_POWERBANK_CALL_RESIDENT &&
	    call_name != OPLUS_UFCS_POWERBANK_CALL_NONRESIDENT) {
		chg_err("powerbank update call_name invalid: %d\n", call_name);
		return -EINVAL;
	}
	return 0;
}

static bool oplus_ufcs_powerbank_update_throttled(struct oplus_ufcs *chip,
						  bool resident)
{
	return (resident || oplus_ufcs_powerbank_nonresident_active(chip)) &&
	       chip->pb_update_jiffies &&
	       !time_after(jiffies, chip->pb_update_jiffies +
			   msecs_to_jiffies(UFCS_POWERBANK_REFRESH_MS));
}

static bool oplus_ufcs_powerbank_skip_nonresident_switch(
	struct oplus_ufcs *chip, bool resident)
{
	if (resident || oplus_ufcs_powerbank_nonresident_active(chip))
		return false;
	if (!chip->pb_update_call_jiffies)
		return false;
	if (!time_before(jiffies, chip->pb_update_call_jiffies +
			msecs_to_jiffies(
				UFCS_POWERBANK_NONRESIDENT_SWITCH_SKIP_MS)))
		return false;

	oplus_ufcs_powerbank_set_nonresident_active(chip, true);
	chg_info("skip nonresident refresh within 10s after resident\n");
	return true;
}

static void oplus_ufcs_powerbank_fetch_dynamic(struct oplus_ufcs *chip)
{
	if (!chip->ufcs_online) {
		chg_info("ufcs not online, skip dynamic refresh\n");
		return;
	}
	if (!chip->ufcs_charging) {
		chg_info("ufcs not charging, schedule powerbank refresh\n");
		schedule_delayed_work(&chip->pb_refresh_work, 0);
		return;
	}
	oplus_ufcs_powerbank_fetch_realtime_info(chip);
}

static void oplus_ufcs_powerbank_update_refresh(struct oplus_ufcs *chip, int call_name)
{
	bool resident = (call_name == OPLUS_UFCS_POWERBANK_CALL_RESIDENT);
	bool skip_refresh;

	skip_refresh =
		oplus_ufcs_powerbank_skip_nonresident_switch(chip, resident);
	chip->pb_update_call_jiffies = jiffies;
	if (skip_refresh)
		return;

	if (resident)
		oplus_ufcs_powerbank_set_nonresident_active(chip, false);

	if (oplus_ufcs_powerbank_update_throttled(chip, resident))
		return;

	chip->pb_update_jiffies = jiffies;
	if (!resident)
		oplus_ufcs_powerbank_set_nonresident_active(chip, true);
	oplus_ufcs_powerbank_fetch_dynamic(chip);
}

int oplus_ufcs_powerbank_update_action(struct oplus_mms *topic, int call_name)
{
	struct oplus_ufcs *chip;
	int rc;

	if (topic == NULL) {
		chg_err("ufcs topic is NULL\n");
		return -ENODEV;
	}

	chip = oplus_mms_get_drvdata(topic);
	rc = oplus_ufcs_powerbank_update_validate(chip, call_name);
	if (rc)
		return rc;

	oplus_ufcs_powerbank_update_refresh(chip, call_name);
	return 0;
}

int oplus_ufcs_powerbank_copy_msg(struct oplus_mms *topic,
				  enum ufcs_topic_item item_id,
				  char *dst, size_t dst_size)
{
	struct oplus_ufcs *chip;
	const char *src;

	if (topic == NULL || dst == NULL || dst_size == 0)
		return -EINVAL;

	chip = oplus_mms_get_drvdata(topic);
	if (chip == NULL)
		return -EINVAL;

	switch (item_id) {
	case UFCS_ITEM_POWERBANK_STATUS:
		src = chip->pb_status_msg;
		break;
	case UFCS_ITEM_POWERBANK_FIXED_MSG:
		src = chip->pb_fixed_msg;
		break;
	case UFCS_ITEM_POWERBANK_DYNAMIC_MSG:
		src = chip->pb_dynamic_msg;
		break;
	case UFCS_ITEM_POWERBANK_ABNORMAL_MSG:
		src = chip->pb_abnormal_msg;
		break;
	default:
		return -EINVAL;
	}

	mutex_lock(&chip->pb_msg_lock);
	strscpy(dst, src, dst_size);
	mutex_unlock(&chip->pb_msg_lock);
	return 0;
}

/* ---- MMS item update callbacks ---- */

static int oplus_ufcs_update_powerbank_str(struct oplus_mms *mms,
					   union mms_msg_data *data,
					   enum ufcs_topic_item item_id)
{
	struct oplus_ufcs *chip;

	if (mms == NULL) {
		chg_err("mms is NULL");
		return -EINVAL;
	}
	if (data == NULL) {
		chg_err("data is NULL");
		return -EINVAL;
	}
	chip = oplus_mms_get_drvdata(mms);
	if (chip == NULL)
		return -EINVAL;

	switch (item_id) {
	case UFCS_ITEM_POWERBANK_STATUS:
		data->strval = chip->pb_status_msg;
		break;
	case UFCS_ITEM_POWERBANK_FIXED_MSG:
		data->strval = chip->pb_fixed_msg;
		break;
	case UFCS_ITEM_POWERBANK_DYNAMIC_MSG:
		data->strval = chip->pb_dynamic_msg;
		break;
	case UFCS_ITEM_POWERBANK_ABNORMAL_MSG:
		data->strval = chip->pb_abnormal_msg;
		break;
	case UFCS_ITEM_POWERBANK_TRACK_MSG:
		data->strval = chip->pb_track_msg;
		break;
	default:
		return -EINVAL;
	}
	return 0;
}

int oplus_ufcs_update_powerbank_status_item(struct oplus_mms *mms,
					union mms_msg_data *data)
{
	return oplus_ufcs_update_powerbank_str(mms, data, UFCS_ITEM_POWERBANK_STATUS);
}

int oplus_ufcs_update_powerbank_fixed_msg(struct oplus_mms *mms,
					union mms_msg_data *data)
{
	return oplus_ufcs_update_powerbank_str(mms, data, UFCS_ITEM_POWERBANK_FIXED_MSG);
}

int oplus_ufcs_update_powerbank_dynamic_msg(struct oplus_mms *mms,
					union mms_msg_data *data)
{
	return oplus_ufcs_update_powerbank_str(mms, data, UFCS_ITEM_POWERBANK_DYNAMIC_MSG);
}

int oplus_ufcs_update_powerbank_abnormal_msg(struct oplus_mms *mms,
					union mms_msg_data *data)
{
	return oplus_ufcs_update_powerbank_str(mms, data, UFCS_ITEM_POWERBANK_ABNORMAL_MSG);
}

int oplus_ufcs_update_powerbank_track_msg(struct oplus_mms *mms,
					union mms_msg_data *data)
{
	return oplus_ufcs_update_powerbank_str(mms, data, UFCS_ITEM_POWERBANK_TRACK_MSG);
}
