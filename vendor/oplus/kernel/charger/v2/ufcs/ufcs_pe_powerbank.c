// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2023-2023 Oplus. All rights reserved.
 */

#define pr_fmt(fmt) "[PE_PB]([%s][%d]): " fmt, __func__, __LINE__

#include <linux/types.h>
#include <linux/slab.h>
#include <linux/delay.h>
#include <linux/device.h>
#include <linux/errno.h>
#include <linux/list.h>

#include "ufcs_policy_engine.h"
#include "ufcs_core.h"
#include "ufcs_event.h"
#include "ufcs_msg.h"

static int ufcs_powerbank_parse_basic_info(struct ufcs_class *class,
	struct ufcs_data_msg_powerbank_basic_info *msg)
{
	u32 data;

	memmove(class->pb_basic_info.battery_code, &msg->data[0],
		UFCS_POWERBANK_BATTERY_CODE_SIZE);

	data = ufcs_powerbank_get_be32(&msg->data[UFCS_POWERBANK_BASIC_OFFSET_OCV]);
	class->pb_basic_info.over_charge_vol_mv = UFCS_POWERBANK_BASIC_OCV(data);

	data = ufcs_powerbank_get_be32(&msg->data[UFCS_POWERBANK_BASIC_OFFSET_ODV]);
	class->pb_basic_info.over_discharge_vol_mv = UFCS_POWERBANK_BASIC_ODV(data);

	data = ufcs_powerbank_get_be32(&msg->data[UFCS_POWERBANK_BASIC_OFFSET_TEMP]);
	class->pb_basic_info.discharge_max_temp = UFCS_POWERBANK_BASIC_DISCHG_MAX_TEMP(data);
	class->pb_basic_info.charge_max_temp = UFCS_POWERBANK_BASIC_CHG_MAX_TEMP(data);

	data = ufcs_powerbank_get_be32(&msg->data[UFCS_POWERBANK_BASIC_OFFSET_CYCLE]);
	class->pb_basic_info.use_month = UFCS_POWERBANK_BASIC_USE_MONTH(data);
	class->pb_basic_info.cycle_count = UFCS_POWERBANK_BASIC_CYCLE_COUNT(data);

	data = ufcs_powerbank_get_be32(&msg->data[UFCS_POWERBANK_BASIC_OFFSET_UPDATE_OCV]);
	class->pb_basic_info.update_over_charge_vol_mv =
		UFCS_POWERBANK_BASIC_UPDATE_OCV(data);
	class->powerbank_supported = true;

	ufcs_info("powerbank basic: battery_code=%*ph, ocv=%u, odv=%u, "
		  "chg_temp=%d, dischg_temp=%d, use_month=%u, "
		  "cycle_count=%u, update_ocv=%u\n",
		  UFCS_POWERBANK_BATTERY_CODE_SIZE,
		  class->pb_basic_info.battery_code,
		  class->pb_basic_info.over_charge_vol_mv,
		  class->pb_basic_info.over_discharge_vol_mv,
		  class->pb_basic_info.charge_max_temp,
		  class->pb_basic_info.discharge_max_temp,
		  class->pb_basic_info.use_month,
		  class->pb_basic_info.cycle_count,
		  class->pb_basic_info.update_over_charge_vol_mv);

	return 0;
}

static int ufcs_powerbank_check_realtime_info(u8 length, u8 cell_num)
{
	if (length < UFCS_POWERBANK_REALTIME_INFO_HEAD_SIZE +
	    UFCS_POWERBANK_REALTIME_INFO_CELL_SIZE +
	    UFCS_POWERBANK_REALTIME_INFO_TAIL_SIZE ||
	    length > UFCS_POWERBANK_REALTIME_INFO_SIZE_MAX ||
	    (length - UFCS_POWERBANK_REALTIME_INFO_HEAD_SIZE -
	     UFCS_POWERBANK_REALTIME_INFO_TAIL_SIZE) %
	    UFCS_POWERBANK_REALTIME_INFO_CELL_SIZE != 0) {
		ufcs_err("invalid powerbank realtime info length=%u\n", length);
		return -EINVAL;
	}
	if (cell_num == 0 || cell_num > UFCS_POWERBANK_REALTIME_INFO_CELL_MAX) {
		ufcs_err("invalid powerbank realtime cell num=%u\n", cell_num);
		return -EINVAL;
	}

	return 0;
}

static void ufcs_powerbank_fill_realtime_info(
	struct ufcs_powerbank_realtime_info *info, u8 *data, u8 length, u8 cell_num)
{
	u32 raw;
	u32 cell_data;
	int i;
	int offset;

