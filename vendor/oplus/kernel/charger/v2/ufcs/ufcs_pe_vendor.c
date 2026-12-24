// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2023-2023 Oplus. All rights reserved.
 */

#define pr_fmt(fmt) "[PE]([%s][%d]): " fmt, __func__, __LINE__

#include <linux/types.h>
#include <linux/slab.h>
#include <linux/delay.h>
#include <linux/device.h>
#include <linux/errno.h>
#include <linux/list.h>
#include <linux/string.h>

#include "ufcs_policy_engine.h"
#include "ufcs_core.h"
#include "ufcs_event.h"
#include "ufcs_msg.h"

int ufcs_pe_oplus_get_emark_info(struct ufcs_class *class)
{
	struct ufcs_msg *msg;
	struct ufcs_event *event = NULL;
	bool soft_reset = false;
	int rc;

retry:
	rc = ufcs_send_oplus_ctrl_msg_get_emark_info_retry(class);
	if (rc < 0) {
		ufcs_err("send oplus get emark info msg error, rc=%d\n", rc);
		goto out;
	}
	start_emark_response_timer(class);

re_recv:
	event = ufcs_get_next_event(class);
	if (event == NULL) {
		if (!class->event.exit) {
			ufcs_err("can't get ufcs event\n");
			goto re_recv;
		}
		return 1;
	}

	switch (event->type) {
	case UFCS_EVENT_RECV_REFUSE:
		msg = event->msg;
		if (msg == NULL) {
			ufcs_err("msg is NULL\n");
			ufcs_free_event(class, &event);
			goto re_recv;
		}
		rc = ufcs_check_refuse_msg(class, msg, UFCS_VENDOR_MSG, 0);
		if (rc >= 0) {
			ufcs_free_event(class, &event);
			goto re_recv;
		}
		stop_emark_response_timer(class);
		if (rc == -EAGAIN) {
			if (soft_reset)
				goto out;
			ufcs_send_ctrl_msg_soft_reset(class);
			soft_reset = true;
			ufcs_free_event(class, &event);
			goto retry;
		}
		fallthrough;
	case UFCS_EVENT_TIMEOUT:
		ufcs_free_event(class, &event);
		class->state.curr = PE_STATE_IDLE;
		return -EPROTO;
	case UFCS_EVENT_OPLUS_RECV_EMARK_INFO_MSG:
		msg = event->msg;
		if (msg == NULL) {
			ufcs_err("msg is NULL\n");
			ufcs_free_event(class, &event);
			goto re_recv;
		}
		stop_emark_response_timer(class);
		class->emark_info = msg->vendor_msg.vnd_msg.data_msg.emark_info.data;
		break;
	case UFCS_EVENT_RECV_SOFT_RESET:
		stop_emark_response_timer(class);
		class->state.curr = PE_STATE_SOFT_RESET;
		return -EPROTO;
	default:
		ufcs_err("unsupported event type, type=%s\n", ufcs_get_event_name(event));
		if (event->msg) {
			rc = -ENOTSUPP;
			goto out;
		}
		ufcs_free_event(class, &event);
		goto re_recv;
	}

out:
	stop_emark_response_timer(class);
	ufcs_free_event(class, &event);
	return rc;
}

int ufcs_pe_oplus_get_power_info(struct ufcs_class *class)
{
	struct ufcs_msg *msg;
	struct ufcs_event *event = NULL;
	int i;
	bool soft_reset = false;
	int rc;

retry:
	rc = ufcs_send_oplus_ctrl_msg_get_power_info_ext_retry(class);
	if (rc < 0) {
		ufcs_err("send oplus get emark info msg error, rc=%d\n", rc);
		goto out;
	}
	start_sender_response_timer(class);

re_recv:
	event = ufcs_get_next_event(class);
	if (event == NULL) {
		if (!class->event.exit) {
			ufcs_err("can't get ufcs event\n");
			goto re_recv;
		}
		return 1;
	}

	switch (event->type) {
	case UFCS_EVENT_RECV_REFUSE:
		msg = event->msg;
		if (msg == NULL) {
			ufcs_err("msg is NULL\n");
			ufcs_free_event(class, &event);
			goto re_recv;
		}
		rc = ufcs_check_refuse_msg(class, msg, UFCS_VENDOR_MSG, 0);
		if (rc >= 0) {
			ufcs_free_event(class, &event);
			goto re_recv;
		}
		stop_sender_response_timer(class);
		if (rc == -EAGAIN) {
			if (soft_reset)
				goto out;
			ufcs_send_ctrl_msg_soft_reset(class);
			soft_reset = true;
			ufcs_free_event(class, &event);
			goto retry;
		}
		fallthrough;
	case UFCS_EVENT_TIMEOUT:
		ufcs_free_event(class, &event);
		class->state.curr = PE_STATE_IDLE;
		return -EPROTO;
	case UFCS_EVENT_OPLUS_RECV_POWER_INFO_MSG:
		msg = event->msg;
		if (msg == NULL) {
			ufcs_err("msg is NULL\n");
			ufcs_free_event(class, &event);
			goto re_recv;
		}
		stop_sender_response_timer(class);
		for (i = 0; i < UFCS_OPLUS_VND_POWER_INFO_MAX; i++) {
			if (msg->vendor_msg.vnd_msg.data_msg.power_info.data[i] == 0)
				break;
			class->pie.data[i] = msg->vendor_msg.vnd_msg.data_msg.power_info.data[i];
		}
		class->pie.num = i;
		if (class->pie.num == 0)
			ufcs_err("pie num is 0\n");
		break;
	case UFCS_EVENT_RECV_SOFT_RESET:
		stop_sender_response_timer(class);
		class->state.curr = PE_STATE_SOFT_RESET;
		return -EPROTO;
	default:
		ufcs_err("unsupported event type, type=%s\n", ufcs_get_event_name(event));
		if (event->msg) {
			rc = -ENOTSUPP;
			goto out;
		}
		ufcs_free_event(class, &event);
		goto re_recv;
	}

out:
	stop_sender_response_timer(class);
	ufcs_free_event(class, &event);
	return rc;
}

