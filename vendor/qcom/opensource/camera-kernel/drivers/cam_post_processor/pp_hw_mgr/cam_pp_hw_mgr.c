// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 */

#include <linux/uaccess.h>
#include <linux/slab.h>
#include <linux/of.h>
#include <linux/io.h>
#include <linux/of_platform.h>
#include <linux/platform_device.h>
#include <linux/mutex.h>
#include <linux/spinlock_types.h>
#include <linux/workqueue.h>
#include <linux/timer.h>
#include <linux/bitops.h>
#include <linux/delay.h>
#include <linux/debugfs.h>
#include <media/cam_defs.h>
#include <media/cam_ope.h>
#include <media/cam_cpas.h>

#include "cam_sync_api.h"
#include "cam_packet_util.h"
#include "cam_hw.h"
#include "cam_hw_mgr_intf.h"
#include "cam_pp_hw_mgr.h"
#include "cam_smmu_api.h"
#include "cam_mem_mgr.h"
#include "cam_worker_wrapper_api.h"
#include "cam_debug_util.h"
#include "cam_soc_util.h"
#include "cam_trace.h"
#include "cam_cpas_api.h"
#include "cam_common_util.h"
#include "cam_cdm_intf_api.h"
#include "cam_cdm_util.h"
#include "cam_cdm.h"
#include "cam_compat.h"
#include "cam_mem_mgr_api.h"
#include "cam_pp_packet_builder.h"
#include "cam_common_dcvs_api.h"

static inline bool __cam_pp_hw_mgr_is_valid_port(
	int in_out_base, uint64_t valid_mask, int res_type)
{
	int idx = res_type - in_out_base;

	/*
	 * Check the exact valid_mask rather than a contiguous range.
	 * Client indices may be non-contiguous
	 */
	return (idx >= 0) && (valid_mask & BIT_ULL(idx));
}

static void __cam_pp_hw_mgr_timer_reset(
	struct cam_req_mgr_timer *watch_dog,
	uint32_t *watch_dog_reset_counter)
{
	if (watch_dog && watch_dog_reset_counter) {
		(*watch_dog_reset_counter)++;
		crm_timer_reset(watch_dog);
	}
}

static inline void __cam_pp_hw_mgr_free_pass_info(
	struct cam_pp_hw_mgr_ctx_request *pp_req,
	uint32_t num_in_res, uint32_t num_out_res)
{
	struct cam_pp_hw_io_config *wr_io_cfg, *rd_io_cfg;

	if (pp_req->wr_io_cfg) {
		for (int i = 0; i < num_out_res; i++) {
			wr_io_cfg = &pp_req->wr_io_cfg[i];
			CAM_MEM_FREE(wr_io_cfg->io_buf);
			CAM_MEM_FREE(wr_io_cfg->num_planes);
		}
		CAM_MEM_FREE(pp_req->wr_io_cfg);
	}

	if (pp_req->rd_io_cfg) {
		for (int i = 0; i < num_in_res; i++) {
			rd_io_cfg = &pp_req->rd_io_cfg[i];
			CAM_MEM_FREE(rd_io_cfg->io_buf);
			CAM_MEM_FREE(rd_io_cfg->num_planes);
		}
		CAM_MEM_FREE(pp_req->rd_io_cfg);
	}

	CAM_MEM_FREE(pp_req->num_stripes);
}

static void __cam_pp_hw_mgr_cleanup_req(
	struct cam_pp_hw_mgr_ctx_request *pp_req,
	struct cam_pp_hw_ctx_data *ctx_data)
{
	int idx;

	if (!pp_req)
		return;

	list_del_init(&pp_req->list);
	idx = pp_req->list_entry_idx;

	/* Performs necessary request cleanup */
	if (pp_req->merged_ip_fence > 0)
		cam_sync_destroy(pp_req->merged_ip_fence);

	cam_mem_put_cpu_buf(pp_req->kmd_cmd_buf_info.handle);
	pp_req->state = CAM_PP_REQ_INVALID_STATE;
	CAM_MEM_FREE(pp_req->cdm_cmd);
	__cam_pp_hw_mgr_free_pass_info(pp_req,
		ctx_data->device_info->caps.num_in_ports,
		ctx_data->device_info->caps.num_out_ports);
	CAM_MEM_FREE(ctx_data->req_list[idx]);
	ctx_data->req_list[idx] = NULL;
	clear_bit(idx, ctx_data->bitmap);
}

static int __cam_pp_hw_mgr_resubmit_requests(
	void *priv, __maybe_unused void *data)
{
	int rc = 0;
	struct cam_pp_hw_mgr_ctx_request *pp_req;
	struct cam_pp_hw_ctx_data *ctx_data =
		(struct cam_pp_hw_ctx_data *)priv;
	struct cam_pp_hw_mgr *hw_mgr;

	if (!ctx_data) {
		CAM_ERR(CAM_PP, "Invalid ctx data");
		return -EINVAL;
	}

	hw_mgr = ctx_data->hw_mgr_priv;
	mutex_lock(&hw_mgr->hw_mgr_mutex);
	mutex_lock(&hw_mgr->ctx_mutex[ctx_data->ctx_id]);
	if (ctx_data->ctx_state != CAM_PP_CTX_STATE_ACQUIRED) {
		mutex_unlock(&hw_mgr->ctx_mutex[ctx_data->ctx_id]);
		mutex_unlock(&hw_mgr->hw_mgr_mutex);
		CAM_ERR(CAM_PP, "%s not in use", ctx_data->ctx_id_string);
		return -EINVAL;
	}

	list_for_each_entry(pp_req, &ctx_data->active_req_list, list) {
		rc = cam_cdm_submit_bls(ctx_data->cdm_handle, pp_req->cdm_cmd);
		if (rc) {
			CAM_ERR(CAM_PP, "Failed to requeue req: %llu on stream: %s",
				pp_req->request_id, ctx_data->ctx_id_string);
			break;
		}

		pp_req->state = CAM_PP_REQ_REAPPLIED_STATE;
		CAM_DBG(CAM_PP, "%s reapplied req: %llu",
			ctx_data->ctx_id_string, pp_req->request_id);
	}

	atomic_set(&ctx_data->requeue_in_progress, 0);
	complete(&ctx_data->requeue_complete);
	mutex_unlock(&hw_mgr->ctx_mutex[ctx_data->ctx_id]);
	mutex_unlock(&hw_mgr->hw_mgr_mutex);
	return rc;
}

static int __cam_pp_hw_mgr_schedule_requests_locked(
	struct cam_pp_hw_mgr *hw_mgr, struct cam_pp_hw_ctx_data *ctx)
{
	int rc;
	struct cam_worker_wrapper_taskdata_args task;
	struct cam_pp_request_work_data *task_data;

	if (list_empty(&ctx->active_req_list))
		return 0;

	mutex_lock(&hw_mgr->hw_mgr_mutex);
	rc = cam_worker_wrapper_get(hw_mgr->request_worker, &task);
	if (rc) {
		CAM_ERR(CAM_PP, "Failed to get task for request worker on %s",
			hw_mgr->device_cfg->name);
		goto err;
	}

	reinit_completion(&ctx->requeue_complete);
	task_data = (struct cam_pp_request_work_data *)
		cam_worker_wrapper_get_task_payload(hw_mgr->request_worker, &task);
	task_data->data = NULL;
	task_data->req_id = 0;
	task_data->type = CAM_PP_REQUEST_WORK_TYPE;
	task.task_priority = WORKER_TASK_PRIORITY_1;
	rc = cam_worker_wrapper_enqueue(hw_mgr->request_worker, &task,
		ctx, task_data, __cam_pp_hw_mgr_resubmit_requests,
		"__cam_pp_hw_mgr_resubmit_requests");
	if (rc) {
		CAM_ERR(CAM_PP, "Failed at enqueuing request task on %s",
			hw_mgr->device_cfg->name);
		goto err;
	}

	atomic_set(&ctx->requeue_in_progress, 1);

err:
	mutex_unlock(&hw_mgr->hw_mgr_mutex);
	return rc;
}

static inline void __cam_pp_hw_mgr_handle_cdm_req_errors_util(
	int evt_param, struct cam_pp_hw_mgr_ctx_request *pp_req,
	struct cam_pp_hw_ctx_data *ctx)
{
	struct cam_pp_hw_frame_done_evt_data frame_done = {0};
	struct cam_hw_done_event_data buf_data = {0};
	struct cam_hw_intf *pp_dev_intf;

	pp_dev_intf = ctx->device_info->dev_intf[0]->hw_intf;

	/* Reset cpp */
	if (pp_dev_intf->hw_ops.reset)
		pp_dev_intf->hw_ops.reset(
			ctx->device_info->dev_intf[0]->hw_intf->hw_priv, NULL, 0x0);

	buf_data.evt_param = evt_param;
	if (pp_req) {
		buf_data.request_id = pp_req->request_id;
	} else {
		/* Handle request ID if there are no active requests */
		buf_data.request_id = ctx->last_applied_req;
	}

	frame_done.frame_status = CAM_CTX_EVT_ID_ERROR;
	frame_done.buf_done_data = &buf_data;

	if (ctx->ctxt_event_cb)
		ctx->ctxt_event_cb(ctx->context_priv, CAM_PP_EVT_ID_FRAME_DONE, &frame_done);
	else
		CAM_ERR(CAM_PP, "%s failed to notify for error", ctx->ctx_id_string);

	CAM_ERR(CAM_PP, "%s signaling error [status: %u] for req: %llu",
		ctx->ctx_id_string, evt_param, buf_data.request_id);

	__cam_pp_hw_mgr_cleanup_req(pp_req, ctx);
}

static void __cam_pp_hw_mgr_cdm_callback(uint32_t handle,
	void *userdata, enum cam_cdm_cb_status status, void *cookie)
{
	struct cam_pp_hw_ctx_data *ctx;
	struct cam_pp_hw_mgr *hw_mgr;
	struct cam_pp_hw_mgr_ctx_request *pp_req = NULL;
	struct cam_pp_hw_frame_done_evt_data frame_done = {0};
	struct cam_hw_done_event_data buf_data = {0};
	uint32_t list_req_idx;

	if (!userdata) {
		CAM_ERR(CAM_PP,
			"Invalid callback params userdata: %pK", userdata);
		return;
	}

	ctx = userdata;
	hw_mgr = ctx->hw_mgr_priv;
	mutex_lock(&hw_mgr->ctx_mutex[ctx->ctx_id]);
	if (ctx->ctx_state != CAM_PP_CTX_STATE_ACQUIRED) {
		CAM_ERR(CAM_PP, "%s not in acquired state, current state: %d",
			ctx->ctx_id_string, ctx->ctx_state);
		goto unlock;
	}

	if (cookie) {
		list_req_idx = *(uint32_t *)cookie;
		if ((list_req_idx >= hw_mgr->device_cfg->max_requests_per_stream)
			|| (!test_bit(list_req_idx, ctx->bitmap))) {
			CAM_ERR(CAM_PP, "%s req with idx: %u not active ",
				ctx->ctx_id_string, list_req_idx);
			goto unlock;
		}
		pp_req = ctx->req_list[list_req_idx];
	} else {
		if (!list_empty(&ctx->active_req_list))
			pp_req = list_first_entry(&ctx->active_req_list,
				struct cam_pp_hw_mgr_ctx_request, list);
	}

	switch (status) {
	case CAM_CDM_CB_STATUS_BL_SUCCESS: {
		struct cam_pp_dev_clk_bw_info *dev_clk_info =
			&ctx->device_info->dev_clk_bw_info[0];

		/* Reset device timer */
		__cam_pp_hw_mgr_timer_reset(dev_clk_info->watch_dog,
			&dev_clk_info->watch_dog_reset_counter);

		/* Reset ctx req timer */
		__cam_pp_hw_mgr_timer_reset(ctx->watch_dog,
			&ctx->watch_dog_reset_counter);

		buf_data.evt_param = CAM_SYNC_COMMON_EVENT_SUCCESS;
		buf_data.request_id = pp_req->request_id;
		frame_done.frame_status = CAM_CTX_EVT_ID_SUCCESS;
		frame_done.buf_done_data = &buf_data;
		CAM_GET_BOOT_TIMESTAMP(buf_data.timestamp);
		pp_req->state = CAM_PP_REQ_SERVICED_STATE;
		ctx->ctxt_event_cb(ctx->context_priv, CAM_PP_EVT_ID_FRAME_DONE, &frame_done);
		CAM_DBG(CAM_PP, "%s signaling done for req: %llu",
			ctx->ctx_id_string, pp_req->request_id);
		__cam_pp_hw_mgr_cleanup_req(pp_req, ctx);
	}
		break;
	case CAM_CDM_CB_STATUS_HW_RESUBMIT: {
		int rc;

		CAM_DBG(CAM_PP, "%s initiating reapply", ctx->ctx_id_string);
		rc = __cam_pp_hw_mgr_schedule_requests_locked(hw_mgr, ctx);

		/* Flag error if resubmission fails */
		if (unlikely(rc)) {
			struct cam_pp_hw_error_evt_data err_evt = {0};

			/* List empty check performed when attempting to reschedule */
			err_evt.err_type = CAM_PP_ERR_TYPE_HW_CFG_ERROR;
			err_evt.req_id = pp_req->request_id;
			ctx->ctxt_event_cb(ctx->context_priv, CAM_PP_EVT_ID_ERROR, &err_evt);
			CAM_ERR(CAM_PP,
				"%s resubmission failed starting req: %llu flagging error",
				ctx->ctx_id_string, pp_req->request_id);
		}

	}
		break;
	case CAM_CDM_CB_STATUS_HW_FLUSH:
		CAM_DBG(CAM_PP, "%s initiated flush is done", ctx->ctx_id_string);
		break;
	case CAM_CDM_CB_STATUS_HW_ERROR: {
		struct cam_pp_hw_error_evt_data err_evt = {0};

		err_evt.err_type = CAM_PP_ERR_TYPE_HW_CFG_ERROR;
		err_evt.req_id = ctx->last_applied_req;
		ctx->ctxt_event_cb(ctx->context_priv, CAM_PP_EVT_ID_ERROR, &err_evt);
		CAM_ERR(CAM_PP,
			"%s encountered cdm error, flagging error with last applied req: %llu",
			ctx->ctx_id_string, ctx->last_applied_req);
	}
		break;
	case CAM_CDM_CB_STATUS_HW_RESET_DONE:
		break;
	case CAM_CDM_CB_STATUS_INVALID_BL_CMD:
		__cam_pp_hw_mgr_handle_cdm_req_errors_util(CAM_SYNC_PP_EVENT_INVLD_CMD,
			pp_req, ctx);
		break;
	case CAM_CDM_CB_STATUS_PAGEFAULT:
		__cam_pp_hw_mgr_handle_cdm_req_errors_util(CAM_SYNC_PP_EVENT_PAGE_FAULT,
			pp_req, ctx);
		break;
	case CAM_CDM_CB_STATUS_UNKNOWN_ERROR:
		__cam_pp_hw_mgr_handle_cdm_req_errors_util(CAM_SYNC_PP_EVENT_HW_ERROR,
			pp_req, ctx);
		break;
	default:
		CAM_ERR(CAM_PP,
			"Unsupported cdm status: %u on stream: %s",
			status, ctx->ctx_id_string);
		break;
	}
unlock:
	mutex_unlock(&hw_mgr->ctx_mutex[ctx->ctx_id]);
}

static inline void __cam_pp_hw_mgr_find_active_ctx_hold_lock(
	struct cam_pp_hw_mgr *hw_mgr, struct cam_pp_hw_ctx_data **ctx_data)
{
	/*
	 * Lock held in this routine, unlock in caller.
	 * Lock held to ensure no ctx updates post finding a
	 * active ctx
	 */
	for (int i = 0; i < hw_mgr->device_cfg->max_supported_streams; i++) {
		if (!hw_mgr->ctx_data[i])
			continue;

		if (hw_mgr->ctx_data[i]->ctx_state !=
			CAM_PP_CTX_STATE_ACQUIRED)
			continue;

		mutex_lock(&hw_mgr->ctx_mutex[i]);
		*ctx_data = hw_mgr->ctx_data[i];
		return;
	}

	*ctx_data = NULL;
}

static int32_t __cam_pp_hw_mgr_irq_bh(void *priv, void *data)
{
	struct cam_pp_irq_bh_work_data *bh_work =
		(struct cam_pp_irq_bh_work_data *)data;
	struct cam_pp_hw_mgr *hw_mgr = priv;
	struct cam_pp_hw_ctx_data *ctx_data = NULL;
	struct cam_pp_hw_intf_data *dev_hw_intf = NULL;

	if (!bh_work || !hw_mgr)
		return -EINVAL;

	for (int i = 0; i < CAM_PP_HW_TYPE_MAX; i++) {
		if (hw_mgr->device_info[i].hw_dev_type != bh_work->th_payload.hw_type)
			continue;

		dev_hw_intf = hw_mgr->device_info[i].dev_intf[0];
		break;
	}

	if (likely(dev_hw_intf))
		dev_hw_intf->hw_intf->hw_ops.process_cmd(dev_hw_intf->hw_intf->hw_priv,
			CAM_PP_HW_PROCESS_IRQ_BH, (void *)&bh_work->th_payload,
			sizeof(struct cam_pp_irq_th_data));

	if (bh_work->th_payload.is_err) {
		__cam_pp_hw_mgr_find_active_ctx_hold_lock(hw_mgr, &ctx_data);

		/* Halt & reset cdm */
		if (likely(ctx_data))
			cam_cdm_handle_error(ctx_data->cdm_handle);

		/* Reset pp */
		if (likely(dev_hw_intf))
			dev_hw_intf->hw_intf->hw_ops.reset(
				dev_hw_intf->hw_intf->hw_priv, NULL, 0x0);

		/* Notify context */
		if (likely(ctx_data)) {
			struct cam_pp_hw_error_evt_data err_evt_data = {0};

			err_evt_data.err_type = bh_work->th_payload.err_code;
			ctx_data->ctxt_event_cb(ctx_data->context_priv,
				CAM_PP_EVT_ID_ERROR, &err_evt_data);
			mutex_unlock(&hw_mgr->ctx_mutex[ctx_data->ctx_id]);
		}
	}
	return 0;
}

static inline void __cam_pp_hw_mgr_populate_irq_statuses(
	struct cam_pp_irq_th_data *dest, struct cam_pp_irq_th_data *src)
{
	dest->cpp_status = src->cpp_status;
	dest->top_status = src->top_status;
	dest->rd_th_payload = src->rd_th_payload;
	dest->wr_th_payload = src->wr_th_payload;
	dest->is_err = src->is_err;
	dest->hw_type = src->hw_type;
}

static int __cam_pp_hw_mgr_irq_cb(void *priv, void *data)
{
	int rc = 0;
	unsigned long flags;
	struct cam_pp_hw_mgr *hw_mgr = (struct cam_pp_hw_mgr *)priv;
	struct cam_pp_irq_th_data *th_data = (struct cam_pp_irq_th_data *)data;
	struct cam_worker_wrapper_taskdata_args task;
	struct cam_pp_irq_bh_work_data *task_data;

	if (!hw_mgr || !th_data)
		return -EINVAL;

	spin_lock_irqsave(&hw_mgr->hw_mgr_lock, flags);
	rc = cam_worker_wrapper_get(hw_mgr->irq_bh_worker, &task);
	if (rc) {
		CAM_ERR(CAM_PP, "No empty task for bh handling on %s",
			hw_mgr->device_cfg->name);
		spin_unlock_irqrestore(&hw_mgr->hw_mgr_lock, flags);
		return rc;
	}

	task_data = (struct cam_pp_irq_bh_work_data *)cam_worker_wrapper_get_task_payload(
		hw_mgr->irq_bh_worker, &task);
	if (!task_data) {
		CAM_ERR(CAM_PP, "No task data for bh handling on %s",
			hw_mgr->device_cfg->name);
		spin_unlock_irqrestore(&hw_mgr->hw_mgr_lock, flags);
		rc = -EAGAIN;
		return rc;
	}

	__cam_pp_hw_mgr_populate_irq_statuses(&task_data->th_payload, th_data);
	task_data->type = CAM_PP_IRQ_BH_WORK_TYPE;
	task.task_priority = WORKER_TASK_PRIORITY_0;
	rc = cam_worker_wrapper_enqueue(hw_mgr->irq_bh_worker, &task,
		hw_mgr, task_data, __cam_pp_hw_mgr_irq_bh,
		"__cam_pp_hw_mgr_irq_bh");
	if (rc)
		CAM_ERR(CAM_PP, "Failed to enqueue task for bh handling on %s",
			hw_mgr->device_cfg->name);

	spin_unlock_irqrestore(&hw_mgr->hw_mgr_lock, flags);
	return rc;
}

static int __cam_pp_hw_mgr_allocate_ctx(
	struct cam_pp_hw_mgr *hw_mgr)
{
	struct cam_pp_hw_ctx_data *ctx_data;
	int i;

	ctx_data = CAM_MEM_ZALLOC(sizeof(struct cam_pp_hw_ctx_data), GFP_KERNEL);
	if (!ctx_data) {
		CAM_ERR(CAM_PP,
			"Failed to allocate ctx data");
		return -ENOMEM;
	}

	for (i = 0; i < hw_mgr->device_cfg->max_supported_streams; i++) {
		if (!hw_mgr->ctx_data[i]) {
			hw_mgr->ctx_data[i] = ctx_data;
			ctx_data->ctx_id = i;
			break;
		}
	}

	if (i == hw_mgr->device_cfg->max_supported_streams) {
		CAM_ERR(CAM_PP,
			"Max contexts in use, failed to allocate a new one on hw_mgr: %s",
			hw_mgr->device_cfg->name);
		CAM_MEM_FREE(ctx_data);
		return -ENOMEM;
	}

	return i;
}

static int __cam_pp_validate_acquire_device_type(
	struct cam_pp_hw_mgr *hw_mgr, uint32_t device_type)
{
	int rc = -EINVAL;

	switch (device_type) {
	case CAM_PP_CUSTOM_DEV_TYPE:
		if (hw_mgr->device_info[CAM_PP_HW_TYPE_DEFAULT].num_devices)
			return CAM_PP_HW_TYPE_DEFAULT;
		break;
	default:
		break;
	}

