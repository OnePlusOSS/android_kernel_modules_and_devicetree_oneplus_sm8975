// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (c) 2017-2021, The Linux Foundation. All rights reserved.
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 */

#include <linux/module.h>
#include <cam_sensor_cmn_header.h>
#include "cam_sensor_core.h"
#include "cam_sensor_util.h"
#include "cam_soc_util.h"
#include "cam_trace.h"
#include "cam_common_util.h"
#include "cam_packet_util.h"
#include "cam_req_mgr_dev.h"

#define CAM_SENSOR_PIPELINE_DELAY_MASK        0xFF
#define CAM_SENSOR_MODESWITCH_DELAY_SHIFT     8
#define CAM_SENSOR_MAX_PER_REQ_SETTINGS       4
#ifdef OPLUS_FEATURE_CAMERA_COMMON
#include "oplus_cam_sensor.h"
#include <cam_kevent_fb_custom.h>
#define STREAMOFF_RETRYNUM 15
bool chip_version_old = FALSE;

#endif

extern struct completion *cam_sensor_get_i3c_completion(uint32_t index);

static void cam_sensor_clear_deferred_streamon_info(
	struct cam_sensor_ctrl_t *s_ctrl)
{
	s_ctrl->streamon_deferred_pending = false;
	s_ctrl->expected_streamon_time = 0;
	s_ctrl->additional_defer_time = 0;
	s_ctrl->startup_exp_time = 0;
}

static int cam_sensor_notify_v4l2_error_event(
	struct cam_sensor_ctrl_t *s_ctrl,
	uint32_t error_type, uint32_t error_code)
{
	int                        rc = 0;
	struct cam_req_mgr_message req_msg = {0};

	req_msg.session_hdl = s_ctrl->bridge_intf.session_hdl;
	req_msg.u.err_msg.device_hdl = s_ctrl->bridge_intf.device_hdl;
	req_msg.u.err_msg.link_hdl = s_ctrl->bridge_intf.link_hdl;
	req_msg.u.err_msg.error_type = error_type;
	req_msg.u.err_msg.request_id = s_ctrl->last_applied_req;
	req_msg.u.err_msg.resource_size = 0x0;
	req_msg.u.err_msg.error_code = error_code;

	CAM_DBG(CAM_SENSOR,
		"v4l2 error event [type: %u code: %u] for req: %llu on %s",
		error_type, error_code, s_ctrl->last_applied_req,
		s_ctrl->sensor_name);

	rc = cam_req_mgr_notify_message(&req_msg,
		V4L_EVENT_CAM_REQ_MGR_ERROR,
		V4L_EVENT_CAM_REQ_MGR_EVENT);
	if (rc)
		CAM_ERR(CAM_SENSOR,
			"Notifying v4l2 error [type: %u code: %u] failed for req id:%llu on %s",
			error_type, error_code, s_ctrl->last_applied_req,
			s_ctrl->sensor_name);

	return rc;
}

#ifdef OPLUS_FEATURE_CAMERA_COMMON
int oplus_cam_sensor_notify_rfi_service(struct cam_sensor_ctrl_t *s_ctrl)
{
	struct cam_req_mgr_message req_msg = {0};
	int rc = 0;

	req_msg.session_hdl = s_ctrl->bridge_intf.session_hdl;
	req_msg.u.err_msg.device_hdl = s_ctrl->bridge_intf.device_hdl;
	req_msg.u.err_msg.link_hdl = s_ctrl->bridge_intf.link_hdl;
	req_msg.u.err_msg.error_type = s_ctrl->id;
	req_msg.u.err_msg.request_id = s_ctrl->last_applied_req;
	req_msg.u.err_msg.resource_size = 0x0;
	req_msg.u.err_msg.error_code = CAM_REQ_MGR_IIC_ERR_ACTUATOR_FAIL;
	rc = cam_req_mgr_notify_message(&req_msg,
		V4L_EVENT_CAM_REQ_MGR_NODE_EVENT,
		V4L_EVENT_CAM_REQ_MGR_EVENT);
	CAM_ERR(CAM_SENSOR,"Notifying v4l2 error [type: %u code: %u] failed on %d id%s",req_msg.u.err_msg.error_type, req_msg.u.err_msg.error_code, s_ctrl->id,s_ctrl->device_name);

	if (rc < 0) {
		CAM_ERR(CAM_ACTUATOR, "send event failed! rc %d", rc);
	} else {
		CAM_ERR(CAM_ACTUATOR, "send event success! rc%d", rc);
	}

	return rc;
}
#endif

static int cam_sensor_notify_msg_req_mgr(
	enum cam_req_mgr_msg_type msg_type,
	struct cam_sensor_ctrl_t *s_ctrl)
{
	int rc = 0;
	struct cam_req_mgr_notify_msg msg = {0};

	msg.link_hdl = s_ctrl->bridge_intf.link_hdl;
	msg.dev_hdl = s_ctrl->bridge_intf.device_hdl;
	msg.msg_type = msg_type;

	if (s_ctrl->bridge_intf.crm_cb &&
		s_ctrl->bridge_intf.crm_cb->add_req) {
		rc = s_ctrl->bridge_intf.crm_cb->notify_msg(&msg);
		if (rc) {
			CAM_ERR(CAM_SENSOR,
				"Notifying req mgr message: %u failed rc: %d", msg_type, rc);
		}
	}

	CAM_DBG(CAM_SENSOR,
		"Successfully notified message : %u to req mgr", msg_type);

	return rc;
}

static int cam_sensor_update_req_mgr(
	struct cam_sensor_ctrl_t *s_ctrl,
	struct cam_packet *csl_packet)
{
	int rc = 0;
	struct cam_req_mgr_add_request add_req;

	memset(&add_req, 0, sizeof(add_req));
	add_req.link_hdl = s_ctrl->bridge_intf.link_hdl;
	add_req.req_id = csl_packet->header.request_id;
	CAM_DBG(CAM_SENSOR, " Rxed Req Id: %llu",
		csl_packet->header.request_id);
	add_req.dev_hdl = s_ctrl->bridge_intf.device_hdl;
	if (s_ctrl->bridge_intf.crm_cb &&
		s_ctrl->bridge_intf.crm_cb->add_req) {
		rc = s_ctrl->bridge_intf.crm_cb->add_req(&add_req);
		if (rc) {
			if (rc == -EBADR)
				CAM_INFO(CAM_SENSOR,
					"Adding request: %llu failed with request manager rc: %d, it has been flushed",
					csl_packet->header.request_id, rc);
			else
				CAM_ERR(CAM_SENSOR,
					"Adding request: %llu failed with request manager rc: %d",
					csl_packet->header.request_id, rc);
			return rc;
		}
	}

	CAM_DBG(CAM_SENSOR, "Successfully add req: %llu to req mgr",
			add_req.req_id);
	return rc;
}

static void cam_sensor_release_stream_rsc(
	struct cam_sensor_ctrl_t *s_ctrl)
{
	struct i2c_settings_array *i2c_set = NULL;
	int rc;

	i2c_set = &(s_ctrl->i2c_data.streamoff_settings);
	if (i2c_set->is_settings_valid == 1) {
		i2c_set->is_settings_valid = -1;
		rc = delete_request(i2c_set);
		if (rc < 0)
			CAM_ERR(CAM_SENSOR,
				"failed while deleting Streamoff settings");
	}

	i2c_set = &(s_ctrl->i2c_data.streamon_settings);
	if (i2c_set->is_settings_valid == 1) {
		i2c_set->is_settings_valid = -1;
		rc = delete_request(i2c_set);
		if (rc < 0)
			CAM_ERR(CAM_SENSOR,
				"failed while deleting Streamon settings");
	}

	i2c_set = &(s_ctrl->i2c_data.debug_settings);
	if (i2c_set->is_settings_valid == 1) {
		i2c_set->is_settings_valid = -1;
		rc = delete_request(i2c_set);
		if (rc < 0)
			CAM_ERR(CAM_SENSOR,
				"failed while deleting debug settings");
	}
}

static void cam_sensor_release_per_frame_resource(
	struct cam_sensor_ctrl_t *s_ctrl)
{
	struct i2c_settings_array *i2c_set = NULL;
	int i, rc;

	if (s_ctrl->i2c_data.deferred_frame_update != NULL) {
		for (i = 0; i < MAX_PER_FRAME_ARRAY; i++) {
			i2c_set = &(s_ctrl->i2c_data.deferred_frame_update[i]);
			if (i2c_set->is_settings_valid == 1) {
				i2c_set->is_settings_valid = -1;
				rc = delete_request(i2c_set);
				if (rc < 0)
					CAM_ERR(CAM_SENSOR,
						"delete deferred frame_update setting for request: %lld rc: %d",
						i2c_set->request_id, rc);
			}
		}
	}

	if (s_ctrl->i2c_data.per_frame != NULL) {
		for (i = 0; i < MAX_PER_FRAME_ARRAY; i++) {
			i2c_set = &(s_ctrl->i2c_data.per_frame[i]);
			if (i2c_set->is_settings_valid == 1) {
				i2c_set->is_settings_valid = -1;
				rc = delete_request(i2c_set);
				if (rc < 0)
					CAM_ERR(CAM_SENSOR,
						"delete per frame setting for request: %lld rc: %d",
						i2c_set->request_id, rc);
			}
		}
	}

	if (s_ctrl->i2c_data.frame_skip != NULL) {
		for (i = 0; i < MAX_PER_FRAME_ARRAY; i++) {
			i2c_set = &(s_ctrl->i2c_data.frame_skip[i]);
			if (i2c_set->is_settings_valid == 1) {
				i2c_set->is_settings_valid = -1;
				rc = delete_request(i2c_set);
				if (rc < 0)
					CAM_ERR(CAM_SENSOR,
						"delete frame skip setting for request: %lld rc: %d",
						i2c_set->request_id, rc);
			}
		}
	}

	if (s_ctrl->i2c_data.bubble_update != NULL) {
		for (i = 0; i < MAX_PER_FRAME_ARRAY; i++) {
			i2c_set = &(s_ctrl->i2c_data.bubble_update[i]);
			if (i2c_set->is_settings_valid == 1) {
				i2c_set->is_settings_valid = -1;
				rc = delete_request(i2c_set);
				if (rc < 0)
					CAM_ERR(CAM_SENSOR,
						"delete bubble update setting for request: %lld rc: %d",
						i2c_set->request_id, rc);
			}
		}
	}
}

static int cam_sensor_handle_res_info(struct cam_sensor_res_info *res_info,
	struct cam_sensor_ctrl_t *s_ctrl)
{
	int rc = 0;
	uint32_t idx = 0, new_pipeline_delay = 0;

	if (!s_ctrl || !res_info) {
		CAM_ERR(CAM_SENSOR, "Invalid params: res_info: %s, s_ctrl: %s",
			CAM_IS_NULL_TO_STR(res_info),
			CAM_IS_NULL_TO_STR(s_ctrl));
		return -EINVAL;
	}

	idx = s_ctrl->last_updated_req % MAX_PER_FRAME_ARRAY;

	/*
	 * The res_info with req id 0 must be followed by a resolution configuration.
	 * So, we need to update last_applied_req to 0, then correct last applied
	 * info can be fetched.
	 */
	if (s_ctrl->last_updated_req == 0)
		s_ctrl->last_applied_req = 0;

	s_ctrl->sensor_res[idx].res_index = res_info->res_index;
	strscpy(s_ctrl->sensor_res[idx].caps, res_info->caps,
		sizeof(s_ctrl->sensor_res[idx].caps));
	s_ctrl->sensor_res[idx].width = res_info->width;
	s_ctrl->sensor_res[idx].height = res_info->height;
	s_ctrl->sensor_res[idx].fps = res_info->fps;
	s_ctrl->sensor_res[idx].request_id = s_ctrl->last_updated_req;
	s_ctrl->sensor_res[idx].feature_mask = CAM_SENSOR_FEATURE_NONE;
	s_ctrl->sensor_res[idx].is_mode_switch = false;
	s_ctrl->sensor_res[idx].vc_index = 0;

	if (res_info->num_valid_params > 0) {
		if (res_info->valid_param_mask & CAM_SENSOR_FEATURE_MASK)
			s_ctrl->sensor_res[idx].feature_mask =
				res_info->params[0];

		if (res_info->valid_param_mask & CAM_SENSOR_NUM_BATCHED_FRAMES)
			s_ctrl->num_batched_frames = res_info->params[1];

		if (res_info->valid_param_mask & CAM_SENSOR_PIPELINE_DELAY_UPDATE) {
			new_pipeline_delay = res_info->params[2];

			if ((new_pipeline_delay >= s_ctrl->modeswitch_delay) &&
				(new_pipeline_delay > CAM_PIPELINE_DELAY_0) &&
				(new_pipeline_delay <= CAM_PIPELINE_DELAY_MAX)) {
				s_ctrl->pipeline_delay = new_pipeline_delay;
			} else {
				CAM_ERR(CAM_SENSOR,
					"Rejecting invalid pipeline delay %d (modeswitch_delay: %d)",
					new_pipeline_delay, s_ctrl->modeswitch_delay);
				rc = -EINVAL;
			}
		}

		if (res_info->valid_param_mask & CAM_SENSOR_CSI_VC_INDEX)
			s_ctrl->sensor_res[idx].vc_index = res_info->params[3];
	}

	s_ctrl->is_res_info_updated = true;

	/* If request id is 0, it will be during an initial config/acquire */
	CAM_INFO(CAM_SENSOR,
		"Sensor[%s-%d] Feature: 0x%x updated for request id: %lld, res index: %u, width: %d, height: %d, capability: %s, fps: %u, pipeline delay: %d, vc_index: %u",
		s_ctrl->sensor_name, s_ctrl->soc_info.index,
		s_ctrl->sensor_res[idx].feature_mask,
		s_ctrl->sensor_res[idx].request_id, s_ctrl->sensor_res[idx].res_index,
		s_ctrl->sensor_res[idx].width, s_ctrl->sensor_res[idx].height,
		s_ctrl->sensor_res[idx].caps, s_ctrl->sensor_res[idx].fps,
		s_ctrl->pipeline_delay, s_ctrl->sensor_res[idx].vc_index);

	return rc;
}

static int cam_sensor_handle_frame_info(struct cam_sensor_ctrl_t *s_ctrl,
	struct cam_sensor_frame_info *frame_info)
{
	int rc = 0;
	struct cam_req_mgr_notify_msg msg = {0};

	CAM_DBG(CAM_SENSOR,
		"sensor:%d req:%llu frame info: frame sync shift:%llu frame duration:%llu blanking duration:%llu",
		s_ctrl->soc_info.index, s_ctrl->last_updated_req,
		frame_info->frame_sync_shift, frame_info->frame_duration,
		frame_info->blanking_duration);

	if (!s_ctrl->bridge_intf.crm_cb ||
		!s_ctrl->bridge_intf.crm_cb->notify_msg) {
		CAM_ERR(CAM_SENSOR, "Invalid crm_cb:%p or notify_msg:%p",
			s_ctrl->bridge_intf.crm_cb,
			s_ctrl->bridge_intf.crm_cb ?
			s_ctrl->bridge_intf.crm_cb->notify_msg :
			NULL);
		return -EINVAL;
	}

	msg.link_hdl = s_ctrl->bridge_intf.link_hdl;
	msg.req_id = s_ctrl->last_updated_req;
	msg.dev_hdl = s_ctrl->bridge_intf.device_hdl;
	msg.msg_type = CAM_REQ_MGR_MSG_SENSOR_FRAME_INFO;
	msg.u.frame_info.frame_sync_shift = frame_info->frame_sync_shift;
	msg.u.frame_info.frame_duration = frame_info->frame_duration;
	msg.u.frame_info.blanking_duration = frame_info->blanking_duration;
	if ((s_ctrl->stream_off_on_flush) && (s_ctrl->sensor_state == CAM_SENSOR_SW_STANDBY))
		msg.u.frame_info.use_for_wd = true;

	rc = s_ctrl->bridge_intf.crm_cb->notify_msg(&msg);
	if (rc) {
		CAM_ERR(CAM_SENSOR,
			"Failed to notify msg SENSOR_FRAME_INFO to CRM at req:%llu, rc:%d",
			s_ctrl->last_updated_req, rc);
		return rc;
	}

	return rc;
}

static int32_t cam_sensor_find_table_idx(struct cam_sensor_ctrl_t *s_ctrl,
	uint64_t req_id)
{
	int32_t idx = -1, i, tmp_idx;

	for (i = 0; i < MAX_PER_FRAME_ARRAY; i++) {
		tmp_idx = s_ctrl->req_table_wr_idx;
		cam_common_dec_idx(&tmp_idx, i, MAX_PER_FRAME_ARRAY);
		if (s_ctrl->req_table[tmp_idx] == req_id)
			idx = tmp_idx;
	}

	return idx;
}

static int cam_sensor_fill_last_applied_info(struct cam_sensor_ctrl_t *s_ctrl,
	struct cam_sensor_last_applied_info *last_applied_info)
{
	uint32_t idx, prev_idx, delta;
	uint64_t prev_req_id;

	if (s_ctrl->pipeline_delay < s_ctrl->modeswitch_delay) {
		CAM_ERR(CAM_SENSOR, "Invalid pipeline delay info, p_delay:%d m_delay:%d",
			s_ctrl->pipeline_delay, s_ctrl->modeswitch_delay);
		return -EINVAL;
	}

	delta = s_ctrl->pipeline_delay - s_ctrl->modeswitch_delay;

	if (s_ctrl->last_applied_req > delta) {
		idx = cam_sensor_find_table_idx(s_ctrl, s_ctrl->last_applied_req);
		if (idx < 0) {
			CAM_ERR(CAM_SENSOR, "Sensor[%d] can't find req:%llu in req table",
				s_ctrl->soc_info.index, s_ctrl->last_applied_req);
			return -EINVAL;
		}

		cam_common_dec_idx(&idx, delta, MAX_PER_FRAME_ARRAY);
		prev_req_id = s_ctrl->req_table[idx];
		prev_idx = prev_req_id % MAX_PER_FRAME_ARRAY;

		/*
		 * If prev req id is 0 or it isn't a mode switch req, then we just
		 * need to take last applied req res info rather than prev applied
		 * res info.
		 */
		if ((prev_req_id == 0) ||
			(s_ctrl->sensor_res[prev_idx].is_mode_switch == false))
			idx = s_ctrl->last_applied_req % MAX_PER_FRAME_ARRAY;
		else
			idx = prev_idx;
	} else if ((s_ctrl->last_applied_req > 0) && (s_ctrl->last_applied_req < delta)) {
		idx = cam_sensor_find_table_idx(s_ctrl, s_ctrl->last_applied_req);
		if (idx < 0) {
			CAM_ERR(CAM_SENSOR, "Sensor[%d] can't find req:%llu in req table",
				s_ctrl->soc_info.index, s_ctrl->last_applied_req);
			return -EINVAL;
		}
	} else {
		idx = 0;
	}

	last_applied_info->req_id = s_ctrl->last_applied_req;
	last_applied_info->feature_mask = s_ctrl->sensor_res[idx].feature_mask;
	last_applied_info->res_index = s_ctrl->sensor_res[idx].res_index;
	last_applied_info->num_valid_params = 1;
	last_applied_info->valid_param_mask = CAM_SENSOR_LAST_APPLIED_CSI_VC_INDEX;
	last_applied_info->params[0] = s_ctrl->sensor_res[idx].vc_index;

	CAM_INFO(CAM_SENSOR,
		"Sensor[%d] last applied info, req:%lld feature_mask:0x%x res_idx:%d vc_index:%u",
		s_ctrl->soc_info.index, last_applied_info->req_id,
		last_applied_info->feature_mask, last_applied_info->res_index,
		s_ctrl->sensor_res[idx].vc_index);

	return 0;
}

static int32_t cam_sensor_generic_blob_handler(void *user_data,
	uint32_t blob_type, uint32_t blob_size, uint8_t *blob_data)
{
	int rc = 0;
	struct cam_sensor_ctrl_t *s_ctrl =
		(struct cam_sensor_ctrl_t *) user_data;

	if (!blob_data || !blob_size) {
		CAM_ERR(CAM_SENSOR, "Invalid blob info %pK %u", blob_data,
			blob_size);
		return -EINVAL;
	}

	switch (blob_type) {
	case CAM_SENSOR_GENERIC_BLOB_RES_INFO: {
		struct cam_sensor_res_info *res_info =
			(struct cam_sensor_res_info *) blob_data;

		if (blob_size < sizeof(struct cam_sensor_res_info)) {
			CAM_ERR(CAM_SENSOR, "RES_INFO: Invalid blob size expected: 0x%x actual: 0x%x",
				sizeof(struct cam_sensor_res_info), blob_size);
			return -EINVAL;
		}

		rc = cam_sensor_handle_res_info(res_info, s_ctrl);
		break;
	}
	case CAM_SENSOR_GENERIC_BLOB_FRAME_INFO: {
		struct cam_sensor_frame_info *frame_info =
			(struct cam_sensor_frame_info *) blob_data;

		if (blob_size < sizeof(struct cam_sensor_frame_info)) {
			CAM_ERR(CAM_SENSOR, "FRAME_INFO: Invalid blob size expected: 0x%x actual: 0x%x",
				sizeof(struct cam_sensor_frame_info), blob_size);
			return -EINVAL;
		}

		rc = cam_sensor_handle_frame_info(s_ctrl, frame_info);
		break;
	}
	case CAM_SENSOR_GENERIC_BLOB_QUERY_LAST_APPLIED_INFO: {
		struct cam_sensor_last_applied_info *last_applied_info =
			(struct cam_sensor_last_applied_info *) blob_data;

		if (blob_size < sizeof(struct cam_sensor_last_applied_info)) {
			CAM_ERR(CAM_SENSOR,
				"Sensor:%d QUERY_LAST_APPLIED_INFO: Invalid blob size expected: 0x%x actual: 0x%x",
				s_ctrl->soc_info.index, sizeof(struct cam_sensor_last_applied_info),
				blob_size);
			return -EINVAL;
		}

		if ((s_ctrl->sensor_state != CAM_SENSOR_ACQUIRE) &&
			(s_ctrl->sensor_state != CAM_SENSOR_SW_STANDBY) &&
			(s_ctrl->sensor_state != CAM_SENSOR_CONFIG)) {
			CAM_WARN(CAM_SENSOR, "sensor:%d get last applied info in state:%d",
				s_ctrl->soc_info.index, s_ctrl->sensor_state);
		}

		rc = cam_sensor_fill_last_applied_info(s_ctrl, last_applied_info);
		break;
	}
	case CAM_SENSOR_GENERIC_BLOB_POWER_STATUS: {
		struct cam_sensor_power_state *current_power_state =
			(struct cam_sensor_power_state *) blob_data;

		if (blob_size < sizeof(struct cam_sensor_power_state)) {
			CAM_ERR(CAM_SENSOR,
				"Sensor:%d POWER_STATE_INFO: Invalid blob size expected: 0x%x actual: 0x%x",
				s_ctrl->soc_info.index, sizeof(struct cam_sensor_power_state),
				blob_size);
			return -EINVAL;
		}

		current_power_state->is_hw_standby = s_ctrl->sensor_state == CAM_SENSOR_HW_STANDBY;
		rc = 0;
		break;
	}
	case CAM_SENSOR_GENERIC_BLOB_EXPECTED_STREAMON_INFO: {
		struct cam_sensor_expected_streamon_info *expected_streamon_info =
			(struct cam_sensor_expected_streamon_info *) blob_data;

		if (blob_size < sizeof(struct cam_sensor_expected_streamon_info)) {
			CAM_ERR(CAM_SENSOR,
				"Sensor:%s:%d EXPECTED_STREAMON_TIME: Invalid blob size expected: 0x%zx actual: 0x%x",
				s_ctrl->sensor_name, s_ctrl->soc_info.index,
				sizeof(struct cam_sensor_expected_streamon_info), blob_size);
			return -EINVAL;
		}

		if (s_ctrl->sensor_state == CAM_SENSOR_START) {
			CAM_WARN(CAM_SENSOR, "sensor:%s:%d get EXPECTED_STREAMON_TIME in state:%d",
				s_ctrl->sensor_name, s_ctrl->soc_info.index,
				s_ctrl->sensor_state);
			return -EPERM;
		}

		s_ctrl->expected_streamon_time = expected_streamon_info->expected_streamon_time;
		s_ctrl->additional_defer_time = expected_streamon_info->additional_defer_time;
		s_ctrl->startup_exp_time = expected_streamon_info->startup_exp_time;

		CAM_DBG(CAM_SENSOR,
			"Sensor:%s:%d expected_streamon_time:%llu additional_defer_time:%llu startup_exp_time:%llu curr_time:%llu",
			s_ctrl->sensor_name, s_ctrl->soc_info.index,
			s_ctrl->expected_streamon_time,
			s_ctrl->additional_defer_time,
			s_ctrl->startup_exp_time,
			ktime_get_boottime_ns());
		break;
	}
	default:
		CAM_WARN(CAM_SENSOR, "Invalid blob type %d", blob_type);
		break;
	}

	return rc;
}