#define UFCS_OPLUS_VDM_RE_RECV	1
#define UFCS_OPLUS_VDM_RETRY	2

typedef int (*ufcs_pe_oplus_vdm_send_fn)(struct ufcs_class *class);
typedef int (*ufcs_pe_oplus_vdm_msg_handler)(struct ufcs_class *class,
	struct ufcs_msg *msg);

static int ufcs_pe_oplus_vdm_handle_refuse(struct ufcs_class *class,
	struct ufcs_event **event, bool *soft_reset)
{
	struct ufcs_msg *msg = (*event)->msg;
	int rc;

	if (msg == NULL) {
		ufcs_err("msg is NULL\n");
		ufcs_free_event(class, event);
		return UFCS_OPLUS_VDM_RE_RECV;
	}
	rc = ufcs_check_refuse_msg(class, msg, UFCS_VENDOR_MSG, 0);
	if (rc >= 0) {
		ufcs_free_event(class, event);
		return UFCS_OPLUS_VDM_RE_RECV;
	}
	stop_sender_response_timer(class);
	if (rc != -EAGAIN) {
		ufcs_free_event(class, event);
		class->state.curr = PE_STATE_IDLE;
		return -EPROTO;
	}
	if (*soft_reset)
		return rc;
	ufcs_send_ctrl_msg_soft_reset(class);
	*soft_reset = true;
	ufcs_free_event(class, event);
	return UFCS_OPLUS_VDM_RETRY;
}

static int ufcs_pe_oplus_vdm_handle_target_msg(struct ufcs_class *class,
	struct ufcs_event **event, ufcs_pe_oplus_vdm_msg_handler msg_handler)
{
	struct ufcs_msg *msg = (*event)->msg;

	if (msg == NULL) {
		ufcs_err("msg is NULL\n");
		ufcs_free_event(class, event);
		return UFCS_OPLUS_VDM_RE_RECV;
	}
	stop_sender_response_timer(class);
	return msg_handler(class, msg);
}

static int ufcs_pe_oplus_product_save_info(struct ufcs_class *class,
	struct ufcs_msg *msg)
{
	memmove(&class->pb_product_info,
		&msg->vendor_msg.vnd_msg.data_msg.pb_product_info,
		sizeof(class->pb_product_info));
	return 0;
}

static int ufcs_pe_oplus_powerbank_battery_copy(u8 *dst, u8 *src,
	u8 offset, u8 size)
{
	if (offset + size > UFCS_OPLUS_VND_POWERBANK_BATTERY_INFO_SIZE) {
		ufcs_err("invalid powerbank battery info field, offset=%u, size=%u\n",
			 offset, size);
		return -EINVAL;
	}

	memmove(dst, &src[offset], size);
	return 0;
}

static int ufcs_pe_oplus_powerbank_battery_save_info(struct ufcs_class *class,
	struct ufcs_msg *msg)
{
	struct ufcs_oplus_data_msg_powerbank_battery_info *data;
	struct ufcs_oplus_powerbank_battery_info *info = &class->pb_battery_info;

	if (msg->vendor_msg.length !=
	    UFCS_OPLUS_VND_POWERBANK_BATTERY_INFO_MSG_LEN) {
		ufcs_err("invalid powerbank battery info len=%u\n",
			 msg->vendor_msg.length);
		return -EINVAL;
	}