	return rc;
}

static int __cam_pp_get_ctx_acquire_info(
	struct cam_pp_hw_mgr *hw_mgr,
	struct cam_hw_acquire_args *args,
	struct cam_pp_acquire_dev_info *acquire_dev_info)
{
	enum cam_pp_hw_type hw_type;
	size_t total_expected_size;
	struct cam_pp_hw_device_info *device_info;

	if (args->num_acq > 1) {
		CAM_ERR(CAM_PP, "Invalid number of resources: %d",
			args->num_acq);
		return -EINVAL;
	}

	if (copy_from_user(acquire_dev_info,
		(void __user *)args->acquire_info,
		sizeof(struct cam_pp_acquire_dev_info))) {
		CAM_ERR(CAM_PP, "Failed in copying acquire args");
		return -EFAULT;
	}

	if (acquire_dev_info->stream_mode >= CAM_SECURE_MODE_SECURE) {
		CAM_ERR(CAM_PP, "Unsupported mode:%d", acquire_dev_info->stream_mode);
		return -EINVAL;
	}

	hw_type = __cam_pp_validate_acquire_device_type(hw_mgr, acquire_dev_info->device_type);
	if (hw_type < 0) {
		CAM_ERR(CAM_PP, "Invalid device type: %u requested", acquire_dev_info->device_type);
		return -EINVAL;
	}

	device_info =  &hw_mgr->device_info[hw_type];

	if ((acquire_dev_info->num_in_res >
			hweight64(device_info->caps.valid_in_res_mask)) ||
		(acquire_dev_info->num_out_res >
			hweight64(device_info->caps.valid_out_res_mask))) {
		CAM_ERR(CAM_PP, "num_in: %u num_out: %u exceeding max supported: %u",
			acquire_dev_info->num_in_res, acquire_dev_info->num_out_res,
			CAM_PP_ACQ_RES_MAX);
		return -EINVAL;
	}

	if (acquire_dev_info->stream_type > CAM_PP_STREAM_TYPE_NRT) {
		CAM_ERR(CAM_PP, "Unsupported stream type: %u",
			acquire_dev_info->stream_type);
		return -EFAULT;
	}

	total_expected_size = (acquire_dev_info->num_in_res * sizeof(struct cam_pp_in_res_info)) +
		(acquire_dev_info->num_out_res * sizeof(struct cam_pp_out_res_info)) +
		sizeof(struct cam_pp_acquire_dev_info);
	if (acquire_dev_info->size < total_expected_size) {
		CAM_ERR(CAM_PP,
			"Invalid struct size: 0x%x expected total: 0x%x num_in: %u num_out: %u",
			acquire_dev_info->size, total_expected_size, acquire_dev_info->num_in_res,
			acquire_dev_info->num_out_res);
		return -EINVAL;
	}

	if (acquire_dev_info->num_in_res) {
		if ((acquire_dev_info->in_res_offset + (acquire_dev_info->num_in_res *
			sizeof(struct cam_pp_in_res_info))) > total_expected_size) {
			CAM_ERR(CAM_PP,
				"Invalid in_res offset: 0x%x expected total size: 0x%x num_in: %u ",
				acquire_dev_info->in_res_offset, total_expected_size,
				acquire_dev_info->num_in_res);
			return -EINVAL;
		}
	}

	if (acquire_dev_info->num_out_res) {
		if ((acquire_dev_info->out_res_offset + (acquire_dev_info->num_out_res *
			sizeof(struct cam_pp_out_res_info))) > total_expected_size) {
			CAM_ERR(CAM_PP,
				"Invalid out_res offset: 0x%x expected total size: 0x%x num_out: %u ",
				acquire_dev_info->out_res_offset, total_expected_size,
				acquire_dev_info->num_out_res);
			return -EINVAL;
		}
	}

	CAM_DBG(CAM_PP,
		"Stream Info -- Type: %u name: %s device_type: %u nrt_stripes_for_arb: %u stream_mode: %u batch_size: %u num_in: %u num_out: %u",
		acquire_dev_info->stream_type, acquire_dev_info->stream_name,
		acquire_dev_info->device_type, acquire_dev_info->nrt_stripes_for_arb,
		acquire_dev_info->stream_mode, acquire_dev_info->batch_size,
		acquire_dev_info->num_in_res, acquire_dev_info->num_out_res);

	return 0;
}

static int __cam_pp_get_process_hw_stream_type(
	uint32_t device_type, uint32_t stream_type,
	int32_t *cdm_priority, uint64_t *frame_timeout)
{
	int hw_dev_type_internal = -1;

	if (device_type == CAM_PP_CUSTOM_DEV_TYPE) {
		hw_dev_type_internal = CAM_PP_HW_TYPE_DEFAULT;
		switch (stream_type) {
		case CAM_PP_STREAM_TYPE_RT:
			*cdm_priority = CAM_CDM_BL_FIFO_2;
			*frame_timeout = CAM_PP_REQ_RT_TIMEOUT;
			break;
		case CAM_PP_STREAM_TYPE_SRT:
			*cdm_priority = CAM_CDM_BL_FIFO_1;
			*frame_timeout = CAM_PP_REQ_SRT_TIMEOUT;
			break;
		case CAM_PP_STREAM_TYPE_NRT:
			*cdm_priority = CAM_CDM_BL_FIFO_0;
			*frame_timeout = CAM_PP_REQ_NRT_TIMEOUT;
			break;
		default:
			/* Stream Types already valided */
			break;
		}
	}

	return hw_dev_type_internal;
}

static int __cam_pp_hw_mgr_initialize_hw(
	struct cam_pp_hw_device_info *device_info)
{
	int rc;
	struct cam_hw_intf *pp_dev_intf;

	pp_dev_intf = device_info->dev_intf[0]->hw_intf;
	rc = pp_dev_intf->hw_ops.init(pp_dev_intf->hw_priv, NULL, 0x0);

	return rc;
}

static int __cam_pp_hw_mgr_set_irq_cb(
	bool set, struct cam_pp_hw_mgr *hw_mgr,
	struct cam_pp_hw_device_info *device_info)
{
	int rc;
	struct cam_pp_set_irq_cb_args irq_cb_args = {0};
	struct cam_hw_intf *pp_dev_intf;

	if (set) {
		irq_cb_args.priv = hw_mgr;
		irq_cb_args.hw_mgr_th = __cam_pp_hw_mgr_irq_cb;
	}

	pp_dev_intf = device_info->dev_intf[0]->hw_intf;
	rc = pp_dev_intf->hw_ops.process_cmd(pp_dev_intf->hw_priv,
		CAM_PP_HW_SET_IRQ_CB, &irq_cb_args, sizeof(irq_cb_args));

	return rc;
}

static int __cam_pp_hw_mgr_deinitialize_hw(
	struct cam_pp_hw_device_info *device_info)
{
	int rc;
	struct cam_hw_intf *pp_dev_intf;

	pp_dev_intf = device_info->dev_intf[0]->hw_intf;
	rc = pp_dev_intf->hw_ops.deinit(pp_dev_intf->hw_priv, NULL, 0x0);

	return rc;
}

static int __cam_pp_hw_mgr_acquire_ports(
	struct cam_pp_hw_ctx_data *ctx_data, bool is_read)
{
	int rc = 0, i;
	struct cam_pp_common_bus_acquire_release bus_acq = {0};
	struct cam_pp_common_bus_port_acquire_release port_acq = {0};
	struct cam_hw_intf *pp_dev_intf = ctx_data->device_info->dev_intf[0]->hw_intf;
	int num_res = is_read ? ctx_data->num_in_res : ctx_data->num_out_res;
	int max_ports = is_read ? ctx_data->device_info->caps.num_in_ports :
		ctx_data->device_info->caps.num_out_ports;
	uint32_t **bus_hdl = is_read ? &ctx_data->bus_rd_hdl : &ctx_data->bus_wr_hdl;

	if (num_res == 0)
		return 0;

	bus_acq.ctx_id = ctx_data->ctx_id;
	if (is_read) {
		bus_acq.read_instance = true;
		port_acq.read_port = true;
	}

	rc = pp_dev_intf->hw_ops.process_cmd(pp_dev_intf->hw_priv,
		CAM_PP_HW_COMMON_BUS_ACQ_CMD, &bus_acq, sizeof(bus_acq));
	if (rc) {
		CAM_ERR(CAM_PP, "%s: failed to acquire common bus %s instance",
			ctx_data->ctx_id_string, is_read ? "read" : "write");
		return rc;
	}

	*bus_hdl = bus_acq.bus_ctx_hdl;
	for (i = 0; i < max_ports; i++) {
		/* Skip empty slots (gaps in non-contiguous client set) */
		if (is_read && !ctx_data->in_res[i].res_type)
			continue;
		if (!is_read && !ctx_data->out_res[i].res_type)
			continue;

		port_acq.bus_ctx_hdl = bus_acq.bus_ctx_hdl;
		if (is_read) {
			port_acq.res_type = ctx_data->in_res[i].res_type;
			port_acq.format   = ctx_data->in_res[i].format;
		} else {
			port_acq.res_type = ctx_data->out_res[i].res_type;
			port_acq.format   = ctx_data->out_res[i].format;
		}

		rc = pp_dev_intf->hw_ops.process_cmd(pp_dev_intf->hw_priv,
			CAM_PP_HW_ACQUIRE_CMD, &port_acq, sizeof(port_acq));
		if (rc) {
			CAM_ERR(CAM_PP, "%s: failed to acquire %s port: 0x%x",
				ctx_data->ctx_id_string, is_read ? "read" : "write",
				port_acq.res_type);
			goto release_ports;
		}
	}

	CAM_DBG(CAM_PP, "%s: common bus %s instance and ports acquired",
		ctx_data->ctx_id_string, is_read ? "read" : "write");

	return 0;

release_ports:
	for (i--; i >= 0; i--) {
		/* Skip empty slots on error unwind */
		if (is_read && !ctx_data->in_res[i].res_type)
			continue;
		if (!is_read && !ctx_data->out_res[i].res_type)
			continue;
		port_acq.bus_ctx_hdl = *bus_hdl;
		port_acq.res_type = is_read ? ctx_data->in_res[i].res_type :
			ctx_data->out_res[i].res_type;

		pp_dev_intf->hw_ops.process_cmd(pp_dev_intf->hw_priv,
			CAM_PP_HW_RELEASE_CMD, &port_acq, sizeof(port_acq));
	}

	pp_dev_intf->hw_ops.process_cmd(pp_dev_intf->hw_priv,
		CAM_PP_HW_COMMON_BUS_REL_CMD, &bus_acq, sizeof(bus_acq));

	return rc;
}

static int __cam_pp_hw_mgr_release_ports(
	struct cam_pp_hw_ctx_data *ctx_data, bool is_read)
{
	int rc = 0;
	struct cam_pp_common_bus_acquire_release bus_rel = {0};
	struct cam_pp_common_bus_port_acquire_release port_rel = {0};
	struct cam_hw_intf *pp_dev_intf = ctx_data->device_info->dev_intf[0]->hw_intf;
	int max_ports = is_read ? ctx_data->device_info->caps.num_in_ports :
		ctx_data->device_info->caps.num_out_ports;
	uint32_t *bus_hdl = is_read ? ctx_data->bus_rd_hdl : ctx_data->bus_wr_hdl;

	if (!bus_hdl)
		return 0;

	bus_rel.ctx_id = ctx_data->ctx_id;
	bus_rel.bus_ctx_hdl = bus_hdl;

	if (is_read) {
		bus_rel.read_instance = true;
		port_rel.read_port = true;
	}

	for (int i = 0; i < max_ports; i++) {
		/* Skip empty slots (gaps in non-contiguous client set) */
		if (is_read && !ctx_data->in_res[i].res_type)
			continue;
		if (!is_read && !ctx_data->out_res[i].res_type)
			continue;

		port_rel.bus_ctx_hdl = bus_hdl;
		port_rel.res_type = is_read ? ctx_data->in_res[i].res_type :
			ctx_data->out_res[i].res_type;

		rc = pp_dev_intf->hw_ops.process_cmd(pp_dev_intf->hw_priv,
			CAM_PP_HW_RELEASE_CMD, &port_rel, sizeof(port_rel));
		if (rc) {
			CAM_ERR(CAM_PP, "%s: failed to release %s port: 0x%x",
				ctx_data->ctx_id_string, is_read ? "read" : "write",
				port_rel.res_type);
		}
	}

	rc = pp_dev_intf->hw_ops.process_cmd(pp_dev_intf->hw_priv,
		CAM_PP_HW_COMMON_BUS_REL_CMD, &bus_rel, sizeof(bus_rel));
	if (rc) {
		CAM_ERR(CAM_PP, "%s: failed to release common bus %s instance",
			ctx_data->ctx_id_string, is_read ? "read" : "write");
		return rc;
	}

	CAM_DBG(CAM_PP, "%s: common bus %s instance and ports released",
		ctx_data->ctx_id_string, is_read ? "read" : "write");

	return 0;
}

static int __cam_pp_hw_mgr_acquire_hw(
	struct cam_pp_hw_ctx_data *ctx_data)
{
	int rc;

	rc = __cam_pp_hw_mgr_acquire_ports(ctx_data, true);
	if (rc)
		return rc;

	rc = __cam_pp_hw_mgr_acquire_ports(ctx_data, false);
	if (rc) {
		__cam_pp_hw_mgr_release_ports(ctx_data, true);
		return rc;
	}

	return 0;
}

static int __cam_pp_hw_mgr_release_hw(
	struct cam_pp_hw_ctx_data *ctx_data)
{
	int rc = 0;

	rc |= __cam_pp_hw_mgr_release_ports(ctx_data, true);
	rc |= __cam_pp_hw_mgr_release_ports(ctx_data, false);

	return rc;
}

static void __cam_pp_hw_mgr_clk_info_init(
	struct cam_pp_hw_ctx_data *ctx_data)
{
	struct cam_hw_info *dev;
	struct cam_hw_soc_info *soc_info;
	struct cam_pp_dev_clk_bw_info *clk_info;

	dev = (struct cam_hw_info *)ctx_data->device_info->dev_intf[0]->hw_intf->hw_priv;
	soc_info = &dev->soc_info;
	clk_info = &ctx_data->device_info->dev_clk_bw_info[0];
	clk_info->accum_base_clk = soc_info->clk_rate[CAM_SVS_VOTE][soc_info->src_clk_idx];
	clk_info->running_clk = soc_info->clk_rate[CAM_SVS_VOTE][soc_info->src_clk_idx];
	clk_info->prev_running_clk = 0;
	memset(clk_info->axi_path, 0,
		CAM_PP_MAX_PER_PATH_VOTES * sizeof(struct cam_cpas_axi_per_path_bw_vote));
	clk_info->watch_dog_reset_counter = 0;
}

static int __cam_pp_hw_mgr_ctx_remove_bw(
	struct cam_pp_hw_mgr *hw_mgr,
	struct cam_pp_hw_ctx_data *ctx_data)
{
	int rc = 0;
	struct cam_pp_hw_device_info *dev_info = NULL;
	struct cam_hw_intf *dev_intf = NULL;
	struct cam_hw_info *dev;
	uint64_t total_ab_bw = 0;
	struct cam_pp_dev_clk_bw_info *dev_clk_bw_info;
	struct cam_pp_cpas_vote bw_update = {0};
	enum cam_pp_hw_type hw_dev_type;
	struct cam_hw_soc_info *soc_info;

	if (!ctx_data->ctx_clk_bw_info.bw_included) {
		CAM_DBG(CAM_PERF|CAM_PP,
			"%s: BW vote has already been removed",
			ctx_data->ctx_id_string);
		return 0;
	}

	dev_info = ctx_data->device_info;
	dev_clk_bw_info = dev_info->dev_clk_bw_info;
	hw_dev_type = dev_info->hw_dev_type;

	CAM_DBG(CAM_PERF, "%s curr_fc: %u base_clk: %u",
		ctx_data->ctx_id_string, ctx_data->ctx_clk_bw_info.ctx_curr_fc,
		ctx_data->ctx_clk_bw_info.ctx_base_clk);

	for (int i = 0; i < ctx_data->ctx_clk_bw_info.num_paths; i++) {
		/* Remove the old vote */
		dev_clk_bw_info->axi_path[i].camnoc_bw -=
			ctx_data->ctx_clk_bw_info.axi_path[i].camnoc_bw;
		dev_clk_bw_info->axi_path[i].mnoc_ab_bw -=
			ctx_data->ctx_clk_bw_info.axi_path[i].mnoc_ab_bw;
		dev_clk_bw_info->axi_path[i].mnoc_ib_bw -=
			ctx_data->ctx_clk_bw_info.axi_path[i].mnoc_ib_bw;
		total_ab_bw += dev_clk_bw_info->axi_path[i].mnoc_ab_bw;

		CAM_DBG(CAM_PERF|CAM_PP,
			"%s: Removing ctx bw from path_type: %s, transac_type: %s, camnoc_bw = %lld mnoc_ab_bw = %lld, mnoc_ib_bw = %lld",
			ctx_data->ctx_id_string,
			cam_cpas_axi_util_path_type_to_string(
			ctx_data->ctx_clk_bw_info.axi_path[i].path_data_type),
			cam_cpas_axi_util_trans_type_to_string(
				ctx_data->ctx_clk_bw_info.axi_path[i].transac_type),
			ctx_data->ctx_clk_bw_info.axi_path[i].camnoc_bw,
			ctx_data->ctx_clk_bw_info.axi_path[i].mnoc_ab_bw,
			ctx_data->ctx_clk_bw_info.axi_path[i].mnoc_ib_bw);

		CAM_DBG(CAM_PERF|CAM_PP,
			"%s: Final HW bw for path_type: %s, transac_type: %s, camnoc_bw = %lld mnoc_ab_bw = %lld, mnoc_ib_bw = %lld",
			ctx_data->ctx_id_string,
			cam_cpas_axi_util_path_type_to_string(
				dev_clk_bw_info->axi_path[i].path_data_type),
			cam_cpas_axi_util_trans_type_to_string(
				dev_clk_bw_info->axi_path[i].transac_type),
			dev_clk_bw_info->axi_path[i].camnoc_bw,
			dev_clk_bw_info->axi_path[i].mnoc_ab_bw,
			dev_clk_bw_info->axi_path[i].mnoc_ib_bw);
	}

	/* Reset stream vote */
	memset(&ctx_data->ctx_clk_bw_info.axi_path[0], 0,
		CAM_PP_MAX_PER_PATH_VOTES *
		sizeof(struct cam_cpas_axi_per_path_bw_vote));
	ctx_data->ctx_clk_bw_info.ctx_base_clk = 0;
	ctx_data->ctx_clk_bw_info.ctx_curr_fc = 0;

	bw_update.axi_vote.num_paths = dev_clk_bw_info->num_paths;
	memcpy(&bw_update.axi_vote.axi_path[0], &dev_clk_bw_info->axi_path[0],
		bw_update.axi_vote.num_paths * sizeof(struct cam_cpas_axi_per_path_bw_vote));
	bw_update.axi_vote_valid = true;

	dev_intf = dev_info->dev_intf[0]->hw_intf;
	dev = dev_intf->hw_priv;
	soc_info = &dev->soc_info;

	/* Post removal if the vote is zero, lower AHB as well */
	if (total_ab_bw == 0) {
		bw_update.ahb_vote.type = CAM_VOTE_ABSOLUTE;
		bw_update.ahb_vote.vote.level = soc_info->lowest_clk_level;
		bw_update.ahb_vote_valid = true;
	}

	if (dev_intf) {
		rc = dev_intf->hw_ops.process_cmd(dev_intf->hw_priv,
			CAM_PP_HW_BW_VOTE, &bw_update, sizeof(bw_update));
		if (rc)
			CAM_ERR(CAM_PP, "%s: failed to update bw vote rc: %d",
				ctx_data->ctx_id_string, rc);
	}

	ctx_data->ctx_clk_bw_info.bw_included = false;
	CAM_DBG(CAM_PERF, "%s curr_fc: %u base_clk: %u after removing vote",
		ctx_data->ctx_id_string, ctx_data->ctx_clk_bw_info.ctx_curr_fc,
		ctx_data->ctx_clk_bw_info.ctx_base_clk);
	return rc;
}

static void __cam_pp_hw_mgr_reset_dev_clk_info(
	struct cam_pp_hw_device_info *dev_info)
{
	dev_info->dev_clk_bw_info->accum_base_clk = 0;
	dev_info->dev_clk_bw_info->running_clk = 0;
	dev_info->dev_clk_bw_info->prev_running_clk = 0;
	cam_common_dcvs_reset_device_info(dev_info->dcvs_dev_hdl);
}

static inline int __cam_pp_hw_mgr_compute_busy_req_cnt(
	struct cam_pp_hw_ctx_data *ctx_data)
{
	int cnt = 0;
	struct cam_pp_hw_mgr_ctx_request *pp_req;

	if (list_empty(&ctx_data->active_req_list))
		return cnt;

	list_for_each_entry(pp_req, &ctx_data->active_req_list, list)
		cnt++;

	return cnt;
}