static int32_t cam_sensor_pkt_parse(struct cam_sensor_ctrl_t *s_ctrl,
	void *arg)
{
	int32_t i, rc = 0;
	uintptr_t generic_ptr;
	struct cam_control *ioctl_ctrl = NULL;
	struct cam_packet *csl_packet = NULL;
	struct cam_packet *csl_packet_u = NULL;
	struct cam_cmd_buf_desc *cmd_desc = NULL;
	struct cam_buf_io_cfg *io_cfg = NULL;
	struct i2c_settings_array *i2c_reg_settings = NULL;
	struct i2c_settings_array *i2c_set_per_req[CAM_SENSOR_MAX_PER_REQ_SETTINGS];
	size_t len_of_buff = 0;
	size_t remain_len = 0;
	int64_t prev_updated_req;
	uint32_t cmd_buf_type, idx;
	struct cam_config_dev_cmd config;
	struct i2c_data_settings *i2c_data = NULL;
	bool is_sensor_read = false;

	ioctl_ctrl = (struct cam_control *)arg;

	if (ioctl_ctrl->handle_type != CAM_HANDLE_USER_POINTER) {
		CAM_ERR(CAM_SENSOR, "Invalid Handle Type");
		return -EINVAL;
	}

	if (copy_from_user(&config,
		u64_to_user_ptr(ioctl_ctrl->handle),
		sizeof(config)))
		return -EFAULT;

	rc = cam_mem_get_cpu_buf(
		config.packet_handle,
		&generic_ptr,
		&len_of_buff);
	if (rc < 0) {
		CAM_ERR(CAM_SENSOR, "Failed in getting the packet: %d", rc);
		return rc;
	}

	remain_len = len_of_buff;
	if ((sizeof(struct cam_packet) > len_of_buff) ||
		((size_t)config.offset >= len_of_buff -
		sizeof(struct cam_packet))) {
		CAM_ERR(CAM_SENSOR,
			"Inval cam_packet strut size: %zu, len_of_buff: %zu",
			 sizeof(struct cam_packet), len_of_buff);
		rc = -EINVAL;
		goto put_ref;
	}

	remain_len -= (size_t)config.offset;
	csl_packet_u = (struct cam_packet *)(generic_ptr +
		(uint32_t)config.offset);
	rc = cam_packet_util_copy_pkt_to_kmd(csl_packet_u, &csl_packet, remain_len);
	if (rc) {
		CAM_ERR(CAM_SENSOR, "Copying packet to KMD failed");
		goto put_ref;
	}

	if ((csl_packet->header.op_code & 0xFFFFFF) !=
		CAM_SENSOR_PACKET_OPCODE_SENSOR_INITIAL_CONFIG &&
		(csl_packet->header.op_code & 0xFFFFFF) !=
		CAM_SENSOR_PACKET_OPCODE_SENSOR_STREAMOFF &&
		csl_packet->header.request_id <= s_ctrl->last_flush_req
		&& s_ctrl->last_flush_req != 0) {
		CAM_ERR(CAM_SENSOR,
			"reject request %lld, last request to flush %u",
			csl_packet->header.request_id, s_ctrl->last_flush_req);
		rc = -EBADR;
		goto end;
	}

	if (csl_packet->header.request_id > s_ctrl->last_flush_req)
		s_ctrl->last_flush_req = 0;

	if ((int64_t)csl_packet->header.request_id < 0) {
		CAM_ERR(CAM_SENSOR,
			"Invalid request_id: %lld for opcode: 0x%x on %s, rejecting packet",
			(int64_t)csl_packet->header.request_id,
			csl_packet->header.op_code & 0xFFFFFF,
			s_ctrl->sensor_name);
		rc = -EINVAL;
		goto end;
	}

	prev_updated_req = s_ctrl->last_updated_req;
	s_ctrl->is_res_info_updated = false;

	i2c_data = &(s_ctrl->i2c_data);
	CAM_DBG(CAM_SENSOR, "%s:%d Header OpCode: %d",
		s_ctrl->sensor_name, s_ctrl->soc_info.index,
		csl_packet->header.op_code);
	switch (csl_packet->header.op_code & 0xFFFFFF) {
	case CAM_SENSOR_PACKET_OPCODE_SENSOR_INITIAL_CONFIG: {
		i2c_reg_settings = &i2c_data->init_settings;
		i2c_reg_settings->request_id = 0;
		i2c_reg_settings->is_settings_valid = 1;
		break;
	}
#ifdef OPLUS_FEATURE_CAMERA_COMMON
	case CAM_SENSOR_PACKET_OPCODE_SENSOR_RESOLUTION: {
		i2c_reg_settings = &i2c_data->resolution_settings;
		i2c_reg_settings->request_id = 0;
		i2c_reg_settings->is_settings_valid = 1;
		break;
	}
	case CAM_SENSOR_PACKET_OPCODE_SENSOR_QSC: {
		i2c_reg_settings = &i2c_data->qsc_settings;
		i2c_reg_settings->request_id = 0;
		i2c_reg_settings->is_settings_valid = 1;
		break;
	}
	case CAM_SENSOR_PACKET_OPCODE_SENSOR_LSC: {
		i2c_reg_settings = &i2c_data->lsc_settings;
		i2c_reg_settings->request_id = 0;
		i2c_reg_settings->is_settings_valid = 1;
		break;
	}
	case CAM_SENSOR_PACKET_OPCODE_SENSOR_AWBOTP: {
		i2c_reg_settings = &i2c_data->awbotp_settings;
		i2c_reg_settings->request_id = 0;
		i2c_reg_settings->is_settings_valid = 1;
		break;
	}
	case CAM_SENSOR_PACKET_OPCODE_SENSOR_SPC: {
		i2c_reg_settings = &i2c_data->spc_settings;
		i2c_reg_settings->request_id = 0;
		i2c_reg_settings->is_settings_valid = 1;
		break;
	}
#endif
	case CAM_SENSOR_PACKET_OPCODE_SENSOR_CONFIG: {
		i2c_reg_settings = &i2c_data->config_settings;
		i2c_reg_settings->request_id = 0;
		i2c_reg_settings->is_settings_valid = 1;
		break;
	}
	case CAM_SENSOR_PACKET_OPCODE_SENSOR_STREAMON: {
		if (s_ctrl->streamon_count > 0) {
			delete_request(&i2c_data->streamon_settings);
			s_ctrl->streamon_count = 0;
		}

		s_ctrl->streamon_count = s_ctrl->streamon_count + 1;
		i2c_reg_settings = &i2c_data->streamon_settings;
		i2c_reg_settings->request_id = 0;
		i2c_reg_settings->is_settings_valid = 1;
		break;
	}
	case CAM_SENSOR_PACKET_OPCODE_SENSOR_STREAMOFF: {
		if (s_ctrl->streamoff_count > 0) {
			delete_request(&i2c_data->streamoff_settings);
			s_ctrl->streamoff_count = 0;
		}

		s_ctrl->streamoff_count = s_ctrl->streamoff_count + 1;
		i2c_reg_settings = &i2c_data->streamoff_settings;
		i2c_reg_settings->request_id = 0;
		i2c_reg_settings->is_settings_valid = 1;
		break;
	}
	case CAM_SENSOR_PACKET_OPCODE_SENSOR_READ: {
		i2c_reg_settings = &(i2c_data->read_settings);
		i2c_reg_settings->request_id = 0;
		i2c_reg_settings->is_settings_valid = 1;

		CAM_DBG(CAM_SENSOR, "number of IO configs: %d:",
			csl_packet->num_io_configs);
		if (csl_packet->num_io_configs == 0) {
			CAM_ERR(CAM_SENSOR, "No I/O configs to process");
			goto end;
		}

		io_cfg = (struct cam_buf_io_cfg *) ((uint8_t *)
			&csl_packet->payload_flex +
			csl_packet->io_configs_offset);

		if (io_cfg == NULL) {
			CAM_ERR(CAM_SENSOR, "I/O config is invalid(NULL)");
			goto end;
		}

		is_sensor_read = true;
		break;
	}
	case CAM_SENSOR_PACKET_OPCODE_SENSOR_UPDATE: {
		if (s_ctrl->sensor_state < CAM_SENSOR_SW_STANDBY) {
			CAM_WARN(CAM_SENSOR,
				"Rxed Update packets without linking in state: %d",
				s_ctrl->sensor_state);
			goto end;
		}

		s_ctrl->req_table[s_ctrl->req_table_wr_idx] = csl_packet->header.request_id;
		cam_common_inc_idx(&s_ctrl->req_table_wr_idx, 1, MAX_PER_FRAME_ARRAY);

		i2c_reg_settings =
			&i2c_data->per_frame[csl_packet->header.request_id %
				MAX_PER_FRAME_ARRAY];
		CAM_DBG(CAM_SENSOR, "Received Packet: %lld req: %lld",
			csl_packet->header.request_id % MAX_PER_FRAME_ARRAY,
			csl_packet->header.request_id);
		if (i2c_reg_settings->is_settings_valid == 1) {
			//Need to clean the previous i2c settings here
			i2c_set_per_req[0] = &i2c_data->per_frame[csl_packet->header.request_id %
				MAX_PER_FRAME_ARRAY];
			i2c_set_per_req[1] = &i2c_data->deferred_frame_update[csl_packet->header.request_id %
				MAX_PER_FRAME_ARRAY];
			i2c_set_per_req[2] = &i2c_data->frame_skip[csl_packet->header.request_id %
				MAX_PER_FRAME_ARRAY];
			i2c_set_per_req[3] = &i2c_data->bubble_update[csl_packet->header.request_id %
				MAX_PER_FRAME_ARRAY];

			for (i = 0; i < CAM_SENSOR_MAX_PER_REQ_SETTINGS; i++) {
				CAM_DBG(CAM_SENSOR, "setting list idx:%d, request_id:%lld, is_settings_valid:%d",
					i, i2c_set_per_req[i]->request_id, i2c_set_per_req[i]->is_settings_valid);
				if ((i2c_set_per_req[i]->request_id) &&
					(i2c_set_per_req[i]->is_settings_valid == 1)) {
						i2c_set_per_req[i]->request_id = 0;
						rc = delete_request(i2c_set_per_req[i]);
						if (rc < 0)
							CAM_ERR(CAM_SENSOR, "Delete request Failed during parse pkt rc:%d", rc);
				}
			}
		}
		break;
	}
	case CAM_SENSOR_PACKET_OPCODE_SENSOR_FRAME_SKIP_UPDATE: {
		if (s_ctrl->sensor_state < CAM_SENSOR_SW_STANDBY) {
			CAM_WARN(CAM_SENSOR,
				"Rxed Update packets without linking in state: %d",
				s_ctrl->sensor_state);
			goto end;
		}

		i2c_reg_settings =
			&i2c_data->frame_skip[csl_packet->header.request_id %
				MAX_PER_FRAME_ARRAY];
		CAM_DBG(CAM_SENSOR, "Received not ready packet: %lld req: %lld",
			csl_packet->header.request_id % MAX_PER_FRAME_ARRAY,
			csl_packet->header.request_id);
		break;
	}
	case CAM_SENSOR_PACKET_OPCODE_SENSOR_BUBBLE_UPDATE: {
		if (s_ctrl->sensor_state < CAM_SENSOR_SW_STANDBY) {
			CAM_WARN(CAM_SENSOR,
				"Rxed Update packets without linking in state: %d",
				s_ctrl->sensor_state);
			goto end;
		}

		i2c_reg_settings =
			&i2c_data->bubble_update[csl_packet->header.request_id %
				MAX_PER_FRAME_ARRAY];
		CAM_DBG(CAM_SENSOR, "Received bubble update packet: %lld req: %lld",
			csl_packet->header.request_id % MAX_PER_FRAME_ARRAY,
			csl_packet->header.request_id);
		break;
	}
	case CAM_SENSOR_PACKET_OPCODE_DEBUG_SETTINGS: {
		i2c_reg_settings = &(i2c_data->debug_settings);
		if (i2c_reg_settings->is_settings_valid == 1) {
			delete_request(i2c_reg_settings);
			CAM_DBG(CAM_SENSOR,
				"Sensor[%s] overriting debug settings packet",
				s_ctrl->sensor_name);
		}
		i2c_reg_settings->request_id = csl_packet->header.request_id;
		i2c_reg_settings->is_settings_valid = 1;
		CAM_DBG(CAM_SENSOR,
			"Sensor[%s] received debug settings packet req: %lld",
			s_ctrl->sensor_name, i2c_reg_settings->request_id);
		break;
	}
	case CAM_SENSOR_PACKET_OPCODE_SENSOR_NOP: {
		if (s_ctrl->sensor_state < CAM_SENSOR_SW_STANDBY) {
			CAM_WARN(CAM_SENSOR,
				"Rxed Update packets without linking in state: %d",
				s_ctrl->sensor_state);
			goto end;
		}

		s_ctrl->req_table[s_ctrl->req_table_wr_idx] = csl_packet->header.request_id;
		cam_common_inc_idx(&s_ctrl->req_table_wr_idx, 1, MAX_PER_FRAME_ARRAY);

		i2c_reg_settings =
			&i2c_data->per_frame[csl_packet->header.request_id %
				MAX_PER_FRAME_ARRAY];
		i2c_reg_settings->request_id = csl_packet->header.request_id;
		i2c_reg_settings->is_settings_valid = 1;

		rc = cam_sensor_update_req_mgr(s_ctrl, csl_packet);
		if (rc && rc != -EBADR)
			CAM_ERR(CAM_SENSOR,
				"Failed in adding request to req_mgr");
		break;
	}
	default:
		CAM_ERR(CAM_SENSOR, "Invalid Packet Header opcode: %d",
			csl_packet->header.op_code & 0xFFFFFF);
		rc = -EINVAL;
		goto end;
	}

	cmd_desc = (struct cam_cmd_buf_desc *)
		((uint8_t *)&csl_packet->payload +
		csl_packet->cmd_buf_offset);

	CAM_DBG(CAM_SENSOR, "cam:%d req:%llu number of command buffers:%d",
		s_ctrl->soc_info.index, csl_packet->header.request_id,
		csl_packet->num_cmd_buf);

	for (i = 0; i < csl_packet->num_cmd_buf; i++) {
		if (!cmd_desc[i].length)
			continue;

		rc = cam_packet_util_validate_cmd_desc(&cmd_desc[i]);
		if (rc) {
			CAM_ERR(CAM_SENSOR, "invalud cmd[%d] buf", i);
			rc = -EINVAL;
			goto end;
		}

		cmd_buf_type = cmd_desc[i].meta_data;
		CAM_DBG(CAM_SENSOR, "cam:%d cmd_buf_type:%d",
			s_ctrl->soc_info.index, cmd_buf_type);

		switch (cmd_buf_type) {
		case CAM_SENSOR_PACKET_I2C_COMMANDS: {
			rc = cam_sensor_i2c_command_parser(&s_ctrl->io_master_info,
				i2c_reg_settings, &cmd_desc[i], 1, io_cfg);
			if (rc < 0) {
				CAM_ERR(CAM_SENSOR, "Fail parsing I2C Pkt: %d", rc);
				goto end;
			}

			if ((is_sensor_read) && (io_cfg != NULL)) {
				rc = cam_sensor_util_add_read_buf_to_list(&(s_ctrl->read_buf_list),
					io_cfg->mem_handle[0]);
				if (rc < 0) {
					CAM_ERR(CAM_SENSOR, "Add read buf to list failed rc:%d", rc);
					goto end;
				}
			}
			break;
		}
		case CAM_SENSOR_PACKET_DEFERRED_I2C_COMMANDS_META: {
			struct i2c_settings_array *i2c_reg_settings_deferred = NULL;

			i2c_reg_settings_deferred =
				&i2c_data->deferred_frame_update[csl_packet->header.request_id %
					MAX_PER_FRAME_ARRAY];

			if (i2c_reg_settings_deferred->is_settings_valid)
				CAM_WARN(CAM_SENSOR,
					"Sensor[%s] receiving duplicate deferred meta settings for req: %llu",
					s_ctrl->sensor_name, csl_packet->header.request_id);

			i2c_reg_settings_deferred->request_id = csl_packet->header.request_id;
			rc = cam_sensor_i2c_command_parser(&s_ctrl->io_master_info,
				i2c_reg_settings_deferred, &cmd_desc[i], 1, io_cfg);
			if (rc < 0) {
				CAM_ERR(CAM_SENSOR, "Fail parsing I2C Pkt: %d", rc);
				goto end;
			}
			break;
		}
		case CAM_SENSOR_PACKET_GENERIC_BLOB: {
			s_ctrl->last_updated_req = csl_packet->header.request_id;
			idx = s_ctrl->last_updated_req % MAX_PER_FRAME_ARRAY;

			rc = cam_packet_util_process_generic_cmd_buffer(&cmd_desc[i],
				cam_sensor_generic_blob_handler, s_ctrl);
			if (rc)
				s_ctrl->sensor_res[idx].request_id = 0;

			break;
		}
		case CAM_SENSOR_PACKET_BUBBLE_UPD_I2C_COMMANDS_META: {
			struct i2c_settings_array *i2c_reg_settings_bubble = NULL;

			i2c_reg_settings_bubble =
				&i2c_data->bubble_update[csl_packet->header.request_id %
				MAX_PER_FRAME_ARRAY];
			if (i2c_reg_settings_bubble->is_settings_valid)
				CAM_WARN(CAM_SENSOR,
					"Sensor[%s] receiving duplicate bubble meta settings for req: %llu",
					s_ctrl->sensor_name, csl_packet->header.request_id);
			i2c_reg_settings_bubble->request_id = csl_packet->header.request_id;
			rc = cam_sensor_i2c_command_parser(&s_ctrl->io_master_info,
				i2c_reg_settings_bubble, &cmd_desc[i], 1, io_cfg);
			if (rc < 0) {
				CAM_ERR(CAM_SENSOR, "Fail parsing I2C Pkt: %d", rc);
				goto end;
			}
			break;
		}
		case CAM_SENSOR_PACKET_FRAME_SKIP_I2C_COMMANDS_META: {
			struct i2c_settings_array *i2c_reg_settings_frame_skip = NULL;

			i2c_reg_settings_frame_skip =
				&i2c_data->frame_skip[csl_packet->header.request_id %
				MAX_PER_FRAME_ARRAY];
			if (i2c_reg_settings_frame_skip->is_settings_valid)
				CAM_WARN(CAM_SENSOR,
					"Sensor[%s] receiving duplicate frame skip meta settings for req: %llu",
					s_ctrl->sensor_name, csl_packet->header.request_id);
			i2c_reg_settings_frame_skip->request_id = csl_packet->header.request_id;

			rc = cam_sensor_i2c_command_parser(&s_ctrl->io_master_info,
				i2c_reg_settings_frame_skip, &cmd_desc[i], 1, io_cfg);
			if (rc < 0) {
				CAM_ERR(CAM_SENSOR, "Fail parsing I2C Pkt: %d", rc);
				goto end;
			}
			break;
		}
		default:
			CAM_ERR(CAM_SENSOR, "invalid cmd buf type %d",
				cmd_buf_type);
			rc = -EINVAL;
			goto end;
		}
	}

	/*
	 * If no res info in current request, then we pick previous
	 * resolution info as current resolution info.
	 * Don't copy the sensor resolution info when the request id
	 * is invalid.
	 */
	if ((!s_ctrl->is_res_info_updated) && (csl_packet->header.request_id != 0)) {
		/*
		 * Update the last updated req at two places.
		 * 1# Got generic blob: The req id can be zero for the initial res info updating
		 * 2# Copy previous res info: The req id can't be zero, in case some queue info
		 * are override by slot0.
		 */
		s_ctrl->last_updated_req = csl_packet->header.request_id;
		s_ctrl->sensor_res[s_ctrl->last_updated_req % MAX_PER_FRAME_ARRAY] =
			s_ctrl->sensor_res[prev_updated_req % MAX_PER_FRAME_ARRAY];
	}

	if ((csl_packet->header.op_code & 0xFFFFFF) ==
		CAM_SENSOR_PACKET_OPCODE_SENSOR_UPDATE) {
		i2c_reg_settings->request_id =
			csl_packet->header.request_id;
		rc = cam_sensor_update_req_mgr(s_ctrl, csl_packet);
		if (rc) {
			if (rc != -EBADR)
				CAM_ERR(CAM_SENSOR,
					"Failed in adding request to req_mgr");
			goto end;
		}
	}

	if ((csl_packet->header.op_code & 0xFFFFFF) ==
		CAM_SENSOR_PACKET_OPCODE_SENSOR_FRAME_SKIP_UPDATE) {
		i2c_reg_settings->request_id =
			csl_packet->header.request_id;
	}

	if ((csl_packet->header.op_code & 0xFFFFFF) ==
		CAM_SENSOR_PACKET_OPCODE_SENSOR_BUBBLE_UPDATE) {
		i2c_reg_settings->request_id =
			csl_packet->header.request_id;
	}

end:
	cam_common_mem_free(csl_packet);
put_ref:
	cam_mem_put_cpu_buf(config.packet_handle);
	return rc;
}