	info->cell_num = cell_num;
	raw = ufcs_powerbank_get_be32(&data[length -
		UFCS_POWERBANK_REALTIME_INFO_HEAD_SIZE]);
	info->temp = UFCS_POWERBANK_REALTIME_TEMP(raw);
	info->soc = UFCS_POWERBANK_REALTIME_SOC(raw);
	info->soh = UFCS_POWERBANK_REALTIME_SOH(raw);
	info->temp_level = UFCS_POWERBANK_REALTIME_TEMP_LEVEL(raw);

	for (i = 0; i < cell_num; i++) {
		offset = length - UFCS_POWERBANK_REALTIME_INFO_HEAD_SIZE -
			(i + 1) * UFCS_POWERBANK_REALTIME_INFO_CELL_SIZE;
		cell_data = ufcs_powerbank_get_be24(&data[offset]);
		info->cell_index[i] = UFCS_POWERBANK_REALTIME_CELL_INDEX(cell_data);
		info->cell_vol_mv[i] = UFCS_POWERBANK_REALTIME_CELL_VOL(cell_data);
	}

	raw = ufcs_powerbank_get_be32(&data[0]);
	info->topology = UFCS_POWERBANK_REALTIME_TOPOLOGY(raw);
	info->series = UFCS_POWERBANK_REALTIME_SERIES(raw);
	info->parallel = UFCS_POWERBANK_REALTIME_PARALLEL(raw);
	info->pack_vol_mv = UFCS_POWERBANK_REALTIME_PACK_VOL(raw);
}

static int ufcs_powerbank_parse_realtime_info(struct ufcs_class *class,
	struct ufcs_data_msg_powerbank_realtime_info *msg, u8 length)
{
	struct ufcs_powerbank_realtime_info *info = &class->pb_realtime_info;
	int i;
	int rc;

	rc = ufcs_powerbank_check_realtime_info(length, msg->cell_num);
	if (rc < 0)
		return rc;

	memset(info, 0, sizeof(*info));
	ufcs_powerbank_fill_realtime_info(info, msg->data, length, msg->cell_num);

	ufcs_info("powerbank realtime: temp=%d, soc=%u, soh=%u, temp_level=%u, "
		  "topology=%u, series=%u, parallel=%u, pack_vol=%u, cell_num=%u\n",
		  info->temp, info->soc, info->soh, info->temp_level,
		  info->topology, info->series, info->parallel,
		  info->pack_vol_mv, info->cell_num);
	for (i = 0; i < info->cell_num; i++)
		ufcs_info("powerbank realtime: cell_index=%u, cell_vol=%u\n",
			  info->cell_index[i], info->cell_vol_mv[i]);

	return 0;
}

static void ufcs_powerbank_fill_abnormal_info(
	struct ufcs_powerbank_abnormal_info *info, u8 *data)
{
	u32 detail = UFCS_POWERBANK_ABNORMAL_DETAIL(data);

	info->total_cnt = UFCS_POWERBANK_ABNORMAL_TOTAL_CNT(data);
	info->session_cnt = UFCS_POWERBANK_ABNORMAL_SESSION_CNT(data);
	info->abnormal_id = UFCS_POWERBANK_ABNORMAL_ID(data);
	info->session_abnormal_id = UFCS_POWERBANK_ABNORMAL_SESSION_ID(data);
	info->abnormal_type = UFCS_POWERBANK_ABNORMAL_TYPE(data);
	info->detail = detail;
	info->timestamp = ufcs_powerbank_get_be64(&data[10]);
	info->timestamp_year = (info->timestamp >> 40) & 0xffff;
	info->timestamp_month = (info->timestamp >> 32) & 0xff;
	info->timestamp_day = (info->timestamp >> 24) & 0xff;
	info->timestamp_hour = (info->timestamp >> 16) & 0xff;
	info->timestamp_minute = (info->timestamp >> 8) & 0xff;
	info->timestamp_second = info->timestamp & 0xff;

	switch (info->abnormal_type) {
	case UFCS_POWERBANK_ABNORMAL_OVER_CHARGE:
		info->over_charge_vol_mv = UFCS_POWERBANK_ABNORMAL_OC_VOL(detail);
		info->over_charge_cell_index = UFCS_POWERBANK_ABNORMAL_OC_CELL(detail);
		break;
	case UFCS_POWERBANK_ABNORMAL_OVER_TEMP:
		info->over_temp = UFCS_POWERBANK_ABNORMAL_OT_TEMP(detail);
		info->charge_state = UFCS_POWERBANK_ABNORMAL_OT_CHARGE_STATE(detail);
		break;
	default:
		ufcs_err("unsupported powerbank abnormal type=%u\n",
			 info->abnormal_type);
		break;
	}
}

static int ufcs_powerbank_parse_abnormal_info(struct ufcs_class *class,
	struct ufcs_data_msg_powerbank_abnormal_info *msg)
{
	struct ufcs_powerbank_abnormal_info *info = &class->pb_abnormal_info;