static int32_t __cam_pp_ctx_req_timer_handler(void *priv, void *data)
{
	struct cam_pp_idle_monitor_work_data *task_data =
		(struct cam_pp_idle_monitor_work_data *)data;
	struct cam_pp_hw_mgr *hw_mgr = priv;
	struct cam_pp_hw_ctx_info *ctx_info =
		(struct cam_pp_hw_ctx_info *)task_data->data;
	struct cam_pp_hw_ctx_data *ctx_data;
	struct cam_pp_hw_error_evt_data err_evt = {0};
	int rc = 0, ctx_id;

	if (!ctx_info) {
		CAM_ERR(CAM_PP, "ctx info is invalid");
		return -EINVAL;
	}

	ctx_id = ctx_info->ctx_id;
	ctx_data = ctx_info->ctx_data;
	if ((!ctx_data) || (ctx_id < 0) || (ctx_id >=
		hw_mgr->device_cfg->max_supported_streams)) {
		CAM_ERR(CAM_PP, "Invalid params ctx_data: %pK ctx_id: %d",
			ctx_data, ctx_id);
		return -EINVAL;
	}

	mutex_lock(&hw_mgr->ctx_mutex[ctx_id]);
	if (ctx_data != hw_mgr->ctx_data[ctx_id]) {
		CAM_WARN(CAM_PP,
			"ctx data is released before accessing it, ctx_id: %u",
			ctx_id);
		goto end;
	}

	if ((ctx_data->ctx_state != CAM_PP_CTX_STATE_ACQUIRED) ||
		(ctx_data->watch_dog_reset_counter == 0)) {
		CAM_DBG(CAM_PERF|CAM_PP, "%s: state %d, counter=%d",
			ctx_data->ctx_id_string, ctx_data->ctx_state,
			ctx_data->watch_dog_reset_counter);
		goto end;
	}

	if (__cam_pp_hw_mgr_compute_busy_req_cnt(ctx_data)) {
		uint64_t delta;
		ktime_t curr = ktime_get();

		/* Validate to see if this stream processing is still within bounds */
		delta = CAM_GET_KTIME_DELTA_NS(ctx_data->last_req_received_time, curr);
		if (delta < (ctx_data->frame_timeout * 1000000LL)) {
			__cam_pp_hw_mgr_timer_reset(ctx_data->watch_dog,
				&ctx_data->watch_dog_reset_counter);
			rc = -EBUSY;
			goto end;
		}

		/* Check if cdm is hung, if not attempt once more to reset */
		if (!cam_cdm_detect_hang_error(ctx_data->cdm_handle)) {
			__cam_pp_hw_mgr_timer_reset(ctx_data->watch_dog,
				&ctx_data->watch_dog_reset_counter);
			rc = -EBUSY;
			goto end;
		}

		/*
		 * Notify user-mode of the starvation -
		 * continue to do so until we have user mode
		 * intervention
		 */
		err_evt.err_type = CAM_PP_ERR_TYPE_HW_STARVATION;
		err_evt.req_id = ctx_data->last_applied_req;
		ctx_data->ctxt_event_cb(ctx_data->context_priv, CAM_PP_EVT_ID_ERROR, &err_evt);
		CAM_ERR(CAM_PP,
			"%s is starved from processing on HW, last_applied: %llu",
			ctx_data->ctx_id_string, ctx_data->last_applied_req);
	}

	__cam_pp_hw_mgr_ctx_remove_bw(hw_mgr, ctx_data);

end:
	mutex_unlock(&hw_mgr->ctx_mutex[ctx_id]);
	CAM_MEM_FREE(ctx_info);
	return rc;
}

static void __cam_pp_ctx_req_timer_cb(struct timer_list *timer_data)
{
	int rc;
	unsigned long flags;
	struct cam_worker_wrapper_taskdata_args task;
	struct cam_pp_idle_monitor_work_data *task_data;
	struct cam_req_mgr_timer *timer =
		container_of(timer_data, struct cam_req_mgr_timer, sys_timer);
	struct cam_pp_hw_ctx_data *ctx_data = timer->parent;
	struct cam_pp_hw_ctx_info *ctx_info;
	struct cam_pp_hw_mgr *hw_mgr = ctx_data->hw_mgr_priv;

	ctx_info = CAM_MEM_ZALLOC(sizeof(struct cam_pp_hw_ctx_info), GFP_ATOMIC);
	if (!ctx_info)
		return;

	ctx_info->ctx_data = ctx_data;
	ctx_info->ctx_id = ctx_data->ctx_id;

	spin_lock_irqsave(&hw_mgr->hw_mgr_lock, flags);
	rc = cam_worker_wrapper_get(hw_mgr->idle_monitor_worker, &task);
	if (rc) {
		CAM_ERR(CAM_PP, "%s: empty task", ctx_data->ctx_id_string);
		CAM_MEM_FREE(ctx_info);
		spin_unlock_irqrestore(&hw_mgr->hw_mgr_lock, flags);
		return;
	}

	task_data = (struct cam_pp_idle_monitor_work_data *)
		cam_worker_wrapper_get_task_payload(hw_mgr->idle_monitor_worker, &task);
	task_data->data = ctx_info;
	task_data->type = CAM_PP_TIMER_WORK_TYPE;
	task.task_priority = WORKER_TASK_PRIORITY_1;
	rc = cam_worker_wrapper_enqueue(hw_mgr->idle_monitor_worker, &task,
		hw_mgr, task_data, __cam_pp_ctx_req_timer_handler,
		"__cam_pp_ctx_req_timer_handler");
	if (rc) {
		CAM_ERR(CAM_PP, "Failed at enqueuing task to workq, ctx: %s",
			ctx_data->ctx_id_string);
		CAM_MEM_FREE(ctx_info);
	}
	spin_unlock_irqrestore(&hw_mgr->hw_mgr_lock, flags);
}

static int __cam_pp_hw_mgr_ctx_clk_info_init(
	struct cam_pp_hw_ctx_data *ctx_data)
{
	int i, src_clk_idx;
	struct cam_hw_soc_info *soc_info;
	struct cam_hw_intf *dev_intf = NULL;
	struct cam_hw_info *dev = NULL;

	dev_intf = ctx_data->device_info->dev_intf[0]->hw_intf;
	if (unlikely(!dev_intf))
		return -EINVAL;

	dev	= (struct cam_hw_info *)dev_intf->hw_priv;
	soc_info = &dev->soc_info;
	src_clk_idx = soc_info->src_clk_idx;

	for (i = 0; i < CAM_PP_MAX_PER_PATH_VOTES; i++) {
		ctx_data->ctx_clk_bw_info.axi_path[i].camnoc_bw = 0;
		ctx_data->ctx_clk_bw_info.axi_path[i].mnoc_ab_bw = 0;
	}

	ctx_data->ctx_clk_bw_info.bw_included = false;
	ctx_data->ctx_clk_bw_info.max_dev_clk_rate =
		soc_info->clk_rate[CAM_MAX_VOTE-1][src_clk_idx];
	ctx_data->ctx_clk_bw_info.ctx_base_clk = 0;
	ctx_data->ctx_clk_bw_info.ctx_curr_fc = 0;

	return 0;
}


static int32_t __cam_pp_hw_mgr_deinit_device_clk(
	void *priv, void *data)
{
	struct cam_pp_clk_update_cmd clk_upd_cmd = {0};
	struct cam_pp_hw_mgr *hw_mgr = (struct cam_pp_hw_mgr *)priv;
	struct cam_pp_idle_monitor_work_data *task_data =
		(struct cam_pp_idle_monitor_work_data *)data;
	struct cam_pp_hw_device_info *dev_info = task_data->data;
	struct cam_pp_dev_clk_bw_info *dev_clk_info = &dev_info->dev_clk_bw_info[0];
	struct cam_pp_hw_ctx_data *ctx_data = NULL;
	struct cam_hw_intf *dev_intf;
	int rc = 0, i, busy = 0;

	mutex_lock(&hw_mgr->hw_mgr_mutex);

	dev_clk_info->accum_base_clk = 0;
	dev_clk_info->running_clk = 0;
	dev_clk_info->prev_running_clk = 0;

	for (i = 0; i < hw_mgr->device_cfg->max_supported_streams; i++) {
		mutex_lock(&hw_mgr->ctx_mutex[i]);
		if (!hw_mgr->ctx_data[i]) {
			mutex_unlock(&hw_mgr->ctx_mutex[i]);
			continue;
		}

		ctx_data = hw_mgr->ctx_data[i];
		if (ctx_data->ctx_state == CAM_PP_CTX_STATE_ACQUIRED) {
			if (ctx_data->device_info->hw_dev_type == dev_info->hw_dev_type) {
				busy = __cam_pp_hw_mgr_compute_busy_req_cnt(ctx_data);
				if (busy) {
					mutex_unlock(&hw_mgr->ctx_mutex[i]);
					break;
				}
				__cam_pp_hw_mgr_ctx_clk_info_init(ctx_data);
			}
		}
		mutex_unlock(&hw_mgr->ctx_mutex[i]);
	}

	if (busy) {
		__cam_pp_hw_mgr_timer_reset(dev_clk_info->watch_dog,
			&dev_clk_info->watch_dog_reset_counter);
		rc = -EBUSY;
		goto done;
	}

	if (i ==  hw_mgr->device_cfg->max_supported_streams) {
		CAM_ERR(CAM_PP, "No acquired ctx data found for hw_mgr: %s",
			hw_mgr->device_cfg->name);
		rc = -EFAULT;
		goto done;
	}

	dev_intf = dev_info->dev_intf[0]->hw_intf;
	if (!dev_intf) {
		rc = -EINVAL;
		goto done;
	}

	clk_upd_cmd.clk_disable = true;
	dev_intf->hw_ops.process_cmd(dev_intf->hw_priv,
		CAM_PP_HW_CLK_CONTROL, &clk_upd_cmd, sizeof(clk_upd_cmd));
	cam_common_dcvs_reset_device_info(dev_info->dcvs_dev_hdl);

done:
	mutex_unlock(&hw_mgr->hw_mgr_mutex);
	return rc;
}

static void __cam_pp_hw_mgr_device_timer_cb(
	struct timer_list *timer_data)
{
	int rc;
	unsigned long flags;
	struct cam_worker_wrapper_taskdata_args task;
	struct cam_pp_idle_monitor_work_data *task_data;
	struct cam_req_mgr_timer *timer =
		container_of(timer_data, struct cam_req_mgr_timer, sys_timer);
	struct cam_pp_hw_device_info *dev_info = timer->parent;
	struct cam_pp_hw_mgr *hw_mgr = dev_info->dev_clk_bw_info[0].timeout_cb_data;

	spin_lock_irqsave(&hw_mgr->hw_mgr_lock, flags);
	rc = cam_worker_wrapper_get(hw_mgr->idle_monitor_worker, &task);
	if (rc) {
		CAM_ERR(CAM_PP, "Failed to get task for dev timer worker on %s",
			hw_mgr->device_cfg->name);
		spin_unlock_irqrestore(&hw_mgr->hw_mgr_lock, flags);
		return;
	}

	task_data = (struct cam_pp_idle_monitor_work_data *)
		cam_worker_wrapper_get_task_payload(hw_mgr->idle_monitor_worker, &task);
	task_data->data = timer->parent;
	task_data->type = CAM_PP_TIMER_WORK_TYPE;
	task.task_priority = WORKER_TASK_PRIORITY_1;
	rc = cam_worker_wrapper_enqueue(hw_mgr->idle_monitor_worker, &task,
		hw_mgr, task_data, __cam_pp_hw_mgr_deinit_device_clk,
		"__cam_pp_hw_mgr_deinit_device_clk");
	if (rc)
		CAM_ERR(CAM_PP, "Failed at enqueuing dev timer task on %s",
			hw_mgr->device_cfg->name);
	spin_unlock_irqrestore(&hw_mgr->hw_mgr_lock, flags);
}

static int __cam_pp_device_timer_start(
	void *hw_mgr_priv, struct cam_pp_hw_device_info *device_info)
{
	int rc = 0;
	struct cam_pp_dev_clk_bw_info *dev_clk_info = NULL;

	dev_clk_info = &device_info->dev_clk_bw_info[0];
	if (!dev_clk_info->watch_dog) {
		dev_clk_info->timeout_cb_data = hw_mgr_priv;
		rc = crm_timer_init(&dev_clk_info->watch_dog,
			CAM_PP_DEV_IDLE_TIMEOUT, device_info,
			&__cam_pp_hw_mgr_device_timer_cb);
		if (rc)
			CAM_ERR(CAM_PP, "Failed to start device timer");
		dev_clk_info->watch_dog_reset_counter = 0;
	}
	return rc;
}

static void __cam_pp_device_timer_stop(
	struct cam_pp_hw_device_info *device_info)
{
	struct cam_pp_dev_clk_bw_info *dev_clk_info =
		&device_info->dev_clk_bw_info[0];

	if (dev_clk_info->watch_dog) {
		dev_clk_info->watch_dog_reset_counter = 0;
		crm_timer_exit(&dev_clk_info->watch_dog);
		dev_clk_info->watch_dog = NULL;
	}
}

static int __cam_pp_ctx_req_timer_stop(
	struct cam_pp_hw_ctx_data *ctx_data)
{
	if (ctx_data->watch_dog) {
		CAM_DBG(CAM_PERF|CAM_PP, "%s: stop context request timer",
			ctx_data->ctx_id_string);
		ctx_data->watch_dog_reset_counter = 0;
		crm_timer_exit(&ctx_data->watch_dog);
		ctx_data->watch_dog = NULL;
	}
	return 0;
}

static int __cam_pp_ctx_req_timer_start(
	struct cam_pp_hw_ctx_data *ctx_data)
{
	int rc;

	rc = crm_timer_init(&ctx_data->watch_dog, ctx_data->frame_timeout,
		ctx_data, &__cam_pp_ctx_req_timer_cb);
	if (rc)
		CAM_ERR(CAM_PP, "%s: Failed to start timer", ctx_data->ctx_id_string);

	ctx_data->watch_dog_reset_counter = 0;

	CAM_DBG(CAM_PERF|CAM_PP, "%s: start timer", ctx_data->ctx_id_string);
	return rc;
}

static inline void __cam_pp_hw_mgr_put_ctx(
	struct cam_pp_hw_mgr *hw_mgr, uint32_t ctx_id)
{
	cam_packet_util_put_unique_tbl(hw_mgr->ctx_data[ctx_id]->src_tbl,
		hw_mgr->ctx_data[ctx_id]->dst_tbl);
	CAM_MEM_FREE(hw_mgr->ctx_data[ctx_id]->req_list);
	CAM_MEM_FREE(hw_mgr->ctx_data[ctx_id]->in_res);
	CAM_MEM_FREE(hw_mgr->ctx_data[ctx_id]->out_res);
	CAM_MEM_FREE(hw_mgr->ctx_data[ctx_id]);
	hw_mgr->ctx_data[ctx_id] = NULL;
}

static const char *__cam_pp_hw_dev_type_to_name(uint32_t dev_type)
{
	switch (dev_type) {
	case CAM_PP_STREAM_TYPE_RT:
		return "RT";
	case CAM_PP_STREAM_TYPE_SRT:
		return "SRT";
	case CAM_PP_STREAM_TYPE_NRT:
		return "NRT";
	default:
		return "Invalid";
	}
}

static int __cam_pp_hw_mgr_validate_pkt_inout_config(
	uint32_t in_base, uint64_t valid_in_res_mask, uint32_t out_base,
	uint64_t valid_out_res_mask, uint32_t max_supported_passes,
	struct cam_packet *packet, struct cam_pp_hw_mgr_ctx_request *pp_req)
{
	int i;
	uint32_t res_type, pass_idx;
	struct cam_buf_io_cfg *io_cfg_ptr =
		(struct cam_buf_io_cfg *)((uint32_t *)&packet->payload_flex +
		packet->io_configs_offset/4);

	for (i = 0 ; i < packet->num_io_configs; i++) {
		res_type = io_cfg_ptr[i].resource_type & CAM_PP_IO_CFG_PORT_ID_MASK;
		pass_idx = io_cfg_ptr[i].resource_type >> CAM_PP_IO_CFG_PASS_IDX_SHIFT;

		if (pass_idx >= max_supported_passes)
			goto err;

		if (io_cfg_ptr[i].direction == CAM_BUF_INPUT) {
			if (!__cam_pp_hw_mgr_is_valid_port(in_base, valid_in_res_mask, res_type))
				goto err;

			pp_req->rd_io_mask |= BIT(res_type - in_base);
		} else if (io_cfg_ptr[i].direction == CAM_BUF_OUTPUT) {
			if (!__cam_pp_hw_mgr_is_valid_port(out_base, valid_out_res_mask, res_type))
				goto err;

			pp_req->wr_io_mask |= BIT(res_type - out_base);
		} else {
			goto err;
		}
	}

	return 0;

err:
	CAM_ERR(CAM_PP,
		"Invalid IO cfg idx: %u direction: %u res_type: %u pass_idx: %u",
		i, io_cfg_ptr[i].direction, io_cfg_ptr[i].resource_type, pass_idx);
	return -EINVAL;
}

static int __cam_pp_hw_mgr_pkt_validation(
	struct cam_pp_hw_device_info *device_info,
	uint32_t max_supported_passes, struct cam_packet *packet,
	struct cam_pp_hw_mgr_ctx_request *pp_req)
{
	int32_t op_code = packet->header.op_code & 0xff;

	if (op_code != CAM_PP_PKT_OPCODE_CONFIG) {
		CAM_ERR(CAM_PP, "Unsupported Opcode in pkt: %d", op_code);
		return -EINVAL;
	}

	if (!packet->num_io_configs || !packet->num_cmd_buf) {
		CAM_ERR(CAM_PP,
			"Invalid num_io_configs: %d num_cmd_buffers: %d provided",
			packet->num_io_configs, packet->num_cmd_buf);
		return -EINVAL;
	}

	return __cam_pp_hw_mgr_validate_pkt_inout_config(device_info->caps.in_base,
		device_info->caps.valid_in_res_mask, device_info->caps.out_base,
		device_info->caps.valid_out_res_mask, max_supported_passes, packet, pp_req);
}

static bool __cam_pp_hw_mgr_detect_bw_change(
	struct cam_pp_hw_mgr_ctx_request *pp_req,
	struct cam_pp_hw_ctx_data *ctx_data)
{
	bool vote_changed = true, busy_vote_higher = false;
	bool busy = !list_empty(&ctx_data->active_req_list);
	struct cam_pp_hw_mgr *hw_mgr = ctx_data->hw_mgr_priv;
	struct cam_pp_dev_clk_bw_info *dev_clk_bw_info =
		hw_mgr->device_info->dev_clk_bw_info;
	struct cam_pp_hw_mgr_clk_bw_update *req_clk_bw_update =
		&pp_req->clk_bw_update;

	/* Here we are assuming the order of the paths populated is always the same */
	if (req_clk_bw_update->num_paths == ctx_data->ctx_clk_bw_info.num_paths) {
		vote_changed = false;
		for (int i = 0; i < req_clk_bw_update->num_paths; i++) {
			if ((req_clk_bw_update->axi_path[i].transac_type !=
				ctx_data->ctx_clk_bw_info.axi_path[i].transac_type) ||
				(req_clk_bw_update->axi_path[i].path_data_type !=
				ctx_data->ctx_clk_bw_info.axi_path[i].path_data_type) ||
				(req_clk_bw_update->axi_path[i].camnoc_bw !=
				ctx_data->ctx_clk_bw_info.axi_path[i].camnoc_bw) ||
				(req_clk_bw_update->axi_path[i].mnoc_ab_bw !=
				ctx_data->ctx_clk_bw_info.axi_path[i].mnoc_ab_bw)) {
				vote_changed = true;
				if (busy)
					busy_vote_higher =
					(ctx_data->ctx_clk_bw_info.axi_path[i].camnoc_bw >
						req_clk_bw_update->axi_path[i].camnoc_bw);
				break;
			}
		}
	}

	/* No change in vote, or if busy but vote is sufficient */
	if (!vote_changed || busy_vote_higher) {
		CAM_DBG(CAM_PERF|CAM_PP,
			"%s: Incoming BW hasn't changed in req: %llu, no update required busy_vote_high: %s",
			ctx_data->ctx_id_string, pp_req->request_id,
			CAM_BOOL_TO_YESNO(busy_vote_higher));
		return false;
	}

	/*
	 * Remove this stream's vote from consolidated vote for this device
	 */
	for (int i = 0; i < ctx_data->ctx_clk_bw_info.num_paths; i++) {
		/* Remove the old vote */
		dev_clk_bw_info->axi_path[i].camnoc_bw -=
			ctx_data->ctx_clk_bw_info.axi_path[i].camnoc_bw;
		dev_clk_bw_info->axi_path[i].mnoc_ab_bw -=
			ctx_data->ctx_clk_bw_info.axi_path[i].mnoc_ab_bw;
		dev_clk_bw_info->axi_path[i].mnoc_ib_bw -=
			ctx_data->ctx_clk_bw_info.axi_path[i].mnoc_ib_bw;
	}

	/* Store stream vote */
	ctx_data->ctx_clk_bw_info.num_paths = req_clk_bw_update->num_paths;
	memcpy(&ctx_data->ctx_clk_bw_info.axi_path[0],
		&req_clk_bw_update->axi_path[0],
		req_clk_bw_update->num_paths *
		sizeof(struct cam_cpas_axi_per_path_bw_vote));

	/* Add the new vote */
	for (int i = 0; i < ctx_data->ctx_clk_bw_info.num_paths; i++) {
		dev_clk_bw_info->axi_path[i].path_data_type =
			req_clk_bw_update->axi_path[i].path_data_type;
		dev_clk_bw_info->axi_path[i].camnoc_bw +=
			req_clk_bw_update->axi_path[i].camnoc_bw;
		dev_clk_bw_info->axi_path[i].mnoc_ab_bw +=
			req_clk_bw_update->axi_path[i].mnoc_ab_bw;
		dev_clk_bw_info->axi_path[i].mnoc_ib_bw +=
			req_clk_bw_update->axi_path[i].mnoc_ib_bw;
		CAM_DBG(CAM_PERF|CAM_PP,
			"%s: Consolidate Path Vote: i[%d] path_idx[%d] : [%s %s] [%lld %lld]",
			ctx_data->ctx_id_string, i, i,
			cam_cpas_axi_util_trans_type_to_string(
				dev_clk_bw_info->axi_path[i].transac_type),
			cam_cpas_axi_util_path_type_to_string(
				dev_clk_bw_info->axi_path[i].path_data_type),
				dev_clk_bw_info->axi_path[i].camnoc_bw,
				dev_clk_bw_info->axi_path[i].mnoc_ab_bw);
	}

	ctx_data->ctx_clk_bw_info.bw_included = true;
	if (dev_clk_bw_info->num_paths < ctx_data->ctx_clk_bw_info.num_paths)
		dev_clk_bw_info->num_paths = ctx_data->ctx_clk_bw_info.num_paths;

	return true;
}