static int32_t cam_sensor_i2c_modes_util(
	struct camera_io_master *io_master_info,
	struct i2c_settings_list *i2c_list)
{
	int32_t rc = 0;
	uint32_t i, size;

	if (i2c_list->op_code == CAM_SENSOR_I2C_WRITE_RANDOM) {
		rc = camera_io_dev_write(io_master_info,
			&(i2c_list->i2c_settings));
		if (rc < 0) {
			CAM_ERR(CAM_SENSOR,
				"Failed to random write I2C settings: %d",
				rc);
			return rc;
		}
	} else if (i2c_list->op_code == CAM_SENSOR_I2C_WRITE_SEQ) {
		rc = camera_io_dev_write_continuous(
			io_master_info,
			&(i2c_list->i2c_settings),
			CAM_SENSOR_I2C_WRITE_SEQ);
		if (rc < 0) {
			CAM_ERR(CAM_SENSOR,
				"Failed to seq write I2C settings: %d",
				rc);
			return rc;
		}
	} else if (i2c_list->op_code == CAM_SENSOR_I2C_WRITE_BURST) {
		rc = camera_io_dev_write_continuous(
			io_master_info,
			&(i2c_list->i2c_settings),
			CAM_SENSOR_I2C_WRITE_BURST);
		if (rc < 0) {
			CAM_ERR(CAM_SENSOR,
				"Failed to burst write I2C settings: %d",
				rc);
			return rc;
		}
	} else if (i2c_list->op_code == CAM_SENSOR_I2C_POLL) {
		size = i2c_list->i2c_settings.size;
		for (i = 0; i < size; i++) {
			rc = camera_io_dev_poll(
			io_master_info,
			i2c_list->i2c_settings.reg_setting[i].reg_addr,
			i2c_list->i2c_settings.reg_setting[i].reg_data,
			i2c_list->i2c_settings.reg_setting[i].data_mask,
			i2c_list->i2c_settings.addr_type,
			i2c_list->i2c_settings.data_type,
			i2c_list->i2c_settings.reg_setting[i].delay);
			if (rc < 0) {
				CAM_ERR(CAM_SENSOR,
					"i2c poll apply setting Fail: %d", rc);
				return rc;
			}
		}
	} else if (i2c_list->op_code == CAM_SENSOR_I2C_READ_RANDOM) {
		size = i2c_list->i2c_settings.size;
		for (i = 0; i < size; i++) {
			rc = camera_io_dev_read(
				io_master_info,
				i2c_list->i2c_settings.reg_setting[i].reg_addr,
				&i2c_list->i2c_settings.reg_setting[i].reg_data,
				i2c_list->i2c_settings.addr_type,
				i2c_list->i2c_settings.data_type,
				false);
			if (rc < 0) {
				CAM_ERR(CAM_SENSOR, "Failed to random read I2C settings: %d", rc);
				return rc;
			}
		}
	} else if (i2c_list->op_code == CAM_SENSOR_I2C_READ_SEQ) {
		rc = camera_io_dev_read_seq(
			io_master_info,
			i2c_list->i2c_settings.reg_setting[0].reg_addr,
			i2c_list->i2c_settings.read_buff,
			i2c_list->i2c_settings.addr_type,
			i2c_list->i2c_settings.data_type,
			i2c_list->i2c_settings.size);
		if (rc < 0) {
			CAM_ERR(CAM_SENSOR, "Failed to seq read I2C settings: %d", rc);
			return rc;
		}
	}

	return rc;
}

static int32_t cam_sensor_update_i2c_info(struct cam_cmd_i2c_info *i2c_info,
	struct cam_sensor_ctrl_t *s_ctrl)
{
	int32_t rc = 0;
	struct cam_sensor_cci_client   *cci_client = NULL;
	struct cam_sensor_qup_client   *qup_client = NULL;

	if (s_ctrl->io_master_info.master_type == CCI_MASTER) {
		cci_client = s_ctrl->io_master_info.cci_client;
		if (!cci_client) {
			CAM_ERR(CAM_SENSOR, "failed: cci_client %pK",
				cci_client);
			return -EINVAL;
		}
		cci_client->cci_i2c_master = s_ctrl->io_master_info.cci_client->cci_i2c_master;
		cci_client->sid = i2c_info->slave_addr >> 1;
		cci_client->retries = 3;
		cci_client->id_map = 0;
		cci_client->i2c_freq_mode = i2c_info->i2c_freq_mode;
		CAM_DBG(CAM_SENSOR, "CCI: %d Master: %d slave_addr: 0x%x freq_mode: %d",
			cci_client->cci_device, cci_client->cci_i2c_master, i2c_info->slave_addr,
			i2c_info->i2c_freq_mode);
	} else if (s_ctrl->io_master_info.master_type == I2C_MASTER) {
		qup_client = s_ctrl->io_master_info.qup_client;
		if (!qup_client) {
			CAM_ERR(CAM_SENSOR, "failed: qup_client %pK",
				qup_client);
			return -EINVAL;
		}
		qup_client->i2c_client->addr = i2c_info->slave_addr;
		CAM_DBG(CAM_SENSOR, "Slave addr: 0x%x", i2c_info->slave_addr);
	}

	s_ctrl->sensordata->slave_info.sensor_slave_addr =
		i2c_info->slave_addr;
	return rc;
}

static int32_t cam_sensor_update_slave_info(void *probe_info,
	uint32_t cmd, struct cam_sensor_ctrl_t *s_ctrl, uint8_t probe_ver)
{
	int32_t rc = 0;
	struct cam_cmd_probe *sensor_probe_info;
	struct cam_cmd_probe_v2 *sensor_probe_info_v2;

	memset(s_ctrl->sensor_name, 0, CAM_SENSOR_NAME_MAX_SIZE);
	memset(s_ctrl->io_master_info.sensor_name, 0, CAM_SENSOR_NAME_MAX_SIZE);

	if (probe_ver == CAM_SENSOR_PACKET_OPCODE_SENSOR_PROBE) {
		sensor_probe_info = (struct cam_cmd_probe *)probe_info;
		s_ctrl->sensordata->slave_info.sensor_id_reg_addr =
			sensor_probe_info->reg_addr;
		s_ctrl->sensordata->slave_info.sensor_id =
			sensor_probe_info->expected_data;
		s_ctrl->sensordata->slave_info.sensor_id_mask =
			sensor_probe_info->data_mask;
		s_ctrl->pipeline_delay =
			sensor_probe_info->reserved;
		s_ctrl->modeswitch_delay = 0;

		s_ctrl->sensor_probe_addr_type = sensor_probe_info->addr_type;
		s_ctrl->sensor_probe_data_type = sensor_probe_info->data_type;

		s_ctrl->probe_sensor_slave_addr = 0;
	} else if (probe_ver == CAM_SENSOR_PACKET_OPCODE_SENSOR_PROBE_V2) {
		sensor_probe_info_v2 = (struct cam_cmd_probe_v2 *)probe_info;
		s_ctrl->sensordata->slave_info.sensor_id_reg_addr =
			sensor_probe_info_v2->reg_addr;
		s_ctrl->sensordata->slave_info.sensor_id =
			sensor_probe_info_v2->expected_data;
		s_ctrl->sensordata->slave_info.sensor_id_mask =
			sensor_probe_info_v2->data_mask;
		s_ctrl->pipeline_delay =
			(sensor_probe_info_v2->pipeline_delay &
			CAM_SENSOR_PIPELINE_DELAY_MASK);
		s_ctrl->modeswitch_delay = (sensor_probe_info_v2->pipeline_delay >>
			CAM_SENSOR_MODESWITCH_DELAY_SHIFT);
		s_ctrl->sensor_probe_addr_type =
			sensor_probe_info_v2->addr_type;
		s_ctrl->sensor_probe_data_type =
			sensor_probe_info_v2->data_type;

		memcpy(s_ctrl->sensor_name, sensor_probe_info_v2->sensor_name,
			CAM_SENSOR_NAME_MAX_SIZE-1);

		s_ctrl->probe_sensor_slave_addr =
			sensor_probe_info_v2->reserved[0];
		memcpy(s_ctrl->io_master_info.sensor_name, sensor_probe_info_v2->sensor_name,
			CAM_SENSOR_NAME_MAX_SIZE-1);
	}

	CAM_DBG(CAM_SENSOR,
		"%s Sensor Addr: 0x%x sensor_id: 0x%x sensor_mask: 0x%x sensor_pipeline_delay:0x%x",
		s_ctrl->sensor_name,
		s_ctrl->sensordata->slave_info.sensor_id_reg_addr,
		s_ctrl->sensordata->slave_info.sensor_id,
		s_ctrl->sensordata->slave_info.sensor_id_mask,
		s_ctrl->pipeline_delay);
	return rc;
}

static int32_t cam_handle_cmd_buffers_for_probe(void *cmd_buf,
	struct cam_sensor_ctrl_t *s_ctrl,
	int32_t probe_cmd_type, uint32_t cmd,
	uint32_t cmd_buf_length, size_t remain_len,
	uint32_t probe_ver, struct cam_cmd_buf_desc *cmd_desc)
{
	int32_t rc = 0;
	size_t required_size = 0;

	switch (probe_cmd_type) {
	case CAM_PROBE_SENSOR_I2C_CMD: {
		struct cam_cmd_i2c_info *i2c_info = NULL;
		void *probe_info;

		if (probe_ver == CAM_SENSOR_PACKET_OPCODE_SENSOR_PROBE)
			required_size = sizeof(struct cam_cmd_i2c_info) +
				sizeof(struct cam_cmd_probe);
		else if(probe_ver == CAM_SENSOR_PACKET_OPCODE_SENSOR_PROBE_V2)
			required_size = sizeof(struct cam_cmd_i2c_info) +
				sizeof(struct cam_cmd_probe_v2);

		if (remain_len < required_size) {
			CAM_ERR(CAM_SENSOR,
				"not enough buffer for cam_cmd_i2c_info");
			return -EINVAL;
		}
		i2c_info = (struct cam_cmd_i2c_info *)cmd_buf;
		rc = cam_sensor_update_i2c_info(i2c_info, s_ctrl);
		if (rc < 0) {
			CAM_ERR(CAM_SENSOR, "Failed in Updating the i2c Info");
			return rc;
		}
		probe_info = cmd_buf + sizeof(struct cam_cmd_i2c_info);
		rc = cam_sensor_update_slave_info(probe_info, cmd, s_ctrl,
							probe_ver);
		if (rc < 0) {
			CAM_ERR(CAM_SENSOR, "Updating the slave Info");
			return rc;
		}
#ifdef OPLUS_FEATURE_CAMERA_COMMON
		probe_info = (struct cam_cmd_probe *)
		    (cmd_buf + sizeof(struct cam_cmd_i2c_info) + sizeof(struct cam_cmd_probe_v2));
		rc = cam_sensor_update_id_info(probe_info, s_ctrl);

		if (rc < 0) {
		    CAM_ERR(CAM_SENSOR, "Updating the id Info");
		    return rc;
		}
#endif
	}
		break;
	case CAM_PROBE_SENSOR_POWER_SEQUENCE_CMD: {
		rc = cam_sensor_update_power_settings(cmd_buf,
			cmd_buf_length, &s_ctrl->sensordata->power_info,
			remain_len);
		if (rc < 0) {
			CAM_ERR(CAM_SENSOR,
				"Failed in updating power settings");
			return rc;
		}
	}
		break;

	case CAM_PROBE_SENSOR_REG_BANK_UNLOCK_CMD: {
		struct i2c_settings_array *i2c_reg_settings = NULL;
		struct i2c_data_settings *i2c_data = NULL;

		CAM_DBG(CAM_SENSOR, "reg_bank unlock settings");
		i2c_data = &(s_ctrl->i2c_data);
		i2c_reg_settings = &i2c_data->reg_bank_unlock_settings;
		delete_request(i2c_reg_settings);
		i2c_reg_settings->request_id = 0;
		rc = cam_sensor_i2c_command_parser(&s_ctrl->io_master_info,
				i2c_reg_settings, cmd_desc, 1, NULL);
		if (rc < 0) {
			CAM_ERR(CAM_SENSOR,
				"Failed in updating reg_bank unlock settings");
			return rc;
		}
	}
		break;
	case CAM_PROBE_SENSOR_REG_BANK_LOCK_CMD: {
		struct i2c_settings_array *i2c_reg_settings = NULL;
		struct i2c_data_settings *i2c_data = NULL;

		CAM_DBG(CAM_SENSOR, "reg_bank lock settings");
		i2c_data = &(s_ctrl->i2c_data);
		i2c_reg_settings = &i2c_data->reg_bank_lock_settings;
		delete_request(i2c_reg_settings);
		i2c_reg_settings->request_id = 0;
		rc = cam_sensor_i2c_command_parser(&s_ctrl->io_master_info,
				i2c_reg_settings, cmd_desc, 1, NULL);
		if (rc < 0) {
			CAM_ERR(CAM_SENSOR,
				"Failed in updating reg_bank lock settings");
			return rc;
		}
	}
		break;
	case CAM_PROBE_SENSOR_I2C_SWITCH_I3C_CMD: {
		struct i2c_settings_array *i2c_reg_settings = NULL;
		struct i2c_data_settings *i2c_data = NULL;

		CAM_DBG(CAM_SENSOR, "Updating the switch i2c to i3c settings");
		i2c_data = &(s_ctrl->i2c_data);
		i2c_reg_settings = &i2c_data->i2c_switch_i3c_settings;
		delete_request(i2c_reg_settings);
		i2c_reg_settings->request_id = 0;
		rc = cam_sensor_i2c_command_parser(&s_ctrl->io_master_info,
				i2c_reg_settings, cmd_desc, 1, NULL);
		if (rc < 0) {
			CAM_ERR(CAM_SENSOR,
				"Failed in updating switch i2c to i3c settings");
			return rc;
		}
	}
		break;

	default:
		CAM_ERR(CAM_SENSOR, "Invalid probe cmd type: %u", probe_cmd_type);
		rc = -EINVAL;
		break;
	}
	return rc;
}

#ifdef OPLUS_FEATURE_CAMERA_COMMON
int32_t cam_handle_mem_ptr(uint64_t handle, uint32_t cmd,
	struct cam_sensor_ctrl_t *s_ctrl)
#else
static int32_t cam_handle_mem_ptr(uint64_t handle, uint32_t cmd,
	struct cam_sensor_ctrl_t *s_ctrl)
#endif
{
	int rc = 0, i;
	uint32_t *cmd_buf;
	void *ptr;
	size_t len;
	struct cam_packet *pkt = NULL;
	struct cam_packet *pkt_u = NULL;
	struct cam_cmd_buf_desc *cmd_desc = NULL;
	uintptr_t cmd_buf1 = 0;
	uintptr_t packet = 0;
	size_t    remain_len = 0;
	uint32_t  probe_ver = 0;
	uint32_t  meta_or_index;

	rc = cam_mem_get_cpu_buf(handle,
		&packet, &len);
	if (rc < 0) {
		CAM_ERR(CAM_SENSOR, "Failed to get the command Buffer");
		return -EINVAL;
	}

	pkt_u = (struct cam_packet *)packet;
	if (pkt_u == NULL) {
		CAM_ERR(CAM_SENSOR, "packet pos is invalid");
		rc = -EINVAL;
		goto put_ref;
	}

	rc = cam_packet_util_copy_pkt_to_kmd(pkt_u, &pkt, len);
	if (rc) {
		CAM_ERR(CAM_SENSOR, "Copying packet to KMD failed");
		goto put_ref;
	}

	if ((len < sizeof(struct cam_packet)) ||
		(pkt->cmd_buf_offset >= (len - sizeof(struct cam_packet)))) {
		CAM_ERR(CAM_SENSOR, "Not enough buf provided");
		rc = -EINVAL;
		goto end;
	}

	cmd_desc = (struct cam_cmd_buf_desc *)
		((uint32_t *)&pkt->payload_flex + pkt->cmd_buf_offset/4);
	if (cmd_desc == NULL) {
		CAM_ERR(CAM_SENSOR, "command descriptor pos is invalid");
		rc = -EINVAL;
		goto end;
	}

	probe_ver = pkt->header.op_code & 0xFFFFFF;
	CAM_DBG(CAM_SENSOR, "Received Header opcode: %u", probe_ver);

	for (i = 0; i < pkt->num_cmd_buf; i++) {
		rc = cam_packet_util_validate_cmd_desc(&cmd_desc[i]);
		if (rc)
			goto end;

		if (!(cmd_desc[i].length))
			continue;
		rc = cam_mem_get_cpu_buf(cmd_desc[i].mem_handle,
			&cmd_buf1, &len);
		if (rc < 0) {
			CAM_ERR(CAM_SENSOR,
				"Failed to parse the command Buffer Header");
			goto end;
		}
		if (cmd_desc[i].offset >= len) {
			CAM_ERR(CAM_SENSOR,
				"offset past length of buffer");
			cam_mem_put_cpu_buf(cmd_desc[i].mem_handle);
			rc = -EINVAL;
			goto end;
		}
		remain_len = len - cmd_desc[i].offset;
		if (cmd_desc[i].length > remain_len) {
			CAM_ERR(CAM_SENSOR,
				"Not enough buffer provided for cmd");
			cam_mem_put_cpu_buf(cmd_desc[i].mem_handle);
			rc = -EINVAL;
			goto end;
		}
		cmd_buf = (uint32_t *)cmd_buf1;
		cmd_buf += cmd_desc[i].offset/4;
		ptr = (void *) cmd_buf;

		/*
		 * If it's 0, only accept it if i == 0 (likely intentional).
		 * Otherwise, fall back to i for backward compatibility.
		 */
		if ((cmd_desc[i].meta_data != 0) || (i == 0)) {
			meta_or_index = cmd_desc[i].meta_data;
			CAM_DBG(CAM_SENSOR, "Using meta_data (%u) for cmd_desc[%d]",
				meta_or_index,
				i);
		} else {
			meta_or_index = i;
			CAM_DBG(CAM_SENSOR, "meta_data (%u) invalid or default, using index (%d)",
				cmd_desc[i].meta_data,
				i);
		}
		rc = cam_handle_cmd_buffers_for_probe(ptr, s_ctrl,
			meta_or_index, cmd, cmd_desc[i].length,
			remain_len, probe_ver, &cmd_desc[i]);

		if (rc < 0) {
			CAM_ERR(CAM_SENSOR,
				"Failed to parse the command Buffer Header");
			cam_mem_put_cpu_buf(cmd_desc[i].mem_handle);
			goto end;
		}
		cam_mem_put_cpu_buf(cmd_desc[i].mem_handle);
	}

end:
	cam_common_mem_free(pkt);
put_ref:
	cam_mem_put_cpu_buf(handle);
	return rc;
}
#ifdef OPLUS_FEATURE_CAMERA_COMMON
EXPORT_SYMBOL(cam_handle_mem_ptr);
#endif

static void cam_sensor_query_cap(struct cam_sensor_ctrl_t *s_ctrl,
	struct  cam_sensor_query_cap *query_cap)
{
	query_cap->pos_roll = s_ctrl->sensordata->pos_roll;
	query_cap->pos_pitch = s_ctrl->sensordata->pos_pitch;
	query_cap->pos_yaw = s_ctrl->sensordata->pos_yaw;
	query_cap->secure_camera = 0;
	query_cap->actuator_slot_id =
		s_ctrl->sensordata->subdev_id[SUB_MODULE_ACTUATOR];
	query_cap->csiphy_slot_id =
		s_ctrl->sensordata->subdev_id[SUB_MODULE_CSIPHY];
	query_cap->eeprom_slot_id =
		s_ctrl->sensordata->subdev_id[SUB_MODULE_EEPROM];
	query_cap->flash_slot_id =
		s_ctrl->sensordata->subdev_id[SUB_MODULE_LED_FLASH];
	query_cap->ois_slot_id =
		s_ctrl->sensordata->subdev_id[SUB_MODULE_OIS];
	query_cap->slot_info =
		s_ctrl->soc_info.index;
}

static uint16_t cam_sensor_id_by_mask(struct cam_sensor_ctrl_t *s_ctrl,
	uint32_t chipid)
{
	uint16_t sensor_id = (uint16_t)(chipid & 0xFFFF);
	int16_t sensor_id_mask = s_ctrl->sensordata->slave_info.sensor_id_mask;

	if (!sensor_id_mask)
		sensor_id_mask = ~sensor_id_mask;

	sensor_id &= sensor_id_mask;
	sensor_id_mask &= -sensor_id_mask;
	sensor_id_mask -= 1;
	while (sensor_id_mask) {
		sensor_id_mask >>= 1;
		sensor_id >>= 1;
	}
	return sensor_id;
}

static int cam_sensor_dump_req_settings(
	struct cam_sensor_ctrl_t *s_ctrl,
	enum cam_sensor_packet_opcodes opcode,
	uint64_t req_id,
	struct i2c_settings_list *i2c_list)
{
	int i = 0;
	struct cam_sensor_i2c_reg_setting *i2c_settings = NULL;
	struct cam_sensor_i2c_reg_array *reg_setting = NULL;

	if (!s_ctrl || ! i2c_list) {
		CAM_ERR(CAM_SENSOR, "Invalid args");
		return -EINVAL;
	}

	i2c_settings = &(i2c_list->i2c_settings);
	if (!i2c_settings)
		return 0;

	reg_setting = i2c_settings->reg_setting;
	if (!reg_setting)
		return 0;

	for (i = 0; i < i2c_settings->size; i++)
		CAM_INFO(CAM_SENSOR,
			"S[%s-%d] Req[%llu] Opcode[%d] [%d/%d] 0x%x=0x%x",
			s_ctrl->sensor_name,
			s_ctrl->soc_info.index,
			req_id,
			opcode,
			i,
			i2c_settings->size,
			reg_setting[i].reg_addr,
			reg_setting[i].reg_data);

	return 0;
}