	data = &msg->vendor_msg.vnd_msg.data_msg.pb_batt_info;
	memset(info, 0, sizeof(*info));
	info->info_type =
		data->data[UFCS_OPLUS_VND_POWERBANK_BATTERY_INFO_TYPE_OFFSET];
	if (info->info_type > UFCS_OPLUS_VND_POWERBANK_BATTERY_INFO_TYPE_MAX) {
		ufcs_err("invalid powerbank battery info type=%u\n",
			 info->info_type);
		return -EINVAL;
	}
	if (info->info_type == UFCS_OPLUS_VND_POWERBANK_BATTERY_INFO_TYPE_ALL) {
		info->cell_count =
			data->data[UFCS_OPLUS_VND_POWERBANK_CELL_COUNT_OFFSET];
		if (info->cell_count == 0 ||
		    info->cell_count >
		    UFCS_OPLUS_VND_POWERBANK_BATTERY_INFO_TYPE_MAX) {
			ufcs_err("invalid powerbank cell count=%u\n",
				 info->cell_count);
			return -EINVAL;
		}
		return ufcs_pe_oplus_powerbank_battery_copy(info->cell_model,
			data->data, UFCS_OPLUS_VND_POWERBANK_CELL_MODEL_OFFSET,
			UFCS_OPLUS_VND_POWERBANK_CELL_MODEL_SIZE);
	} else {
		return ufcs_pe_oplus_powerbank_battery_copy(info->battery_code,
			data->data, UFCS_OPLUS_VND_POWERBANK_BATTERY_CODE_OFFSET,
			UFCS_OPLUS_VND_POWERBANK_BATTERY_CODE_SIZE);
	}
}

static int ufcs_pe_oplus_send_powerbank_battery_info(struct ufcs_class *class)
{
	return ufcs_send_oplus_ctrl_msg_get_powerbank_battery_info_retry(class,
		class->pb_battery_info.info_type);
}

static int ufcs_pe_oplus_vdm_handle_unexpected(struct ufcs_class *class,
	struct ufcs_event **event)
{
	ufcs_err("unsupported event type, type=%s\n", ufcs_get_event_name(*event));
	if ((*event)->msg)
		return -ENOTSUPP;
	ufcs_free_event(class, event);
	return UFCS_OPLUS_VDM_RE_RECV;
}

static int ufcs_pe_oplus_vdm_handle_event(struct ufcs_class *class,
	struct ufcs_event **event, bool *soft_reset,
	enum ufcs_event_type target_event, ufcs_pe_oplus_vdm_msg_handler msg_handler)
{
	switch ((*event)->type) {
	case UFCS_EVENT_RECV_REFUSE:
		return ufcs_pe_oplus_vdm_handle_refuse(class, event, soft_reset);
	case UFCS_EVENT_TIMEOUT:
		ufcs_free_event(class, event);
		class->state.curr = PE_STATE_IDLE;
		return -EPROTO;
	case UFCS_EVENT_RECV_SOFT_RESET:
		stop_sender_response_timer(class);
		class->state.curr = PE_STATE_SOFT_RESET;
		ufcs_free_event(class, event);
		return -EPROTO;
	default:
		if ((*event)->type == target_event)
			return ufcs_pe_oplus_vdm_handle_target_msg(class, event,
				msg_handler);
		return ufcs_pe_oplus_vdm_handle_unexpected(class, event);
	}
}

static int ufcs_pe_oplus_vdm_request(struct ufcs_class *class,
	ufcs_pe_oplus_vdm_send_fn send_msg, enum ufcs_event_type target_event,
	ufcs_pe_oplus_vdm_msg_handler msg_handler)
{
	struct ufcs_event *event = NULL;
	bool soft_reset = false;
	int ret;
	int rc;

retry:
	rc = send_msg(class);
	if (rc < 0) {
		ufcs_err("send oplus vdm msg error, rc=%d\n", rc);
		goto out;
	}
	start_sender_response_timer(class);

re_recv:
	event = ufcs_get_next_event(class);
	if (event == NULL) {
		if (!class->event.exit) {
			ufcs_err("can't get ufcs event\n");
			goto re_recv;
		}
		return 1;
	}

	ret = ufcs_pe_oplus_vdm_handle_event(class, &event, &soft_reset,
		target_event, msg_handler);
	if (ret == UFCS_OPLUS_VDM_RE_RECV)
		goto re_recv;
	if (ret == UFCS_OPLUS_VDM_RETRY)
		goto retry;
	if (ret == -ENOTSUPP || ret == -EAGAIN) {
		rc = ret;
		goto out;
	}
	if (ret < 0)
		return ret;

out:
	stop_sender_response_timer(class);
	ufcs_free_event(class, &event);
	return rc;
}

int ufcs_pe_oplus_get_powerbank_product_info(struct ufcs_class *class)
{
	return ufcs_pe_oplus_vdm_request(class,
		ufcs_send_oplus_ctrl_msg_get_powerbank_product_info_retry,
		UFCS_EVENT_OPLUS_RECV_POWERBANK_PRODUCT_INFO_MSG,
		ufcs_pe_oplus_product_save_info);
}

int ufcs_pe_oplus_get_powerbank_battery_info(struct ufcs_class *class,
	u8 info_type)
{
	class->pb_battery_info.info_type = info_type;
	return ufcs_pe_oplus_vdm_request(class,
		ufcs_pe_oplus_send_powerbank_battery_info,
		UFCS_EVENT_OPLUS_RECV_POWERBANK_BATTERY_INFO_MSG,
		ufcs_pe_oplus_powerbank_battery_save_info);
}