static int __cam_pp_hw_mgr_calc_accumulated_base_clk(
	struct cam_pp_hw_mgr *hw_mgr,
	struct cam_pp_dev_clk_bw_info *dev_clk_bw_info)
{
	dev_clk_bw_info->accum_base_clk = 0;
	for (int i = 0; i < hw_mgr->device_cfg->max_supported_streams; i++) {
		if (!hw_mgr->ctx_data[i])
			continue;

		if (hw_mgr->ctx_data[i]->ctx_state != CAM_PP_CTX_STATE_ACQUIRED)
			continue;

		dev_clk_bw_info->accum_base_clk +=
			hw_mgr->ctx_data[i]->ctx_clk_bw_info.ctx_base_clk;
	}

	return 0;
}

static inline int __cam_pp_hw_mgr_get_dcvs_stream_type(
	uint32_t stream_type)
{
	switch (stream_type) {
	case CAM_PP_STREAM_TYPE_RT:
		return CAM_COMMON_DCVS_RT_STREAM;
	case CAM_PP_STREAM_TYPE_SRT:
		return CAM_COMMON_DCVS_SRT_STREAM;
	case CAM_PP_STREAM_TYPE_NRT:
		return CAM_COMMON_DCVS_NRT_STREAM;
	default:
		return 0;
	}
}

static int __cam_pp_hw_mgr_req_clk_update(
	struct cam_pp_hw_mgr_ctx_request *pp_req,
	struct cam_pp_hw_ctx_data *ctx_data)
{
	int rc;
	struct cam_hw_intf *hw_intf = NULL;
	struct cam_pp_clk_update_cmd clk_upd_cmd = {0};
	struct cam_common_dcvs_input_param input_param = {0};
	uint64_t required_base_clk = 0;

	if (!ctx_data->device_info) {
		CAM_ERR(CAM_PP, "%s: device_info is NULL",
			ctx_data->ctx_id_string);
		return -EINVAL;
	}

	if (!pp_req->clk_bw_update.rt_flag)
		required_base_clk = ctx_data->ctx_clk_bw_info.max_dev_clk_rate;
	else
		CAM_COMMON_DCVS_CALC_REQ_BASE_CLK(required_base_clk,
			pp_req->clk_bw_update.frame_cycles,
			pp_req->clk_bw_update.budget_ns);

	__cam_pp_hw_mgr_calc_accumulated_base_clk(ctx_data->hw_mgr_priv,
		ctx_data->device_info->dev_clk_bw_info);

	ctx_data->ctx_clk_bw_info.ctx_base_clk = required_base_clk;
	input_param.accumulated_base_clk = ctx_data->device_info->dev_clk_bw_info->accum_base_clk;
	input_param.clock_budget = pp_req->clk_bw_update.budget_ns;
	input_param.frame_cycle_duration = pp_req->clk_bw_update.frame_cycles;
	input_param.curr_ctxt_pending_req_count =
		__cam_pp_hw_mgr_compute_busy_req_cnt(ctx_data);
	input_param.req_id = pp_req->request_id;
	input_param.stream_id = ctx_data->ctx_id_string;
	input_param.current_frame_cycle = ctx_data->ctx_clk_bw_info.ctx_curr_fc;
	input_param.requested_base_clk = required_base_clk;
	input_param.current_running_clk = ctx_data->device_info->dev_clk_bw_info->running_clk;
	input_param.stream_type = __cam_pp_hw_mgr_get_dcvs_stream_type(ctx_data->stream_type);

	CAM_DBG(CAM_PP,
		"%s: Req: %lld frame_cycles: %u [curr_fc: %u] budget: %u accum_base_clk: %u required_base_clk: %u pending_req_cnt: %u rt: %s",
		ctx_data->ctx_id_string, pp_req->request_id, input_param.frame_cycle_duration,
		input_param.current_frame_cycle, input_param.clock_budget,
		input_param.accumulated_base_clk, required_base_clk,
		input_param.curr_ctxt_pending_req_count,
		CAM_BOOL_TO_YESNO(pp_req->clk_bw_update.rt_flag));

	rc = cam_common_dcvs_check_update_clk_rate(
		ctx_data->device_info->dcvs_dev_hdl, &input_param);
	if (rc) {
		CAM_ERR(CAM_PP, "%s DCVS clk update failed rc: %d",
			ctx_data->ctx_id_string, rc);
		return rc;
	}

	ctx_data->ctx_clk_bw_info.ctx_curr_fc = pp_req->clk_bw_update.frame_cycles;

	if (!input_param.is_clock_updated) {
		CAM_DBG(CAM_PP|CAM_PERF, "%s: No clk update on req: %llu running_clk: %u",
			ctx_data->ctx_id_string, pp_req->request_id,
			ctx_data->device_info->dev_clk_bw_info->running_clk);
		return 0;
	}

	ctx_data->device_info->dev_clk_bw_info->prev_running_clk =
		ctx_data->device_info->dev_clk_bw_info->running_clk;
	ctx_data->device_info->dev_clk_bw_info->running_clk = input_param.final_clk;

	hw_intf = ctx_data->device_info->dev_intf[0]->hw_intf;
	if (unlikely(!hw_intf))
		return -EINVAL;

	clk_upd_cmd.req_clk_rate = input_param.final_clk;
	rc = hw_intf->hw_ops.process_cmd(hw_intf->hw_priv,
		CAM_PP_HW_CLK_CONTROL, &clk_upd_cmd, sizeof(clk_upd_cmd));
	if (rc)
		CAM_ERR(CAM_PP,
			"%s: Failed in updating clk vote for dev_type: %u on req: %llu rc: %d",
			ctx_data->ctx_id_string, ctx_data->device_info->hw_dev_type,
			pp_req->request_id, rc);
	else
		CAM_DBG(CAM_PP|CAM_PERF,
			"%s: clock updated to %u from %u for dev_type: %u on req: %llu",
			ctx_data->ctx_id_string, clk_upd_cmd.req_clk_rate,
			ctx_data->device_info->dev_clk_bw_info->prev_running_clk,
			ctx_data->device_info->hw_dev_type, pp_req->request_id);

	return rc;
}

static int __cam_pp_hw_mgr_req_bw_update(
	struct cam_pp_hw_mgr_ctx_request *pp_req,
	struct cam_pp_hw_ctx_data *ctx_data)
{
	int rc = 0;
	bool bw_upd_req;
	struct cam_hw_intf *hw_intf = NULL;
	struct cam_pp_dev_clk_bw_info *dev_clk_bw_info =
		ctx_data->device_info->dev_clk_bw_info;
	struct cam_pp_cpas_vote bw_update = {0};

	bw_upd_req = __cam_pp_hw_mgr_detect_bw_change(pp_req, ctx_data);
	if (!bw_upd_req) {
		CAM_DBG(CAM_PERF,
			"%s no bw update required for req: %llu",
			ctx_data->ctx_id_string, pp_req->request_id);
		return rc;
	}

	bw_update.axi_vote.num_paths = dev_clk_bw_info->num_paths;
	memcpy(&bw_update.axi_vote.axi_path[0],
		&dev_clk_bw_info->axi_path[0],
		bw_update.axi_vote.num_paths *
		sizeof(struct cam_cpas_axi_per_path_bw_vote));
	bw_update.axi_vote_valid = true;

	/*
	 * Currently BW is voted as a whole per device
	 * No division since there is no sharing
	 */
	hw_intf = ctx_data->device_info->dev_intf[0]->hw_intf;
	if (unlikely(!hw_intf))
		return -EINVAL;

	rc = hw_intf->hw_ops.process_cmd(hw_intf->hw_priv,
		CAM_PP_HW_BW_VOTE, &bw_update, sizeof(bw_update));
	if (rc)
		CAM_ERR(CAM_PP,
			"%s: Failed in updating cpas vote for dev_type: %u on req: %llu rc: %d",
			ctx_data->ctx_id_string, ctx_data->device_info->hw_dev_type,
			pp_req->request_id, rc);

	return rc;
}

static int __cam_pp_handle_blob_read_config_update(
	struct cam_pp_hw_mgr_ctx_request *pp_req,
	struct cam_pp_hw_ctx_data *ctx_data,
	struct cam_common_bus_rd_blob_config *bus_rd_blob)
{
	int rc;
	struct cam_pp_hw_mgr *hw_mgr = (struct cam_pp_hw_mgr *)ctx_data->hw_mgr_priv;
	struct cam_common_rd_bus_config rd_bus_config = {0};
	struct com_common_rd_bus_pass_info *rd_bus_pass_info = {0};
	struct cam_pp_common_bus_config_update bus_config_update = {0};
	struct cam_hw_intf *pp_dev_intf =
		ctx_data->device_info->dev_intf[0]->hw_intf;

	rd_bus_config.config_blob = bus_rd_blob;
	bus_config_update.bus_ctx_hdl = ctx_data->bus_rd_hdl;
	bus_config_update.config_update = (void *)&rd_bus_config;
	rc = pp_dev_intf->hw_ops.process_cmd(pp_dev_intf->hw_priv,
		CAM_PP_HW_READ_CFG_UPD, (void *)&bus_config_update,
		sizeof(struct cam_pp_common_bus_config_update));
	if (rc) {
		CAM_ERR(CAM_PP, "%s: Failed in processing read config blob rc: %d",
			ctx_data->ctx_id_string, rc);
		return rc;
	}

	if (rd_bus_config.num_passes > hw_mgr->device_cfg->max_passes_supported) {
		CAM_ERR(CAM_PP,
			"%s: Exceeding max passes that can be supported provided passes: %u",
			ctx_data->ctx_id_string, rd_bus_config.num_passes);
		return -EINVAL;
	}

	for (int i = 0; i < rd_bus_config.num_passes; i++) {
		rd_bus_pass_info = &rd_bus_config.pass_res_info[i];

		if (rd_bus_pass_info->num_stripes)
			pp_req->num_stripes[i] = rd_bus_pass_info->num_stripes;
	}

	CAM_DBG(CAM_PP,
		"%s: processed read config blob on req: %llu with num_passes: %u",
		ctx_data->ctx_id_string, pp_req->request_id, rd_bus_config.num_passes);

	return 0;
}

static int __cam_pp_handle_blob_write_config_update(
	struct cam_pp_hw_mgr_ctx_request *pp_req,
	struct cam_pp_hw_ctx_data *ctx_data,
	struct cam_common_bus_wr_blob_config *bus_wr_blob)
{
	int rc;
	struct cam_common_wr_bus_config wr_bus_config = {0};
	struct cam_pp_hw_mgr *hw_mgr = (struct cam_pp_hw_mgr *)ctx_data->hw_mgr_priv;
	struct com_common_wr_bus_pass_info *wr_bus_pass_info = {0};
	struct cam_pp_common_bus_config_update bus_config_update = {0};
	struct cam_hw_intf *pp_dev_intf =
		ctx_data->device_info->dev_intf[0]->hw_intf;

	wr_bus_config.config_blob = bus_wr_blob;
	bus_config_update.bus_ctx_hdl = ctx_data->bus_wr_hdl;
	bus_config_update.config_update = (void *)&wr_bus_config;
	rc = pp_dev_intf->hw_ops.process_cmd(pp_dev_intf->hw_priv,
		CAM_PP_HW_WRITE_CFG_UPD, (void *)&bus_config_update,
		sizeof(struct cam_pp_common_bus_config_update));
	if (rc) {
		CAM_ERR(CAM_PP, "%s: Failed in processing write config blob rc: %d",
			ctx_data->ctx_id_string, rc);
		return rc;
	}

	if (wr_bus_config.num_passes > hw_mgr->device_cfg->max_passes_supported) {
		CAM_ERR(CAM_PP,
			"%s: Exceeding max passes that can be supported provided passes: %u",
			ctx_data->ctx_id_string, wr_bus_config.num_passes);
		return -EINVAL;
	}

	for (int i = 0; i < wr_bus_config.num_passes; i++) {
		wr_bus_pass_info = &wr_bus_config.pass_res_info[i];

		if (wr_bus_pass_info->num_stripes)
			pp_req->num_stripes[i] = wr_bus_pass_info->num_stripes;
	}

	CAM_DBG(CAM_PP,
		"%s: processed write config blob on req: %llu with num_passes: %u",
		ctx_data->ctx_id_string, pp_req->request_id, wr_bus_config.num_passes);

	return 0;
}

static int __cam_pp_hw_mgr_generic_blob_handler(void *user_data,
	uint32_t blob_type, uint32_t blob_size, uint8_t *blob_data)
{
	int rc = 0;
	struct cam_pp_generic_blob_info *blob_info = user_data;
	struct cam_pp_hw_ctx_data *ctx_data = NULL;
	struct cam_hw_prepare_update_args *prepare = NULL;

	if (!blob_data || (blob_size == 0) || !blob_info) {
		CAM_ERR(CAM_PP, "Invalid args data %pK size %d info %pK",
			blob_data, blob_size, blob_info);
		return -EINVAL;
	}

	prepare = blob_info->prepare;
	if (!prepare || !prepare->ctxt_to_hw_map) {
		CAM_ERR(CAM_PP, "Prepare is NULL for blob_type: %d", blob_type);
		return -EINVAL;
	}

	ctx_data = prepare->ctxt_to_hw_map;
	switch (blob_type) {
	case CAM_COMMON_BUS_RD_CFG_BLOB: {
		struct cam_common_bus_rd_blob_config *rd_blob_config, *rd_blob_config_u;
		size_t blob_upd_size;

		if (blob_size < sizeof(struct cam_common_bus_rd_blob_config)) {
			CAM_ERR(CAM_PP, "%s: Invalid blob size: %u",
				ctx_data->ctx_id_string, blob_size);
			return -EINVAL;
		}

		rd_blob_config_u = (struct cam_common_bus_rd_blob_config *)blob_data;

		if ((!rd_blob_config_u->num_ports) ||
			(rd_blob_config_u->num_ports == 0xffffffff)) {
			CAM_ERR(CAM_PP, "%s: Invalid num_ports %u in rd config blob",
				ctx_data->ctx_id_string, rd_blob_config_u->num_ports);
			return -EINVAL;
		}

		blob_upd_size = (sizeof(struct cam_common_bus_rd_blob_config) +
			(rd_blob_config_u->num_ports) *
			sizeof(struct cam_common_bus_rd_port_config));
		if (blob_size < blob_upd_size) {
			CAM_ERR(CAM_PP, "%s: Invalid blob size [expected %lu actual %lu]",
				ctx_data->ctx_id_string, blob_upd_size, blob_size);
			return -EINVAL;
		}

		rc = cam_common_mem_kdup((void **)&rd_blob_config,
			rd_blob_config_u, blob_upd_size);
		if (rc) {
			CAM_ERR(CAM_PP, "Failed to allocate & copy rd blob info rc: %d", rc);
			return rc;
		}

		rc = __cam_pp_handle_blob_read_config_update(blob_info->pp_req, ctx_data,
			rd_blob_config);
		if (rc)
			CAM_ERR(CAM_PP, "Read blob config update failed on ctx: %s rc: %d",
				ctx_data->ctx_id_string, rc);
		cam_common_mem_free(rd_blob_config);
	}
		break;
	case CAM_COMMON_BUS_WR_CFG_BLOB: {
		struct cam_common_bus_wr_blob_config *wr_blob_config, *wr_blob_config_u;
		size_t blob_upd_size;

		if (blob_size < sizeof(struct cam_common_bus_wr_blob_config)) {
			CAM_ERR(CAM_PP, "%s: Invalid blob size: %u",
				ctx_data->ctx_id_string, blob_size);
			return -EINVAL;
		}

		wr_blob_config_u = (struct cam_common_bus_wr_blob_config *)blob_data;

		if ((!wr_blob_config_u->num_ports) ||
			(wr_blob_config_u->num_ports == 0xffffffff)) {
			CAM_ERR(CAM_PP, "%s: Invalid num_ports %u in wr config blob",
				ctx_data->ctx_id_string, wr_blob_config_u->num_ports);
			return -EINVAL;
		}

		blob_upd_size = (sizeof(struct cam_common_bus_wr_blob_config) +
			(wr_blob_config_u->num_ports) *
			sizeof(struct cam_common_bus_wr_port_cfg));
		if (blob_size < blob_upd_size) {
			CAM_ERR(CAM_PP, "%s: Invalid blob size [expected %lu actual %lu]",
				ctx_data->ctx_id_string, blob_upd_size, blob_size);
			return -EINVAL;
		}

		rc = cam_common_mem_kdup((void **)&wr_blob_config,
			wr_blob_config_u, blob_upd_size);
		if (rc) {
			CAM_ERR(CAM_PP, "Failed to allocate & copy wr blob info rc: %d", rc);
			return rc;
		}

		rc = __cam_pp_handle_blob_write_config_update(blob_info->pp_req, ctx_data,
			wr_blob_config);
		if (rc)
			CAM_ERR(CAM_PP, "Write blob config update failed on ctx: %s rc: %d",
				ctx_data->ctx_id_string, rc);
		 cam_common_mem_free(wr_blob_config);
	}
		break;
	case CAM_PP_GENERIC_BLOB_TYPE_CLK_BW_INFO: {
		struct cam_pp_clk_bw_update *clk_bw_update_blob, *clk_bw_update_blob_u;
		struct cam_pp_hw_mgr_clk_bw_update *clk_bw_update;
		struct cam_pp_hw_mgr_ctx_request *pp_req = blob_info->pp_req;
		size_t blob_upd_size;

		if (blob_size < sizeof(struct cam_pp_clk_bw_update)) {
			CAM_ERR(CAM_PP, "Mismatch blob size %d expected %lu",
				blob_size, sizeof(struct cam_pp_clk_bw_update));
			return -EINVAL;
		}

		clk_bw_update_blob_u = (struct cam_pp_clk_bw_update *)blob_data;
		if ((clk_bw_update_blob_u->num_paths == 0) ||
			(clk_bw_update_blob_u->num_paths > CAM_PP_MAX_PER_PATH_VOTES)) {
			CAM_ERR(CAM_PP, "Invalid number of paths: %u",
				clk_bw_update_blob_u->num_paths);
			return -EINVAL;
		}

		blob_upd_size = sizeof(struct cam_pp_clk_bw_update) +
			(clk_bw_update_blob_u->num_paths *
			sizeof(struct cam_axi_per_path_bw_vote));
		if (blob_size < blob_upd_size) {
			CAM_ERR(CAM_PP, "Invalid blob size: %u", blob_size);
			return -EINVAL;
		}

		rc = cam_common_mem_kdup((void **)&clk_bw_update_blob,
			clk_bw_update_blob_u, blob_upd_size);
		if (rc) {
			CAM_ERR(CAM_PP, "Failed to allocate & copy bw info rc: %d", rc);
			return rc;
		}

		clk_bw_update = &pp_req->clk_bw_update;
		clk_bw_update->budget_ns = clk_bw_update_blob->budget_ns;
		clk_bw_update->frame_cycles = clk_bw_update_blob->frame_cycles;
		clk_bw_update->rt_flag = clk_bw_update_blob->rt_flag;
		clk_bw_update->num_paths = clk_bw_update_blob->num_paths;

		for (int i = 0; i < clk_bw_update_blob->num_paths; i++) {
			clk_bw_update->axi_path[i].usage_data =
				clk_bw_update_blob->axi_path[i].usage_data;
			clk_bw_update->axi_path[i].transac_type =
				clk_bw_update_blob->axi_path[i].transac_type;
			clk_bw_update->axi_path[i].path_data_type =
				clk_bw_update_blob->axi_path[i].path_data_type;
			clk_bw_update->axi_path[i].vote_level = 0;
			clk_bw_update->axi_path[i].camnoc_bw =
				clk_bw_update_blob->axi_path[i].camnoc_bw;
			clk_bw_update->axi_path[i].mnoc_ab_bw =
				clk_bw_update_blob->axi_path[i].mnoc_ab_bw;
			clk_bw_update->axi_path[i].mnoc_ib_bw =
				clk_bw_update_blob->axi_path[i].mnoc_ib_bw;
		}
		CAM_DBG(CAM_PP, "%s req: %llu budget: %llu, frame_cycles: %llu, rt_flag: %d",
			ctx_data->ctx_id_string, pp_req->request_id,
			clk_bw_update_blob->budget_ns, clk_bw_update_blob->frame_cycles,
			clk_bw_update_blob->rt_flag);
		 cam_common_mem_free(clk_bw_update_blob);
	}
		break;
	default:
		CAM_ERR(CAM_PP, "Unsupported blob type: %u on ctx: %s",
			blob_type, ctx_data->ctx_id_string);
		rc = -EINVAL;
		break;
	}

	return rc;
}

static int __cam_pp_hw_mgr_validate_pp_config_meta(
	struct cam_pp_config_meta *pp_config_meta,
	struct cam_pp_hw_ctx_data *ctx_data,
	struct cam_pp_hw_mgr_ctx_request *pp_req)
{
	struct cam_pp_cmd_buf_info *pp_cmd_buf;

	if ((!pp_config_meta->batch_size) ||
		(pp_config_meta->batch_size >= CAM_PP_MAX_BATCH_SIZE)) {
		CAM_ERR(CAM_PP, "Invalid batch size: %u req: %llu ctx: %s",
			pp_config_meta->batch_size, pp_req->request_id, ctx_data->ctx_id_string);
		return -EINVAL;
	}