void cam_sensor_shutdown(struct cam_sensor_ctrl_t *s_ctrl)
{
	struct cam_sensor_power_ctrl_t *power_info =
		&s_ctrl->sensordata->power_info;
	int rc = 0;

	if ((s_ctrl->sensor_state == CAM_SENSOR_INIT) &&
		(s_ctrl->is_probe_succeed == 0))
		return;

	cam_sensor_clear_deferred_streamon_info(s_ctrl);
	hrtimer_cancel(&s_ctrl->streamon_timer);

	cam_sensor_release_stream_rsc(s_ctrl);
	cam_sensor_release_per_frame_resource(s_ctrl);

	if (s_ctrl->sensor_state != CAM_SENSOR_INIT)
		cam_sensor_power_down(s_ctrl);

	if (s_ctrl->bridge_intf.device_hdl != -1) {
		rc = cam_destroy_device_hdl(s_ctrl->bridge_intf.device_hdl);
		if (rc < 0)
			CAM_ERR(CAM_SENSOR,
				"dhdl already destroyed: rc = %d", rc);
	}

	s_ctrl->bridge_intf.device_hdl = -1;
	s_ctrl->bridge_intf.link_hdl = -1;
	s_ctrl->bridge_intf.session_hdl = -1;
	CAM_MEM_FREE(power_info->power_setting);
	CAM_MEM_FREE(power_info->power_down_setting);
	power_info->power_setting = NULL;
	power_info->power_down_setting = NULL;
	power_info->power_setting_size = 0;
	power_info->power_down_setting_size = 0;
	s_ctrl->streamon_count = 0;
	s_ctrl->streamoff_count = 0;
	s_ctrl->is_probe_succeed = 0;
	s_ctrl->last_flush_req = 0;
	s_ctrl->sensor_state = CAM_SENSOR_INIT;
#ifdef OPLUS_FEATURE_CAMERA_COMMON
	s_ctrl->streamon_num = 0;
#endif
}

#ifdef OPLUS_FEATURE_CAMERA_COMMON
int cam_sensor_match_id(struct cam_sensor_ctrl_t *s_ctrl)
#else
static int cam_sensor_match_id(struct cam_sensor_ctrl_t *s_ctrl)
#endif
{
	int rc = 0;
	uint32_t chipid = 0;
	struct cam_camera_slave_info *slave_info;

	slave_info = &(s_ctrl->sensordata->slave_info);

	if (!slave_info) {
		CAM_ERR(CAM_SENSOR, " failed: %pK",
			 slave_info);
		return -EINVAL;
	}

	if (s_ctrl->hw_no_ops)
		return rc;

	if (s_ctrl->io_master_info.master_type == I2C_MASTER) {
		if (s_ctrl->probe_sensor_slave_addr != 0) {
			CAM_DBG(CAM_SENSOR, "%s read id: 0x%x -> 0x%x", s_ctrl->sensor_name,
				s_ctrl->io_master_info.qup_client->i2c_client->addr,
				s_ctrl->probe_sensor_slave_addr);
			s_ctrl->io_master_info.qup_client->i2c_client->addr =
				s_ctrl->probe_sensor_slave_addr;
		}
	} else if (s_ctrl->io_master_info.master_type == CCI_MASTER) {
		if (s_ctrl->probe_sensor_slave_addr != 0) {
			CAM_DBG(CAM_SENSOR, "%s read id: 0x%x -> 0x%x", s_ctrl->sensor_name,
				s_ctrl->io_master_info.cci_client->sid << 1,
				s_ctrl->probe_sensor_slave_addr);
			s_ctrl->io_master_info.cci_client->sid =
				s_ctrl->probe_sensor_slave_addr >> 1;
		}
	}
#ifdef OPLUS_FEATURE_CAMERA_COMMON
	oplus_get_sensor_gpio_status(s_ctrl);
	int ret = 0;
	ret = oplus_sensor_special_config(s_ctrl);
	if (ret < 0) {
		CAM_ERR(CAM_SENSOR, "oplus_sensor_special_config failed ret:%d", ret);
		return -EINVAL;
	}
#endif
	rc = camera_io_dev_read(
		&(s_ctrl->io_master_info),
		slave_info->sensor_id_reg_addr,
		&chipid, s_ctrl->sensor_probe_addr_type,
		s_ctrl->sensor_probe_data_type, true);
#ifdef OPLUS_FEATURE_CAMERA_COMMON
	oplus_get_sensor_gpio_status(s_ctrl);
#endif
	CAM_DBG(CAM_SENSOR, "%s read id: 0x%x expected id 0x%x:",
		s_ctrl->sensor_name, chipid, slave_info->sensor_id);

	if (cam_sensor_id_by_mask(s_ctrl, chipid) != slave_info->sensor_id) {
		CAM_WARN(CAM_SENSOR, "%s read id: 0x%x expected id 0x%x:",
				s_ctrl->sensor_name, chipid,
				slave_info->sensor_id);
		return -ENODEV;
	}
#ifdef OPLUS_FEATURE_CAMERA_COMMON
        rc = cam_sensor_match_id_oem(s_ctrl,chipid);
#endif
	return rc;
}
#ifdef OPLUS_FEATURE_CAMERA_COMMON
EXPORT_SYMBOL(cam_sensor_match_id);
#endif

static bool cam_sensor_cancel_deferred_streamon(
	struct cam_sensor_ctrl_t *s_ctrl)
{
	if (!s_ctrl->streamon_deferred_pending)
		return false;

	/*
	 * Do not use hrtimer_cancel() as the only serialization mechanism.
	 * The hrtimer callback may already have queued the worker before the
	 * stop/flush path gets here. Clear the pending flag while holding
	 * cam_sensor_mutex so such a worker becomes a nop after it gets the
	 * mutex.
	 */
	hrtimer_cancel(&s_ctrl->streamon_timer);
	cam_sensor_clear_deferred_streamon_info(s_ctrl);

	CAM_DBG(CAM_SENSOR, "sensor:%s cancelled deferred stream-on",
		s_ctrl->sensor_name);

	return true;
}

static int cam_sensor_stream_off(struct cam_sensor_ctrl_t *s_ctrl)
{
	int               rc = 0;
	struct timespec64 ts;
	uint64_t          ms, sec, min, hrs;
	bool              deferred_streamon_cancelled;

	deferred_streamon_cancelled = cam_sensor_cancel_deferred_streamon(s_ctrl);

	if (deferred_streamon_cancelled) {
		/*
		 * Stream-on was not physically applied yet, so no streamoff
		 * I2C sequence is required. Treat STOP_DEV as a successful
		 * cancellation of the pending deferred stream-on.
		 */
		cam_sensor_release_per_frame_resource(s_ctrl);
		s_ctrl->last_flush_req = 0;
		s_ctrl->sensor_state = CAM_SENSOR_ACQUIRE;
		s_ctrl->stream_off_on_flush = false;
		CAM_INFO(CAM_SENSOR,
			"%s the deferred steram on is cancelled by stream_off",
			s_ctrl->sensor_name);
		return 0;
	}

	if (s_ctrl->sensor_state != CAM_SENSOR_START &&
		(s_ctrl->sensor_state != CAM_SENSOR_SW_STANDBY)) {
		rc = -EINVAL;
		CAM_WARN(CAM_SENSOR,
			"Not in right state to stop %s state: %d",
			s_ctrl->sensor_name, s_ctrl->sensor_state);
		goto end;
	}

	if (!s_ctrl->stream_off_on_flush &&
		s_ctrl->i2c_data.streamoff_settings.is_settings_valid &&
		(s_ctrl->i2c_data.streamoff_settings.request_id == 0)) {
#ifdef OPLUS_FEATURE_CAMERA_COMMON
		for(int i = 0 ;i < STREAMOFF_RETRYNUM; i++) {
			rc = cam_sensor_apply_settings(s_ctrl, 0,
				CAM_SENSOR_PACKET_OPCODE_SENSOR_STREAMOFF);
			if (rc < 0)
			{
				CAM_ERR(CAM_SENSOR,
					"cannot apply streamoff settings for %s.try %d times,total %d times",
					s_ctrl->sensor_name,i,STREAMOFF_RETRYNUM);
				usleep_range(200000, 200000);//200ms
			}
			else
				break;
		}
#else
		rc = cam_sensor_apply_settings(s_ctrl, 0,
			CAM_SENSOR_PACKET_OPCODE_SENSOR_STREAMOFF);
		if (rc < 0)
			CAM_ERR(CAM_SENSOR,
				"cannot apply streamoff settings for %s",
				s_ctrl->sensor_name);
#endif
	}

	cam_sensor_release_per_frame_resource(s_ctrl);
	s_ctrl->last_flush_req = 0;
	s_ctrl->sensor_state = CAM_SENSOR_ACQUIRE;
	s_ctrl->stream_off_on_flush = false;

	CAM_GET_TIMESTAMP(ts);
	CAM_CONVERT_TIMESTAMP_FORMAT(ts, hrs, min, sec, ms);

	CAM_INFO(CAM_SENSOR,
		"%llu:%llu:%llu.%llu CAM_STOP_DEV Success for %s sensor_id:0x%x,sensor_slave_addr:0x%x",
		hrs, min, sec, ms,
		s_ctrl->sensor_name,
		s_ctrl->sensordata->slave_info.sensor_id,
		s_ctrl->sensordata->slave_info.sensor_slave_addr);

end:
	return rc;
}

static int cam_sensor_stream_on(struct cam_sensor_ctrl_t *s_ctrl)
{
	int rc = 0;
	struct timespec64 ts;
	uint64_t ms, sec, min, hrs;
	struct cam_req_mgr_timer_notify timer;
	uint64_t t_start, t_after_apply;

	if ((s_ctrl->sensor_state == CAM_SENSOR_INIT) ||
		(s_ctrl->sensor_state == CAM_SENSOR_START) ||
		(s_ctrl->sensor_state == CAM_SENSOR_HW_STANDBY) ||
		(s_ctrl->sensor_state == CAM_SENSOR_SW_STANDBY)) {
		rc = -EINVAL;
		CAM_WARN(CAM_SENSOR,
			"Not in right state to start %s state: %d",
			s_ctrl->sensor_name,
			s_ctrl->sensor_state);
		goto end;
	}

	t_start = ktime_get_boottime_ns();

	if (s_ctrl->i2c_data.streamon_settings.is_settings_valid &&
		(s_ctrl->i2c_data.streamon_settings.request_id == 0)) {
		rc = cam_sensor_apply_settings(s_ctrl, 0,
			CAM_SENSOR_PACKET_OPCODE_SENSOR_STREAMON);
		if (rc < 0) {
			CAM_ERR(CAM_SENSOR,
				"cannot apply streamon settings for %s",
				s_ctrl->sensor_name);
			goto end;
		}
	}

	t_after_apply = ktime_get_boottime_ns();

	CAM_INFO(CAM_SENSOR,
		"sensor:%s:%d streamon_timing: expected_ts:%llu additional_time:%llu actual_ts:%llu delta_to_expected_us:%lld delta_to_additional_us:%lld apply_settings_us:%llu",
		s_ctrl->sensor_name,
		s_ctrl->soc_info.index,
		s_ctrl->expected_streamon_time,
		s_ctrl->additional_defer_time,
		t_start,
		(s_ctrl->expected_streamon_time < t_start) ?
			(int64_t)(t_start - s_ctrl->expected_streamon_time) / CAM_COMMON_NS_PER_US :
			(int64_t)(s_ctrl->expected_streamon_time - t_start) / CAM_COMMON_NS_PER_US,
		(s_ctrl->expected_streamon_time + s_ctrl->additional_defer_time < t_start) ?
			(int64_t)(t_start - s_ctrl->expected_streamon_time -
				s_ctrl->additional_defer_time) / CAM_COMMON_NS_PER_US :
			(int64_t)(s_ctrl->expected_streamon_time + s_ctrl->additional_defer_time -
				t_start) / CAM_COMMON_NS_PER_US,
		(t_after_apply - t_start) / CAM_COMMON_NS_PER_US);

	s_ctrl->sensor_state = CAM_SENSOR_START;

	if (s_ctrl->stream_off_after_eof)
		s_ctrl->is_stopped_by_user = false;

	/*
	 * Store the stream-on boot timestamp (right after the stream-on
	 * settings were written over i2c). On the first SOF, the ISP context
	 * sends its first SOF boot timestamp through CRM to this sensor, which
	 * uses this value to measure the stream-on to first-SOF latency.
	 */
	s_ctrl->streamon_boot_ts = t_after_apply;

	if (s_ctrl->bridge_intf.crm_cb &&
		s_ctrl->bridge_intf.crm_cb->notify_timer) {
		timer.link_hdl = s_ctrl->bridge_intf.link_hdl;
		timer.dev_hdl = s_ctrl->bridge_intf.device_hdl;
		timer.state = true;
		rc = s_ctrl->bridge_intf.crm_cb->notify_timer(&timer);
		if (rc) {
			CAM_ERR(CAM_SENSOR,
				"%s Enable CRM SOF freeze timer failed rc: %d",
				s_ctrl->sensor_name, rc);
			s_ctrl->sensor_state = CAM_SENSOR_ACQUIRE;
			goto end;
		}
	}

	CAM_GET_TIMESTAMP(ts);
	CAM_CONVERT_TIMESTAMP_FORMAT(ts, hrs, min, sec, ms);

	CAM_INFO(CAM_SENSOR,
		"%llu:%llu:%llu.%llu CAM_START_DEV Success for %s:%d sensor_id:0x%x,sensor_slave_addr:0x%x num_batched_frames:%d",
		hrs, min, sec, ms,
		s_ctrl->sensor_name,
		s_ctrl->soc_info.index,
		s_ctrl->sensordata->slave_info.sensor_id,
		s_ctrl->sensordata->slave_info.sensor_slave_addr,
		s_ctrl->num_batched_frames);

end:
	return rc;
}

static int cam_sensor_process_stream_on(void *priv, void *data)
{
	int rc = 0;
	struct cam_sensor_ctrl_t *s_ctrl = NULL;

	if (!data || !priv) {
		CAM_ERR(CAM_SENSOR, "input args NULL %pK %pK", data, priv);
		return -EINVAL;
	}

	s_ctrl = (struct cam_sensor_ctrl_t *)priv;

	mutex_lock(&s_ctrl->cam_sensor_mutex);
	/*
	 * STOP/FLUSH streamoff may cancel the deferred stream-on after the
	 * hrtimer callback has queued this worker but before the worker gets
	 * cam_sensor_mutex. In that case the worker must not apply stream-on.
	 */
	if (!s_ctrl->streamon_deferred_pending) {
		CAM_INFO(CAM_SENSOR, "sensor:%s deferred stream-on cancelled",
			s_ctrl->sensor_name);
		mutex_unlock(&s_ctrl->cam_sensor_mutex);
		return 0;
	}

	s_ctrl->streamon_deferred_pending = false;
	rc = cam_sensor_stream_on(s_ctrl);
	cam_sensor_clear_deferred_streamon_info(s_ctrl);
	mutex_unlock(&s_ctrl->cam_sensor_mutex);

	return rc;
}

enum hrtimer_restart cam_sensor_streamon_timer_func(struct hrtimer *timer)
{
	int                                      rc = 0;
	struct cam_sensor_ctrl_t                *s_ctrl = NULL;
	struct cam_worker_wrapper_taskdata_args  task;
	struct crm_task_payload                 *task_data;

	s_ctrl = (struct cam_sensor_ctrl_t *)container_of(timer,
		struct cam_sensor_ctrl_t, streamon_timer);

	rc = cam_worker_wrapper_get(s_ctrl->streamon_worker_ctx, &task);
	if (rc) {
		CAM_ERR(CAM_CRM, "sensor:%s No empty task", s_ctrl->sensor_name);
		goto err;
	}

	task_data = (struct crm_task_payload *)cam_worker_wrapper_get_task_payload(
		s_ctrl->streamon_worker_ctx, &task);
	if (!task_data) {
		CAM_ERR(CAM_CRM, "get task payload failed.");
		goto err;
	}

	task.task_priority = WORKER_TASK_PRIORITY_0;

	cam_worker_wrapper_enqueue(s_ctrl->streamon_worker_ctx,
		&task, s_ctrl, task_data, &cam_sensor_process_stream_on,
		"cam_sensor_streamon_timer_func");

err:
	return HRTIMER_NORESTART;
}