	memset(info, 0, sizeof(*info));
	ufcs_powerbank_fill_abnormal_info(info, msg->data);

	ufcs_info("powerbank abnormal: total_cnt=%u, session_cnt=%u, "
		  "abnormal_id=%u, session_id=%u, type=%u, detail=0x%x, "
		  "time=%04u-%02u-%02u %02u:%02u:%02u\n",
		  info->total_cnt, info->session_cnt,
		  info->abnormal_id, info->session_abnormal_id,
		  info->abnormal_type, info->detail,
		  info->timestamp_year, info->timestamp_month,
		  info->timestamp_day, info->timestamp_hour,
		  info->timestamp_minute, info->timestamp_second);
	if (info->abnormal_type == UFCS_POWERBANK_ABNORMAL_OVER_CHARGE)
		ufcs_info("powerbank abnormal: over_charge_vol=%u, over_charge_cell=%u\n",
			  info->over_charge_vol_mv, info->over_charge_cell_index);
	else if (info->abnormal_type == UFCS_POWERBANK_ABNORMAL_OVER_TEMP)
		ufcs_info("powerbank abnormal: over_temp=%d, charge_state=%u\n",
			  info->over_temp, info->charge_state);

	return 0;
}

#define UFCS_POWERBANK_WAIT_CONTINUE	1
#define UFCS_POWERBANK_WAIT_RETRY	2

typedef int (*ufcs_powerbank_send_cb)(struct ufcs_class *class, int data);
typedef int (*ufcs_powerbank_parse_cb)(struct ufcs_class *class,
	struct ufcs_msg *msg);

static int ufcs_powerbank_send_basic_info(struct ufcs_class *class, int data)
{
	(void)data;

	return ufcs_send_ctrl_msg_get_powerbank_basic_info_retry(class);
}

static int ufcs_powerbank_send_realtime_info(struct ufcs_class *class, int data)
{
	(void)data;

	return ufcs_send_ctrl_msg_get_powerbank_realtime_info_retry(class);
}

static int ufcs_powerbank_send_abnormal_info(struct ufcs_class *class, int data)
{
	return ufcs_send_data_msg_powerbank_abnormal_event_retry(class, data);
}

static int ufcs_powerbank_parse_basic_event(struct ufcs_class *class,
	struct ufcs_msg *msg)
{
	if (msg->data_msg.length != UFCS_POWERBANK_BASIC_INFO_SIZE) {
		ufcs_err("invalid powerbank basic info length=%u\n",
			 msg->data_msg.length);
		return -EINVAL;
	}

	return ufcs_powerbank_parse_basic_info(class, &msg->data_msg.pb_basic_info);
}

static int ufcs_powerbank_parse_realtime_event(struct ufcs_class *class,
	struct ufcs_msg *msg)
{
	return ufcs_powerbank_parse_realtime_info(class,
		&msg->data_msg.pb_realtime_info, msg->data_msg.length);
}

static int ufcs_powerbank_parse_abnormal_event(struct ufcs_class *class,
	struct ufcs_msg *msg)
{
	int rc;

	if (msg->data_msg.length != UFCS_POWERBANK_ABNORMAL_INFO_SIZE) {
		ufcs_err("invalid powerbank abnormal info length=%u\n",
			 msg->data_msg.length);
		return -EINVAL;
	}

	rc = ufcs_powerbank_parse_abnormal_info(class,
		&msg->data_msg.pb_abnormal_info);
	if (rc == 0)
		class->powerbank_abnormal_notify = false;

	return rc;
}

static int ufcs_powerbank_handle_refuse(struct ufcs_class *class,
	struct ufcs_event **event, int msg_type, int msg_cmd, bool *soft_reset)
{
	struct ufcs_msg *msg = (*event)->msg;
	int rc;

	if (msg == NULL) {
		ufcs_err("msg is NULL\n");
		ufcs_free_event(class, event);
		return UFCS_POWERBANK_WAIT_CONTINUE;
	}

	rc = ufcs_check_refuse_msg(class, msg, msg_type, msg_cmd);
	if (rc >= 0) {
		ufcs_free_event(class, event);
		return UFCS_POWERBANK_WAIT_CONTINUE;
	}

	stop_sender_response_timer(class);
	if (rc != -EAGAIN) {
		ufcs_free_event(class, event);
		return -EPROTO;
	}
	if (*soft_reset) {
		ufcs_free_event(class, event);
		return rc;
	}

	ufcs_send_ctrl_msg_soft_reset(class);
	*soft_reset = true;
	ufcs_free_event(class, event);
	return UFCS_POWERBANK_WAIT_RETRY;
}

static int ufcs_powerbank_handle_target(struct ufcs_class *class,
	struct ufcs_event **event, ufcs_powerbank_parse_cb parse)
{
	struct ufcs_msg *msg = (*event)->msg;
	int rc;