	pp_req->batch_size = pp_config_meta->batch_size;
	for (int frame_idx = 0; frame_idx < pp_req->batch_size; frame_idx++) {
		uint32_t num_cmd_bufs = pp_config_meta->num_cmd_bufs[frame_idx];

		if (num_cmd_bufs >= CAM_PP_MAX_CMD_BUFS) {
			CAM_ERR(CAM_PP, "Invalid cmd buffers: %u frame: %u req: %llu ctx: %s",
				num_cmd_bufs, frame_idx, pp_req->request_id,
				ctx_data->ctx_id_string);
			return -EINVAL;
		}

		for (int cmd_buf_idx = 0; cmd_buf_idx < num_cmd_bufs; cmd_buf_idx++) {
			pp_cmd_buf = &pp_config_meta->cmd_buf[frame_idx][cmd_buf_idx];

			switch (pp_cmd_buf->cmd_buf_scope) {
			case CAM_PP_CMD_BUF_FOR_BATCH:
				if (!frame_idx) {
					CAM_ERR(CAM_PP,
						"Batch setting provided on multiple frames - frame: %u req: %llu ctx: %s",
						frame_idx, pp_req->request_id,
						ctx_data->ctx_id_string);
					return -EINVAL;
				}

				pp_req->setting_chk_mask[frame_idx] |=
					BIT(CAM_PP_CMD_BUF_FOR_BATCH);
				break;
			case CAM_PP_CMD_BUF_FOR_FRAME:
				pp_req->setting_chk_mask[frame_idx] |=
					BIT(CAM_PP_CMD_BUF_FOR_FRAME);
				break;
			case CAM_PP_CMD_BUF_FOR_PASS:
				pp_req->setting_chk_mask[frame_idx] |=
					BIT(CAM_PP_CMD_BUF_FOR_PASS);
				break;
			case CAM_PP_CMD_BUF_FOR_STRIPE:
				pp_req->setting_chk_mask[frame_idx] |=
					BIT(CAM_PP_CMD_BUF_FOR_STRIPE);
				break;
			case CAM_PP_CMD_BUF_FOR_DUMP:
				pp_req->setting_chk_mask[frame_idx] |=
					BIT(CAM_PP_CMD_BUF_FOR_DUMP);
				break;
			default:
				CAM_ERR(CAM_PP, "Unsupported cmd buf scope: %u req: %llu ctx: %s",
					pp_cmd_buf->cmd_buf_scope, pp_req->request_id,
					ctx_data->ctx_id_string);
				return -EINVAL;
			}
			CAM_DBG(CAM_PP,
				"Ctx: %s req: %llu frame: %u scope: %u buffering: %u type: %u settings_mask: 0x%x",
				ctx_data->ctx_id_string, pp_req->request_id, frame_idx,
				pp_cmd_buf->cmd_buf_scope, pp_cmd_buf->cmd_buf_type,
				pp_cmd_buf->cmd_config_type, pp_req->setting_chk_mask[frame_idx]);
		}
	}
	return 0;
}

static inline size_t __cam_pp_hw_mgr_compute_meta_config_size(
	struct cam_pp_config_meta *pp_config_meta)
{
	size_t total_exp_size = offsetof(struct cam_pp_config_meta, cmd_buf);

	for (int i = 0; i < pp_config_meta->batch_size; i++) {
		if (likely(pp_config_meta->num_cmd_bufs[i]))
			total_exp_size += sizeof(struct cam_pp_cmd_buf_info) *
				pp_config_meta->num_cmd_bufs[i];
	}

	return total_exp_size;
}

static int __cam_pp_hw_mgr_process_cmd_buf_desc(
	struct cam_packet *pkt, struct cam_hw_prepare_update_args *prepare_args,
	struct cam_pp_hw_ctx_data *ctx_data, struct cam_pp_hw_mgr_ctx_request *pp_req)
{
	int rc = -EINVAL, i;
	uintptr_t cpu_addr;
	size_t len;
	struct cam_pp_config_meta *pp_config_meta, *pp_config_meta_u;
	struct cam_cmd_buf_desc *cmd_desc = (struct cam_cmd_buf_desc *)
		((uint32_t *)&pkt->payload_flex + pkt->cmd_buf_offset / 4);

	for (i = 0; i < pkt->num_cmd_buf; i++) {
		rc = cam_packet_util_validate_cmd_desc(&cmd_desc[i]);
		if (rc)
			return rc;

		switch (cmd_desc[i].meta_data) {
		case CAM_PP_PKT_META_CONFIG_TYPE: {
			size_t exp_size = 0;

			if (pp_req->config_meta) {
				CAM_ERR(CAM_PP,
					"Config meta already configured for req: %llu ctx: %s",
					pp_req->request_id, ctx_data->ctx_id_string);
				return -EINVAL;
			}

			rc = cam_mem_get_cpu_buf(cmd_desc[i].mem_handle,
				&cpu_addr, &len);
			if (rc || !cpu_addr) {
				CAM_ERR(CAM_PP,
					"Failed to get cpu addr for cmd buf hdl 0x%x for req: %llu ctx: %s",
					cmd_desc[i].mem_handle, pp_req->request_id,
					ctx_data->ctx_id_string);
				return -EINVAL;
			}

			if ((len <= cmd_desc[i].offset) ||
				(cmd_desc[i].size < cmd_desc[i].length) ||
				((len - cmd_desc[i].offset) < cmd_desc[i].length)) {
				CAM_ERR(CAM_PP,
					"Invalid offset/length for mem_hdl: 0x%x  for req: %llu ctx: %s",
					cmd_desc[i].mem_handle, pp_req->request_id,
					ctx_data->ctx_id_string);
				rc = -EINVAL;
				cam_mem_put_cpu_buf(cmd_desc[i].mem_handle);
				goto end;
			}

			pp_config_meta_u = (struct cam_pp_config_meta *)
				(((uint8_t *)cpu_addr) + cmd_desc[i].offset);

			exp_size = __cam_pp_hw_mgr_compute_meta_config_size(pp_config_meta_u);
			if (len < exp_size) {
				CAM_ERR(CAM_PP,
					"Size mismatch exp: %zu actual: %zu for req: %llu ctx: %s",
					exp_size, len, pp_req->request_id,
					ctx_data->ctx_id_string);
				rc = -EINVAL;
				cam_mem_put_cpu_buf(cmd_desc[i].mem_handle);
				goto end;
			}

			rc = __cam_pp_hw_mgr_validate_pp_config_meta(pp_config_meta_u, ctx_data,
				pp_req);
			if (rc) {
				cam_mem_put_cpu_buf(cmd_desc[i].mem_handle);
				goto end;
			}

			rc = cam_common_mem_kdup((void **)&pp_config_meta,
				pp_config_meta_u, exp_size);
			if (rc) {
				CAM_ERR(CAM_PP, "Failed to allocate & copy config meta rc: %d", rc);
				cam_mem_put_cpu_buf(cmd_desc[i].mem_handle);
				goto end;
			}
			pp_req->config_meta = pp_config_meta;
			cam_mem_put_cpu_buf(cmd_desc[i].mem_handle);
		}
			break;
		case CAM_PP_PKT_META_BLOB_TYPE: {
			struct cam_pp_generic_blob_info blob_usr_info;

			blob_usr_info.prepare = prepare_args;
			blob_usr_info.pp_req = pp_req;
			rc = cam_packet_util_process_generic_cmd_buffer(&cmd_desc[i],
				__cam_pp_hw_mgr_generic_blob_handler, &blob_usr_info);
		}
			break;
		default:
			CAM_ERR(CAM_PP, "%u meta_data type cmd buf not supported",
				cmd_desc[i].meta_data);
			return -EINVAL;
		}
	}

	if (!pp_req->config_meta) {
		CAM_ERR(CAM_PP,
			"No config meta provided for req: %llu on ctx: %s",
			pp_req->request_id, ctx_data->ctx_id_string);
		rc = -EINVAL;
	}

end:
	return rc;
}

static int __cam_pp_hw_mgr_process_io_cfg_util(
	bool is_in_port, int32_t pass_idx, int32_t res_type,
	struct cam_hw_prepare_update_args *prepare_args,
	struct cam_pp_hw_ctx_data *ctx_data,
	struct cam_buf_io_cfg *io_cfg,
	struct cam_pp_hw_io_config *pp_io_cfg)
{
	int rc = 0;
	uint32_t res_idx;
	size_t size;
	struct cam_pp_hw_io_buf_info *io_buf_info;
	struct cam_pp_hw_mgr *hw_mgr = (struct cam_pp_hw_mgr *)ctx_data->hw_mgr_priv;

	for (int plane_id = 0; plane_id < CAM_PACKET_MAX_PLANES; plane_id++) {
		if (!io_cfg->mem_handle[plane_id])
			continue;

		pp_io_cfg->num_planes[pass_idx]++;
		io_buf_info = &pp_io_cfg->io_buf[pass_idx][plane_id];

		rc = cam_mem_get_io_buf(io_cfg->mem_handle[plane_id],
			hw_mgr->pp_iommu_hdl.non_secure, &io_buf_info->iova_addr, &size, NULL,
			(!plane_id ? prepare_args->buf_tracker : NULL));
		if (rc) {
			CAM_ERR(CAM_PP, "%s failed to get IO buf for mem_hdl: 0x%x res: 0x%x",
				ctx_data->ctx_id_string, io_cfg->mem_handle[plane_id], res_type);
			return rc;
		}

		io_buf_info->iova_addr += io_cfg->offsets[plane_id];
		io_buf_info->meta_size = io_cfg->planes[plane_id].meta_size;
		io_buf_info->width = io_cfg->planes[plane_id].width;
		io_buf_info->height = io_cfg->planes[plane_id].height;
		io_buf_info->x_init = io_cfg->planes[plane_id].h_init;
		io_buf_info->meta_size = io_cfg->planes[plane_id].meta_size;
		io_buf_info->stride = io_cfg->planes[plane_id].plane_stride;
		io_buf_info->addr_incr = io_cfg->planes[plane_id].plane_stride *
			io_cfg->planes[plane_id].slice_height;


		if (plane_id == 0) {
			if (is_in_port) {
				res_idx = res_type - ctx_data->device_info->caps.in_base;
				io_buf_info->packer_fmt = ctx_data->in_res[res_idx].format;
				io_buf_info->pix_pattern = ctx_data->in_res[res_idx].pixel_pattern;
				io_buf_info->alignment = ctx_data->in_res[res_idx].pix_alignment;
				io_buf_info->unpack_fmt = ctx_data->in_res[res_idx].unpacker_format;
			} else {
				res_idx = res_type - ctx_data->device_info->caps.out_base;
				io_buf_info->packer_fmt = ctx_data->out_res[res_idx].format;
				io_buf_info->pix_pattern = ctx_data->out_res[res_idx].pixel_pattern;
				io_buf_info->alignment = ctx_data->out_res[res_idx].alignment;
				io_buf_info->packer_fmt = ctx_data->out_res[res_idx].packer_format;
			}
		}

		io_buf_info->is_valid = true;

		CAM_DBG(CAM_PP,
			"IO config processed for ctx: %s res: 0x%x [dir: %u fence: %d] pass: %u plane: %u width: 0x%x height: 0x%x x_init: 0x%x iova: 0x%x stride: 0x%x pix_pattern: 0x%x pix_align: 0x%x unpack_fmt: 0x%x packer_fmt: 0x%x meta_size: 0x%x",
			ctx_data->ctx_id_string, res_type, io_cfg->direction, io_cfg->fence,
			pass_idx, plane_id, io_buf_info->width, io_buf_info->height,
			io_buf_info->x_init, io_buf_info->iova_addr, io_buf_info->stride,
			io_buf_info->pix_pattern, io_buf_info->alignment, io_buf_info->unpack_fmt,
			io_buf_info->packer_fmt, io_buf_info->meta_size);
	}

	/* pass idx is zero indexed */
	pp_io_cfg->num_passes = pass_idx + 1;

	return rc;
}

static int __cam_pp_hw_mgr_process_io_config(
	struct cam_packet *packet, struct cam_hw_prepare_update_args *prepare_args,
	struct cam_pp_hw_ctx_data *ctx_data, struct cam_pp_hw_mgr_ctx_request *pp_req)
{
	struct cam_pp_hw_mgr *hw_mgr = (struct cam_pp_hw_mgr *)ctx_data->hw_mgr_priv;
	struct cam_buf_io_cfg *io_cfg_ptr = NULL;
	struct cam_pp_hw_io_config *wr_io_cfg, *rd_io_cfg;
	int32_t *sync_in_obj;
	uint32_t in_base = ctx_data->device_info->caps.in_base;
	uint32_t out_base = ctx_data->device_info->caps.out_base;
	int32_t merged_sync_in_obj, res_type, pass_idx, rc = -EINVAL, num_input = 0, num_passes = 0;

	io_cfg_ptr = (struct cam_buf_io_cfg *)((uint32_t *) &packet->payload_flex +
		packet->io_configs_offset/4);
	prepare_args->num_out_map_entries = 0;
	prepare_args->num_in_map_entries = 0;
	pp_req->num_passes = 0;

	sync_in_obj = CAM_MEM_ZALLOC_ARRAY(
		(ctx_data->device_info->caps.num_in_ports *
		hw_mgr->device_cfg->max_passes_supported),
		sizeof(*sync_in_obj), GFP_KERNEL);
	if (!sync_in_obj) {
		CAM_ERR(CAM_PP, "Failed to allocate input fence memory on req: %llu for ctx: %s",
			packet->header.request_id, ctx_data->ctx_id_string);
		return -ENOMEM;
	}

	/* Validations done as part of pkt validation, loop to populate buffers */
	for (int i = 0; i < packet->num_io_configs; i++) {
		res_type = io_cfg_ptr[i].resource_type & CAM_PP_IO_CFG_PORT_ID_MASK;
		pass_idx = io_cfg_ptr[i].resource_type >> CAM_PP_IO_CFG_PASS_IDX_SHIFT;

		if (io_cfg_ptr[i].direction == CAM_BUF_INPUT) {
			rd_io_cfg = &pp_req->rd_io_cfg[res_type - in_base];
			rd_io_cfg->res_type = res_type;

			rc = __cam_pp_hw_mgr_process_io_cfg_util(true, pass_idx, res_type,
				prepare_args, ctx_data, &io_cfg_ptr[i], rd_io_cfg);
			if (rc) {
				CAM_ERR(CAM_PP,
					"Failed to process io cfg for input res: 0x%x pass: %u rc: %d ctx: %s",
					res_type, pass_idx, rc, ctx_data->ctx_id_string);
				goto err;
			}
			/*
			 * Interpass buffers do not require fencing
			 */
			if (io_cfg_ptr[i].fence != CAM_SYNC_INVALID_OBJ)
				sync_in_obj[num_input++] = io_cfg_ptr[i].fence;

		} else if (io_cfg_ptr[i].direction == CAM_BUF_OUTPUT) {
			wr_io_cfg = &pp_req->wr_io_cfg[res_type - out_base];
			wr_io_cfg->res_type = res_type;
			rc = __cam_pp_hw_mgr_process_io_cfg_util(false, pass_idx, res_type,
				prepare_args, ctx_data, &io_cfg_ptr[i], wr_io_cfg);
			if (rc) {
				CAM_ERR(CAM_PP,
					"Failed to process io cfg for output res: 0x%x pass: %u rc: %d ctx: %s",
					res_type, pass_idx, rc, ctx_data->ctx_id_string);
				goto err;
			}
			/*
			 * Interpass buffers do not require fencing, invalid output fences
			 * handled in context utils
			 */
			prepare_args->out_map_entries[prepare_args->num_out_map_entries].sync_id =
				io_cfg_ptr[i].fence;
			prepare_args->out_map_entries[
				prepare_args->num_out_map_entries].resource_handle =
				io_cfg_ptr[i].resource_type;
			prepare_args->num_out_map_entries++;
		}
		num_passes = max(pass_idx, num_passes);
	}

	/* Pass index is zero indexed */
	pp_req->num_passes = num_passes + 1;

	if (num_input > 1) {
		num_input = cam_common_util_remove_duplicate_arr(sync_in_obj, num_input);

		if (num_input > 1) {
			rc = cam_sync_merge(&sync_in_obj[0], num_input, &merged_sync_in_obj);
			if (rc)
				goto err;

			prepare_args->in_map_entries[0].sync_id = merged_sync_in_obj;
			prepare_args->num_in_map_entries = 1;
			pp_req->merged_ip_fence = merged_sync_in_obj;
			CAM_DBG(CAM_REQ|CAM_PP, "%s: req_id: %llu merged input sync obj: %d",
				ctx_data->ctx_id_string, packet->header.request_id,
				merged_sync_in_obj);
		} else {
			prepare_args->in_map_entries[0].sync_id = sync_in_obj[0];
			prepare_args->num_in_map_entries = 1;
			pp_req->merged_ip_fence = -1;
		}
	} else {
		CAM_DBG(CAM_PP, "%s: No input fences for req id: %llu",
			ctx_data->ctx_id_string, packet->header.request_id);
		prepare_args->num_in_map_entries = 0;
		pp_req->merged_ip_fence = -1;
	}

	CAM_MEM_FREE(sync_in_obj);
	return rc;
err:
	CAM_MEM_FREE(sync_in_obj);
	prepare_args->num_out_map_entries = 0;
	prepare_args->num_in_map_entries = 0;
	return rc;
}

static int __cam_pp_hw_mgr_handle_config_err(
	struct cam_pp_hw_mgr_ctx_request *pp_req,
	struct cam_pp_hw_ctx_data *ctx_data)
{
	struct cam_pp_hw_frame_done_evt_data frame_done_data = {0};
	struct cam_hw_done_event_data buf_data = {0};

	buf_data.request_id = pp_req->request_id;
	buf_data.evt_param = 0;
	frame_done_data.frame_status = CAM_CTX_EVT_ID_ERROR;
	frame_done_data.buf_done_data = &buf_data;
	ctx_data->ctxt_event_cb(ctx_data->context_priv, CAM_PP_EVT_ID_FRAME_DONE,
		&frame_done_data);

	__cam_pp_hw_mgr_cleanup_req(pp_req, ctx_data);

	return 0;
}

static int __cam_pp_submit_cdm_bl(void *priv, void *data)
{
	int rc;
	struct cam_pp_request_work_data *task_data = NULL;
	struct cam_pp_hw_ctx_data *ctx_data;
	struct cam_cdm_bl_request *cdm_cmd;
	struct cam_pp_hw_mgr *hw_mgr;

	if (!data || !priv) {
		CAM_ERR(CAM_PP, "Invalid params %pK %pK", data, priv);
		return -EINVAL;
	}

	ctx_data = priv;
	hw_mgr = ctx_data->hw_mgr_priv;
	task_data = (struct cam_pp_request_work_data *)data;

	mutex_lock(&hw_mgr->hw_mgr_mutex);
	cdm_cmd = task_data->data;
	if (!cdm_cmd) {
		CAM_ERR(CAM_PP, "Invalid cdm cmd %pK", cdm_cmd);
		rc = -EINVAL;
		goto unlock;
	}

	if (ctx_data->ctx_state != CAM_PP_CTX_STATE_ACQUIRED) {
		CAM_ERR(CAM_PP, "%s not in use", ctx_data->ctx_id_string);
		rc = -EINVAL;
		goto unlock;
	}

	if (task_data->req_id <= ctx_data->last_flush_req) {
		CAM_WARN(CAM_OPE,
			"request %lld has been flushed, reject apply",
			task_data->req_id, ctx_data->last_flush_req);
		rc = -EINVAL;
		goto unlock;
	}

	CAM_DBG(CAM_PP, "Req: %llu submitted to cdm on stream: %s",
		task_data->req_id, ctx_data->ctx_id_string);

	if (task_data->req_id > ctx_data->last_flush_req)
		ctx_data->last_flush_req = 0;

	rc = cam_cdm_submit_bls(ctx_data->cdm_handle, cdm_cmd);

unlock:
	mutex_unlock(&hw_mgr->hw_mgr_mutex);
	return rc;
}