int32_t cam_sensor_driver_cmd(struct cam_sensor_ctrl_t *s_ctrl,
	void *arg)
{
	int rc = 0, pkt_opcode = 0;
	struct cam_control *cmd = (struct cam_control *)arg;
	struct cam_sensor_power_ctrl_t *power_info = NULL;

#ifdef OPLUS_FEATURE_CAMERA_COMMON
	char trace[64] = {0};
	char fb_payload[PAYLOAD_LENGTH] = {0};
#endif

	if (!s_ctrl || !arg) {
		CAM_ERR(CAM_SENSOR, "s_ctrl is NULL");
		return -EINVAL;
	}

	power_info = &s_ctrl->sensordata->power_info;

	if (cmd->op_code != CAM_SENSOR_PROBE_CMD) {
		if (cmd->handle_type != CAM_HANDLE_USER_POINTER) {
			CAM_ERR(CAM_SENSOR, "Invalid handle type: %d",
				cmd->handle_type);
			return -EINVAL;
		}
	}

	mutex_lock(&(s_ctrl->cam_sensor_mutex));
	switch (cmd->op_code) {
	case CAM_SENSOR_PROBE_CMD: {
		if (s_ctrl->is_probe_succeed == 1) {
			CAM_WARN(CAM_SENSOR,
				"Sensor %s already Probed in the slot",
				s_ctrl->sensor_name);
			break;
		}

		if (cmd->handle_type ==
			CAM_HANDLE_MEM_HANDLE) {
			rc = cam_handle_mem_ptr(cmd->handle, cmd->op_code,
				s_ctrl);
			if (rc < 0) {
				CAM_ERR(CAM_SENSOR, "Get Buffer Handle Failed");
				goto release_mutex;
			}
		} else {
			CAM_ERR(CAM_SENSOR, "Invalid Command Type: %d",
				cmd->handle_type);
			rc = -EINVAL;
			goto release_mutex;
		}

		/* Parse and fill vreg params for powerup settings */
		rc = msm_camera_fill_vreg_params(
			&s_ctrl->soc_info,
			s_ctrl->sensordata->power_info.power_setting,
			s_ctrl->sensordata->power_info.power_setting_size);
		if (rc < 0) {
			CAM_ERR(CAM_SENSOR,
				"Fail in filling vreg params for %s PUP rc %d",
				s_ctrl->sensor_name, rc);
			goto free_power_settings;
		}

		/* Parse and fill vreg params for powerdown settings*/
		rc = msm_camera_fill_vreg_params(
			&s_ctrl->soc_info,
			s_ctrl->sensordata->power_info.power_down_setting,
			s_ctrl->sensordata->power_info.power_down_setting_size);
		if (rc < 0) {
			CAM_ERR(CAM_SENSOR,
				"Fail in filling vreg params for %s PDOWN rc %d",
				s_ctrl->sensor_name, rc);
			goto free_power_settings;
		}

		/* Power up and probe sensor */
		if (!(s_ctrl->hw_no_probe_pw_ops)) {
			rc = cam_sensor_power_up(s_ctrl, false);
			if (rc < 0) {
				CAM_ERR(CAM_SENSOR,
					"Power up failed for %s sensor_id: 0x%x, slave_addr: 0x%x",
					s_ctrl->sensor_name,
					s_ctrl->sensordata->slave_info.sensor_id,
					s_ctrl->sensordata->slave_info.sensor_slave_addr
					);
				goto free_power_settings;
			}

			if (s_ctrl->i3c_dev_with_i2c_init &&
				(s_ctrl->io_master_info.master_type == I2C_MASTER)) {
				rc = cam_sensor_switch_i2c_to_i3c(s_ctrl);
				if (rc < 0) {
					CAM_ERR(CAM_SENSOR, "Failed to switch to i3c mode for %s",
						s_ctrl->sensor_name);
					cam_sensor_power_down(s_ctrl);
					goto free_power_settings;
				}
			}

			if (s_ctrl->i2c_data.reg_bank_unlock_settings.is_settings_valid) {
				rc = cam_sensor_apply_settings(s_ctrl, 0,
					CAM_SENSOR_PACKET_OPCODE_SENSOR_REG_BANK_UNLOCK);
				if (rc < 0) {
					CAM_ERR(CAM_SENSOR, "%s REG_bank unlock failed", s_ctrl->sensor_name);
					cam_sensor_power_down(s_ctrl);
					goto free_power_settings;
				}
				rc = delete_request(&(s_ctrl->i2c_data.reg_bank_unlock_settings));
				if (rc < 0) {
					CAM_ERR(CAM_SENSOR,
						"failed while deleting REG_bank unlock settings");
					cam_sensor_power_down(s_ctrl);
					goto free_power_settings;
				}
			}

			/* Match sensor ID */
			rc = cam_sensor_match_id(s_ctrl);
			if (rc < 0) {
				CAM_INFO(CAM_SENSOR,
					"Probe failed for %s slot:%d, slave_addr:0x%x, sensor_id:0x%x",
					s_ctrl->sensor_name,
					s_ctrl->soc_info.index,
					s_ctrl->sensordata->slave_info.sensor_slave_addr,
					s_ctrl->sensordata->slave_info.sensor_id);
				cam_sensor_power_down(s_ctrl);
				msleep(20);
				goto free_power_settings;
			}

			if (s_ctrl->i2c_data.reg_bank_lock_settings.is_settings_valid) {
				rc = cam_sensor_apply_settings(s_ctrl, 0,
					CAM_SENSOR_PACKET_OPCODE_SENSOR_REG_BANK_LOCK);
				if (rc < 0) {
					CAM_ERR(CAM_SENSOR, "%s REG_bank lock failed", s_ctrl->sensor_name);
					cam_sensor_power_down(s_ctrl);
					goto free_power_settings;
				}
				rc = delete_request(&(s_ctrl->i2c_data.reg_bank_lock_settings));
				if (rc < 0) {
					CAM_ERR(CAM_SENSOR,
						"failed while deleting REG_bank lock settings");
					cam_sensor_power_down(s_ctrl);
					goto free_power_settings;
				}
			}
		} else {
			CAM_DBG(CAM_SENSOR, "%s-slot[%d] probe with hw_no_probe_pw_ops[%d]",
				s_ctrl->sensor_name,
				s_ctrl->soc_info.index,
				s_ctrl->hw_no_probe_pw_ops);
		}

		if (!(s_ctrl->hw_no_probe_pw_ops)) {
			rc = cam_sensor_power_down(s_ctrl);
			if (rc < 0) {
				CAM_ERR(CAM_SENSOR, "Fail in %s sensor Power Down",
					s_ctrl->sensor_name);
				goto free_power_settings;
			}
		}

		/*
		 * Set probe succeeded flag to 1 so that no other camera shall
		 * probed on this slot
		 */
		s_ctrl->is_probe_succeed = 1;
		s_ctrl->sensor_state = CAM_SENSOR_INIT;

		CAM_INFO(CAM_SENSOR,
				"Probe success for %s slot:%d,slave_addr:0x%x,sensor_id:0x%x",
				s_ctrl->sensor_name,
				s_ctrl->soc_info.index,
				s_ctrl->sensordata->slave_info.sensor_slave_addr,
				s_ctrl->sensordata->slave_info.sensor_id);

	}
		break;
	case CAM_ACQUIRE_DEV: {
		struct cam_sensor_acquire_dev sensor_acq_dev;
		struct cam_sensor_acquire_info sensor_acq_params;
		struct cam_create_dev_hdl bridge_params;
		struct cam_hw_soc_info *soc_info = &s_ctrl->soc_info;

		memset(&sensor_acq_params, 0, sizeof(sensor_acq_params));

		if ((s_ctrl->is_probe_succeed == 0) ||
			(s_ctrl->sensor_state != CAM_SENSOR_INIT)) {
			CAM_WARN(CAM_SENSOR,
				"Not in right state to aquire %s state: %d",
				s_ctrl->sensor_name, s_ctrl->sensor_state);
			rc = -EINVAL;
			goto release_mutex;
		}

		if (s_ctrl->bridge_intf.device_hdl != -1) {
			CAM_ERR(CAM_SENSOR,
				"%s Device is already acquired",
				s_ctrl->sensor_name);
			rc = -EINVAL;
			goto release_mutex;
		}
		rc = copy_from_user(&sensor_acq_dev,
			u64_to_user_ptr(cmd->handle),
			sizeof(sensor_acq_dev));
		if (rc < 0) {
			CAM_ERR(CAM_SENSOR, "Failed Copying from user");
			goto release_mutex;
		}

		if (sensor_acq_dev.info_handle) {
			rc = copy_from_user(&sensor_acq_params,
				u64_to_user_ptr(sensor_acq_dev.info_handle),
				sizeof(sensor_acq_params));
			if (rc < 0) {
				CAM_ERR(CAM_SENSOR,
					"Failed Copying from User for params");
				goto release_mutex;
			}
		}

		bridge_params.session_hdl = sensor_acq_dev.session_handle;
		bridge_params.ops = &s_ctrl->bridge_intf.ops;
		bridge_params.v4l2_sub_dev_flag = 0;
		bridge_params.media_entity_flag = 0;
		bridge_params.priv = s_ctrl;
		bridge_params.dev_id = CAM_SENSOR;

		sensor_acq_dev.device_handle =
			cam_create_device_hdl(&bridge_params);
		if (sensor_acq_dev.device_handle <= 0) {
			rc = -EFAULT;
			CAM_ERR(CAM_SENSOR, "Can not create device handle");
			goto release_mutex;
		}
		s_ctrl->bridge_intf.device_hdl = sensor_acq_dev.device_handle;
		s_ctrl->bridge_intf.session_hdl = sensor_acq_dev.session_handle;

		CAM_DBG(CAM_SENSOR, "%s Device Handle: %d",
			s_ctrl->sensor_name, sensor_acq_dev.device_handle);
		if (copy_to_user(u64_to_user_ptr(cmd->handle),
			&sensor_acq_dev,
			sizeof(struct cam_sensor_acquire_dev))) {
			CAM_ERR(CAM_SENSOR, "Failed Copy to User");
			rc = -EFAULT;
			goto release_mutex;
		}

		s_ctrl->hw_standby_enabled =
			sensor_acq_params.whether_enter_hw_standby && soc_info->hw_standby_support;
		rc = cam_sensor_power_up(s_ctrl, s_ctrl->hw_standby_enabled);
		if (rc < 0) {
			CAM_ERR(CAM_SENSOR,
				"Sensor Power up failed for %s sensor_id:0x%x, slave_addr:0x%x",
				s_ctrl->sensor_name,
				s_ctrl->sensordata->slave_info.sensor_id,
				s_ctrl->sensordata->slave_info.sensor_slave_addr
				);
			goto release_mutex;
		}

		if (s_ctrl->i3c_dev_with_i2c_init &&
				(s_ctrl->io_master_info.master_type == I2C_MASTER)) {
			rc = cam_sensor_switch_i2c_to_i3c(s_ctrl);
			if (rc < 0) {
				CAM_ERR(CAM_SENSOR, "Failed to switch to i3c mode for %s", s_ctrl->sensor_name);
				goto release_mutex;
			}
		}

		s_ctrl->sensor_state = s_ctrl->hw_standby_enabled ?
			CAM_SENSOR_HW_STANDBY : CAM_SENSOR_ACQUIRE;
		s_ctrl->last_flush_req = 0;
		s_ctrl->is_stopped_by_user = false;
		s_ctrl->last_updated_req = 0;
		s_ctrl->last_applied_req = 0;
		s_ctrl->num_batched_frames = 0;
		s_ctrl->last_applied_done_timestamp = 0;
		s_ctrl->stream_off_on_flush = false;
		cam_sensor_clear_deferred_streamon_info(s_ctrl);
		s_ctrl->req_table_wr_idx = 0;
		memset(s_ctrl->sensor_res, 0, sizeof(s_ctrl->sensor_res));
		memset(s_ctrl->req_table, 0, sizeof(s_ctrl->req_table));
		CAM_INFO(CAM_SENSOR,
			"CAM_ACQUIRE_DEV Success for %s sensor_id:0x%x,sensor_slave_addr:0x%x,state:%d,hw_standby_acquire:%d,hw_standby_support:%d",
			s_ctrl->sensor_name,
			s_ctrl->sensordata->slave_info.sensor_id,
			s_ctrl->sensordata->slave_info.sensor_slave_addr,
			s_ctrl->sensor_state,
			sensor_acq_params.whether_enter_hw_standby,
			soc_info->hw_standby_support);
	}
		break;
	case CAM_RELEASE_DEV: {
		if ((s_ctrl->sensor_state == CAM_SENSOR_INIT) ||
			(s_ctrl->sensor_state == CAM_SENSOR_START)) {
			rc = -EINVAL;
			CAM_WARN(CAM_SENSOR,
				"Not in right state to release %s state: %d",
				s_ctrl->sensor_name, s_ctrl->sensor_state);
			goto release_mutex;
		}

		if (s_ctrl->bridge_intf.link_hdl != -1) {
			CAM_ERR(CAM_SENSOR,
				"%s Device [%d] still active on link 0x%x",
				s_ctrl->sensor_name,
				s_ctrl->sensor_state,
				s_ctrl->bridge_intf.link_hdl);
			rc = -EAGAIN;
			goto release_mutex;
		}

		rc = cam_sensor_power_down(s_ctrl);
		if (rc < 0) {
			CAM_ERR(CAM_SENSOR,
				"Sensor Power Down failed for %s sensor_id: 0x%x, slave_addr:0x%x",
				s_ctrl->sensor_name,
				s_ctrl->sensordata->slave_info.sensor_id,
				s_ctrl->sensordata->slave_info.sensor_slave_addr
				);
			goto release_mutex;
		}

		cam_sensor_release_per_frame_resource(s_ctrl);
		cam_sensor_release_stream_rsc(s_ctrl);
		if (s_ctrl->bridge_intf.device_hdl == -1) {
			CAM_ERR(CAM_SENSOR,
				"Invalid Handles: %s link hdl: %d device hdl: %d",
				s_ctrl->sensor_name,
				s_ctrl->bridge_intf.device_hdl,
				s_ctrl->bridge_intf.link_hdl);
			rc = -EINVAL;
			goto release_mutex;
		}
		rc = cam_destroy_device_hdl(s_ctrl->bridge_intf.device_hdl);
		if (rc < 0)
			CAM_ERR(CAM_SENSOR,
				"Failed in destroying %s device hdl",
				s_ctrl->sensor_name);
		s_ctrl->bridge_intf.device_hdl = -1;
		s_ctrl->bridge_intf.link_hdl = -1;
		s_ctrl->bridge_intf.session_hdl = -1;

		s_ctrl->sensor_state = CAM_SENSOR_INIT;
		CAM_INFO(CAM_SENSOR,
			"CAM_RELEASE_DEV Success for %s sensor_id:0x%x, slave_addr:0x%x",
			s_ctrl->sensor_name,
			s_ctrl->sensordata->slave_info.sensor_id,
			s_ctrl->sensordata->slave_info.sensor_slave_addr);
		s_ctrl->streamon_count = 0;
		s_ctrl->streamoff_count = 0;
		s_ctrl->last_flush_req = 0;
		s_ctrl->last_applied_done_timestamp = 0;
		s_ctrl->stream_off_on_flush = false;
#ifdef OPLUS_FEATURE_CAMERA_COMMON
		s_ctrl->streamon_num = 0;
#endif
	}
		break;
	case CAM_ACQUIRE_HW: {
		struct cam_sensor_power_ctrl_t  *power_info;
		struct cam_hw_soc_info          *soc_info = &s_ctrl->soc_info;
		struct cam_sensor_acquire_info   sensor_acq_hw;
		struct cam_acquire_hw_cmd_v1     acq_hw_cmd;
		uint32_t                         api_version = 0;

		memset(&sensor_acq_hw, 0, sizeof(sensor_acq_hw));
		memset(&acq_hw_cmd, 0, sizeof(acq_hw_cmd));

		if (copy_from_user(&api_version, u64_to_user_ptr(cmd->handle),
			sizeof(api_version))) {
			rc = -EFAULT;
			CAM_ERR(CAM_SENSOR, "Failed to read acquire hw api version");
			goto release_mutex;
		}

		if (api_version != CAM_ACQUIRE_HW_STRUCT_VERSION_1) {
			CAM_ERR(CAM_SENSOR, "Unsupported acquire hw api version %u",
				api_version);
			rc = -EINVAL;
			goto release_mutex;
		}

		if (copy_from_user(&acq_hw_cmd, u64_to_user_ptr(cmd->handle),
			sizeof(acq_hw_cmd))) {
			rc = -EFAULT;
			CAM_ERR(CAM_SENSOR, "Failed copying acquire hw v1 cmd");
			goto release_mutex;
		}

		if (acq_hw_cmd.struct_version != CAM_ACQUIRE_HW_STRUCT_VERSION_1) {
			CAM_ERR(CAM_SENSOR,
				"Unmatched acquire hw api version %u and struct version %u",
				api_version, acq_hw_cmd.struct_version);
			rc = -EINVAL;
			goto release_mutex;
		}

		/* for now we only support user pointer */
		if (acq_hw_cmd.handle_type != CAM_HANDLE_USER_POINTER) {
			CAM_ERR(CAM_SENSOR, "Only user pointer is supported for CAM_ACQUIRE_HW");
			rc = -EINVAL;
			goto release_mutex;
		}

		if (acq_hw_cmd.resource_hdl) {
			if (acq_hw_cmd.data_size < sizeof(sensor_acq_hw)) {
				CAM_ERR(CAM_SENSOR, "data_size is not a valid value: %u",
					acq_hw_cmd.data_size);
				rc = -EINVAL;
				goto release_mutex;
			}

			if (copy_from_user(&sensor_acq_hw, u64_to_user_ptr(acq_hw_cmd.resource_hdl),
				sizeof(sensor_acq_hw))) {
				rc = -EFAULT;
				CAM_ERR(CAM_SENSOR, "Failed copying acquire hw info");
				goto release_mutex;
			}
		}

		power_info = &s_ctrl->sensordata->power_info;

		s_ctrl->hw_standby_enabled =
			sensor_acq_hw.whether_enter_hw_standby && soc_info->hw_standby_support;

		if (s_ctrl->sensor_state != CAM_SENSOR_HW_STANDBY) {
			if (s_ctrl->sensor_state >= CAM_SENSOR_ACQUIRE) {
				CAM_DBG(CAM_SENSOR,
					"Sensor %s:%d in state %d, no need to partial power up",
					s_ctrl->sensor_name,
					s_ctrl->sensordata->slave_info.sensor_id,
					s_ctrl->sensor_state);
				/*
				 * Below path only restores the software state for the normal
				 * CONFIG_DEV/START_DEV sequence. START_DEV is responsible for
				 * applying stream-on settings.
				 */
				if (s_ctrl->sensor_state == CAM_SENSOR_SW_STANDBY)
					s_ctrl->sensor_state = CAM_SENSOR_ACQUIRE;
				rc = 0;
			} else {
				CAM_ERR(CAM_SENSOR, "Invalid sensor state %d for CAM_ACQUIRE_HW",
					s_ctrl->sensor_state);
				rc = -EINVAL;
				goto release_mutex;
			}
		} else {
			power_info->enter_hw_standby = false;
			power_info->whether_in_hw_standby_state =
				(s_ctrl->sensor_state == CAM_SENSOR_HW_STANDBY);
			rc = cam_sensor_core_power_up(power_info, soc_info);
			if (rc) {
				CAM_ERR(CAM_SENSOR, "Sensor Exit HW Standby failed %d", rc);
				goto release_mutex;
			}

			s_ctrl->sensor_state = CAM_SENSOR_ACQUIRE;
			CAM_DBG(CAM_SENSOR, "Sensor Exit HW standby done");
		}

		CAM_INFO(CAM_SENSOR,
			"CAM_ACQUIRE_HW Success for %s sensor_id:0x%x,sensor_slave_addr:0x%x,enter_hw_standby:%d",
			s_ctrl->sensor_name,
			s_ctrl->sensordata->slave_info.sensor_id,
			s_ctrl->sensordata->slave_info.sensor_slave_addr,
			s_ctrl->hw_standby_enabled);
	}
		break;
	case CAM_RELEASE_HW: {
		struct cam_sensor_power_ctrl_t *power_info;
		struct cam_hw_soc_info         *soc_info = &s_ctrl->soc_info;

		power_info = &s_ctrl->sensordata->power_info;

		if (s_ctrl->sensor_state < CAM_SENSOR_ACQUIRE) {
			CAM_WARN(CAM_SENSOR, "Abnormal sensor state for sensor enter HW standby.");
		} else if (soc_info->hw_standby_support && s_ctrl->hw_standby_enabled) {
			power_info->enter_hw_standby = s_ctrl->hw_standby_enabled;
			power_info->whether_in_hw_standby_state =
				(s_ctrl->sensor_state == CAM_SENSOR_HW_STANDBY);

			rc = cam_sensor_util_power_down(power_info, soc_info);
			if (rc) {
				CAM_ERR(CAM_SENSOR, "Sensor Enter HW STANDBY failed");
				goto release_mutex;
			}

			s_ctrl->sensor_state = CAM_SENSOR_HW_STANDBY;
			CAM_DBG(CAM_SENSOR, "Sensor Enter HW standby success");
		}
		CAM_INFO(CAM_SENSOR,
			"CAM_RELEASE_HW Success for %s sensor_id:0x%x,sensor_slave_addr:0x%x,enter_hw_standby %d state %d",
			s_ctrl->sensor_name,
			s_ctrl->sensordata->slave_info.sensor_id,
			s_ctrl->sensordata->slave_info.sensor_slave_addr,
			s_ctrl->hw_standby_enabled,
			s_ctrl->sensor_state);
	}
		break;
	case CAM_QUERY_CAP: {
		struct  cam_sensor_query_cap sensor_cap;

		CAM_DBG(CAM_SENSOR, "%s Sensor Queried", s_ctrl->sensor_name);
		cam_sensor_query_cap(s_ctrl, &sensor_cap);
		if (copy_to_user(u64_to_user_ptr(cmd->handle),
			&sensor_cap, sizeof(struct  cam_sensor_query_cap))) {
			CAM_ERR(CAM_SENSOR, "Failed Copy to User");
			rc = -EFAULT;
			goto release_mutex;
		}
		break;
	}
	case CAM_START_DEV: {
		uint64_t curr_timestamp = ktime_get_boottime_ns();
		uint64_t deferred_time = 0;

#ifdef OPLUS_FEATURE_CAMERA_COMMON
		trace_begin("%s sensor_stream_on", s_ctrl->sensor_name);
		memset(trace, 0, sizeof(trace));
		snprintf(trace, sizeof(trace), "KMD %s", s_ctrl->sensor_name);
		trace_int(trace, 1);
#endif

		if (s_ctrl->expected_streamon_time > curr_timestamp)
			deferred_time = s_ctrl->expected_streamon_time -
				curr_timestamp;
		else if ((s_ctrl->expected_streamon_time + s_ctrl->additional_defer_time
			> curr_timestamp))
			deferred_time = s_ctrl->expected_streamon_time +
				s_ctrl->additional_defer_time - curr_timestamp;

		CAM_INFO(CAM_SENSOR,
			"sensor:%s curr_timestamp:%llu expected_streamon_time:%llu additional_defer_time:%llu deferred_time:%llu",
			s_ctrl->sensor_name, curr_timestamp,
			s_ctrl->expected_streamon_time, s_ctrl->additional_defer_time,
			deferred_time);

		if (deferred_time > CAM_SENSOR_MAX_DEFERRED_STREAM_ON_TIME) {
			CAM_WARN(CAM_SENSOR,
				"sensor:%s:%d deferred_time:%llu exceeds max:%u, stream on immediately",
				s_ctrl->sensor_name, s_ctrl->soc_info.index,
				deferred_time, CAM_SENSOR_MAX_DEFERRED_STREAM_ON_TIME);
			deferred_time = 0;
		}

		if (deferred_time) {
			s_ctrl->streamon_deferred_pending = true;
			hrtimer_start(&s_ctrl->streamon_timer,
				ns_to_ktime(deferred_time), HRTIMER_MODE_REL);
		} else {
			s_ctrl->streamon_deferred_pending = false;
			rc = cam_sensor_stream_on(s_ctrl);
			cam_sensor_clear_deferred_streamon_info(s_ctrl);
		}
#ifdef OPLUS_FEATURE_CAMERA_COMMON
		trace_end();
#endif
		if (rc)
			goto release_mutex;
	}
		break;
	case CAM_STOP_DEV: {
		if (s_ctrl->stream_off_after_eof) {
			s_ctrl->is_stopped_by_user = true;
			CAM_DBG(CAM_SENSOR,
				"Ignore stop dev cmd, sensor %s already in streamed off state",
				s_ctrl->sensor_name);
			goto release_mutex;
		}

#ifdef OPLUS_FEATURE_CAMERA_COMMON
		trace_begin("%s sensor_stream_off", s_ctrl->sensor_name);
		memset(trace, 0, sizeof(trace));
		snprintf(trace, sizeof(trace), "KMD %s", s_ctrl->sensor_name);
		trace_int(trace, 0);
#endif

		rc = cam_sensor_stream_off(s_ctrl);

#ifdef OPLUS_FEATURE_CAMERA_COMMON
		trace_end();
#endif

		if (rc)
			goto release_mutex;
	}
		break;
	case CAM_CONFIG_DEV: {
		rc = cam_sensor_pkt_parse(s_ctrl, arg);
		if (rc < 0) {
			if (rc == -EBADR)
				CAM_INFO(CAM_SENSOR,
					"%s:Failed pkt parse. rc: %d, it has been flushed",
					s_ctrl->sensor_name, rc);
			else
				CAM_ERR(CAM_SENSOR,
					"%s:Failed pkt parse. rc: %d",
					s_ctrl->sensor_name, rc);
			goto release_mutex;
		}
		if (s_ctrl->i2c_data.init_settings.is_settings_valid &&
			(s_ctrl->i2c_data.init_settings.request_id == 0)) {

			pkt_opcode =
				CAM_SENSOR_PACKET_OPCODE_SENSOR_INITIAL_CONFIG;
			rc = cam_sensor_apply_settings(s_ctrl, 0,
				pkt_opcode);

#ifdef OPLUS_FEATURE_CAMERA_COMMON
			if ((rc == -EAGAIN || rc == -ETIMEDOUT || rc == -EINVAL) &&
#else
			if ((rc == -EAGAIN) &&
#endif
			(s_ctrl->io_master_info.master_type == CCI_MASTER)) {
				/* If CCI hardware is resetting we need to wait
				 * for sometime before reapply
				 */
				CAM_WARN(CAM_SENSOR,
					"%s: Reapplying the Init settings due to cci hw reset",
					s_ctrl->sensor_name);
				usleep_range(1000, 1010);
#ifdef OPLUS_FEATURE_CAMERA_COMMON
				cam_sensor_power_down(s_ctrl);
				cam_sensor_power_up(s_ctrl, false);
#endif
				rc = cam_sensor_apply_settings(s_ctrl, 0,
					pkt_opcode);
			}
			s_ctrl->i2c_data.init_settings.request_id = -1;

			if (rc < 0) {
				CAM_ERR(CAM_SENSOR,
					"%s: cannot apply init settings rc= %d",
					s_ctrl->sensor_name, rc);
				delete_request(&s_ctrl->i2c_data.init_settings);
				goto release_mutex;
			}
			rc = delete_request(&s_ctrl->i2c_data.init_settings);
			if (rc < 0) {
				CAM_ERR(CAM_SENSOR,
					"%s: Fail in deleting the Init settings",
					s_ctrl->sensor_name);
				goto release_mutex;
			}
		}

#ifdef OPLUS_FEATURE_CAMERA_COMMON
		rc = oplus_cam_sensor_apply_settings(s_ctrl);
		if (rc < 0) {
				CAM_ERR(CAM_SENSOR,"%s: Fail in oplus_cam_sensor_apply_settings",s_ctrl->sensor_name);
				KEVENT_FB_SNESOR_WR_FAILED(fb_payload, "apply setting fail", s_ctrl->sensordata->slave_info.sensor_id);
				goto release_mutex;
		}
#endif
		if (s_ctrl->i2c_data.config_settings.is_settings_valid &&
			(s_ctrl->i2c_data.config_settings.request_id == 0) &&
			!list_empty(&s_ctrl->i2c_data.config_settings.list_head)) {
			if (s_ctrl->sensor_state == CAM_SENSOR_START) {
				delete_request(&s_ctrl->i2c_data.config_settings);
				CAM_ERR(CAM_SENSOR,
					"%s: get config setting in start state",
					s_ctrl->sensor_name);
					goto release_mutex;
			}

			rc = cam_sensor_apply_settings(s_ctrl, 0,
				CAM_SENSOR_PACKET_OPCODE_SENSOR_CONFIG);

			s_ctrl->i2c_data.config_settings.request_id = -1;

			if (rc < 0) {
				CAM_ERR(CAM_SENSOR,
					"%s: cannot apply config settings",
					s_ctrl->sensor_name);
				delete_request(
					&s_ctrl->i2c_data.config_settings);
				goto release_mutex;
			}
			rc = delete_request(&s_ctrl->i2c_data.config_settings);
			if (rc < 0) {
				CAM_ERR(CAM_SENSOR,
					"%s: Fail in deleting the config settings",
					s_ctrl->sensor_name);
				goto release_mutex;
			}
			s_ctrl->sensor_state = CAM_SENSOR_CONFIG;
		}

		if (s_ctrl->i2c_data.read_settings.is_settings_valid) {
			if (!s_ctrl->hw_no_ops)
				rc = cam_sensor_i2c_read_data(
					&s_ctrl->i2c_data.read_settings,
					&s_ctrl->io_master_info);
			if (rc < 0) {
				CAM_ERR(CAM_SENSOR, "%s: cannot read data: %d",
					s_ctrl->sensor_name, rc);
				delete_request(&s_ctrl->i2c_data.read_settings);
				goto release_mutex;
			}
			rc = delete_request(
				&s_ctrl->i2c_data.read_settings);
			if (rc < 0) {
				CAM_ERR(CAM_SENSOR,
					"%s: Fail in deleting the read settings",
					s_ctrl->sensor_name);
				goto release_mutex;
			}
		}

		CAM_DBG(CAM_SENSOR, "%s:%d stream_off_on_flush:%d sensor_state:%d",
			s_ctrl->sensor_name, s_ctrl->soc_info.index,
			s_ctrl->stream_off_on_flush, s_ctrl->sensor_state);

		if ((s_ctrl->stream_off_on_flush) && (s_ctrl->sensor_state == CAM_SENSOR_CONFIG)) {
			rc = cam_sensor_notify_msg_req_mgr(
				CAM_REQ_MGR_MSG_NOTIFY_FOR_SYNCED_RESUME, s_ctrl);
			if (!rc)
				s_ctrl->stream_off_on_flush = false;
		}
	}
		break;
	case CAM_QUERY_HW_DEV_INFO: {
		void *blob_data = CAM_MEM_ZALLOC(cmd->size, GFP_KERNEL);

		if (!blob_data) {
			rc = -ENOMEM;
			CAM_ERR(CAM_SENSOR, "Failed to allocate memory for blob_data, size: %u",
				cmd->size);
			goto release_mutex;
		}

		rc = copy_from_user(blob_data, u64_to_user_ptr(cmd->handle),
			cmd->size);
		if (rc) {
			CAM_MEM_FREE(blob_data);
			CAM_ERR(CAM_SENSOR, "Failed in copy from user, rc=%d",
				rc);
			goto release_mutex;
		}

		rc = cam_packet_util_process_generic_blob(cmd->size, blob_data,
			cam_sensor_generic_blob_handler, s_ctrl);
		if (rc) {
			CAM_MEM_FREE(blob_data);
			goto release_mutex;
		}

		rc = copy_to_user(u64_to_user_ptr(cmd->handle), blob_data,
			cmd->size);
		if (rc)
			CAM_ERR(CAM_SENSOR, "Failed in copy to user, rc=%d", rc);

		CAM_MEM_FREE(blob_data);
		break;
	}
	default:
		CAM_ERR(CAM_SENSOR, "%s: Invalid Opcode: %d",
			s_ctrl->sensor_name, cmd->op_code);
		rc = -EINVAL;
		goto release_mutex;
	}

release_mutex:
	cam_sensor_util_release_read_buf(&(s_ctrl->read_buf_list));
	mutex_unlock(&(s_ctrl->cam_sensor_mutex));
	return rc;

free_power_settings:
	CAM_MEM_FREE(power_info->power_setting);
	CAM_MEM_FREE(power_info->power_down_setting);
	power_info->power_setting = NULL;
	power_info->power_down_setting = NULL;
	power_info->power_down_setting_size = 0;
	power_info->power_setting_size = 0;
	mutex_unlock(&(s_ctrl->cam_sensor_mutex));
	return rc;
}
#ifdef OPLUS_FEATURE_CAMERA_COMMON
EXPORT_SYMBOL(cam_sensor_driver_cmd);
#endif

int cam_sensor_publish_dev_info(struct cam_req_mgr_device_info *info)
{
	int rc = 0;
	struct cam_sensor_ctrl_t *s_ctrl = NULL;

	if (!info)
		return -EINVAL;

	s_ctrl = (struct cam_sensor_ctrl_t *)
		cam_get_device_priv(info->dev_hdl);

	if (!s_ctrl) {
		CAM_ERR(CAM_SENSOR, "Device data is NULL");
		return -EINVAL;
	}

	info->dev_id = CAM_REQ_MGR_DEVICE_SENSOR;
	snprintf(info->name, sizeof(info->name), "%s(%s)",
		CAM_SENSOR_NAME, s_ctrl->sensor_name);
	if (s_ctrl->num_batched_frames >= 2) {
		info->p_delay = 1;
		info->m_delay = s_ctrl->modeswitch_delay;
	} else if (s_ctrl->pipeline_delay >= 1 && s_ctrl->pipeline_delay <= 3) {
		info->p_delay = s_ctrl->pipeline_delay;
		info->m_delay = s_ctrl->modeswitch_delay;
	} else {
		info->p_delay = CAM_PIPELINE_DELAY_2;
		info->m_delay = CAM_MODESWITCH_DELAY_2;
	}
	info->trigger = CAM_TRIGGER_POINT_SOF;
	info->resume_sync_on = true;

	CAM_DBG(CAM_REQ|CAM_SENSOR, "num batched frames %d p_delay is %d",
		s_ctrl->num_batched_frames, info->p_delay);

	return rc;
}

int cam_sensor_establish_link(struct cam_req_mgr_core_dev_link_setup *link)
{
	struct cam_sensor_ctrl_t *s_ctrl = NULL;

	if (!link)
		return -EINVAL;

	s_ctrl = (struct cam_sensor_ctrl_t *)
		cam_get_device_priv(link->dev_hdl);
	if (!s_ctrl) {
		CAM_ERR(CAM_SENSOR, "Device data is NULL");
		return -EINVAL;
	}

	mutex_lock(&s_ctrl->cam_sensor_mutex);
	if (link->link_enable) {
		s_ctrl->bridge_intf.link_hdl = link->link_hdl;
		s_ctrl->bridge_intf.crm_cb = link->crm_cb;
	} else {
		s_ctrl->bridge_intf.link_hdl = -1;
		s_ctrl->bridge_intf.crm_cb = NULL;
	}
	mutex_unlock(&s_ctrl->cam_sensor_mutex);

	return 0;
}

int cam_sensor_switch_i2c_to_i3c(struct cam_sensor_ctrl_t *s_ctrl)
{
	int                   rc = 0;
	struct completion    *i3c_probe_completion = NULL;

	if (!s_ctrl) {
		CAM_ERR(CAM_SENSOR, "failed: %pK", s_ctrl);
		return -EINVAL;
	}

	if (s_ctrl->hw_no_ops)
		return rc;

	if (!s_ctrl->i3c_dev_with_i2c_init ||
		!s_ctrl->io_master_info.qup_client ||
		(s_ctrl->io_master_info.master_type != I2C_MASTER) ||
		!s_ctrl->i2c_data.i2c_switch_i3c_settings.is_settings_valid)
		return rc;

	s_ctrl->io_master_info.qup_client->i3c_wait_for_hotjoin = true;

	/*
	 * Reinit so the lazy QUP init on the first I3C transfer waits for
	 * the fresh Hot Join, not a stale signal from a prior session.
	 */
	i3c_probe_completion = cam_sensor_get_i3c_completion(s_ctrl->soc_info.index);
	reinit_completion(i3c_probe_completion);
	s_ctrl->io_master_info.i3c_probe_completion = i3c_probe_completion;
	s_ctrl->io_master_info.qup_client->qup_io_active = false;

	CAM_DBG(CAM_SENSOR,
		"Sensor %s slot:%d sensor_id:0x%x - Switching I2C to I3C mode",
		s_ctrl->sensor_name, s_ctrl->soc_info.index,
		s_ctrl->sensordata->slave_info.sensor_id);
	rc = cam_sensor_apply_settings(s_ctrl, 0,
		CAM_SENSOR_PACKET_OPCODE_SENSOR_SWITCH_TO_I3C);
	if (rc < 0) {
		CAM_ERR(CAM_SENSOR, "Switch %s to I3C status failed",
			s_ctrl->sensor_name);
		return rc;
	}

	camera_io_release(&(s_ctrl->io_master_info));
	s_ctrl->io_master_info.master_type = I3C_MASTER;
	CAM_DBG(CAM_SENSOR, "Switch %s from I2C to I3C done", s_ctrl->sensor_name);
	rc = camera_io_init(&(s_ctrl->io_master_info));
	if (rc < 0) {
		s_ctrl->io_master_info.master_type = I2C_MASTER;
		CAM_ERR(CAM_SENSOR, "io_init failed: rc: %d", rc);

		if (camera_io_init(&(s_ctrl->io_master_info)) < 0)
			CAM_ERR(CAM_SENSOR, "Failed to recover I2C master");

		return rc;
	}

	if (s_ctrl->is_probe_succeed) {
		rc = cam_sensor_match_id(s_ctrl);
		if (rc < 0) {
			CAM_WARN(CAM_SENSOR,
				"Failed verifying match_id of %s after switched to I3C",
				s_ctrl->sensor_name);
			return -EINVAL;
		}
	}

	return rc;
}

int cam_sensor_power(struct v4l2_subdev *sd, int on)
{
	struct cam_sensor_ctrl_t *s_ctrl = v4l2_get_subdevdata(sd);
	if (!s_ctrl) {
		CAM_ERR(CAM_SENSOR, "s_ctrl ptr is NULL");
		return -EINVAL;
	}

	mutex_lock(&(s_ctrl->cam_sensor_mutex));
	if (!on && s_ctrl->sensor_state == CAM_SENSOR_START) {
		cam_sensor_power_down(s_ctrl);
		s_ctrl->sensor_state = CAM_SENSOR_ACQUIRE;
	}
	mutex_unlock(&(s_ctrl->cam_sensor_mutex));

	return 0;
}

int cam_sensor_power_up(struct cam_sensor_ctrl_t *s_ctrl,
	bool enter_hw_standby)
{
	int rc = 0;
	struct cam_sensor_power_ctrl_t *power_info;
	struct cam_camera_slave_info   *slave_info;
	struct cam_hw_soc_info         *soc_info = &s_ctrl->soc_info;
#ifdef OPLUS_FEATURE_CAMERA_COMMON
	int ret = 0;
	int pwr_gpio = -1;
#endif

	if (!s_ctrl) {
		CAM_ERR(CAM_SENSOR, "failed: %pK", s_ctrl);
		return -EINVAL;
	}

	if (s_ctrl->hw_no_ops)
		return rc;

	power_info = &s_ctrl->sensordata->power_info;
	slave_info = &(s_ctrl->sensordata->slave_info);

	if (!power_info || !slave_info) {
		CAM_ERR(CAM_SENSOR, "failed: %pK %pK", power_info, slave_info);
		return -EINVAL;
	}

#ifdef OPLUS_FEATURE_CAMERA_COMMON
	mutex_lock(&(s_ctrl->sensor_power_state_mutex));
	if(s_ctrl->sensor_power_state != CAM_SENSOR_POWER_OFF)
	{
		s_ctrl->sensor_power_state = CAM_SENSOR_POWER_ON;
		mutex_lock(&(s_ctrl->sensor_initsetting_mutex));
		if (s_ctrl->sensor_initsetting_state != CAM_SENSOR_SETTING_WRITE_SUCCESS)
		{
			s_ctrl->sensor_initsetting_state = CAM_SENSOR_SETTING_WRITE_INVALID;
		}
		if (s_ctrl->sensor_qsc_setting.qscsetting_state != CAM_SENSOR_SETTING_WRITE_SUCCESS)
		{
			s_ctrl->sensor_qsc_setting.qscsetting_state = CAM_SENSOR_SETTING_WRITE_INVALID;
		}
		mutex_unlock(&(s_ctrl->sensor_initsetting_mutex));
		mutex_unlock(&(s_ctrl->sensor_power_state_mutex));
		CAM_INFO(CAM_SENSOR, "sensor have power up!");
		rc = 0;
		return rc;
	}
#endif

	if (s_ctrl->bob_pwm_switch) {
		if (cam_sensor_bob_pwm_mode_switch(soc_info,
			s_ctrl->bob_reg_index, true))
			CAM_WARN(CAM_SENSOR, "BoB PWM setup failed");
	}

#ifdef OPLUS_FEATURE_CAMERA_COMMON
	if (!s_ctrl->io_master_info.cci_client) {
		trace_begin("0x%x aon user", s_ctrl->sensordata->slave_info.sensor_id);
	} else {
		trace_begin("%d_0x%x aon user", s_ctrl->io_master_info.cci_client->cci_i2c_master, s_ctrl->sensordata->slave_info.sensor_id);
	}
#endif

	if (s_ctrl->aon_camera_id != NOT_AON_CAM) {
		CAM_INFO(CAM_SENSOR,
			"Setup for Main Camera with csiphy index: %d",
			s_ctrl->sensordata->subdev_id[SUB_MODULE_CSIPHY]);
		rc = cam_sensor_util_aon_ops(true,
			s_ctrl->sensordata->subdev_id[SUB_MODULE_CSIPHY]);
		if (rc) {
			CAM_ERR(CAM_SENSOR,
				"Main camera access operation is not successful rc: %d",
				rc);
#ifdef OPLUS_FEATURE_CAMERA_COMMON
			trace_end();
			mutex_unlock(&(s_ctrl->sensor_power_state_mutex));
#endif
			return rc;
		}
	}

#ifdef OPLUS_FEATURE_CAMERA_COMMON
	trace_end();
	if (!s_ctrl->io_master_info.cci_client) {
		trace_begin("0x%x Power Up", s_ctrl->sensordata->slave_info.sensor_id);
	} else {
		trace_begin("%d_0x%x Power Up", s_ctrl->io_master_info.cci_client->cci_i2c_master, s_ctrl->sensordata->slave_info.sensor_id);
	}
#endif

	/*
	 * For I3C: reinit the probe completion on io_master_info so the lazy
	 * wait in camera_qup_ensure_ready uses a fresh signal this session.
	 */
	if (s_ctrl->io_master_info.master_type == I3C_MASTER) {
		struct completion *i3c_probe_completion =
			cam_sensor_get_i3c_completion(s_ctrl->soc_info.index);

		reinit_completion(i3c_probe_completion);
		s_ctrl->io_master_info.i3c_probe_completion = i3c_probe_completion;
		if (s_ctrl->io_master_info.qup_client) {
			s_ctrl->io_master_info.qup_client->qup_io_active = false;
			s_ctrl->io_master_info.qup_client->i3c_wait_for_hotjoin = true;
		}
	}
#ifdef OPLUS_FEATURE_CAMERA_COMMON
	/*
	 * QUP (I2C/I3C): init before power_up for lazy QUP PM.
	 * CCI: defer io_init until after core_power_up so GDSC/rails are up.
	 */
	if (s_ctrl->io_master_info.master_type != CCI_MASTER) {
		rc = camera_io_init(&(s_ctrl->io_master_info));
		if (rc < 0) {
			CAM_ERR(CAM_SENSOR, "io_init failed: rc: %d", rc);
			goto powerup_failure;
		}
	}
#else
	rc = camera_io_init(&(s_ctrl->io_master_info));
	if (rc < 0) {
		CAM_ERR(CAM_SENSOR, "io_init failed: rc: %d", rc);
		goto powerup_failure;
	}
#endif

#ifdef OPLUS_FEATURE_CAMERA_COMMON
	if (s_ctrl->is_io_extension_sensor)
	{
		ret = gpio_request(s_ctrl->rst_gpio + GPIO_DYNAMIC_BASE, "reset_input");
		if (ret < 0)
		{
			CAM_ERR(CAM_SENSOR, "gpio_request fail");
		}
		else
		{
			if (gpio_direction_input(s_ctrl->rst_gpio + GPIO_DYNAMIC_BASE))
			{
				CAM_INFO(CAM_SENSOR, "gpio_direction_input fail");
			}
			else
			{
				CAM_ERR(CAM_SENSOR, "before power up ans gpio value %d",
					gpio_get_value_cansleep(s_ctrl->rst_gpio + GPIO_DYNAMIC_BASE));
			}
		}

		if (power_info->gpio_num_info &&
			power_info->gpio_num_info->valid[SENSOR_CUSTOM_GPIO1]) {
			pwr_gpio = power_info->gpio_num_info->gpio_num[SENSOR_CUSTOM_GPIO1];
		}

		if (pwr_gpio >= 0) {
			int pwr_ret = 0;

			pwr_ret = gpio_request(pwr_gpio, "cam_pwr_status");
			if (pwr_ret < 0) {
				CAM_ERR(CAM_SENSOR, "pwr gpio_request fail gpio=%d rc=%d",
					pwr_gpio, pwr_ret);
			} else {
				CAM_ERR(CAM_SENSOR, "before power up pwr gpio %d value %d",
					pwr_gpio, gpio_get_value_cansleep(pwr_gpio));
				/* free so power_up can request via gpio-req-tbl */
				gpio_free(pwr_gpio);
			}
		}
	}
#endif

	power_info->enter_hw_standby = enter_hw_standby;
	power_info->whether_in_hw_standby_state =
		(s_ctrl->sensor_state == CAM_SENSOR_HW_STANDBY);

	rc = cam_sensor_core_power_up(power_info, soc_info);

#ifdef OPLUS_FEATURE_CAMERA_COMMON
	if (s_ctrl->is_io_extension_sensor)
	{
		if (pwr_gpio >= 0) {
			CAM_ERR(CAM_SENSOR, "after power up pwr gpio %d value %d",
				pwr_gpio, gpio_get_value_cansleep(pwr_gpio));
		}

		if (ret == 0)
		{
			int i = 0;
			int j = 0;
			int power_result = 0;

			for (i = 0; !gpio_get_value_cansleep(s_ctrl->rst_gpio + GPIO_DYNAMIC_BASE) && i < 200; i++)
			{
				usleep_range(2000, 2010);
			}

			if (i == 200)
			{
				power_result = cam_sensor_util_power_down(power_info, soc_info);
				if (power_result < 0)
				{
					CAM_ERR(CAM_SENSOR, "core power down failed:%d", power_result);
				}

				usleep_range(20000, 20010);

				power_result = cam_sensor_core_power_up(power_info, soc_info);
				if (power_result < 0)
				{
					CAM_ERR(CAM_SENSOR, "core power up failed:%d", power_result);
				}

				for (j = 0; !gpio_get_value_cansleep(s_ctrl->rst_gpio + GPIO_DYNAMIC_BASE) && j < 200; j++)
				{
					usleep_range(2000, 2010);
				}
			}

			if (i < 200 || j < 200)
			{
				CAM_INFO(CAM_SENSOR, "after power up ans gpio value %d, delay %d ms",
					gpio_get_value_cansleep(s_ctrl->rst_gpio + GPIO_DYNAMIC_BASE), 2 * i + 2 * j);
				usleep_range(11250, 11300);
				CAM_INFO(CAM_SENSOR, "sleep before i2c transaction");
			}
			else
			{
				rc = -EINVAL;
				CAM_ERR(CAM_SENSOR, "GPIO never went HIGH after 1 retries");
			}
		}
		gpio_free(s_ctrl->rst_gpio + GPIO_DYNAMIC_BASE);
	}
#endif

	if (rc < 0) {
		CAM_ERR(CAM_SENSOR, "core power up failed:%d", rc);
#ifdef OPLUS_FEATURE_CAMERA_COMMON
		if (s_ctrl->io_master_info.master_type != CCI_MASTER)
#endif
			camera_io_release(&(s_ctrl->io_master_info));
#ifdef OPLUS_FEATURE_CAMERA_COMMON
		trace_end();
		mutex_unlock(&(s_ctrl->sensor_power_state_mutex));
#endif
		goto powerup_failure;
	}
#ifdef OPLUS_FEATURE_CAMERA_COMMON
	if (s_ctrl->io_master_info.master_type == CCI_MASTER) {
		rc = camera_io_init(&(s_ctrl->io_master_info));
		if (rc < 0) {
			CAM_ERR(CAM_SENSOR, "cci_init failed: rc: %d", rc);
			goto cci_failure;
		}
	}
#endif

#ifdef OPLUS_FEATURE_CAMERA_COMMON
	trace_end();
	if (!s_ctrl->io_master_info.cci_client) {
		trace_begin("0x%x Init", s_ctrl->sensordata->slave_info.sensor_id);
	} else {
		trace_begin("%d_0x%x Init", s_ctrl->io_master_info.cci_client->cci_i2c_master, s_ctrl->sensordata->slave_info.sensor_id);
	}
#endif


#ifdef OPLUS_FEATURE_CAMERA_COMMON
	trace_end();
	CAM_INFO(CAM_SENSOR,
		"Sensor Power up success for %s sensor_id:0x%x, slave_addr:0x%x",
		s_ctrl->sensor_name,
		s_ctrl->sensordata->slave_info.sensor_id,
		s_ctrl->sensordata->slave_info.sensor_slave_addr
		);
	s_ctrl->sensor_power_state = CAM_SENSOR_POWER_ON;
	mutex_lock(&(s_ctrl->sensor_initsetting_mutex));
	s_ctrl->sensor_initsetting_state = CAM_SENSOR_SETTING_WRITE_INVALID;
	s_ctrl->sensor_qsc_setting.qscsetting_state = CAM_SENSOR_SETTING_WRITE_INVALID;
	mutex_unlock(&(s_ctrl->sensor_initsetting_mutex));
	mutex_unlock(&(s_ctrl->sensor_power_state_mutex));
	mempool_set_sensor_powerup();
#endif
	return rc;

#ifdef OPLUS_FEATURE_CAMERA_COMMON
cci_failure:
	power_info->enter_hw_standby = !power_info->enter_hw_standby;
	power_info->whether_in_hw_standby_state =
		!power_info->whether_in_hw_standby_state;
	if (cam_sensor_util_power_down(power_info, soc_info))
		CAM_ERR(CAM_SENSOR, "power down failure");
#endif

powerup_failure:
	if (s_ctrl->aon_camera_id != NOT_AON_CAM) {
		if (cam_sensor_util_aon_ops(false,
			s_ctrl->sensordata->subdev_id[SUB_MODULE_CSIPHY]))
			CAM_ERR(CAM_SENSOR,
				"Main camera disable CPAS operation is not successful");
	}
	return rc;

}
#ifdef OPLUS_FEATURE_CAMERA_COMMON
EXPORT_SYMBOL(cam_sensor_power_up);
#endif

int cam_sensor_power_down(struct cam_sensor_ctrl_t *s_ctrl)
{
	struct cam_sensor_power_ctrl_t *power_info;
	struct cam_hw_soc_info *soc_info;
	int ret, rc = 0;

	if (!s_ctrl) {
		CAM_ERR(CAM_SENSOR, "failed: s_ctrl %pK", s_ctrl);
		return -EINVAL;
	}

	if (s_ctrl->hw_no_ops)
		return rc;

	/*
	 * Even if any section of powerdown fails, we still need to move on
	 * to release resources, otherwise it might block camera from opening
	 * next time. Report the error as well.
	 */

	power_info = &s_ctrl->sensordata->power_info;
	soc_info = &s_ctrl->soc_info;

	if (!power_info) {
		CAM_ERR(CAM_SENSOR, "failed: %s power_info %pK",
			s_ctrl->sensor_name, power_info);
		rc = -EINVAL;
	} else {

#ifdef OPLUS_FEATURE_CAMERA_COMMON
		mutex_lock(&(s_ctrl->sensor_power_state_mutex));
		if(s_ctrl->sensor_power_state != CAM_SENSOR_POWER_ON)
		{
			s_ctrl->sensor_power_state = CAM_SENSOR_POWER_OFF;
			mutex_lock(&(s_ctrl->sensor_initsetting_mutex));
			s_ctrl->sensor_initsetting_state = CAM_SENSOR_SETTING_WRITE_INVALID;
			s_ctrl->sensor_qsc_setting.qscsetting_state = CAM_SENSOR_SETTING_WRITE_INVALID;
			mutex_unlock(&(s_ctrl->sensor_initsetting_mutex));
			CAM_INFO(CAM_SENSOR, "sensor have power down!");
			mutex_unlock(&(s_ctrl->sensor_power_state_mutex));
			return rc;
		}
#endif

		power_info->enter_hw_standby = false;
		power_info->whether_in_hw_standby_state =
			(s_ctrl->sensor_state == CAM_SENSOR_HW_STANDBY);

		ret = cam_sensor_util_power_down(power_info, soc_info);
		if (ret < 0) {
			CAM_ERR(CAM_SENSOR, "%s core power down failed:%d",
				s_ctrl->sensor_name, ret);
			rc = ret;
		}
	}

	if (s_ctrl->aon_camera_id != NOT_AON_CAM) {
		CAM_INFO(CAM_SENSOR,
			"Setup for AON FW with csiphy index: %d",
			s_ctrl->sensordata->subdev_id[SUB_MODULE_CSIPHY]);
		ret = cam_sensor_util_aon_ops(false,
			s_ctrl->sensordata->subdev_id[SUB_MODULE_CSIPHY]);
		if (ret) {
			CAM_ERR(CAM_SENSOR,
				"Main camera disable CPAS operation failed ret: %d", ret);
			rc = ret;
		}
	}

	if (s_ctrl->bob_pwm_switch) {
		ret = cam_sensor_bob_pwm_mode_switch(soc_info,
			s_ctrl->bob_reg_index, false);
		if (ret)
			CAM_WARN(CAM_SENSOR,
				"%s BoB PWM setup failed ret: %d",
				s_ctrl->sensor_name, ret);
	}

	camera_io_release(&(s_ctrl->io_master_info));

#ifdef OPLUS_FEATURE_CAMERA_COMMON
	CAM_INFO(CAM_SENSOR,
		"Power down success for %s sensor_id: 0x%x, slave_addr: 0x%x",
		s_ctrl->sensor_name,
		s_ctrl->sensordata->slave_info.sensor_id,
		s_ctrl->sensordata->slave_info.sensor_slave_addr);
	s_ctrl->sensor_power_state = CAM_SENSOR_POWER_OFF;
	mutex_lock(&(s_ctrl->sensor_initsetting_mutex));
	s_ctrl->sensor_initsetting_state = CAM_SENSOR_SETTING_WRITE_INVALID;
	s_ctrl->sensor_qsc_setting.qscsetting_state = CAM_SENSOR_SETTING_WRITE_INVALID;
	mutex_unlock(&(s_ctrl->sensor_initsetting_mutex));
	mutex_unlock(&(s_ctrl->sensor_power_state_mutex));
	mempool_set_sensor_powerdown();
#endif

	if (s_ctrl->i3c_dev_with_i2c_init &&
		(s_ctrl->io_master_info.master_type == I3C_MASTER)) {
		s_ctrl->io_master_info.master_type = I2C_MASTER;
		CAM_DBG(CAM_SENSOR,
			"Sensor %s slot:%d sensor_id:0x%x - I3C switch to I2C done",
			s_ctrl->sensor_name, s_ctrl->soc_info.index,
			s_ctrl->sensordata->slave_info.sensor_id);
	}

	return rc;
}
#ifdef OPLUS_FEATURE_CAMERA_COMMON
EXPORT_SYMBOL(cam_sensor_power_down);
#endif

int cam_sensor_apply_settings(struct cam_sensor_ctrl_t *s_ctrl,
	int64_t req_id, enum cam_sensor_packet_opcodes opcode)
{
	int rc = 0, offset, i, j;
	uint64_t top = 0, del_req_id = 0;
	struct i2c_settings_array *i2c_set = NULL;
	struct i2c_settings_array *i2c_set_per_req[CAM_SENSOR_MAX_PER_REQ_SETTINGS];
	struct i2c_settings_list *i2c_list;
	ktime_t current_time;
	struct timespec64 current_ts;

#ifdef OPLUS_FEATURE_CAMERA_COMMON
	mutex_lock(&(s_ctrl->sensor_power_state_mutex));
	if(s_ctrl->sensor_power_state == CAM_SENSOR_POWER_OFF) {
		CAM_INFO(CAM_SENSOR, "sensor have power down ,cannot apply setting");
		mutex_unlock(&(s_ctrl->sensor_power_state_mutex));
		return rc;
	}
	mutex_unlock(&(s_ctrl->sensor_power_state_mutex));
#endif

	if (req_id == 0) {
		switch (opcode) {
		case CAM_SENSOR_PACKET_OPCODE_SENSOR_STREAMON: {
			i2c_set = &s_ctrl->i2c_data.streamon_settings;
#ifdef OPLUS_FEATURE_CAMERA_COMMON
			s_ctrl->streamon_num = s_ctrl->streamon_num + 1;
#endif
			break;
		}
		case CAM_SENSOR_PACKET_OPCODE_SENSOR_INITIAL_CONFIG: {
#ifdef OPLUS_FEATURE_CAMERA_COMMON
			mutex_lock(&(s_ctrl->sensor_initsetting_mutex));
			if(s_ctrl->sensor_initsetting_state != CAM_SENSOR_SETTING_WRITE_INVALID)
			{
				mutex_unlock(&(s_ctrl->sensor_initsetting_mutex));
				CAM_INFO(CAM_SENSOR, "init setting have write");
				return 0;
			}
			mutex_unlock(&(s_ctrl->sensor_initsetting_mutex));
#endif
			i2c_set = &s_ctrl->i2c_data.init_settings;
			break;
		}
		case CAM_SENSOR_PACKET_OPCODE_SENSOR_CONFIG: {
			i2c_set = &s_ctrl->i2c_data.config_settings;
			break;
		}
		case CAM_SENSOR_PACKET_OPCODE_SENSOR_STREAMOFF: {
			i2c_set = &s_ctrl->i2c_data.streamoff_settings;
			break;
		}
		case CAM_SENSOR_PACKET_OPCODE_SENSOR_REG_BANK_UNLOCK: {
			i2c_set = &s_ctrl->i2c_data.reg_bank_unlock_settings;
			break;
		}
		case CAM_SENSOR_PACKET_OPCODE_SENSOR_REG_BANK_LOCK: {
			i2c_set = &s_ctrl->i2c_data.reg_bank_lock_settings;
			break;
		}
#ifdef OPLUS_FEATURE_CAMERA_COMMON
		case CAM_SENSOR_PACKET_OPCODE_SENSOR_RESOLUTION: {
			i2c_set = &s_ctrl->i2c_data.resolution_settings;
			s_ctrl->streamon_num = 0;
			break;
		}
		case CAM_SENSOR_PACKET_OPCODE_SENSOR_QSC: {
			i2c_set = &s_ctrl->i2c_data.qsc_settings;
			break;
		}
		case CAM_SENSOR_PACKET_OPCODE_SENSOR_LSC: {
			i2c_set = &s_ctrl->i2c_data.lsc_settings;
			break;
		}
		case CAM_SENSOR_PACKET_OPCODE_SENSOR_AWBOTP: {
			i2c_set = &s_ctrl->i2c_data.awbotp_settings;
			break;
		}
		case CAM_SENSOR_PACKET_OPCODE_SENSOR_SPC: {
			i2c_set = &s_ctrl->i2c_data.spc_settings;
			break;
		}
#endif
		case CAM_SENSOR_PACKET_OPCODE_SENSOR_SWITCH_TO_I3C: {
			i2c_set = &s_ctrl->i2c_data.i2c_switch_i3c_settings;
			break;
		}
		case CAM_SENSOR_PACKET_OPCODE_SENSOR_UPDATE:
		case CAM_SENSOR_PACKET_OPCODE_SENSOR_FRAME_SKIP_UPDATE:
		case CAM_SENSOR_PACKET_OPCODE_SENSOR_PROBE:
		case CAM_SENSOR_PACKET_OPCODE_SENSOR_PROBE_V2:
		default:
			return 0;
		}
		if (i2c_set->is_settings_valid == 1) {
#ifdef OPLUS_FEATURE_CAMERA_COMMON
			if (!s_ctrl->io_master_info.cci_client) {
				trace_begin("0x%x Apply Setting %d", s_ctrl->sensordata->slave_info.sensor_id, opcode);
			} else {
				trace_begin("%d_0x%x Apply Setting %d", s_ctrl->io_master_info.cci_client->cci_i2c_master, s_ctrl->sensordata->slave_info.sensor_id, opcode);
			}
#endif
			list_for_each_entry(i2c_list,
				&(i2c_set->list_head), list) {
#ifdef OPLUS_FEATURE_CAMERA_COMMON
				oplus_sensor_ov_bypass_framedrop(s_ctrl,opcode,i2c_list);
				oplus_sensor_sony_bypass_vsync(s_ctrl,i2c_list);
				oplus_get_sensor_gpio_status(s_ctrl);
#endif
				if (!s_ctrl->hw_no_ops)
					rc = cam_sensor_i2c_modes_util(
						&(s_ctrl->io_master_info),
						i2c_list);
				if (rc < 0) {
#ifdef OPLUS_FEATURE_CAMERA_COMMON
					oplus_get_sensor_gpio_status(s_ctrl);
#endif
					CAM_ERR(CAM_SENSOR,
						"Sensor[%s] failed to apply settings for opcode:%d rc:%d",
						s_ctrl->sensor_name, opcode, rc);

#ifdef OPLUS_FEATURE_CAMERA_COMMON
					if (-110 == rc)
					{
						//Set Notify Rfi Reduced power
						CAM_ERR(CAM_ACTUATOR,"notify RFI to reduce Frequency");
						oplus_cam_sensor_notify_rfi_service(s_ctrl);
						return rc;
					}
					trace_end();
#endif

					return rc;
				}
			}
#ifdef OPLUS_FEATURE_CAMERA_COMMON
			trace_end();
#endif
		}
		ktime_get_clocktai_ts64(&i2c_set->applied_timestamp);
	} else if (req_id > 0) {
		offset = req_id % MAX_PER_FRAME_ARRAY;

		i2c_set_per_req[0] = s_ctrl->i2c_data.per_frame;
		i2c_set_per_req[1] = s_ctrl->i2c_data.frame_skip;
		i2c_set_per_req[2] = s_ctrl->i2c_data.bubble_update;
		i2c_set_per_req[3] = s_ctrl->i2c_data.deferred_frame_update;

		if (opcode == CAM_SENSOR_PACKET_OPCODE_SENSOR_FRAME_SKIP_UPDATE)
			i2c_set = s_ctrl->i2c_data.frame_skip;
		else if (opcode == CAM_SENSOR_PACKET_OPCODE_SENSOR_BUBBLE_UPDATE) {
			i2c_set = s_ctrl->i2c_data.bubble_update;
			/*
			 * If bubble update isn't valid, then we just use
			 * per frame update.
			 */
			if (!(i2c_set[offset].is_settings_valid == 1) &&
				(i2c_set[offset].request_id == req_id))
				i2c_set = s_ctrl->i2c_data.per_frame;
		} else if (opcode == CAM_SENSOR_PACKET_OPCODE_SENSOR_DEFERRED_META)
			i2c_set = s_ctrl->i2c_data.deferred_frame_update;
		else
			i2c_set = s_ctrl->i2c_data.per_frame;

		if (i2c_set[offset].is_settings_valid == 1 &&
			i2c_set[offset].request_id == req_id) {
			list_for_each_entry(i2c_list,
				&(i2c_set[offset].list_head), list) {
#ifdef OPLUS_FEATURE_CAMERA_COMMON
				oplus_sensor_sony_bypass_vsync(s_ctrl,i2c_list);
#endif
				if (!s_ctrl->hw_no_ops) {
					if (s_ctrl->en_req_dump)
						cam_sensor_dump_req_settings(s_ctrl, opcode,
							req_id, i2c_list);
					rc = cam_sensor_i2c_modes_util(
						&(s_ctrl->io_master_info),
						i2c_list);
				}
				if (rc < 0) {
					CAM_ERR(CAM_SENSOR,
						"Sensor[%s] failed to apply settings for req:%lld rc:%d",
						s_ctrl->sensor_name, req_id, rc);
#ifdef OPLUS_FEATURE_CAMERA_COMMON
					if (-110 == rc)
					{
						//Set Notify Rfi Reduced power
						CAM_ERR(CAM_ACTUATOR,"notify RFI to reduce Frequency");
						oplus_cam_sensor_notify_rfi_service(s_ctrl);
						return rc;
					}
#endif

					return rc;
				}
			}
			CAM_DBG(CAM_SENSOR, "applied req_id: %llu", req_id);
		} else {
			CAM_DBG(CAM_SENSOR,
				"Invalid/NOP request to apply: %lld", req_id);
		}

		/* Record the sensor setting applied done timestamp */
		current_time = ktime_get_boottime();
		current_ts = ktime_to_timespec64(current_time);
		s_ctrl->last_applied_done_timestamp = current_ts.tv_sec * NSEC_PER_SEC +
			current_ts.tv_nsec;
		CAM_DBG(CAM_REQ|CAM_SENSOR,
			"Apply req:%lld done on %ld:%06ld last_applied_done_timestamp:0x%llx",
			req_id, current_ts.tv_sec,
			current_ts.tv_nsec/NSEC_PER_USEC, s_ctrl->last_applied_done_timestamp);

		s_ctrl->last_applied_req = req_id;
		ktime_get_clocktai_ts64(&i2c_set[offset].applied_timestamp);
		CAM_DBG(CAM_REQ|CAM_SENSOR,
			"Sensor[%d] updating last_applied [req id: %lld last_applied: %lld] with opcode:%d",
			s_ctrl->soc_info.index, req_id, s_ctrl->last_applied_req, opcode);

		/* Change the logic dynamically */
		for (i = 0; i < MAX_PER_FRAME_ARRAY; i++) {
			if ((req_id >=
				i2c_set[i].request_id + s_ctrl->pipeline_delay) &&
				(top <
				i2c_set[i].request_id + s_ctrl->pipeline_delay) &&
				(i2c_set[i].is_settings_valid
					== 1)) {
				del_req_id = top;
				top = i2c_set[i].request_id;
			}
		}

		if ((top < req_id) & (req_id > s_ctrl->pipeline_delay)) {
			if ((((top % MAX_PER_FRAME_ARRAY) - (req_id %
				MAX_PER_FRAME_ARRAY)) >= BATCH_SIZE_MAX) ||
				(((top % MAX_PER_FRAME_ARRAY) - (req_id %
				MAX_PER_FRAME_ARRAY)) <= -BATCH_SIZE_MAX))
				del_req_id = req_id  - s_ctrl->pipeline_delay - 1;
		}

		if (!del_req_id)
			return rc;

		CAM_DBG(CAM_SENSOR, "top: %llu, del_req_id:%llu",
			top, del_req_id);

		/* Delete all the per request settings */
		for (i = 0; i < CAM_SENSOR_MAX_PER_REQ_SETTINGS; i++) {
			i2c_set = i2c_set_per_req[i];
			for (j = 0; j < MAX_PER_FRAME_ARRAY; j++) {
				if ((del_req_id >
					i2c_set[j].request_id) && (
					i2c_set[j].is_settings_valid
						== 1)) {
					i2c_set[j].request_id = 0;
					rc = delete_request(
						&(i2c_set[j]));
					if (rc < 0)
						CAM_ERR(CAM_SENSOR,
							"Delete request Fail:%lld rc:%d i:%d j:%d",
							del_req_id, rc, i, j);
				}
			}
		}
	}
#ifdef OPLUS_FEATURE_CAMERA_COMMON
	if (opcode == CAM_SENSOR_PACKET_OPCODE_SENSOR_INITIAL_CONFIG)
	{
		s_ctrl->sensor_initsetting_state = CAM_SENSOR_SETTING_WRITE_SUCCESS;
	}
#endif
	return rc;
}
#ifdef OPLUS_FEATURE_CAMERA_COMMON
EXPORT_SYMBOL(cam_sensor_apply_settings);
#endif

static int cam_sensor_apply_deferred_meta(struct cam_sensor_ctrl_t *s_ctrl,
	struct cam_req_mgr_apply_request *apply)
{
	int rc = 0, idx, tbl_idx, offset;
	uint64_t prev_req_id;
	struct i2c_settings_array *i2c_set = NULL;

	if (apply->request_id > 1) {
		tbl_idx = cam_sensor_find_table_idx(s_ctrl, apply->request_id);
		if (tbl_idx < 0) {
			CAM_DBG(CAM_SENSOR, "Sensor[%d] can't find req:%llu in req table",
				s_ctrl->soc_info.index, apply->request_id);
			return rc;
		}

		cam_common_dec_idx(&tbl_idx, 1, MAX_PER_FRAME_ARRAY);
		prev_req_id = s_ctrl->req_table[tbl_idx];
		if (prev_req_id == 0) {
			CAM_DBG(CAM_SENSOR, "Sensor[%d] req:%llu doesn't have a previous valid req",
				s_ctrl->soc_info.index, apply->request_id);
			return rc;
		}

		idx = prev_req_id % MAX_PER_FRAME_ARRAY;

		if (s_ctrl->sensor_res[idx].feature_mask &
			CAM_SENSOR_FEATURE_ALWAYS_APPLY_DEFERRED_META) {
			offset = prev_req_id % MAX_PER_FRAME_ARRAY;
			i2c_set = s_ctrl->i2c_data.deferred_frame_update;

			if (i2c_set && (i2c_set[offset].is_settings_valid == 1) &&
				(i2c_set[offset].request_id == prev_req_id)) {
				mutex_lock(&(s_ctrl->cam_sensor_mutex));
				rc = cam_sensor_apply_settings(s_ctrl, prev_req_id,
					CAM_SENSOR_PACKET_OPCODE_SENSOR_DEFERRED_META);
				if (!rc)
					s_ctrl->sensor_res[idx].is_mode_switch = true;
				mutex_unlock(&(s_ctrl->cam_sensor_mutex));
				CAM_DBG(CAM_SENSOR,
					"Sensor[%d] applying deferred settings from req id: %lld is_mode_switch:%d",
					s_ctrl->soc_info.index, prev_req_id,
					s_ctrl->sensor_res[idx].is_mode_switch);
			}
		}
	}

	return rc;
}

int32_t cam_sensor_apply_request(struct cam_req_mgr_apply_request *apply)
{
	int32_t rc = 0;
	struct cam_sensor_ctrl_t *s_ctrl = NULL;
	int32_t curr_idx, last_applied_idx;
	enum cam_sensor_packet_opcodes opcode =
		CAM_SENSOR_PACKET_OPCODE_SENSOR_UPDATE;

	if (!apply)
		return -EINVAL;

	s_ctrl = (struct cam_sensor_ctrl_t *)
		cam_get_device_priv(apply->dev_hdl);
	if (!s_ctrl) {
		CAM_ERR(CAM_SENSOR, "Device data is NULL");
		return -EINVAL;
	}

	rc = cam_sensor_apply_deferred_meta(s_ctrl, apply);
	if (rc) {
		CAM_ERR(CAM_SENSOR, "Sensor[%d] failed to apply deferred meta for req:%lld",
			s_ctrl->soc_info.index,
			apply->request_id);
		return rc;
	}

	if ((apply->recovery) && (apply->request_id > 0)) {
		if (apply->request_id <= s_ctrl->last_applied_req) {
			/*
			 * Use bubble update for request reapply
			 */
			curr_idx = apply->request_id % MAX_PER_FRAME_ARRAY;
			last_applied_idx = s_ctrl->last_applied_req % MAX_PER_FRAME_ARRAY;
			opcode = CAM_SENSOR_PACKET_OPCODE_SENSOR_BUBBLE_UPDATE;
			CAM_INFO(CAM_REQ|CAM_SENSOR,
				"Sensor[%d] update req id: %lld [last_applied: %lld] with opcode:%d recovery: %d last_applied_res_idx: %u current_res_idx: %u",
				s_ctrl->soc_info.index, apply->request_id,
				s_ctrl->last_applied_req, opcode, apply->recovery,
				s_ctrl->sensor_res[last_applied_idx].res_index,
				s_ctrl->sensor_res[curr_idx].res_index);
		}
	}

	CAM_DBG(CAM_REQ|CAM_SENSOR,
		"Sensor[%d] update req id: %lld [last_applied: %lld] with opcode:%d recovery: %d",
		s_ctrl->soc_info.index, apply->request_id,
		s_ctrl->last_applied_req, opcode, apply->recovery);
	trace_cam_apply_req("Sensor", s_ctrl->soc_info.index, apply->request_id, apply->link_hdl);

	mutex_lock(&(s_ctrl->cam_sensor_mutex));
	rc = cam_sensor_apply_settings(s_ctrl, apply->request_id,
		opcode);
	if (!rc)
		apply->last_applied_done_timestamp = s_ctrl->last_applied_done_timestamp;
	mutex_unlock(&(s_ctrl->cam_sensor_mutex));
	return rc;
}

int32_t cam_sensor_notify_frame_skip(struct cam_req_mgr_apply_request *apply)
{
	int32_t rc = 0;
	struct cam_sensor_ctrl_t *s_ctrl = NULL;
	enum cam_sensor_packet_opcodes opcode =
		CAM_SENSOR_PACKET_OPCODE_SENSOR_FRAME_SKIP_UPDATE;

	if (!apply)
		return -EINVAL;

	s_ctrl = (struct cam_sensor_ctrl_t *)
		cam_get_device_priv(apply->dev_hdl);
	if (!s_ctrl) {
		CAM_ERR(CAM_SENSOR, "Device data is NULL");
		return -EINVAL;
	}

	CAM_DBG(CAM_REQ|CAM_SENSOR, "Sensor[%d] handle frame skip for req id: %lld",
		s_ctrl->soc_info.index, apply->request_id);
	trace_cam_notify_frame_skip("Sensor", apply->request_id);
	mutex_lock(&(s_ctrl->cam_sensor_mutex));
	rc = cam_sensor_apply_settings(s_ctrl, apply->request_id,
		opcode);
	/*
	 * If mode switch delay is 1, and there are no further requests
	 */
	if ((s_ctrl->modeswitch_delay == CAM_MODESWITCH_DELAY_1) && (apply->no_further_requests)) {
		int deferred_rc;

		deferred_rc = cam_sensor_apply_settings(s_ctrl, apply->request_id,
			CAM_SENSOR_PACKET_OPCODE_SENSOR_DEFERRED_META);
		if (deferred_rc)
			CAM_ERR(CAM_SENSOR,
				"Sensor[%d] failed to apply deferred meta for req:%lld rc:%d",
				s_ctrl->soc_info.index, apply->request_id, deferred_rc);
		else
			CAM_DBG(CAM_SENSOR,
				"Sensor[%d] applying deferred settings from req id: %lld",
				s_ctrl->soc_info.index, apply->request_id);
	}

	mutex_unlock(&(s_ctrl->cam_sensor_mutex));
	return rc;
}

int32_t cam_sensor_flush_request(struct cam_req_mgr_flush_request *flush_req)
{
	int32_t rc = 0, i;
	uint32_t cancel_req_id_found = 0;
	struct cam_sensor_ctrl_t *s_ctrl = NULL;
	struct i2c_settings_array *i2c_set = NULL;

	if (!flush_req)
		return -EINVAL;

	s_ctrl = (struct cam_sensor_ctrl_t *)
		cam_get_device_priv(flush_req->dev_hdl);
	if (!s_ctrl) {
		CAM_ERR(CAM_SENSOR, "Device data is NULL");
		return -EINVAL;
	}

	CAM_DBG(CAM_SENSOR, "%s:%d sensor_state:%d last reqest to flush is %lld",
		s_ctrl->sensor_name, s_ctrl->soc_info.index,
		s_ctrl->sensor_state, flush_req->req_id);

	mutex_lock(&(s_ctrl->cam_sensor_mutex));
	if ((s_ctrl->sensor_state != CAM_SENSOR_START) &&
		(s_ctrl->sensor_state != CAM_SENSOR_CONFIG)) {
		/*
		 * In new vfps arch, userland will do flush then switch to main role in same
		 * pipeline. But the sensor state is ACQUIRE now, we need to set below flag
		 * for resume notification.
		 */
		if (flush_req->enable_sensor_standby) {
			s_ctrl->sensor_state = CAM_SENSOR_SW_STANDBY;
			s_ctrl->stream_off_on_flush = true;
		}
		mutex_unlock(&(s_ctrl->cam_sensor_mutex));
		return rc;
	}

	if (s_ctrl->i2c_data.deferred_frame_update == NULL) {
		CAM_ERR(CAM_SENSOR, "i2c frame data is NULL");
		mutex_unlock(&(s_ctrl->cam_sensor_mutex));
		return -EINVAL;
	}

	if (s_ctrl->i2c_data.per_frame == NULL) {
		CAM_ERR(CAM_SENSOR, "i2c frame data is NULL");
		mutex_unlock(&(s_ctrl->cam_sensor_mutex));
		return -EINVAL;
	}

	if (s_ctrl->i2c_data.frame_skip == NULL) {
		CAM_ERR(CAM_SENSOR, "i2c not ready data is NULL");
		mutex_unlock(&(s_ctrl->cam_sensor_mutex));
		return -EINVAL;
	}

	if (flush_req->type == CAM_REQ_MGR_FLUSH_TYPE_ALL) {
		s_ctrl->last_flush_req = flush_req->req_id;
		CAM_DBG(CAM_SENSOR, "%s:%d last reqest to flush is %lld",
			s_ctrl->sensor_name, s_ctrl->soc_info.index,
			flush_req->req_id);

		if (s_ctrl->stream_off_after_eof || flush_req->enable_sensor_standby) {
			cam_sensor_stream_off(s_ctrl);
			s_ctrl->is_stopped_by_user = false;
			if (flush_req->enable_sensor_standby) {
				s_ctrl->sensor_state = CAM_SENSOR_SW_STANDBY;
				s_ctrl->stream_off_on_flush = true;
			}
		}

		s_ctrl->stream_off_on_flush = flush_req->enable_sensor_standby;
	}

	for (i = 0; i < MAX_PER_FRAME_ARRAY; i++) {
		i2c_set = &(s_ctrl->i2c_data.deferred_frame_update[i]);

		if ((flush_req->type == CAM_REQ_MGR_FLUSH_TYPE_CANCEL_REQ)
				&& (i2c_set->request_id != flush_req->req_id))
			continue;

		if (i2c_set->is_settings_valid == 1) {
			rc = delete_request(i2c_set);
			if (rc < 0)
				CAM_ERR(CAM_SENSOR,
					"delete request for no valid deferred req: %lld rc: %d",
					i2c_set->request_id, rc);

			if (flush_req->type ==
				CAM_REQ_MGR_FLUSH_TYPE_CANCEL_REQ) {
				cancel_req_id_found = 1;
				break;
			}
		}
	}

	for (i = 0; i < MAX_PER_FRAME_ARRAY; i++) {
		i2c_set = &(s_ctrl->i2c_data.per_frame[i]);

		if ((flush_req->type == CAM_REQ_MGR_FLUSH_TYPE_CANCEL_REQ)
				&& (i2c_set->request_id != flush_req->req_id))
			continue;

		if (i2c_set->is_settings_valid == 1) {
			rc = delete_request(i2c_set);
			if (rc < 0)
				CAM_ERR(CAM_SENSOR,
					"delete request: %lld rc: %d",
					i2c_set->request_id, rc);

			if (flush_req->type ==
				CAM_REQ_MGR_FLUSH_TYPE_CANCEL_REQ) {
				cancel_req_id_found = 1;
				break;
			}
		}
	}

	for (i = 0; i < MAX_PER_FRAME_ARRAY; i++) {
		i2c_set = &(s_ctrl->i2c_data.frame_skip[i]);

		if ((flush_req->type == CAM_REQ_MGR_FLUSH_TYPE_CANCEL_REQ)
				&& (i2c_set->request_id != flush_req->req_id))
			continue;

		if (i2c_set->is_settings_valid == 1) {
			rc = delete_request(i2c_set);
			if (rc < 0)
				CAM_ERR(CAM_SENSOR,
					"delete request for not ready packet: %lld rc: %d",
					i2c_set->request_id, rc);

			if (flush_req->type ==
				CAM_REQ_MGR_FLUSH_TYPE_CANCEL_REQ) {
				cancel_req_id_found = 1;
				break;
			}
		}
	}

	if (flush_req->type == CAM_REQ_MGR_FLUSH_TYPE_CANCEL_REQ &&
		!cancel_req_id_found)
		CAM_DBG(CAM_SENSOR,
			"Flush request id:%lld not found in the pending list",
			flush_req->req_id);

	mutex_unlock(&(s_ctrl->cam_sensor_mutex));
	return rc;
}

int cam_sensor_process_evt(struct cam_req_mgr_link_evt_data *evt_data)
{
	int                        rc = 0, offset;
	struct cam_sensor_ctrl_t  *s_ctrl = NULL;
	struct i2c_settings_array *i2c_set = NULL;

	if (!evt_data)
		return -EINVAL;

	s_ctrl = (struct cam_sensor_ctrl_t *)
		cam_get_device_priv(evt_data->dev_hdl);
	if (!s_ctrl) {
		CAM_ERR(CAM_SENSOR, "Device data is NULL");
		return -EINVAL;
	}

	CAM_DBG(CAM_SENSOR, "Received evt:%d", evt_data->evt_type);

	mutex_lock(&(s_ctrl->cam_sensor_mutex));

	switch (evt_data->evt_type) {
	case CAM_REQ_MGR_LINK_EVT_EOF:
		if (s_ctrl->stream_off_after_eof && !s_ctrl->stream_off_on_flush) {
			rc = cam_sensor_stream_off(s_ctrl);
			if (rc) {
				CAM_ERR(CAM_SENSOR, "Failed to stream off %s",
					s_ctrl->sensor_name);

				cam_sensor_notify_v4l2_error_event(s_ctrl,
					CAM_REQ_MGR_ERROR_TYPE_FULL_RECOVERY,
					CAM_REQ_MGR_SENSOR_STREAM_OFF_FAILED);
			}
		}
		break;
	case CAM_REQ_MGR_LINK_EVT_UPDATE_PROPERTIES:
		if (evt_data->u.properties_mask &
			CAM_LINK_PROPERTY_SENSOR_STANDBY_AFTER_EOF)
			s_ctrl->stream_off_after_eof = true;
		else
			s_ctrl->stream_off_after_eof = false;

		CAM_DBG(CAM_SENSOR, "sensor %s stream off after eof:%s",
			s_ctrl->sensor_name,
			CAM_BOOL_TO_YESNO(s_ctrl->stream_off_after_eof));
		break;
	case CAM_REQ_MGR_LINK_EVT_RESUME_HW: {
		struct timespec64 ts;
		uint64_t ms, sec, min, hrs;

		if (s_ctrl->i2c_data.streamon_settings.is_settings_valid &&
			(s_ctrl->i2c_data.streamon_settings.request_id == 0)) {
			rc = cam_sensor_apply_settings(s_ctrl, 0,
				CAM_SENSOR_PACKET_OPCODE_SENSOR_STREAMON);
			if (rc < 0) {
				CAM_ERR(CAM_SENSOR,
					"cannot apply streamon settings for %s",
					s_ctrl->sensor_name);
				break;
			}
			s_ctrl->sensor_state = CAM_SENSOR_START;
			s_ctrl->stream_off_on_flush = false;
			CAM_GET_TIMESTAMP(ts);
			CAM_CONVERT_TIMESTAMP_FORMAT(ts, hrs, min, sec, ms);

			CAM_INFO(CAM_SENSOR,
				"%llu:%llu:%llu.%llu CAM_START_DEV for %s sensor_id:0x%x,sensor_slave_addr:0x%x num_batched_frames:%d post flush",
				hrs, min, sec, ms,
				s_ctrl->sensor_name,
				s_ctrl->sensordata->slave_info.sensor_id,
				s_ctrl->sensordata->slave_info.sensor_slave_addr,
				s_ctrl->num_batched_frames);
		}
	}
		break;
	case CAM_REQ_MGR_LINK_EVT_FRAME_DURATION_CHANGING: {
		evt_data->u.frame_duration_changing = false;
		offset = evt_data->req_id % MAX_PER_FRAME_ARRAY;
		i2c_set = s_ctrl->i2c_data.frame_skip;

		if (i2c_set[offset].is_settings_valid &&
			(i2c_set[offset].request_id == evt_data->req_id))
			evt_data->u.frame_duration_changing = true;

		i2c_set = s_ctrl->i2c_data.bubble_update;
		if (i2c_set[offset].is_settings_valid && evt_data->u.is_recovery &&
			(evt_data->req_id <= s_ctrl->last_applied_req) &&
			(i2c_set[offset].request_id == evt_data->req_id))
			evt_data->u.frame_duration_changing = true;
	}
		break;
	case CAM_REQ_MGR_LINK_EVT_FIRST_SOF_TS: {
		/*
		 * The ISP context forwards its first SOF boot timestamp through
		 * CRM after stream on. Together with the stream-on boot timestamp
		 * captured locally, log the stream-on to first-SOF latency. Both
		 * timestamps use CLOCK_BOOTTIME so they can be subtracted
		 * directly. Also log the sensor startup (MIPI wakeup and init)
		 * time and the latency excluding that startup time, so the
		 * latency can be attributed accordingly.
		 */
		uint64_t first_sof_boot_ts =
			evt_data->u.first_sof_info.first_sof_boot_ts;
		uint64_t latency, latency_excl_startup, avg_excl_startup;

		if (s_ctrl->streamon_boot_ts &&
			(first_sof_boot_ts > s_ctrl->streamon_boot_ts)) {
			latency = first_sof_boot_ts - s_ctrl->streamon_boot_ts;
			latency_excl_startup =
				(latency > s_ctrl->startup_exp_time) ?
				(latency - s_ctrl->startup_exp_time) : 0;

			/*
			 * Accumulate the latency excluding startup across camera
			 * open sessions to report a running average. Reset the
			 * running sum and count before adding this sample if it
			 * would overflow the sum or the count.
			 */
			if ((s_ctrl->latency_excl_startup_cnt == U32_MAX) ||
				(s_ctrl->latency_excl_startup_sum >
					U64_MAX - latency_excl_startup)) {
				s_ctrl->latency_excl_startup_sum = 0;
				s_ctrl->latency_excl_startup_cnt = 0;
			}
			s_ctrl->latency_excl_startup_sum += latency_excl_startup;
			s_ctrl->latency_excl_startup_cnt++;
			avg_excl_startup = s_ctrl->latency_excl_startup_sum /
				s_ctrl->latency_excl_startup_cnt;

			CAM_INFO(CAM_SENSOR,
				"streamon_to_first_sof: sensor: %s link: 0x%x streamon_boot_ts: %llu first_sof_boot_ts: %llu latency_us: %llu startup_exp_us: %llu latency_excl_startup_us: %llu avg_latency_excl_startup_us: %llu samples: %u",
				s_ctrl->sensor_name, s_ctrl->bridge_intf.link_hdl,
				s_ctrl->streamon_boot_ts, first_sof_boot_ts,
				latency / 1000, s_ctrl->startup_exp_time / 1000,
				latency_excl_startup / 1000, avg_excl_startup / 1000,
				s_ctrl->latency_excl_startup_cnt);
		} else {
			CAM_DBG(CAM_SENSOR,
				"sensor: %s skip latency calc streamon_boot_ts: %llu first_sof_boot_ts: %llu",
				s_ctrl->sensor_name, s_ctrl->streamon_boot_ts,
				first_sof_boot_ts);
		}
	}
		break;
	default:
		/* No handling */
		break;
	}

	mutex_unlock(&(s_ctrl->cam_sensor_mutex));

	return rc;
}

static void cam_sensor_dump_request_info(struct cam_sensor_ctrl_t  *s_ctrl,
	uint64_t req_id)
{
	int                        i, j, offset;
	size_t                     len = 0;
	char                       log_info[512];
	struct i2c_settings_array *i2c_set;
	struct i2c_settings_list  *i2c_list;

	CAM_INFO(CAM_SENSOR, "\tSensor:%s dump req info for req:%llu",
		s_ctrl->sensor_name, req_id);

	offset = req_id % MAX_PER_FRAME_ARRAY;

	i2c_set = s_ctrl->i2c_data.per_frame;
	if (i2c_set[offset].is_settings_valid &&
		(i2c_set[offset].request_id == req_id)) {
		i = 0;
		list_for_each_entry(i2c_list,
			&(i2c_set[offset].list_head), list) {
			i++;
			CAM_INFO(CAM_SENSOR,
				"\tSensor:%s per_frame_setting list:%d setting size:%d req:%llu at time[%llu: %09llu]",
				s_ctrl->sensor_name, i,
				i2c_list->i2c_settings.size, req_id,
				i2c_set[offset].applied_timestamp.tv_sec,
				i2c_set[offset].applied_timestamp.tv_nsec);
			for (j = 0; j < i2c_list->i2c_settings.size; j++) {
				int log_info_len = snprintf(NULL, 0, "%04d: 0x%04x=0x%04x",
						j, i2c_list->i2c_settings.reg_setting[j].reg_addr,
						i2c_list->i2c_settings.reg_setting[j].reg_data);

				/* Check if the log buf has remaining space for new log */
				if (512 - len < (log_info_len + 50)) {
					len = 0;
					CAM_INFO(CAM_SENSOR, "\t Sensor:%s req:%llu %s",
						s_ctrl->sensor_name, req_id, log_info);
				}

				CAM_INFO_BUF(CAM_SENSOR, log_info, 512, &len,
					"%04d: 0x%04x=0x%04x",
					j, i2c_list->i2c_settings.reg_setting[j].reg_addr,
					i2c_list->i2c_settings.reg_setting[j].reg_data);
			}
			len = 0;
			CAM_INFO(CAM_SENSOR, "\tSensor:%s req:%llu %s",
				s_ctrl->sensor_name, req_id, log_info);
		}
	} else {
		CAM_INFO(CAM_SENSOR,
			"\tsensor:%s per_frame_setting is_settings_valid:%d request_id:%llu",
			s_ctrl->sensor_name, i2c_set[offset].is_settings_valid,
			i2c_set[offset].request_id);
	}

	i2c_set = s_ctrl->i2c_data.frame_skip;
	if (i2c_set[offset].is_settings_valid &&
		(i2c_set[offset].request_id == req_id)) {
		i = 0;
		list_for_each_entry(i2c_list,
			&(i2c_set[offset].list_head), list) {
			i++;
			CAM_INFO(CAM_SENSOR,
				"\tsensor:%s frame_skip_setting list:%d setting size:%d req:%llu at time[%llu: %09llu]",
				s_ctrl->sensor_name, i,
				i2c_list->i2c_settings.size, req_id,
				i2c_set[offset].applied_timestamp.tv_sec,
				i2c_set[offset].applied_timestamp.tv_nsec);
			for (j = 0; j < i2c_list->i2c_settings.size; j++)
				CAM_INFO(CAM_SENSOR,
						"\tsensor:%s [%04d/%04d] req:%lld reg addr:0x%04x reg data:0x%04x",
						s_ctrl->sensor_name, j,
						i2c_list->i2c_settings.size, req_id,
						i2c_list->i2c_settings.reg_setting[j].reg_addr,
						i2c_list->i2c_settings.reg_setting[j].reg_data);
		}
	} else {
		CAM_INFO(CAM_SENSOR,
			"\tsensor:%s frame_skip_setting is_settings_valid:%d request_id:%llu",
			s_ctrl->sensor_name, i2c_set[offset].is_settings_valid,
			i2c_set[offset].request_id);
	}
}

int cam_sensor_dump_request(struct cam_req_mgr_dump_info *dump)
{
	int                       i, idx, rc;
	uint32_t                  j;
	uint64_t                  req_id;
	struct cam_sensor_ctrl_t *s_ctrl = NULL;
	struct cam_sensor_last_applied_info last_applied_info;
	struct i2c_settings_array *i2c_set = NULL;
	struct i2c_settings_list  *i2c_list;

	s_ctrl = (struct cam_sensor_ctrl_t *)
		cam_get_device_priv(dump->dev_hdl);
	if (!s_ctrl) {
		CAM_ERR(CAM_SENSOR, "Device data is NULL");
		return -EINVAL;
	}

	cam_sensor_fill_last_applied_info(s_ctrl, &last_applied_info);

	mutex_lock(&(s_ctrl->cam_sensor_mutex));
	CAM_INFO(CAM_SENSOR,
		"Sensor:[%s-%d] dump req_info, last applied sensor req:%llu error_req:%llu",
		s_ctrl->sensor_name, s_ctrl->soc_info.index,
		s_ctrl->last_applied_req, dump->req_id);

	idx = s_ctrl->last_updated_req % MAX_PER_FRAME_ARRAY;
	CAM_INFO(CAM_SENSOR,
		"Sensor[%s-%d] Feature: 0x%x updated for request id: %lu, res index: %u, width: %d, height: %d, capability: %s, fps: %u",
		s_ctrl->sensor_name, s_ctrl->soc_info.index,
		s_ctrl->sensor_res[idx].feature_mask,
		s_ctrl->sensor_res[idx].request_id, s_ctrl->sensor_res[idx].res_index,
		s_ctrl->sensor_res[idx].width, s_ctrl->sensor_res[idx].height,
		s_ctrl->sensor_res[idx].caps, s_ctrl->sensor_res[idx].fps);

	req_id = s_ctrl->last_applied_req;
	for (i = 0; (req_id > 0) && (i <= (s_ctrl->pipeline_delay + 1));
		req_id--, i++)
		cam_sensor_dump_request_info(s_ctrl, req_id);

	i2c_set = &(s_ctrl->i2c_data.debug_settings);
	if ((i2c_set->is_settings_valid) && (s_ctrl->sensor_state == CAM_SENSOR_START)) {
		CAM_INFO(CAM_SENSOR,
			"Sensor[%s-%d] executing debug settings from dump path",
			s_ctrl->sensor_name, s_ctrl->soc_info.index);

		list_for_each_entry(i2c_list, &(i2c_set->list_head), list) {
			if (!s_ctrl->hw_no_ops) {
				rc = cam_sensor_i2c_modes_util(
					&(s_ctrl->io_master_info),
					i2c_list);
				if (rc < 0) {
					CAM_ERR(CAM_SENSOR,
						"Sensor[%s] failed to apply debug settings rc:%d",
						s_ctrl->sensor_name, rc);
					goto dump_request_end;
				}
			}
			if (i2c_list->op_code == CAM_SENSOR_I2C_READ_RANDOM) {
				for (j = 0; j < i2c_list->i2c_settings.size; j++) {
					CAM_INFO(CAM_SENSOR,
						"Sensor:%s random_read: addr=0x%04x data=0x%02x",
						s_ctrl->sensor_name,
						i2c_list->i2c_settings.reg_setting[j].reg_addr,
						i2c_list->i2c_settings.reg_setting[j].reg_data);
				}
			} else if (i2c_list->op_code == CAM_SENSOR_I2C_READ_SEQ) {
				if (i2c_list->i2c_settings.read_buff) {
					uint64_t read_data = 0;
					uint8_t *rbuf = i2c_list->i2c_settings.read_buff;
					uint32_t seq_size = i2c_list->i2c_settings.size;
					uint32_t num_bytes = min_t(uint32_t,
						seq_size,
						(uint32_t)sizeof(uint64_t));
					uint32_t reg_addr =
						i2c_list->i2c_settings.reg_setting[0].reg_addr;

					/* Dump the sequential data in groups of size num_bytes */
					for (i = 0; i < seq_size; i += num_bytes) {
						for (j = 0; j < num_bytes; j++) {
							read_data = (read_data << 8) |
								(uint64_t)rbuf[i + j];
						}

						CAM_INFO(CAM_SENSOR,
							"Sensor:%s seq_read: addr=0x%04x data=0x%02llx",
							s_ctrl->sensor_name,
							reg_addr + (i * num_bytes),
							read_data);
						read_data = 0;
					}
				}
			}
		}
	} else {
		CAM_DBG(CAM_SENSOR,
			"Sensor[%s-%d] debug_settings not programmed, skipping",
			s_ctrl->sensor_name, s_ctrl->soc_info.index);
	}

dump_request_end:
	mutex_unlock(&(s_ctrl->cam_sensor_mutex));

	return 0;
}