	if (msg == NULL) {
		ufcs_err("msg is NULL\n");
		ufcs_free_event(class, event);
		return UFCS_POWERBANK_WAIT_CONTINUE;
	}

	stop_sender_response_timer(class);
	rc = parse(class, msg);
	ufcs_free_event(class, event);

	return rc;
}

static int ufcs_powerbank_handle_unexpected(struct ufcs_class *class,
	struct ufcs_event **event)
{
	ufcs_err("unsupported event type, type=%s\n", ufcs_get_event_name(*event));
	if ((*event)->msg) {
		stop_sender_response_timer(class);
		ufcs_free_event(class, event);
		return -ENOTSUPP;
	}

	ufcs_free_event(class, event);
	return UFCS_POWERBANK_WAIT_CONTINUE;
}

static int ufcs_powerbank_handle_event(struct ufcs_class *class,
	struct ufcs_event **event, enum ufcs_event_type target,
	int msg_type, int msg_cmd, ufcs_powerbank_parse_cb parse,
	bool *soft_reset)
{
	if ((*event)->type == UFCS_EVENT_RECV_REFUSE)
		return ufcs_powerbank_handle_refuse(class, event, msg_type,
			msg_cmd, soft_reset);
	if ((*event)->type == target)
		return ufcs_powerbank_handle_target(class, event, parse);
	if ((*event)->type == UFCS_EVENT_RECV_SOFT_RESET) {
		stop_sender_response_timer(class);
		class->state.curr = PE_STATE_SOFT_RESET;
		ufcs_free_event(class, event);
		return -EPROTO;
	}
	if ((*event)->type == UFCS_EVENT_TIMEOUT) {
		class->state.curr = PE_STATE_IDLE;
		ufcs_free_event(class, event);
		return -EPROTO;
	}

	return ufcs_powerbank_handle_unexpected(class, event);
}

static int ufcs_powerbank_wait_event(struct ufcs_class *class,
	enum ufcs_event_type target, int msg_type, int msg_cmd,
	ufcs_powerbank_parse_cb parse, bool *soft_reset)
{
	struct ufcs_event *event;
	int rc = UFCS_POWERBANK_WAIT_CONTINUE;

	do {
		event = ufcs_get_next_event(class);
		if (event == NULL) {
			if (class->event.exit)
				return 1;
			ufcs_err("can't get ufcs event\n");
			continue;
		}
		rc = ufcs_powerbank_handle_event(class, &event, target,
			msg_type, msg_cmd, parse, soft_reset);
	} while (rc == UFCS_POWERBANK_WAIT_CONTINUE);

	return rc;
}

static int ufcs_powerbank_request_info(struct ufcs_class *class,
	ufcs_powerbank_send_cb send, int data, enum ufcs_event_type target,
	int msg_type, int msg_cmd, ufcs_powerbank_parse_cb parse,
	const char *name)
{
	bool soft_reset = false;
	int rc;

	do {
		rc = send(class, data);
		if (rc < 0) {
			ufcs_err("send %s msg error, rc=%d\n", name, rc);
			return rc;
		}
		start_sender_response_timer(class);
		rc = ufcs_powerbank_wait_event(class, target, msg_type,
			msg_cmd, parse, &soft_reset);
	} while (rc == UFCS_POWERBANK_WAIT_RETRY);

	return rc;
}

int ufcs_pe_get_powerbank_basic_info(struct ufcs_class *class)
{
	return ufcs_powerbank_request_info(class, ufcs_powerbank_send_basic_info,
		0, UFCS_EVENT_RECV_POWERBANK_BASIC_INFO, UFCS_CTRL_MSG,
		CTRL_MSG_GET_POWERBANK_BASIC_INFO, ufcs_powerbank_parse_basic_event,
		"get powerbank basic info");
}

int ufcs_pe_get_powerbank_realtime_info(struct ufcs_class *class)
{
	return ufcs_powerbank_request_info(class, ufcs_powerbank_send_realtime_info,
		0, UFCS_EVENT_RECV_POWERBANK_REALTIME_INFO, UFCS_CTRL_MSG,
		CTRL_MSG_GET_POWERBANK_REALTIME_INFO,
		ufcs_powerbank_parse_realtime_event,
		"get powerbank realtime info");
}

int ufcs_pe_get_powerbank_abnormal_info(struct ufcs_class *class,
	enum ufcs_powerbank_abnormal_event_type event_type)
{
	return ufcs_powerbank_request_info(class, ufcs_powerbank_send_abnormal_info,
		event_type, UFCS_EVENT_RECV_POWERBANK_ABNORMAL_INFO,
		UFCS_DATA_MSG, DATA_MSG_POWERBANK_ABNORMAL_EVENT_TYPE,
		ufcs_powerbank_parse_abnormal_event,
		"powerbank abnormal event");
}