static int __cam_pp_hw_mgr_config_hw(void *hw_priv,
	void *hw_config_args)
{
	int rc = 0;
	struct cam_pp_hw_mgr *hw_mgr = hw_priv;
	struct cam_hw_config_args *config_args = hw_config_args;
	struct cam_pp_hw_ctx_data *ctx_data = NULL;
	struct cam_pp_hw_mgr_ctx_request *pp_req = NULL;
	struct cam_hw_update_entry *hw_update_entries;
	struct cam_cdm_bl_request *cdm_cmd;
	struct cam_worker_wrapper_taskdata_args task;
	struct cam_pp_request_work_data *task_data;
	struct cam_hw_update_entry *entry;

	if (!hw_mgr || !config_args) {
		CAM_ERR(CAM_OPE, "Invalid arguments %pK %pK",
			hw_mgr, config_args);
		return -EINVAL;
	}

	ctx_data = config_args->ctxt_to_hw_map;
	pp_req = config_args->priv;
	cdm_cmd = pp_req->cdm_cmd;
	if (!config_args->num_hw_update_entries) {
		CAM_ERR(CAM_PP,
			"No hw update enteries are available for req: %llu on stream: %s",
			pp_req->request_id, ctx_data->ctx_id_string);
		return -EINVAL;
	}

	mutex_lock(&hw_mgr->hw_mgr_mutex);
	mutex_lock(&hw_mgr->ctx_mutex[ctx_data->ctx_id]);
	if (ctx_data->ctx_state != CAM_PP_CTX_STATE_ACQUIRED) {
		CAM_ERR(CAM_PP, "%s not in use", ctx_data->ctx_id_string);
		mutex_unlock(&hw_mgr->ctx_mutex[ctx_data->ctx_id]);
		mutex_unlock(&hw_mgr->hw_mgr_mutex);
		return -EINVAL;
	}

	if (pp_req->request_id <= ctx_data->last_flush_req)
		CAM_WARN(CAM_PP,
			"Anomaly submitting flushed req %llu [last_flush %llu] in ctx %s",
			pp_req->request_id, ctx_data->last_flush_req,
			ctx_data->ctx_id_string);

	/* If requeue is in progress, let's wait before queuing this frame */
	if (atomic_read(&ctx_data->requeue_in_progress)) {
		mutex_unlock(&hw_mgr->ctx_mutex[ctx_data->ctx_id]);
		mutex_unlock(&hw_mgr->hw_mgr_mutex);

		/* Wait for completion outside the lock */
		if (!cam_common_wait_for_completion_timeout(&ctx_data->requeue_complete,
			CAM_PP_HW_MGR_REQUEUE_REQ_TIMEOUT)) {
			CAM_ERR(CAM_PP, "Requeue is stuck in ctx: %s, rejecting applying req: %llu",
			ctx_data->ctx_id_string, pp_req->request_id);
			return -EAGAIN;
		}

		/* Reacquire locks and re-check state */
		mutex_lock(&hw_mgr->hw_mgr_mutex);
		mutex_lock(&hw_mgr->ctx_mutex[ctx_data->ctx_id]);
		if (ctx_data->ctx_state != CAM_PP_CTX_STATE_ACQUIRED) {
			CAM_ERR(CAM_PP, "%s not in use", ctx_data->ctx_id_string);

			mutex_unlock(&hw_mgr->ctx_mutex[ctx_data->ctx_id]);
			mutex_unlock(&hw_mgr->hw_mgr_mutex);
			return -EINVAL;
		}
	}

	if (cam_presil_mode_enabled()) {
		CAM_INFO(CAM_PP,
			"Sending relevant buffers for request: %llu to presil on ctx: %s",
			pp_req->request_id, ctx_data->ctx_id_string);
		rc = cam_presil_send_buffers_from_packet(pp_req->packet,
			hw_mgr->pp_iommu_hdl.non_secure,
			hw_mgr->pp_cdm_iommu_hdl.non_secure);
		if (rc) {
			CAM_ERR(CAM_PP,
				"Error sending buffers for request: %llu to presil on ctx: %s",
				pp_req->request_id, ctx_data->ctx_id_string);
			goto err;
		}
	}

	hw_update_entries = config_args->hw_update_entries;

	/* Update cdm cmds */
	cdm_cmd->flag = true;
	cdm_cmd->type = CAM_CDM_BL_CMD_TYPE_MEM_HANDLE;
	cdm_cmd->userdata = ctx_data;
	cdm_cmd->cookie = pp_req->list_entry_idx;
	cdm_cmd->gen_irq_arb = true;
	cdm_cmd->genirq_buff = &pp_req->kmd_cmd_buf_info;
	cdm_cmd->cmd_arrary_count = 0;
	for (int i = 0; i < config_args->num_hw_update_entries; i++) {
		entry = &hw_update_entries[i];

		cdm_cmd->cmd_flex[i].arbitrate = entry->set_arb;
		cdm_cmd->cmd_flex[i].bl_addr.mem_handle = entry->handle;
		cdm_cmd->cmd_flex[i].offset = entry->offset;
		cdm_cmd->cmd_flex[i].len = entry->len;
		cdm_cmd->cmd_arrary_count++;
		CAM_DBG(CAM_PP,
			"Req: %lld on ctx: %s entry: %d handle: 0x%x offset: 0x%x len: 0x%x",
			pp_req->request_id, ctx_data->ctx_id_string, i,
			cdm_cmd->cmd_flex[i].bl_addr.mem_handle, cdm_cmd->cmd_flex[i].offset,
			cdm_cmd->cmd_flex[i].len);
	}

	/* Update clock */
	rc = __cam_pp_hw_mgr_req_clk_update(pp_req, ctx_data);
	if (rc) {
		CAM_ERR(CAM_PP, "%s failed to update clk for req: %lld",
			ctx_data->ctx_id_string, pp_req->request_id);
		goto err;
	}

	/* Update BW */
	rc = __cam_pp_hw_mgr_req_bw_update(pp_req, ctx_data);
	if (rc) {
		CAM_ERR(CAM_PP, "%s failed to update bw for req: %lld",
			ctx_data->ctx_id_string, pp_req->request_id);
		goto err;
	}

	rc = cam_worker_wrapper_get(hw_mgr->request_worker, &task);
	if (rc) {
		CAM_ERR(CAM_PP, "Failed to get task for request worker on %s",
			hw_mgr->device_cfg->name);
		goto err;
	}

	task_data = (struct cam_pp_request_work_data *)
		cam_worker_wrapper_get_task_payload(hw_mgr->request_worker, &task);
	task_data->data = (void *)cdm_cmd;
	task_data->req_id = pp_req->request_id;
	task_data->type = CAM_PP_REQUEST_WORK_TYPE;
	task.task_priority = WORKER_TASK_PRIORITY_1;
	rc = cam_worker_wrapper_enqueue(hw_mgr->request_worker, &task,
		ctx_data, task_data, __cam_pp_submit_cdm_bl,
		"__cam_pp_submit_cdm_bl");
	if (rc) {
		CAM_ERR(CAM_PP, "Failed at enqueuing request task on %s",
			hw_mgr->device_cfg->name);
		goto err;
	}

	CAM_DBG(CAM_REQ|CAM_PP, "Config queued for req_id %llu on stream: %s",
		pp_req->request_id, ctx_data->ctx_id_string);
	CAM_GET_BOOT_TIMESTAMP(pp_req->submit_timestamp);
	pp_req->state = CAM_PP_REQ_APPLIED_STATE;
	ctx_data->last_applied_req = pp_req->request_id;
	list_add_tail(&pp_req->list, &ctx_data->active_req_list);
	mutex_unlock(&hw_mgr->ctx_mutex[ctx_data->ctx_id]);
	mutex_unlock(&hw_mgr->hw_mgr_mutex);

	return rc;
err:
	__cam_pp_hw_mgr_handle_config_err(pp_req, ctx_data);
	mutex_unlock(&hw_mgr->ctx_mutex[ctx_data->ctx_id]);
	mutex_unlock(&hw_mgr->hw_mgr_mutex);
	return rc;
}


static int __cam_pp_hw_mgr_prepare_cdm_packet(
	struct cam_hw_prepare_update_args *prepare_args,
	struct cam_pp_hw_ctx_data *ctx_data,
	struct cam_pp_hw_mgr_ctx_request *pp_req)
{
	int rc;
	char buffer[256];
	struct cam_pp_hw_mgr *hw_mgr = (struct cam_pp_hw_mgr *)ctx_data->hw_mgr_priv;
	struct cam_pp_hw_cdm_bl_prep_params bl_prep_params = {0};

	snprintf(buffer, sizeof(buffer), "%s Req: %llu", ctx_data->ctx_id_string,
		pp_req->request_id);
	bl_prep_params.caller_id = (const char *)buffer;
	bl_prep_params.nrt_stripes_for_arb = ctx_data->acq_inputs.nrt_stripes_arb;
	bl_prep_params.stream_type = ctx_data->stream_type;
	bl_prep_params.pp_config_meta = pp_req->config_meta;
	bl_prep_params.rd_io_mask = pp_req->rd_io_mask;
	bl_prep_params.wr_io_mask = pp_req->wr_io_mask;
	bl_prep_params.rd_io_cfg = &pp_req->rd_io_cfg[0];
	bl_prep_params.wr_io_cfg = &pp_req->wr_io_cfg[0];
	bl_prep_params.iommu_hdl = &hw_mgr->pp_iommu_hdl;
	bl_prep_params.cdm_iommu_hdl = &hw_mgr->pp_cdm_iommu_hdl;
	bl_prep_params.prepare = prepare_args;
	bl_prep_params.kmd_buf_info = &pp_req->kmd_cmd_buf_info;
	bl_prep_params.cdm_ops = ctx_data->cdm_ops;
	bl_prep_params.num_passes = pp_req->num_passes;
	bl_prep_params.striping_en = hw_mgr->device_cfg->striping_en;
	bl_prep_params.num_stripes = &pp_req->num_stripes[0];
	bl_prep_params.setting_chk_mask = &pp_req->setting_chk_mask[0];
	bl_prep_params.dev_intf = ctx_data->device_info->dev_intf[0];
	bl_prep_params.bus_rd_ctx_hdl = ctx_data->bus_rd_hdl;
	bl_prep_params.bus_wr_ctx_hdl = ctx_data->bus_wr_hdl;

	rc = cam_pp_build_cdm_packet(&bl_prep_params);
	if (rc)
		CAM_ERR(CAM_PP, "Failed to prep cdm packet req: %llu ctx: %s rc: %d",
			pp_req->request_id, ctx_data->ctx_id_string, rc);
	return rc;
}

static inline int __cam_pp_hw_mgr_allocate_cdm_cmd(
	struct cam_cdm_bl_request **cdm_cmd)
{
	*cdm_cmd = CAM_MEM_ZALLOC(((sizeof(struct cam_cdm_bl_request)) +
		((CAM_CTX_CFG_MAX - 1) * sizeof(struct cam_cdm_bl_cmd))), GFP_KERNEL);
	if (!(*cdm_cmd)) {
		CAM_ERR(CAM_PP, "Failed to allocate cdm bl memory");
		return -ENOMEM;
	}

	return 0;
}

static inline int __cam_pp_hw_mgr_allocate_for_passes(
	bool striping_en, uint32_t max_passes,
	uint32_t num_in_res, uint32_t num_out_res,
	struct cam_pp_hw_mgr_ctx_request *pp_req)
{
	int rc = 0, i;
	struct cam_pp_hw_io_config *wr_io_cfg, *rd_io_cfg;

	/* Allocate IO config arrays sized by queried port counts */
	pp_req->wr_io_cfg = CAM_MEM_ZALLOC_ARRAY(num_out_res,
		sizeof(*pp_req->wr_io_cfg), GFP_KERNEL);
	pp_req->rd_io_cfg = CAM_MEM_ZALLOC_ARRAY(num_in_res,
		sizeof(*pp_req->rd_io_cfg), GFP_KERNEL);
	if (!pp_req->wr_io_cfg || !pp_req->rd_io_cfg) {
		CAM_ERR(CAM_PP, "IO cfg array alloc failed on req: %llu",
			pp_req->request_id);
		CAM_MEM_FREE(pp_req->wr_io_cfg);
		CAM_MEM_FREE(pp_req->rd_io_cfg);
		return -ENOMEM;
	}

	for (i = 0; i < num_out_res; i++) {
		wr_io_cfg = &pp_req->wr_io_cfg[i];
		wr_io_cfg->io_buf = CAM_MEM_ALLOC(max_passes * sizeof(*wr_io_cfg->io_buf),
			GFP_KERNEL);
		wr_io_cfg->num_planes = CAM_MEM_ALLOC(max_passes * sizeof(*wr_io_cfg->num_planes),
			GFP_KERNEL);
		if (!wr_io_cfg->io_buf || !wr_io_cfg->num_planes) {
			CAM_ERR(CAM_PP, "Memory allocation for wr pass info failed on req: %llu",
				pp_req->request_id);
			rc = -ENOMEM;
			break;
		}
	}

	if (!rc) {
		for (i = 0; i < num_in_res; i++) {
			rd_io_cfg = &pp_req->rd_io_cfg[i];
			rd_io_cfg->io_buf = CAM_MEM_ALLOC(max_passes * sizeof(*rd_io_cfg->io_buf),
				GFP_KERNEL);
			rd_io_cfg->num_planes = CAM_MEM_ALLOC(
				max_passes * sizeof(*rd_io_cfg->num_planes), GFP_KERNEL);
			if (!rd_io_cfg->io_buf || !rd_io_cfg->num_planes) {
				CAM_ERR(CAM_PP,
					"Memory allocation for rd pass info failed on req: %llu",
					pp_req->request_id);
				rc = -ENOMEM;
				break;
			}
		}
	}

	if (!rc && striping_en) {
		pp_req->num_stripes = CAM_MEM_ALLOC(max_passes * sizeof(*pp_req->num_stripes),
			GFP_KERNEL);
		if (!pp_req->num_stripes) {
			CAM_ERR(CAM_PP, "Failed to allocate memory for striping on req: %llu",
				pp_req->request_id);
			rc = -ENOMEM;
		}
	}

	if (rc)
		__cam_pp_hw_mgr_free_pass_info(pp_req, num_in_res, num_out_res);

	return rc;
}

static int __cam_pp_hw_mgr_prepare_update(void *hw_mgr_priv,
	void *prepare_hw_update_args)
{
	int rc = 0, request_idx;
	struct cam_packet *packet = NULL;
	struct cam_pp_hw_mgr *hw_mgr = hw_mgr_priv;
	struct cam_hw_prepare_update_args *prepare_args =
		prepare_hw_update_args;
	struct cam_pp_hw_ctx_data *ctx_data = NULL;
	struct cam_pp_hw_mgr_ctx_request *pp_req;

	if ((!prepare_args) || (!hw_mgr) || (!prepare_args->packet)) {
		CAM_ERR(CAM_PP, "Invalid args: %p %p", prepare_args, hw_mgr);
		return -EINVAL;
	}

	ctx_data = prepare_args->ctxt_to_hw_map;
	if (!ctx_data) {
		CAM_ERR(CAM_PP, "Invalid ctx data %p", ctx_data);
		return -EINVAL;
	}

	mutex_lock(&hw_mgr->ctx_mutex[ctx_data->ctx_id]);
	if (ctx_data->ctx_state != CAM_PP_CTX_STATE_ACQUIRED) {
		CAM_ERR(CAM_PP, "ctx: %d not in acquired state: %d",
			ctx_data->ctx_id, ctx_data->ctx_state);
		rc = -EINVAL;
		mutex_unlock(&hw_mgr->ctx_mutex[ctx_data->ctx_id]);
		return rc;
	}

	packet = prepare_args->packet;
	rc = cam_packet_util_validate_packet(packet, prepare_args->remain_len);
	if (rc) {
		CAM_ERR(CAM_PP,
			"Req: %d packet validation failed ctx: %s rc: %d",
			packet->header.request_id, ctx_data->ctx_id_string, rc);
		goto unlock;
	}

	request_idx = find_first_zero_bit(ctx_data->bitmap, ctx_data->bits);
	if (request_idx >= hw_mgr->device_cfg->max_requests_per_stream
		|| request_idx < 0) {
		rc = -EAGAIN;
		CAM_ERR(CAM_PP,
			"Req: %d failed in finding free req ctx: %s rc: %d",
			packet->header.request_id, ctx_data->ctx_id_string, rc);
		goto unlock;
	}

	set_bit(request_idx, ctx_data->bitmap);
	ctx_data->req_list[request_idx] =
		CAM_MEM_ZALLOC(sizeof(struct cam_pp_hw_mgr_ctx_request), GFP_KERNEL);
	if (!ctx_data->req_list[request_idx]) {
		rc = -ENOMEM;
		CAM_ERR(CAM_PP,
			"Req: %d failed in allocating mem for req holder ctx: %s rc: %d",
			packet->header.request_id, ctx_data->ctx_id_string, rc);
		goto req_alloc_failed;
	}

	pp_req = ctx_data->req_list[request_idx];
	pp_req->request_id = packet->header.request_id;
	pp_req->list_entry_idx = request_idx;
	pp_req->config_meta = NULL;
	pp_req->merged_ip_fence = -1;
	INIT_LIST_HEAD(&pp_req->list);

	rc = __cam_pp_hw_mgr_allocate_for_passes(hw_mgr->device_cfg->striping_en,
		hw_mgr->device_cfg->max_passes_supported,
		ctx_data->device_info->caps.num_in_ports,
		ctx_data->device_info->caps.num_out_ports,
		pp_req);
	if (rc) {
		CAM_ERR(CAM_PP,
			"Failed to allocate res list on Req: %d for ctx: %s rc: %d",
			packet->header.request_id, ctx_data->ctx_id_string, rc);
		goto free_req_holder;
	}

	rc = __cam_pp_hw_mgr_pkt_validation(ctx_data->device_info,
		hw_mgr->device_cfg->max_passes_supported, packet, pp_req);
	if (rc) {
		CAM_ERR(CAM_PP,
			"Req: %d packet for pp validation failed ctx: %s rc: %d",
			packet->header.request_id, ctx_data->ctx_id_string, rc);
		goto free_req;
	}

	rc = cam_packet_util_process_patches(packet, prepare_args->buf_tracker,
		hw_mgr->pp_cdm_iommu_hdl.non_secure, hw_mgr->pp_cdm_iommu_hdl.secure,
		true, ctx_data->src_tbl, ctx_data->dst_tbl);
	if (rc) {
		CAM_ERR(CAM_PP,
			"Req: %d packet failed in patching ctx: %s rc: %d",
			packet->header.request_id, ctx_data->ctx_id_string, rc);
		goto free_req;
	}

	rc = cam_packet_util_get_kmd_buffer(packet, &pp_req->kmd_cmd_buf_info);
	if (rc) {
		CAM_ERR(CAM_PP,
			"Req: %d failed in getting kmd cmd buffer ctx: %s rc: %d",
			packet->header.request_id, ctx_data->ctx_id_string, rc);
		goto free_req;
	}

	rc = __cam_pp_hw_mgr_process_io_config(packet, prepare_args, ctx_data, pp_req);
	if (rc) {
		CAM_ERR(CAM_PP,
			"Req: %d failed in parsing io_cfg ctx: %s rc: %d",
			packet->header.request_id, ctx_data->ctx_id_string, rc);
		goto put_kmd_buf;
	}

	rc = __cam_pp_hw_mgr_process_cmd_buf_desc(packet, prepare_args, ctx_data, pp_req);
	if (rc) {
		CAM_ERR(CAM_PP,
			"Req: %d failed in parsing cmd buffer desc ctx: %s rc: %d",
			packet->header.request_id, ctx_data->ctx_id_string, rc);
		goto put_cmd_buf;
	}

	rc = __cam_pp_hw_mgr_prepare_cdm_packet(prepare_args, ctx_data, pp_req);
	if (rc)
		goto put_cmd_buf;

	rc = __cam_pp_hw_mgr_allocate_cdm_cmd(&pp_req->cdm_cmd);
	if (rc)
		goto put_cmd_buf;

	CAM_DBG(CAM_PP, "Req: %llu prepared for stream: %s",
		pp_req->request_id, ctx_data->ctx_id_string);

	INIT_LIST_HEAD(&pp_req->list);
	pp_req->state = CAM_PP_REQ_PREPARED_STATE;
	ctx_data->last_req_received_time = ktime_get();
	prepare_args->priv = pp_req;
	if (cam_presil_mode_enabled())
		pp_req->packet = packet;

	if (pp_req->config_meta) {
		cam_common_mem_free(pp_req->config_meta);
		pp_req->config_meta = NULL;
	}

	mutex_unlock(&hw_mgr->ctx_mutex[ctx_data->ctx_id]);
	return rc;
put_cmd_buf:
	if (pp_req->config_meta) {
		cam_common_mem_free(pp_req->config_meta);
		pp_req->config_meta = NULL;
	}
put_kmd_buf:
	cam_mem_put_cpu_buf(pp_req->kmd_cmd_buf_info.handle);
free_req:
	if (pp_req->merged_ip_fence > 0)
		cam_sync_destroy(pp_req->merged_ip_fence);
	__cam_pp_hw_mgr_free_pass_info(pp_req,
		ctx_data->device_info->caps.num_in_ports,
		ctx_data->device_info->caps.num_out_ports);
free_req_holder:
	CAM_MEM_FREE(ctx_data->req_list[request_idx]);
	ctx_data->req_list[request_idx] = NULL;
req_alloc_failed:
	clear_bit(request_idx, ctx_data->bitmap);
unlock:
	mutex_unlock(&hw_mgr->ctx_mutex[ctx_data->ctx_id]);
	return rc;
}

static int __cam_pp_hw_mgr_flush_req(
	struct cam_pp_hw_ctx_data *ctx_data,
	struct cam_hw_flush_args *flush_args)
{
	int rc = -EINVAL;
	struct cam_pp_hw_mgr *hw_mgr = ctx_data->hw_mgr_priv;
	struct cam_pp_hw_mgr_ctx_request *pp_req = flush_args->flush_req_pending[0];
	int64_t request_id = pp_req->request_id;

	for (int i = 0; i < hw_mgr->device_cfg->max_requests_per_stream; i++) {
		if (!ctx_data->req_list[i])
			continue;

		if (ctx_data->req_list[i]->request_id != request_id)
			continue;

		if (ctx_data->req_list[i]->state > CAM_PP_REQ_PREPARED_STATE) {
			CAM_ERR(CAM_PP, "%s req: %llu already applied cannot cancel",
				ctx_data->ctx_id_string, request_id);
			return -EPERM;
		}

		__cam_pp_hw_mgr_cleanup_req(ctx_data->req_list[i], ctx_data);
		rc = 0;
		CAM_DBG(CAM_PP, "%s req: %llu canceled successfully",
			ctx_data->ctx_id_string, request_id);
		break;
	}

	return rc;
}

static int __cam_pp_hw_mgr_flush_all_locked(
	struct cam_pp_hw_ctx_data *ctx_data,
	struct cam_hw_flush_args *flush_args)
{
	int rc;
	struct cam_pp_hw_mgr *hw_mgr = ctx_data->hw_mgr_priv;
	struct cam_pp_hw_device_info *device_info = ctx_data->device_info;

	rc = cam_cdm_flush_hw(ctx_data->cdm_handle);
	if (rc)
		CAM_ERR(CAM_PP, "%s cdm flush failed with rc: %d",
			ctx_data->ctx_id_string, rc);

	rc = device_info->dev_intf[0]->hw_intf->hw_ops.reset(
		device_info->dev_intf[0]->hw_intf->hw_priv, NULL, 0x0);
	if (rc)
		CAM_ERR(CAM_PP, "%s device reset failed with rc: %d",
			ctx_data->ctx_id_string, rc);

	for (int i = 0; i < hw_mgr->device_cfg->max_requests_per_stream; i++) {
		if (!ctx_data->req_list[i])
			continue;

		__cam_pp_hw_mgr_cleanup_req(ctx_data->req_list[i], ctx_data);
	}

	return rc;
}

static void __cam_pp_hw_mgr_flush_dump(
	const char *ctx_id_string,
	struct cam_hw_flush_args *flush_args)
{
	struct cam_pp_hw_mgr_ctx_request *pp_req;

	for (int i = 0; i < flush_args->num_req_active; i++) {
		pp_req = flush_args->flush_req_active[i];
		CAM_DBG(CAM_PP, "Flushing active request %llu in ctx %s",
			pp_req->request_id, ctx_id_string);
	}

	for (int i = 0; i < flush_args->num_req_pending; i++) {
		pp_req = flush_args->flush_req_pending[i];
		CAM_DBG(CAM_PP, "Flushing pending request %llu in ctx %s",
			pp_req->request_id, ctx_id_string);
	}
}

static int __cam_pp_hw_mgr_flush(void *hw_priv, void *hw_flush_args)
{
	int rc;
	struct cam_hw_flush_args *flush_args = hw_flush_args;
	struct cam_pp_hw_ctx_data *ctx_data;
	struct cam_pp_hw_mgr *hw_mgr = hw_priv;

	if ((!hw_priv) || (!hw_flush_args)) {
		CAM_ERR(CAM_PP,
			"Invalid input params hw_priv: %pK flush_args: %pK",
			hw_priv, hw_flush_args);
		return -EINVAL;
	}

	ctx_data = flush_args->ctxt_to_hw_map;
	if (!ctx_data) {
		CAM_ERR(CAM_PP, "Invalid ctx ptr: %pK", ctx_data);
		return -EINVAL;
	}

	ctx_data->last_flush_req = flush_args->last_flush_req;
	CAM_DBG(CAM_PP, "%s flush_type: %u last_flush: %llu",
		ctx_data->ctx_id_string, flush_args->flush_type,
		ctx_data->last_flush_req);

	mutex_lock(&hw_mgr->ctx_mutex[ctx_data->ctx_id]);
	switch (flush_args->flush_type) {
	case CAM_FLUSH_TYPE_ALL:
		__cam_pp_hw_mgr_flush_dump(ctx_data->ctx_id_string, flush_args);
		rc = __cam_pp_hw_mgr_flush_all_locked(ctx_data, flush_args);
		break;
	case CAM_FLUSH_TYPE_REQ:
		rc = __cam_pp_hw_mgr_flush_req(ctx_data, flush_args);
		break;
	default:
		CAM_ERR(CAM_PP, "Flush type: %u not supported", flush_args->flush_type);
		rc = -EINVAL;
		break;
	}
	mutex_unlock(&hw_mgr->ctx_mutex[ctx_data->ctx_id]);
	return rc;
}

static int __cam_pp_hw_mgr_release_ctx_locked(
	struct cam_pp_hw_mgr *hw_mgr,
	struct cam_pp_hw_ctx_data *ctx_data)
{
	int rc;

	ctx_data->ctx_state = CAM_PP_CTX_STATE_RELEASE;
	rc = __cam_pp_hw_mgr_release_hw(ctx_data);
	if (rc)
		CAM_WARN(CAM_PP, "Release HW failed on ctx: %s",
			ctx_data->ctx_id_string);

	rc = cam_cdm_stream_off(ctx_data->cdm_handle);
	if (rc)
		CAM_WARN(CAM_PP, "CDM stream failed on ctx: %s",
			ctx_data->ctx_id_string);

	rc = cam_cdm_release(ctx_data->cdm_handle);
	if (rc)
		CAM_WARN(CAM_PP, "CDM release failed on ctx: %s",
			ctx_data->ctx_id_string);

	__cam_pp_hw_mgr_ctx_remove_bw(hw_mgr, ctx_data);
	for (int i = 0; i < hw_mgr->device_cfg->max_requests_per_stream; i++) {
		if (!ctx_data->req_list[i])
			continue;

		__cam_pp_hw_mgr_cleanup_req(ctx_data->req_list[i], ctx_data);
	}
	__cam_pp_ctx_req_timer_stop(ctx_data);
	ctx_data->device_info->active_ctx_dev_count--;
	/* Remove stream's vote from total dev vote */
	ctx_data->device_info->dev_clk_bw_info[0].accum_base_clk -=
		ctx_data->ctx_clk_bw_info.ctx_base_clk;

	CAM_DBG(CAM_PP, "%s stream released",
		ctx_data->ctx_id_string);
	__cam_pp_hw_mgr_put_ctx(hw_mgr, ctx_data->ctx_id);

	return rc;
}

static int __cam_pp_hw_mgr_release(void *hw_mgr_priv,
	void *release_hw_args)
{
	int rc = 0, hw_dev_type, ctx_id;
	struct cam_hw_release_args *release_hw = release_hw_args;
	struct cam_pp_hw_mgr *hw_mgr = hw_mgr_priv;
	struct cam_pp_hw_ctx_data *ctx_data = NULL;

	if (!release_hw || !hw_mgr) {
		CAM_ERR(CAM_PP, "Invalid args: %pK %pK", release_hw, hw_mgr);
		return -EINVAL;
	}

	ctx_data = release_hw->ctxt_to_hw_map;
	if (!ctx_data) {
		CAM_ERR(CAM_ICP, "Invalid ctx data %pK", ctx_data);
		return -EINVAL;
	}

	ctx_id = ctx_data->ctx_id;
	mutex_lock(&hw_mgr->hw_mgr_mutex);
	mutex_lock(&hw_mgr->ctx_mutex[ctx_id]);
	if (ctx_data->ctx_state != CAM_PP_CTX_STATE_ACQUIRED) {
		CAM_WARN(CAM_PP,
			"%s: is not in acquired state, failed to release",
			ctx_data->ctx_id_string);
		mutex_unlock(&hw_mgr->ctx_mutex[ctx_id]);
		mutex_unlock(&hw_mgr->hw_mgr_mutex);
		return -EINVAL;
	}

	CAM_DBG(CAM_PP, "%s stream released", ctx_data->ctx_id_string);
	hw_dev_type	= ctx_data->device_info->hw_dev_type;
	__cam_pp_hw_mgr_release_ctx_locked(hw_mgr, ctx_data);
	mutex_unlock(&hw_mgr->ctx_mutex[ctx_id]);

	if (!hw_mgr->device_info[hw_dev_type].active_ctx_dev_count) {
		__cam_pp_hw_mgr_reset_dev_clk_info(
			&hw_mgr->device_info[hw_dev_type]);
		__cam_pp_hw_mgr_set_irq_cb(false, hw_mgr, &hw_mgr->device_info[hw_dev_type]);
		__cam_pp_hw_mgr_deinitialize_hw(&hw_mgr->device_info[hw_dev_type]);
		__cam_pp_device_timer_stop(&hw_mgr->device_info[hw_dev_type]);
	}
	mutex_unlock(&hw_mgr->hw_mgr_mutex);
	return rc;
}

static int __cam_pp_hw_mgr_populate_ctx_data(
	struct cam_hw_acquire_args *args,
	struct cam_pp_acquire_dev_info *acquire_dev_info,
	struct cam_pp_hw_ctx_data *ctx_data)
{
	/* user ptr not to be modified for correctness */
	const void __user *acquire_info = (const void __user *)args->acquire_info;
	const struct cam_pp_out_res_info __user *out_port;
	const struct cam_pp_in_res_info __user *in_port;
	uint32_t max_in_ports = ctx_data->device_info->caps.num_in_ports;
	uint32_t max_out_ports = ctx_data->device_info->caps.num_out_ports;
	bool valid_res;

	ctx_data->acq_inputs.nrt_stripes_arb =
		acquire_dev_info->nrt_stripes_for_arb;
	ctx_data->acq_inputs.stream_mode = acquire_dev_info->stream_mode;
	ctx_data->acq_inputs.feature_flag = acquire_dev_info->feature_flag;
	ctx_data->acq_inputs.batch_size = acquire_dev_info->batch_size;
	ctx_data->stream_type = acquire_dev_info->stream_type;

	if (acquire_dev_info->num_in_res) {
		ctx_data->in_res = CAM_MEM_ZALLOC_ARRAY(max_in_ports,
			sizeof(struct cam_pp_in_res_info), GFP_KERNEL);
		if (!ctx_data->in_res)
			return -ENOMEM;

		in_port = (const struct cam_pp_in_res_info __user *)
			(acquire_info + acquire_dev_info->in_res_offset);

		/*
		 * Scatter each resource to its client-index slot so that
		 * in_res[res_type - in_base] is always the correct entry.
		 * This handles non-contiguous client sets
		 */
		ctx_data->num_in_res = acquire_dev_info->num_in_res;
		for (int i = 0; i < acquire_dev_info->num_in_res; i++) {
			struct cam_pp_in_res_info entry;
			int idx;

			if (copy_from_user(&entry, &in_port[i], sizeof(entry))) {
				CAM_ERR(CAM_PP, "Failed in copying input port config");
				return -EFAULT;
			}

			valid_res = __cam_pp_hw_mgr_is_valid_port(
				ctx_data->device_info->caps.in_base,
				ctx_data->device_info->caps.valid_in_res_mask,
				entry.res_type);

			if (!valid_res) {
				CAM_ERR(CAM_PP, "Unsupported in res_type: %u ctx: %s",
					entry.res_type, ctx_data->ctx_id_string);
				return -EINVAL;
			}

			idx = entry.res_type - ctx_data->device_info->caps.in_base;
			ctx_data->in_res[idx] = entry;

			CAM_DBG(CAM_PP,
				"IN res info -- res_type: %u format: %u width: %u height: %u pix_align: %u unpacker: %u max_stripe_size: %u fps: %u",
				entry.res_type, entry.format,
				entry.width, entry.height,
				entry.pix_alignment, entry.unpacker_format,
				entry.max_stripe_size, entry.fps);
		}
	}

	if (acquire_dev_info->num_out_res) {
		ctx_data->out_res = CAM_MEM_ZALLOC_ARRAY(max_out_ports,
			sizeof(struct cam_pp_out_res_info), GFP_KERNEL);
		if (!ctx_data->out_res)
			return -ENOMEM;

		out_port = (const struct cam_pp_out_res_info __user *)
			(acquire_info + acquire_dev_info->out_res_offset);

		/*
		 * Scatter each resource to its client-index slot so that
		 * out_res[res_type - out_base] is always the correct entry.
		 */
		ctx_data->num_out_res = acquire_dev_info->num_out_res;
		for (int i = 0; i < acquire_dev_info->num_out_res; i++) {
			struct cam_pp_out_res_info entry;
			int idx;

			if (copy_from_user(&entry, &out_port[i], sizeof(entry))) {
				CAM_ERR(CAM_PP, "Failed in copying output port config");
				return -EFAULT;
			}

			valid_res = __cam_pp_hw_mgr_is_valid_port(
				ctx_data->device_info->caps.out_base,
				ctx_data->device_info->caps.valid_out_res_mask,
				entry.res_type);

			if (!valid_res) {
				CAM_ERR(CAM_PP, "Unsupported out res_type: %u ctx: %s",
					entry.res_type, ctx_data->ctx_id_string);
				return -EINVAL;
			}

			idx = entry.res_type - ctx_data->device_info->caps.out_base;
			ctx_data->out_res[idx] = entry;

			CAM_DBG(CAM_PP,
				"OUT res info -- res_type: %u format: %u width: %u height: %u pix_align: %u unpacker: %u pattern: %u period: %u",
				entry.res_type, entry.format,
				entry.width, entry.height,
				entry.alignment, entry.packer_format,
				entry.subsample_pattern,
				entry.subsample_period);
		}
	}

	CAM_DBG(CAM_PP,
		"%s nrt_stripes_arb: %u stream_mode: %u feature_flag: %u batch_size: %u",
		ctx_data->ctx_id_string, ctx_data->acq_inputs.nrt_stripes_arb,
		ctx_data->acq_inputs.stream_mode, ctx_data->acq_inputs.feature_flag,
		ctx_data->acq_inputs.batch_size);

	return 0;
}

static int __cam_pp_hw_mgr_acquire(void *hw_mgr_priv,
	void *acquire_hw_args)
{
	struct cam_hw_acquire_args *args = acquire_hw_args;
	struct cam_pp_hw_mgr *hw_mgr = hw_mgr_priv;
	struct cam_pp_acquire_dev_info acquire_dev_info = {0};
	int rc = 0, bitmap_size, ctx_id, cdm_priority;
	struct cam_pp_hw_ctx_data *ctx_data;
	struct cam_cdm_acquire_data cdm_acquire = {0};
	enum cam_pp_hw_type hw_dev_type;

	if ((!hw_mgr_priv) || (!acquire_hw_args) || (!args->event_cb)) {
		CAM_ERR(CAM_PP, "Invalid params: %pK %pK %pK", hw_mgr_priv,
			acquire_hw_args, args->event_cb);
		return -EINVAL;
	}

	mutex_lock(&hw_mgr->hw_mgr_mutex);
	ctx_id = __cam_pp_hw_mgr_allocate_ctx(hw_mgr);
	if (ctx_id < 0)
		goto end;

	rc = __cam_pp_get_ctx_acquire_info(hw_mgr, args, &acquire_dev_info);
	if (rc)
		goto free_ctx;

	mutex_lock(&hw_mgr->ctx_mutex[ctx_id]);
	ctx_data = hw_mgr->ctx_data[ctx_id];
	ctx_data->context_priv = args->context_data;
	ctx_data->hw_mgr_priv = hw_mgr_priv;
	ctx_data->ctxt_event_cb = args->event_cb;
	args->ctxt_to_hw_map = ctx_data;
	args->hw_mgr_ctx_id = ctx_data->ctx_id;

	hw_dev_type = __cam_pp_get_process_hw_stream_type(acquire_dev_info.device_type,
		acquire_dev_info.stream_type, &cdm_priority, &ctx_data->frame_timeout);
	if (hw_dev_type < 0) {
		CAM_ERR(CAM_PP, "Invalid device type picked for stream type: %u",
			acquire_dev_info.stream_type);
		rc = -EINVAL;
		goto get_dev_type_failed;
	}

	scnprintf(ctx_data->ctx_id_string, sizeof(ctx_data->ctx_id_string),
		"%s_%s_core_ctx[%d]_hwmgr_ctx[%d]",
		hw_mgr->device_cfg->name,
		__cam_pp_hw_dev_type_to_name(acquire_dev_info.stream_type),
		args->ctx_id, ctx_data->ctx_id);

	ctx_data->device_info = &hw_mgr->device_info[hw_dev_type];

	memcpy(cdm_acquire.identifier, hw_mgr->device_cfg->name, strlen(hw_mgr->device_cfg->name));
	cdm_acquire.cell_index = 0;
	cdm_acquire.handle = 0;
	cdm_acquire.priority = cdm_priority;
	cdm_acquire.userdata = ctx_data;
	cdm_acquire.cam_cdm_callback = __cam_pp_hw_mgr_cdm_callback;
	cdm_acquire.id = CAM_CDM_VIRTUAL;
	cdm_acquire.base_array_cnt = 1;
	cdm_acquire.base_array[0] =
		hw_mgr->device_info[hw_dev_type].cdm_reg_map[0];

	rc = cam_cdm_acquire(&cdm_acquire);
	if (rc) {
		CAM_ERR(CAM_PP,
			"Failed to acquire cdm for stream_type: %u priority: %d ctx: %s rc: %d",
			acquire_dev_info.stream_type, cdm_priority, ctx_data->ctx_id_string, rc);
		goto get_dev_type_failed;
	}

	ctx_data->cdm_handle = cdm_acquire.handle;
	ctx_data->cdm_ops = cdm_acquire.ops;

	rc = cam_cdm_stream_on(ctx_data->cdm_handle);
	if (rc) {
		CAM_ERR(CAM_PP, "Failed to streamon cdm for ctx: %s rc: %d",
			ctx_data->ctx_id_string, rc);
		goto cdm_streamon_failed;
	}

	CAM_DBG(CAM_PP, "%s cdm: 0x%x streamed on with priority: %u",
		ctx_data->ctx_id_string, cdm_priority);

	bitmap_size = BITS_TO_LONGS(hw_mgr->device_cfg->max_requests_per_stream) * sizeof(long);
	ctx_data->bitmap = CAM_MEM_ZALLOC(bitmap_size, GFP_KERNEL);
	if (!ctx_data->bitmap) {
		CAM_ERR(CAM_PP,
			"Failed to allocate stream bitmap for frame tracking for ctx: %s",
			ctx_data->ctx_id_string);
			rc = -ENOMEM;
		goto bitmap_alloc_failed;
	}

	ctx_data->bits = bitmap_size * BITS_PER_BYTE;

	/* Save acquire params in ctx data */
	rc = __cam_pp_hw_mgr_populate_ctx_data(args, &acquire_dev_info, ctx_data);
	if (rc)
		goto acquire_populate_failed;

	rc = __cam_pp_hw_mgr_acquire_hw(ctx_data);
	if (rc)
		goto acquire_cmd_failed;

	if (!ctx_data->device_info->active_ctx_dev_count) {
		rc = __cam_pp_hw_mgr_initialize_hw(ctx_data->device_info);
		if (rc)
			goto hw_init_failed;

		rc = __cam_pp_hw_mgr_set_irq_cb(true, hw_mgr, ctx_data->device_info);
		if (rc) {
			__cam_pp_hw_mgr_deinitialize_hw(ctx_data->device_info);
			goto hw_init_failed;
		}

		__cam_pp_hw_mgr_clk_info_init(ctx_data);
	}

	rc = cam_packet_util_get_unique_tbl(&ctx_data->src_tbl, &ctx_data->dst_tbl);
	if (rc)
		goto get_patch_tbl_failed;

	ctx_data->req_list = CAM_MEM_ZALLOC_ARRAY(
		hw_mgr->device_cfg->max_requests_per_stream,
		sizeof(*ctx_data->req_list), GFP_KERNEL);
	if (!ctx_data->req_list) {
		rc = -ENOMEM;
		CAM_ERR(CAM_PP, "Failed to allocate request list for ctx: %s",
			ctx_data->ctx_id_string);
		goto req_alloc_failed;
	}

	__cam_pp_ctx_req_timer_start(ctx_data);
	__cam_pp_hw_mgr_ctx_clk_info_init(ctx_data);
	__cam_pp_device_timer_start(hw_mgr, ctx_data->device_info);

	INIT_LIST_HEAD(&ctx_data->active_req_list);
	init_completion(&ctx_data->requeue_complete);
	atomic_set(&ctx_data->requeue_in_progress, 0);

	ctx_data->device_info->active_ctx_dev_count++;
	ctx_data->ctx_state = CAM_PP_CTX_STATE_ACQUIRED;

	CAM_DBG(CAM_PP, "%s acquired successfully", ctx_data->ctx_id_string);

	mutex_unlock(&hw_mgr->ctx_mutex[ctx_id]);
	mutex_unlock(&hw_mgr->hw_mgr_mutex);
	return 0;

req_alloc_failed:
get_patch_tbl_failed:
	if (ctx_data->device_info->active_ctx_dev_count) {
		__cam_pp_hw_mgr_set_irq_cb(false, hw_mgr, ctx_data->device_info);
		__cam_pp_hw_mgr_deinitialize_hw(ctx_data->device_info);
	}
hw_init_failed:
	__cam_pp_hw_mgr_release_hw(ctx_data);
acquire_populate_failed:
acquire_cmd_failed:
	CAM_MEM_FREE(ctx_data->bitmap);
bitmap_alloc_failed:
	cam_cdm_stream_off(ctx_data->cdm_handle);
cdm_streamon_failed:
	cam_cdm_release(ctx_data->cdm_handle);
get_dev_type_failed:
	mutex_unlock(&hw_mgr->ctx_mutex[ctx_id]);
free_ctx:
	__cam_pp_hw_mgr_put_ctx(hw_mgr, ctx_id);
end:
	mutex_unlock(&hw_mgr->hw_mgr_mutex);
	return rc;
}

static inline int __cam_pp_hw_mgr_translate_dev_type(
	enum cam_pp_hw_type hw_type)
{
	if (hw_type == CAM_PP_HW_TYPE_DEFAULT)
		return CAM_PP_CUSTOM_DEV_TYPE;

	return CAM_PP_UNKNOWN_DEV_TYPE;
}

static int __cam_pp_hw_mgr_handle_query_blob(void *user_data,
	uint32_t type, uint32_t size, uint8_t *data)
{
	int rc = 0;
	struct cam_pp_hw_mgr *hw_mgr;

	if (!user_data)
		return -EINVAL;

	hw_mgr = (struct cam_pp_hw_mgr *)user_data;

	switch (type) {
	case CAM_PP_GENERIC_QUERY_BLOB: {
		struct cam_pp_query_caps *query;

		if (size < sizeof(struct cam_pp_query_caps)) {
			CAM_ERR(CAM_PP,
				"Invalid size for query blob type: %d size: %u actual: %u",
				type, size, sizeof(struct cam_pp_query_caps));
			return -EINVAL;
		}

		query = (struct cam_pp_query_caps *)data;
		query->cdm_iommu_handle.non_secure = hw_mgr->pp_cdm_iommu_hdl.non_secure;
		query->cdm_iommu_handle.secure = hw_mgr->pp_cdm_iommu_hdl.secure;
		query->dev_iommu_handle.non_secure = hw_mgr->pp_iommu_hdl.non_secure;
		query->dev_iommu_handle.secure = hw_mgr->pp_iommu_hdl.secure;
		query->num_hws = hweight32(hw_mgr->hw_capability_mask);
		for (int i = 0, j = 0; i < CAM_PP_HW_TYPE_MAX; i++) {
			if (!hw_mgr->device_info[i].num_devices)
				continue;

			query->hw_info[j].hw_version = 0x0;
			query->hw_info[j].num_instances = hw_mgr->device_info[i].num_devices;
			query->hw_info[j].hw_dev_type = __cam_pp_hw_mgr_translate_dev_type(
				hw_mgr->device_info[i].hw_dev_type);
			CAM_DBG(CAM_PP, "%d version: 0x%x num_instances: %u dev_type: %u",
				j, query->hw_info[j].hw_version, query->hw_info[j].num_instances,
				query->hw_info[j].hw_dev_type);
			j++;
		}
		CAM_DBG(CAM_PP,
			"Generic query blob processed iommu_hdl: 0x%x cdm_iommu_hdl: 0x%x",
			query->dev_iommu_handle.non_secure, query->cdm_iommu_handle.non_secure);
	}
		break;
	default:
		CAM_WARN(CAM_PP, "Query blob type: %u not supported", type);
		rc = -EINVAL;
		break;
	}

	return rc;
}

static int __cam_pp_hw_mgr_get_hw_caps(
	void *hw_mgr_priv, void *query_blob_cmd)
{
	int rc;
	struct cam_pp_hw_mgr *hw_mgr = hw_mgr_priv;
	struct cam_query_caps_blob_cmd *query_blob;

	if (!hw_mgr || !query_blob_cmd)
		return -EINVAL;

	query_blob = (struct cam_query_caps_blob_cmd *)query_blob_cmd;

	rc = cam_packet_util_process_generic_blob(
		query_blob->blob_size, query_blob->query_blob,
		__cam_pp_hw_mgr_handle_query_blob, (void *)hw_mgr);

	return rc;
}

#ifdef CONFIG_CAM_TEST_IRQ_LINE
static int __cam_pp_hw_mgr_test_irq_line(struct cam_pp_hw_mgr *hw_mgr)
{
	int rc = 0, idx;
	uint32_t hw_cap_mask = hw_mgr->hw_capability_mask;
	struct cam_pp_hw_device_info *device_info;
	struct cam_hw_intf *pp_dev_intf;

	/* Iterate through all capability bits set in hw_cap_mask */
	while (hw_cap_mask) {
		/* Find first set bit (0-based index) */
		idx = ffs(hw_cap_mask) - 1;

		device_info = &hw_mgr->device_info[idx];
		for (int i = 0; i < device_info->num_devices; i++) {
			pp_dev_intf = device_info->dev_intf[i]->hw_intf;
			if (!pp_dev_intf)
				continue;

			rc = pp_dev_intf->hw_ops.test_irq_line(pp_dev_intf->hw_priv);
			if (rc) {
				CAM_ERR(CAM_PP,
					"Failed to verify IRQ line for dev_type: %d idx: %d",
					device_info->hw_dev_type, idx);
				return rc;
			}
		}
		/* Clear the processed bit */
		hw_cap_mask &= (hw_cap_mask - 1);

	}
	CAM_INFO(CAM_PP, "Successfully verified IRQ lines");
	return rc;
}
#else
static int __cam_pp_hw_mgr_test_irq_line(struct cam_pp_hw_mgr *hw_mgr)
{
	CAM_ERR(CAM_PP, "IRQ line verification disabled");
	return -EPERM;
}
#endif

#if (defined(CONFIG_CAM_TEST_IRQ_LINE) && defined(CONFIG_CAM_TEST_IRQ_LINE_AT_PROBE))
static int __cam_pp_hw_mgr_test_irq_line_at_probe(struct cam_pp_hw_mgr *hw_mgr)
{
	return __cam_pp_hw_mgr_test_irq_line(hw_mgr);
}
#else
static int __cam_pp_hw_mgr_test_irq_line_at_probe(struct cam_pp_hw_mgr *hw_mgr)
{
	return 0;
}
#endif

static int __cam_pp_hw_mgr_set_irq_line_test(void *data, u64 val)
{
	__cam_pp_hw_mgr_test_irq_line(data);
	return 0;
}

static int __cam_pp_hw_mgr_get_irq_line_test(void *data, u64 *val)
{
	return 0;
}

DEFINE_SIMPLE_ATTRIBUTE(__cam_pp_hw_mgr_irq_line_test,
	__cam_pp_hw_mgr_get_irq_line_test,
	__cam_pp_hw_mgr_set_irq_line_test, "%08llu");

static int __cam_pp_hw_mgr_create_debugfs(
	struct cam_pp_hw_mgr *hw_mgr)
{
	int rc = 0;
	struct dentry *dbgfileptr = NULL;

	if (!cam_debugfs_available())
		return 0;

	rc = cam_debugfs_create_subdir("pp", &dbgfileptr);
	if (rc) {
		CAM_ERR(CAM_PP, "Could not create debugfs directory");
		rc = -ENOENT;
		goto end;
	}

	hw_mgr->dentry = dbgfileptr;
	debugfs_create_file("test_irq_line", 0644, hw_mgr->dentry,
		hw_mgr, &__cam_pp_hw_mgr_irq_line_test);

end:
	return rc;
}


static int __cam_pp_hw_mgr_create_worker_util(
	struct cam_pp_hw_mgr *hw_mgr, const char *worker_name,
	int num_tasks, int flags, int usage_irq, size_t payload_size,
	void **work_ptr, void **worker_ptr)
{
	char worker_id[32];
	struct cam_worker_wrapper_init_args args = {0};
	int rc;

	scnprintf(worker_id, sizeof(worker_id), "%s_%s", hw_mgr->device_cfg->name, worker_name);
	args.name = worker_id;
	args.num_tasks = num_tasks;
	args.max_active = 0;
	args.in_irq = usage_irq;
	args.flag = flags;
	args.priv_data = NULL;
	args.index = 0;
	args.worker_ctx_priv = worker_ptr;

	rc = cam_worker_wrapper_init(&args, WORKER_CLASS_NRT);
	if (rc)
		return rc;

	*work_ptr = CAM_MEM_ZALLOC_ARRAY(num_tasks, payload_size, GFP_KERNEL);
	if (!*work_ptr) {
		cam_worker_wrapper_deinit(*worker_ptr);
		return -ENOMEM;
	}

	CAM_DBG(CAM_PP,
		"%s for num_tasks: %u initialized with payload_size: %zu flags: %d usage_irq: %d",
		worker_id, num_tasks, payload_size, flags, usage_irq);

	return 0;
}


static int __cam_pp_hw_mgr_create_workers(
	struct cam_pp_hw_mgr *hw_mgr)
{
	int rc, num_tasks = 0;

	num_tasks = CAM_PP_WORKER_NUM_TASK_MAX;
	rc = __cam_pp_hw_mgr_create_worker_util(hw_mgr, "pp_request_worker",
		num_tasks, 0, WORKER_USAGE_NON_IRQ, sizeof(struct cam_pp_request_work_data),
		(void **)&hw_mgr->request_work, &hw_mgr->request_worker);
	if (rc)
		return rc;

	/* Bind payload for request worker */
	for (int i = 0; i < num_tasks; i++)
		cam_worker_wrapper_payload_bind(hw_mgr->request_worker,
			&hw_mgr->request_work[i], i);

	rc = __cam_pp_hw_mgr_create_worker_util(hw_mgr, "pp_irq_bh_worker",
		num_tasks, (CAM_WORKER_FLAG_HIGHPRI | CAM_WORKER_FLAG_SERIAL),
		WORKER_USAGE_IRQ, sizeof(struct cam_pp_irq_bh_work_data),
		(void **)&hw_mgr->irq_bh_work, &hw_mgr->irq_bh_worker);
	if (rc)
		goto cleanup_request_worker;

	/* Bind payload for irq bh worker */
	for (int i = 0; i < num_tasks; i++)
		cam_worker_wrapper_payload_bind(hw_mgr->irq_bh_worker,
			&hw_mgr->irq_bh_work[i], i);

	num_tasks = CAM_PP_WORKER_NUM_TASK_MIN;
	rc = __cam_pp_hw_mgr_create_worker_util(hw_mgr, "pp_idle_monitor_worker",
		num_tasks, 0, WORKER_USAGE_NON_IRQ,
		sizeof(struct cam_pp_idle_monitor_work_data),
		(void **)&hw_mgr->idle_monitor_work, &hw_mgr->idle_monitor_worker);
	if (rc)
		goto cleanup_irqbh_worker;

	/* Bind payload for idle monitor worker */
	for (int i = 0; i < num_tasks; i++)
		cam_worker_wrapper_payload_bind(hw_mgr->idle_monitor_worker,
			&hw_mgr->idle_monitor_work[i], i);

	return 0;

cleanup_irqbh_worker:
	CAM_MEM_FREE(hw_mgr->irq_bh_work);
	cam_worker_wrapper_deinit(hw_mgr->irq_bh_worker);
cleanup_request_worker:
	CAM_MEM_FREE(hw_mgr->request_work);
	cam_worker_wrapper_deinit(hw_mgr->request_worker);

	return rc;
}

static inline void __cam_pp_hw_mgr_destroy_workers(
	struct cam_pp_hw_mgr *hw_mgr)
{
	cam_worker_wrapper_deinit(hw_mgr->request_worker);
	cam_worker_wrapper_deinit(hw_mgr->idle_monitor_worker);
	cam_worker_wrapper_deinit(hw_mgr->irq_bh_worker);

	CAM_MEM_FREE(hw_mgr->request_work);
	CAM_MEM_FREE(hw_mgr->idle_monitor_work);
	CAM_MEM_FREE(hw_mgr->irq_bh_work);
}

static void __cam_pp_hw_mgr_deinitialize_devices(
	struct cam_pp_hw_mgr *hw_mgr)
{
	int32_t idx, rc;

	while (hw_mgr->hw_capability_mask) {
		idx = ffs(hw_mgr->hw_capability_mask) - 1;

		rc = cam_common_dcvs_deregister_device(hw_mgr->device_info[idx].dcvs_dev_hdl);
		if (rc)
			CAM_WARN(CAM_PP,
				"Failed to deregister dcvs for device_type: %d on hw_mgr: %s rc: %d",
				hw_mgr->device_info[idx].hw_dev_type, hw_mgr->device_cfg->name, rc);

		CAM_MEM_FREE(hw_mgr->device_info[idx].cdm_reg_map);
		CAM_MEM_FREE(hw_mgr->device_info[idx].dev_clk_bw_info);
		CAM_MEM_FREE(hw_mgr->device_info[idx].dev_intf);
		hw_mgr->hw_capability_mask &= (hw_mgr->hw_capability_mask - 1);
	}
}

static int __cam_pp_hw_mgr_initialize_for_dcvs(
	const struct cam_pp_subdev_cfg *device_cfg,
	struct cam_hw_soc_info *soc_info)
{
	struct cam_common_dcvs_init_info dcvs_init_info = {0};

	dcvs_init_info.soc_info = soc_info;
	dcvs_init_info.max_pending_rt_req =  device_cfg->dcvs_params.max_pending_rt_req;
	dcvs_init_info.max_pending_nrt_req = device_cfg->dcvs_params.max_pending_nrt_req;
	dcvs_init_info.max_pending_srt_req = device_cfg->dcvs_params.max_pending_srt_req;
	dcvs_init_info.overclocking_threshold = device_cfg->dcvs_params.overclocking_threshold;
	dcvs_init_info.scaling_policy_type = device_cfg->dcvs_params.scaling_type;

	CAM_DBG(CAM_PP,
		"%s DCVS init dev: %s max_pending_req[rt: %u nrt: %u srt: %u] overclk_thresh: %u scaling_policy: %d",
		device_cfg->name, soc_info->dev_name, dcvs_init_info.max_pending_rt_req,
		dcvs_init_info.max_pending_nrt_req, dcvs_init_info.max_pending_srt_req,
		dcvs_init_info.overclocking_threshold, dcvs_init_info.scaling_policy_type);

	return cam_common_dcvs_register_device(&dcvs_init_info);
}

static int __cam_pp_hw_mgr_initialize_devices(struct device_node *np,
	struct cam_pp_hw_mgr *hw_mgr)
{
	int rc = 0, i, dev_type;
	uint32_t num;
	struct cam_hw_info *pp_device;
	struct cam_hw_soc_info *soc_info;
	struct cam_hw_intf *pp_dev_intf;

	rc = of_property_read_u32(np, "num-cpp", &num);
	if (!rc) {
		dev_type = CAM_PP_HW_TYPE_DEFAULT;
		hw_mgr->hw_capability_mask |= BIT(dev_type);
		hw_mgr->device_info[dev_type].num_devices = num;
		hw_mgr->device_info[dev_type].hw_dev_type = dev_type;
		hw_mgr->device_info[dev_type].dev_intf =
			CAM_MEM_ZALLOC_ARRAY(num, sizeof(struct cam_pp_hw_intf_data *),
			GFP_KERNEL);
		if (!hw_mgr->device_info[dev_type].dev_intf)
			return -ENOMEM;

		hw_mgr->device_info[dev_type].dev_clk_bw_info =
			CAM_MEM_ZALLOC_ARRAY(num, sizeof(struct cam_pp_dev_clk_bw_info),
			GFP_KERNEL);
		if (!hw_mgr->device_info[dev_type].dev_clk_bw_info) {
			rc = -ENOMEM;
			goto cleanup_dev_intf;
		}

		hw_mgr->device_info[dev_type].cdm_reg_map =
			CAM_MEM_ZALLOC_ARRAY(num, sizeof(struct cam_soc_reg_map *), GFP_KERNEL);
		if (!hw_mgr->device_info[dev_type].cdm_reg_map) {
			rc = -ENOMEM;
			goto cleanup_clk_info;
		}

		/* Initialize in and out port base for cpp */
		hw_mgr->device_info[dev_type].caps.in_base = CAM_CPP_IN_RES_BASE;
		hw_mgr->device_info[dev_type].caps.out_base = CAM_CPP_OUT_RES_BASE;
		for (i = 0; i < num; i++) {
			rc = cam_cpp_hw_init(&hw_mgr->device_info[dev_type].dev_intf[i], i);
			if (rc)
				goto cleanup_pp_default;

			pp_dev_intf = hw_mgr->device_info[dev_type].dev_intf[i]->hw_intf;
			pp_device = pp_dev_intf->hw_priv;
			soc_info = &pp_device->soc_info;
			hw_mgr->device_info[dev_type].cdm_reg_map[i] =
				soc_info->reg_map[0].mem_base;
			 /* Query & register for dcvs once per device */
			if (i == 0) {
				int hdl;

				pp_dev_intf->hw_ops.process_cmd(pp_dev_intf->hw_priv,
					CAM_PP_HW_QUERY_CAPS, &hw_mgr->device_info[dev_type].caps,
					sizeof(struct cam_pp_hw_capability));

				CAM_DBG(CAM_PP,
					"HW caps queried: num_in_ports: %u num_out_ports: %u",
					hw_mgr->device_info[dev_type].caps.num_in_ports,
					hw_mgr->device_info[dev_type].caps.num_out_ports);

				hdl = __cam_pp_hw_mgr_initialize_for_dcvs(hw_mgr->device_cfg,
					soc_info);
				if (hdl < 0) {
					CAM_ERR(CAM_PP,
						"DCVS initialization failed for cpp rc: %d", hdl);
					goto cleanup_pp_default;
				}
				hw_mgr->device_info[dev_type].dcvs_dev_hdl = hdl;
			}
		}
	}

	if (unlikely(!hw_mgr->hw_capability_mask)) {
		CAM_ERR(CAM_PP, "No post processor HWs found for %s",
			hw_mgr->device_cfg->name);
		rc = -EINVAL;
	}

	return rc;

cleanup_pp_default:
	CAM_MEM_FREE(hw_mgr->device_info[dev_type].cdm_reg_map);
cleanup_clk_info:
	CAM_MEM_FREE(hw_mgr->device_info[dev_type].dev_clk_bw_info);
cleanup_dev_intf:
	CAM_MEM_FREE(hw_mgr->device_info[dev_type].dev_intf);
	return rc;
}

int cam_pp_hw_mgr_init(const struct cam_pp_subdev_cfg *dev_cfg,
	struct device_node *of_node, struct cam_hw_mgr_intf *hw_mgr_intf,
	void **pp_hw_mgr, int *iommu_hdl)
{
	int i, rc = 0;
	struct cam_pp_hw_mgr *hw_mgr = NULL;

	if (!of_node || !hw_mgr_intf || !pp_hw_mgr || !iommu_hdl) {
		CAM_ERR(CAM_PP,
			"Invalid args of_node %pK hw_mgr_intf %pK hw_mgr %pK iommu_hdl %pK",
			of_node, hw_mgr_intf, pp_hw_mgr, iommu_hdl);
		return -EINVAL;
	}

	memset(hw_mgr_intf, 0, sizeof(struct cam_hw_mgr_intf));

	hw_mgr = CAM_MEM_ZALLOC(sizeof(struct cam_pp_hw_mgr), GFP_KERNEL);
	if (!hw_mgr) {
		CAM_ERR(CAM_PP, "Failed to allocate hw_mgr for driver: %s",
			dev_cfg->name);
		return -ENOMEM;
	}

	hw_mgr->device_cfg = dev_cfg;

	/*
	 * Check if any critical device configuration parameter is zero,
	 * which indicates an invalid setup
	 */
	if (!(hw_mgr->device_cfg->max_passes_supported &&
		hw_mgr->device_cfg->max_requests_per_stream &&
		hw_mgr->device_cfg->max_supported_streams)) {
		CAM_ERR(CAM_PP,
			"Init params invalid for %s max_passes: %u max_requests: %u max_streams: %u",
			hw_mgr->device_cfg->name, hw_mgr->device_cfg->max_passes_supported,
			hw_mgr->device_cfg->max_requests_per_stream,
			hw_mgr->device_cfg->max_supported_streams);
		rc = -EINVAL;
		goto free_hw_mgr;
	}

	mutex_init(&hw_mgr->hw_mgr_mutex);
	rc = __cam_pp_hw_mgr_initialize_devices(of_node, hw_mgr);
	if (rc) {
		CAM_ERR(CAM_PP, "Failed to initialize devices for driver: %s", dev_cfg->name);
		goto free_hw_mgr;
	}

	hw_mgr->ctx_data = CAM_MEM_ZALLOC_ARRAY(dev_cfg->max_supported_streams,
		sizeof(struct cam_pp_hw_ctx_data), GFP_KERNEL);
	if (!hw_mgr->ctx_data) {
		CAM_ERR(CAM_PP,
			"Failed at allocating context [max: %d] data memory for driver: %s",
			dev_cfg->max_supported_streams, dev_cfg->name);
		rc = -ENOMEM;
		goto free_devices;
	}

	hw_mgr->ctx_mutex = CAM_MEM_ZALLOC_ARRAY(dev_cfg->max_supported_streams,
		sizeof(struct mutex), GFP_KERNEL);
	if (!hw_mgr->ctx_mutex) {
		CAM_ERR(CAM_PP,
			"Failed at allocating memmory for ctx [max: %d] mutex for driver: %s",
			dev_cfg->max_supported_streams, dev_cfg->name);
		rc = -ENOMEM;
		goto free_ctx_data;
	}

	for (i = 0; i < dev_cfg->max_supported_streams; i++)
		mutex_init(&hw_mgr->ctx_mutex[i]);

	hw_mgr_intf->hw_mgr_priv = hw_mgr;
	hw_mgr_intf->hw_caps_blob_query = __cam_pp_hw_mgr_get_hw_caps;
	hw_mgr_intf->hw_acquire = __cam_pp_hw_mgr_acquire;
	hw_mgr_intf->hw_release = __cam_pp_hw_mgr_release;
	hw_mgr_intf->hw_prepare_update = __cam_pp_hw_mgr_prepare_update;
	hw_mgr_intf->hw_config = __cam_pp_hw_mgr_config_hw;
	hw_mgr_intf->hw_flush = __cam_pp_hw_mgr_flush;

	rc = cam_smmu_get_handle(dev_cfg->name, &hw_mgr->pp_iommu_hdl.non_secure);
	if (rc) {
		CAM_ERR(CAM_PP, "mmu handle for %s failed: %d", dev_cfg->name, rc);
		goto free_ctx_mutex;
	}

	rc = cam_smmu_get_handle("cam-secure", &hw_mgr->pp_iommu_hdl.secure);
	if (rc) {
		CAM_ERR(CAM_PP, "Getting secure mmu handle failed rc: %d for driver: %s",
			rc, dev_cfg->name);
		goto free_iommu_hdl;
	}

	rc = cam_cdm_get_iommu_handle(dev_cfg->name, &hw_mgr->pp_cdm_iommu_hdl);
	if (rc) {
		CAM_ERR(CAM_PP, "get cdm mmu handle for %s failed rc: %d",
			dev_cfg->name, rc);
		goto free_pp_secure_hdl;
	}

	rc = __cam_pp_hw_mgr_create_workers(hw_mgr);
	if (rc) {
		CAM_ERR(CAM_PP, "Failed to create workers rc: %d for driver: %s",
			rc, dev_cfg->name);
		goto free_cdm_iommu_hdl;
	}

	*pp_hw_mgr = hw_mgr;
	*iommu_hdl = hw_mgr->pp_iommu_hdl.non_secure;
	spin_lock_init(&hw_mgr->hw_mgr_lock);
	if (__cam_pp_hw_mgr_create_debugfs(hw_mgr))
		CAM_WARN(CAM_PP, "Failed to create debugfs for %s", hw_mgr->device_cfg->name);

	if (__cam_pp_hw_mgr_test_irq_line_at_probe(hw_mgr))
		CAM_WARN(CAM_PP, "IRQ line test failed for %s", hw_mgr->device_cfg->name);

	CAM_DBG(CAM_PP, "%s successfully initialized", hw_mgr->device_cfg->name);
	return 0;

free_cdm_iommu_hdl:
	cam_smmu_destroy_handle(hw_mgr->pp_cdm_iommu_hdl.non_secure);
free_pp_secure_hdl:
	cam_smmu_destroy_handle(hw_mgr->pp_iommu_hdl.secure);
free_iommu_hdl:
	cam_smmu_destroy_handle(hw_mgr->pp_iommu_hdl.non_secure);
free_ctx_mutex:
	for (i = 0; i < dev_cfg->max_supported_streams; i++)
		mutex_destroy(&hw_mgr->ctx_mutex[i]);
	CAM_MEM_FREE(hw_mgr->ctx_mutex);
free_ctx_data:
	CAM_MEM_FREE(hw_mgr->ctx_data);
free_devices:
	__cam_pp_hw_mgr_deinitialize_devices(hw_mgr);
free_hw_mgr:
	CAM_MEM_FREE(hw_mgr);

	return rc;
}

void cam_pp_hw_mgr_deinit(void *pp_hw_mgr)
{
	int i, j;
	struct cam_pp_hw_mgr *hw_mgr = (struct cam_pp_hw_mgr *)pp_hw_mgr;

	hw_mgr->dentry = NULL;

	__cam_pp_hw_mgr_destroy_workers(pp_hw_mgr);

	cam_smmu_destroy_handle(hw_mgr->pp_cdm_iommu_hdl.non_secure);
	cam_smmu_destroy_handle(hw_mgr->pp_iommu_hdl.non_secure);

	for (i = 0; i < CAM_PP_HW_TYPE_MAX; i++) {
		if (!hw_mgr->device_info[i].num_devices)
			continue;

		for (j = 0; j < hw_mgr->device_info[i].num_devices; j++)
			CAM_MEM_FREE(hw_mgr->device_info[i].dev_intf[j]);

		memset(&hw_mgr->device_info[i], 0x0,
			sizeof(struct cam_pp_hw_device_info));
	}

	for (i = 0; i < hw_mgr->device_cfg->max_supported_streams; i++) {
		mutex_destroy(&hw_mgr->ctx_mutex[i]);
		if (!hw_mgr->ctx_data[i])
			continue;

		CAM_MEM_FREE(hw_mgr->ctx_data[i]);
	}
	__cam_pp_hw_mgr_deinitialize_devices(hw_mgr);
	mutex_destroy(&hw_mgr->hw_mgr_mutex);
	CAM_MEM_FREE(hw_mgr->ctx_mutex);
	CAM_MEM_FREE(hw_mgr->ctx_data);
	CAM_MEM_FREE(hw_mgr);
}
