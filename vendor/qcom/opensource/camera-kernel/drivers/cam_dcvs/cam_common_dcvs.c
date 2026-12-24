// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 */

#include <linux/module.h>
#include <linux/types.h>
#include <linux/mutex.h>

#include "cam_debug_util.h"
#include "cam_mem_mgr_api.h"
#include "cam_common_dcvs.h"
#include "cam_common_dcvs_api.h"

static struct cam_util_dcvs_table d_tbl;

int cam_common_dcvs_init(void)
{
	int rc = -ENOMEM;
	int bitmap_size;

	mutex_init(&d_tbl.idx_lock);
	d_tbl.num_client = 0;

	for (int i = 0; i < CAM_COMMON_DCVS_NUM_DEVICES; i++)
		mutex_init(&d_tbl.client_info[i].client_lock);

	/* Check for overflow before allocation */
	if (CAM_COMMON_DCVS_NUM_DEVICES >
		(SIZE_MAX / sizeof(long) / BITS_PER_LONG)) {
		CAM_ERR(CAM_PERF, "Device count too large for bitmap allocation");
		rc = -EINVAL;
		goto end;
	}

	bitmap_size = BITS_TO_LONGS(CAM_COMMON_DCVS_NUM_DEVICES) * sizeof(long);
	d_tbl.bitmap = CAM_MEM_ZALLOC(bitmap_size, GFP_KERNEL);
	if (!d_tbl.bitmap) {
		rc = -ENOMEM;
		goto end;
	}

	d_tbl.bits = bitmap_size * BITS_PER_BYTE;
	bitmap_zero(d_tbl.bitmap, d_tbl.bits);
	set_bit(0, d_tbl.bitmap);

	return 0;
end:
	for (int i = 0; i < CAM_COMMON_DCVS_NUM_DEVICES; i++) {
		mutex_destroy(&d_tbl.client_info[i].client_lock);
		atomic64_set(&d_tbl.client_info[i].monitor_head, -1);
		memset(d_tbl.client_info[i].dcvs_monitor_entries, 0,
			CAM_COMMON_DCVS_MONITOR_MAX_ENTRIES *
			sizeof(struct cam_common_dcvs_monitor));
	}

	mutex_destroy(&d_tbl.idx_lock);
	return rc;
}

int cam_common_dcvs_deinit(void)
{
	d_tbl.num_client = 0;

	bitmap_zero(d_tbl.bitmap, d_tbl.bits);
	CAM_MEM_FREE(d_tbl.bitmap);
	d_tbl.bitmap = NULL;
	for (int i = 0; i < CAM_COMMON_DCVS_NUM_DEVICES; i++) {
		if (d_tbl.client_info[i].dcvs_init_info)
			CAM_MEM_FREE(d_tbl.client_info[i].dcvs_init_info);

		if (d_tbl.client_info[i].dcvs_clk_info)
			CAM_MEM_FREE(d_tbl.client_info[i].dcvs_clk_info);

		mutex_destroy(&d_tbl.client_info[i].client_lock);
		atomic64_set(&d_tbl.client_info[i].monitor_head, -1);
	}

	mutex_destroy(&d_tbl.idx_lock);
	return 0;
}

static int32_t cam_common_dcvs_get_free_idx(void)
{
	int32_t idx;

	mutex_lock(&d_tbl.idx_lock);
	idx = find_first_zero_bit(d_tbl.bitmap, d_tbl.bits);
	if (idx >= CAM_COMMON_DCVS_NUM_DEVICES || idx <= 0) {
		mutex_unlock(&d_tbl.idx_lock);
		CAM_ERR(CAM_PERF, "no more free index, capacity reached idx:%d", idx);
		return -ENOMEM;
	}
	set_bit(idx, d_tbl.bitmap);
	mutex_unlock(&d_tbl.idx_lock);

	return idx;
}

static void cam_common_dcvs_put_idx(int32_t idx)
{
	mutex_lock(&d_tbl.idx_lock);
	clear_bit(idx, d_tbl.bitmap);
	mutex_unlock(&d_tbl.idx_lock);
}

static void cam_common_dcvs_update_init_info_monitor(int32_t idx)
{
	struct cam_common_dcvs_monitor *entry;
	struct cam_common_dcvs_init_info *dcvs_init;
	int iterator;

	CAM_COMMON_DCVS_INC_MONITOR_HEAD(&d_tbl.client_info[idx].monitor_head, &iterator);

	entry = &d_tbl.client_info[idx].dcvs_monitor_entries[iterator];
	dcvs_init = d_tbl.client_info[idx].dcvs_init_info;

	CAM_GET_TIMESTAMP(entry->timestamp);

	entry->max_pending_rt_req = dcvs_init->max_pending_rt_req;
	entry->max_pending_nrt_req = dcvs_init->max_pending_nrt_req;
	entry->max_pending_srt_req = dcvs_init->max_pending_srt_req;
	entry->req_scaling_factor = dcvs_init->pending_req_scaling_factor;
	entry->clk_scaling_factor = dcvs_init->clk_div_factor;
	entry->scaling_type = dcvs_init->scaling_policy_type;
}

int cam_common_dcvs_register_device(
	struct cam_common_dcvs_init_info *dcvs_init_info)
{
	int dev_hdl;
	struct cam_common_dcvs_init_info *dcvs_info;
	struct cam_common_dcvs_clk_info  *dcvs_clk_info;
	int32_t idx;

	if (!dcvs_init_info) {
		CAM_ERR(CAM_PERF, "Invalid args %p", dcvs_init_info);
		return -EINVAL;
	}

	if (!dcvs_init_info->soc_info) {
		CAM_ERR(CAM_PERF, "Invalid args %p", dcvs_init_info->soc_info);
		return -EINVAL;
	}

	idx = cam_common_dcvs_get_free_idx();
	if (idx <= 0) {
		CAM_ERR(CAM_PERF, "no free idx available");
		return -ENOMEM;
	}

	dcvs_info = CAM_MEM_ZALLOC(sizeof(struct cam_common_dcvs_init_info), GFP_KERNEL);

	if (!dcvs_info) {
		CAM_ERR(CAM_PERF, "dcvs init info memory allocation is failed");
		cam_common_dcvs_put_idx(idx);
		return -ENOMEM;
	}

	dcvs_clk_info = CAM_MEM_ZALLOC(sizeof(struct cam_common_dcvs_clk_info), GFP_KERNEL);

	if (!dcvs_clk_info) {
		CAM_ERR(CAM_PERF, "dcvs clk info memory allocation is failed");
		goto free_dcvs_info;
	}

	dcvs_info->max_pending_nrt_req = dcvs_init_info->max_pending_nrt_req;
	dcvs_info->pending_req_scaling_factor = dcvs_init_info->pending_req_scaling_factor;
	dcvs_info->max_pending_rt_req = dcvs_init_info->max_pending_rt_req;
	dcvs_info->max_pending_srt_req = dcvs_init_info->max_pending_srt_req;
	dcvs_info->clk_div_factor = dcvs_init_info->clk_div_factor;
	dcvs_info->soc_info = dcvs_init_info->soc_info;
	dcvs_info->overclocking_threshold = dcvs_init_info->overclocking_threshold;
	dcvs_info->scaling_policy_type = dcvs_init_info->scaling_policy_type;

	CAM_DBG(CAM_PERF,
		"nrt_ctxt_threshold:%u pendig_req_factor:%u rt_ctxt_threshold:%u srt_ctxt_threshold:%uclk_div_factor:%u over_clk_threshold:%u scaling_type:%d curr_clk_freq: %u",
		dcvs_info->max_pending_nrt_req, dcvs_info->pending_req_scaling_factor,
		dcvs_info->max_pending_rt_req, dcvs_info->max_pending_srt_req,
		dcvs_info->clk_div_factor, dcvs_info->overclocking_threshold,
		dcvs_info->scaling_policy_type, dcvs_clk_info->curr_clk_freq);

	mutex_lock(&d_tbl.client_info[idx].client_lock);
	d_tbl.client_info[idx].dcvs_init_info = dcvs_info;
	d_tbl.client_info[idx].dcvs_clk_info = dcvs_clk_info;
	dev_hdl = GET_DCVS_HANDLE(idx);
	d_tbl.num_client++;
	cam_common_dcvs_update_init_info_monitor(idx);
	mutex_unlock(&d_tbl.client_info[idx].client_lock);

	return dev_hdl;

free_dcvs_info:
	CAM_MEM_FREE(dcvs_info);
	cam_common_dcvs_put_idx(idx);
	return -ENOMEM;
}

static int cam_common_dcvs_actual_clk_rate_idx(
	struct cam_common_dcvs_init_info *dcvs_init_info,
	uint32_t base_clk)
{
	int i;
	const struct cam_hw_soc_info *soc_info;

	soc_info = dcvs_init_info->soc_info;
	for (i = 0; i < CAM_MAX_VOTE; i++) {
		if (soc_info->clk_rate[i][soc_info->src_clk_idx] >= base_clk)
			return i;
	}

	return (CAM_MAX_VOTE - 1);
}

static int cam_common_dcvs_lower_clk_rate(
	uint32_t idx, uint32_t base_clk)
{
	int clk_rate_idx;
	struct cam_common_dcvs_init_info *dcvs_init_info;
	const struct cam_hw_soc_info *soc_info;

	dcvs_init_info = d_tbl.client_info[idx].dcvs_init_info;
	soc_info = dcvs_init_info->soc_info;
	clk_rate_idx = cam_common_dcvs_actual_clk_rate_idx(dcvs_init_info, base_clk);

	if (clk_rate_idx > 0)
		return soc_info->clk_rate[clk_rate_idx - 1][soc_info->src_clk_idx];

	CAM_DBG(CAM_PERF, "Already clk at lower level clk_rate_idx%d",
		clk_rate_idx);

	return base_clk;
}

static int cam_common_dcvs_next_clk_rate(uint32_t idx,
	uint32_t base_clk)
{
	int clk_rate_idx;
	struct cam_common_dcvs_init_info *dcvs_init_info;
	const struct cam_hw_soc_info	 *soc_info;

	dcvs_init_info = d_tbl.client_info[idx].dcvs_init_info;
	soc_info = dcvs_init_info->soc_info;
	clk_rate_idx = cam_common_dcvs_actual_clk_rate_idx(dcvs_init_info, base_clk);

	if (clk_rate_idx < (CAM_MAX_VOTE - 1)) {
		CAM_INFO(CAM_PERF, "returning from here clk_rate_idx =%d clk_rate = %u",
			clk_rate_idx + 1,
			soc_info->clk_rate[clk_rate_idx + 1][soc_info->src_clk_idx]);
		return soc_info->clk_rate[clk_rate_idx + 1][soc_info->src_clk_idx];
	}

	CAM_DBG(CAM_PERF, "Already clk at higher level clk_rate_idx:%d",
		clk_rate_idx);

	return base_clk;
}

static int cam_common_dcvs_actual_clk_rate(uint32_t idx,
	uint32_t base_clk)
{
	int i;
	struct cam_common_dcvs_init_info *dcvs_init_info;
	const struct cam_hw_soc_info *soc_info;

	dcvs_init_info = d_tbl.client_info[idx].dcvs_init_info;
	soc_info = dcvs_init_info->soc_info;
	for (i = 0; i < CAM_MAX_VOTE; i++) {
		if (soc_info->clk_rate[i][soc_info->src_clk_idx] >= base_clk)
			return dcvs_init_info->soc_info->clk_rate[i][soc_info->src_clk_idx];
	}

	CAM_DBG(CAM_PERF, "base clock: %u", base_clk);
	return base_clk;
}

static bool cam_common_dcvs_is_over_clk(
	struct cam_common_dcvs_clk_info *dcvs_clk_info,
	struct cam_common_dcvs_init_info *dcvs_init_info)
{
	int base_clk_idx, curr_clk_idx;

	base_clk_idx = cam_common_dcvs_actual_clk_rate_idx(
		dcvs_init_info, dcvs_clk_info->accumulated_base_clock);

	curr_clk_idx = cam_common_dcvs_actual_clk_rate_idx(dcvs_init_info,
		dcvs_clk_info->curr_clk_freq);

	CAM_DBG(CAM_PERF, "bc_idx = %d cc_idx = %d bclk = %d total_bclk = %d, c_clk = %d",
		base_clk_idx, curr_clk_idx, dcvs_clk_info->base_clk_freq,
		dcvs_clk_info->accumulated_base_clock, dcvs_clk_info->curr_clk_freq);

	if (curr_clk_idx > base_clk_idx)
		return true;

	return false;
}

static bool cam_common_dcvs_clk_overclk_free(
	uint32_t idx,
	struct cam_common_dcvs_clk_info *dcvs_clk_info,
	struct cam_common_dcvs_init_info *dcvs_init_info,
	uint32_t base_clk)
{
	bool rc = false;

	if (dcvs_clk_info->over_clked < dcvs_init_info->overclocking_threshold) {
		/* Not yet at threshold, just increment the counter */
		dcvs_clk_info->over_clked++;
	} else {
		/* Threshold reached, reduce clock rate */
		dcvs_clk_info->curr_clk_freq =
			cam_common_dcvs_lower_clk_rate(idx,
			dcvs_clk_info->curr_clk_freq);

		if (dcvs_clk_info->curr_clk_freq > dcvs_clk_info->accumulated_base_clock) {
			/* Still overclocked, check if it's truly overclocked */
			if (cam_common_dcvs_is_over_clk(dcvs_clk_info,
				dcvs_init_info))
				dcvs_clk_info->over_clked = 0;
		} else if (dcvs_clk_info->curr_clk_freq <
			dcvs_clk_info->accumulated_base_clock) {
			/* Clock dropped too low, bump it up one level */
			dcvs_clk_info->curr_clk_freq =
				cam_common_dcvs_next_clk_rate(idx,
				dcvs_clk_info->curr_clk_freq);
				dcvs_clk_info->over_clked = 0;
		} else if (dcvs_clk_info->curr_clk_freq ==
			dcvs_clk_info->accumulated_base_clock) {
			/* Clock is at base level, reset counter */
			dcvs_clk_info->over_clked = 0;
		}
		rc = true;
	}

	return rc;
}

static bool cam_common_dcvs_update_clk_free(int32_t idx,
	struct cam_common_dcvs_input_param *input_param)
{
	int rc = false;
	bool over_clocked = false;
	struct cam_common_dcvs_clk_info *dcvs_clk_info;
	struct cam_common_dcvs_init_info *dcvs_init_info;
	uint32_t base_clk;

	dcvs_clk_info = d_tbl.client_info[idx].dcvs_clk_info;
	dcvs_init_info = d_tbl.client_info[idx].dcvs_init_info;
	base_clk = dcvs_clk_info->base_clk_freq;

	/*
	 * current clock is higher than sum of base clocks, we
	 * can not consider it is over clocked. if it is greater than
	 * discrete clock level then only it is considered as over clock.
	 */
	over_clocked = cam_common_dcvs_is_over_clk(dcvs_clk_info,
		dcvs_init_info);

	/* Handle overclocking */
	if (dcvs_clk_info->curr_clk_freq > dcvs_clk_info->accumulated_base_clock &&
		over_clocked) {
		rc = cam_common_dcvs_clk_overclk_free(idx, dcvs_clk_info,
			dcvs_init_info, base_clk);
	} else if (dcvs_clk_info->curr_clk_freq >= dcvs_clk_info->accumulated_base_clock) {
		/* Overclocked but not considered overclocked by index */
		dcvs_clk_info->over_clked = 0;
	}  else if (dcvs_clk_info->curr_clk_freq < dcvs_clk_info->accumulated_base_clock) {
		/* Clock is too low, reset to valid level */
		dcvs_clk_info->curr_clk_freq = cam_common_dcvs_actual_clk_rate(idx,
			dcvs_clk_info->accumulated_base_clock);
		rc = true;
	}

	return rc;
}

static bool cam_common_dcvs_updated_clk_busy(int32_t idx,
	struct cam_common_dcvs_input_param *input_param)
{
	uint32_t next_clk_level, actual_clk;
	bool rc = false;
	struct cam_common_dcvs_clk_info *dcvs_clk_info;
	uint32_t base_clk;

	dcvs_clk_info = d_tbl.client_info[idx].dcvs_clk_info;
	base_clk = dcvs_clk_info->base_clk_freq;
	dcvs_clk_info->over_clked = 0;
	CAM_DBG(CAM_PERF, "frame_cycle %d curr_fc:%d cntxt_name:%s",
		input_param->frame_cycle_duration, input_param->current_frame_cycle,
		input_param->stream_id);

	/* Update clock rate when the system is busy (based on frame cycle comparison) */
	/* Case 1: Frame cycle increased — system is busier */
	if (input_param->frame_cycle_duration > input_param->current_frame_cycle) {
		actual_clk = cam_common_dcvs_actual_clk_rate(idx, base_clk);

		if (dcvs_clk_info->accumulated_base_clock > actual_clk) {
			/* Use total base clock if it's higher than the actual clock */
			dcvs_clk_info->curr_clk_freq = dcvs_clk_info->accumulated_base_clock;
		} else {
			/* Otherwise, move to the next higher clock level */
			next_clk_level = cam_common_dcvs_next_clk_rate(idx,
				dcvs_clk_info->curr_clk_freq);
			dcvs_clk_info->curr_clk_freq = next_clk_level;
		}

		CAM_DBG(CAM_PERF, "update curr_clk: %u", dcvs_clk_info->curr_clk_freq);
		rc = true;

	} else {
		/* Case 2: Frame cycle did not increase — still consider bumping up clock */
		next_clk_level =
			cam_common_dcvs_next_clk_rate(idx,
			dcvs_clk_info->curr_clk_freq);

		CAM_DBG(CAM_PERF, "next_clk_level %u curr_clk:%u",
			next_clk_level, dcvs_clk_info->curr_clk_freq);

		if (dcvs_clk_info->curr_clk_freq < next_clk_level) {
			dcvs_clk_info->curr_clk_freq = next_clk_level;
			CAM_DBG(CAM_PERF, "update curr_clk: %u", dcvs_clk_info->curr_clk_freq);
			rc = true;
		}
	}
	return rc;
}

static void cam_common_dcvs_update_monitor(int32_t idx,
	const char *log_buf)
{
	struct cam_common_dcvs_monitor *entry;
	struct cam_common_dcvs_clk_info *dcvs_clk;
	int iterator;

	CAM_COMMON_DCVS_INC_MONITOR_HEAD(&d_tbl.client_info[idx].monitor_head, &iterator);

	entry = &d_tbl.client_info[idx].dcvs_monitor_entries[iterator];
	dcvs_clk = d_tbl.client_info[idx].dcvs_clk_info;

	CAM_GET_TIMESTAMP(entry->timestamp);
	strscpy(entry->log_buf, log_buf,
		sizeof(entry->log_buf));

	entry->is_active = dcvs_clk->is_active;
	entry->curr_clk_freq = dcvs_clk->curr_clk_freq;
	entry->base_clk_freq = dcvs_clk->base_clk_freq;
	entry->accumulated_base_clk = dcvs_clk->accumulated_base_clock;
}

static void cam_common_dcvs_dump_monitor_array(void)
{
	struct cam_common_dcvs_monitor *entry;
	int state_head;
	uint32_t num_entries;
	uint64_t ms, hrs, min, sec;
	struct timespec64 curr_timestamp;
	int i, j;

	for (j = 0; j < d_tbl.num_client; j++) {
		mutex_lock(&d_tbl.client_info[j].client_lock);
		state_head = atomic64_read(&d_tbl.client_info[j].monitor_head);

		if (state_head == -1) {
			CAM_WARN(CAM_PERF, "No valid entries in dcvs monitor array");
			mutex_unlock(&d_tbl.client_info[j].client_lock);
			return;
		} else if (state_head < CAM_COMMON_DCVS_MONITOR_MAX_ENTRIES) {
			num_entries = state_head;
		} else {
			num_entries = CAM_COMMON_DCVS_MONITOR_MAX_ENTRIES;
		}

		entry = &d_tbl.client_info[j].dcvs_monitor_entries[0];
		if (!entry)
			CAM_ERR(CAM_PERF, "entry is null");

		CAM_GET_TIMESTAMP(curr_timestamp);
		CAM_CONVERT_TIMESTAMP_FORMAT(curr_timestamp, hrs, min, sec, ms);

		CAM_INFO(CAM_PERF,
			"**** %llu:%llu:%llu.%llu : ======== Dumping monitor information ===========",
			hrs, min, sec, ms);

		CAM_INFO(CAM_PERF,
		"**** ======== Dumping Init information ===========");
		CAM_INFO(CAM_PERF,
			"scaling_type:%d clk_scaling_factor:%u req_factor:%u rt_threshold:%u nrt_threshold:%u srt_threshold:%u",
			entry->scaling_type, entry->clk_scaling_factor,
			entry->req_scaling_factor, entry->max_pending_rt_req,
			entry->max_pending_nrt_req, entry->max_pending_srt_req);

		for (i = 0; i < num_entries; i++) {
			entry = &d_tbl.client_info[j].dcvs_monitor_entries[i];
			CAM_CONVERT_TIMESTAMP_FORMAT(entry->timestamp, hrs, min, sec, ms);

			CAM_INFO(CAM_PERF,
				"**** %llu:%llu:%llu.%llu : Index[%d] busy:%d, curr_clk[%u]",
				hrs, min, sec, ms, i, entry->log_buf,
				entry->is_active, entry->curr_clk_freq);
		}
		mutex_unlock(&d_tbl.client_info[j].client_lock);
	}
}

static int cam_common_dcvs_get_threshold(int32_t idx,
	int stream_type)
{
	struct cam_common_dcvs_init_info *dcvs_int_info;
	int rc = 0;

	dcvs_int_info = d_tbl.client_info[idx].dcvs_init_info;
	switch (stream_type) {
	case CAM_COMMON_DCVS_RT_STREAM:
		rc = dcvs_int_info->max_pending_rt_req;
		break;
	case CAM_COMMON_DCVS_NRT_STREAM:
		rc = dcvs_int_info->max_pending_nrt_req;
		break;
	case CAM_COMMON_DCVS_SRT_STREAM:
		rc = dcvs_int_info->max_pending_srt_req;
		break;
	default:
		CAM_WARN(CAM_PERF, "default case returning RT stream threshold");
		rc = dcvs_int_info->max_pending_rt_req;
		break;
	}

	return rc;
}

static inline int32_t cam_common_dcvs_get_index(
	int32_t dev_hdl) {

	int32_t idx;

	if (!dev_hdl) {
		CAM_ERR(CAM_PERF, "Invalid device handle: %d", dev_hdl);
		return -EINVAL;
	}

	idx = GET_DCVS_IDX(dev_hdl);
	if (idx <= 0 || idx >= CAM_COMMON_DCVS_NUM_DEVICES) {
		CAM_ERR(CAM_PERF, "Invalid device index: %d", idx);
		return -EINVAL;
	}

	if (!test_bit(idx, d_tbl.bitmap)) {
		CAM_ERR(CAM_PERF, "Device at index %d not registered", idx);
		return -EINVAL;
	}

	return idx;
}

int cam_common_dcvs_check_update_clk_rate(
	int32_t dev_hdl,
	struct cam_common_dcvs_input_param *input_param)
{
	int32_t idx;
	struct cam_common_dcvs_clk_info *dcvs_clk_info;
	struct cam_common_dcvs_init_info *dcvs_init_info;
	int rc = 0, curr_ctxt_threshold;
	bool is_clk_updated = false;
	char log_buf[CAM_COMMON_DCVS_LOG_BUF_LEN] = {0};

	mutex_lock(&d_tbl.idx_lock);
	idx = cam_common_dcvs_get_index(dev_hdl);
	if (idx < 0) {
		mutex_unlock(&d_tbl.idx_lock);
		return -EINVAL;
	}
	mutex_unlock(&d_tbl.idx_lock);

	mutex_lock(&d_tbl.client_info[idx].client_lock);
	dcvs_clk_info = d_tbl.client_info[idx].dcvs_clk_info;
	dcvs_init_info = d_tbl.client_info[idx].dcvs_init_info;
	dcvs_clk_info->base_clk_freq = input_param->requested_base_clk;
	dcvs_clk_info->accumulated_base_clock = input_param->accumulated_base_clk;
	dcvs_clk_info->curr_clk_freq = input_param->current_running_clk;

	CAM_DBG(CAM_PERF,
		"device_idx:%d stream:%s pending_req_curr_ctxt:%u curr_clk received:%u base_clk:%u total_base_clk:%u scaling_type:%d",
		idx, input_param->stream_id, input_param->curr_ctxt_pending_req_count,
		dcvs_clk_info->curr_clk_freq, dcvs_clk_info->base_clk_freq,
		input_param->accumulated_base_clk,
		dcvs_init_info->scaling_policy_type);

	switch (dcvs_init_info->scaling_policy_type) {
	case CAM_COMMON_DCVS_CLK_SCALING: {
		if (input_param->total_curr_req_clk >
			(CAM_COMMON_DCVS_COMPUTE_FACTOR(
			dcvs_init_info->clk_div_factor,
			input_param->applied_clock))) {
			dcvs_clk_info->is_active = true;
			CAM_DBG(CAM_PERF, "busy idx:%d", idx);
			is_clk_updated = cam_common_dcvs_updated_clk_busy(idx, input_param);
		}
		break;
	}
	case CAM_COMMON_DCVS_REMAINING_REQ_NUM:{
		curr_ctxt_threshold =
			cam_common_dcvs_get_threshold(idx, input_param->stream_type);

		if ((input_param->curr_ctxt_pending_req_count >=
			curr_ctxt_threshold)) {
			dcvs_clk_info->is_active = true;
			CAM_DBG(CAM_PERF, "dev idx:%d busy:%d", idx, dcvs_clk_info->is_active);
			is_clk_updated = cam_common_dcvs_updated_clk_busy(idx, input_param);
		} else {
			dcvs_clk_info->is_active = false;
			CAM_DBG(CAM_PERF, "dev idx:%d busy:%d", idx, dcvs_clk_info->is_active);
			is_clk_updated = cam_common_dcvs_update_clk_free(idx, input_param);
		}
		break;
	}
	default: {
		CAM_WARN(CAM_PERF, "please specify the algo type");
		break;
	}
	}

	input_param->final_clk = dcvs_clk_info->curr_clk_freq;
	input_param->is_clock_updated = is_clk_updated;
	input_param->over_clked = dcvs_clk_info->over_clked;
	scnprintf(log_buf, CAM_COMMON_DCVS_LOG_BUF_LEN,
			" [context:%s req_id:%llu stream_type:%d]",
			input_param->stream_id, input_param->req_id,
			input_param->stream_type);
	cam_common_dcvs_update_monitor(idx, log_buf);
	mutex_unlock(&d_tbl.client_info[idx].client_lock);
	return rc;
}

int cam_common_dcvs_debug_info(int dev_hdl,
	struct cam_common_dcvs_clk_info *device_clk_info)
{
	int32_t idx;
	struct cam_common_dcvs_clk_info *dcvs_clk_info;

	mutex_lock(&d_tbl.idx_lock);
	idx = cam_common_dcvs_get_index(dev_hdl);
	if (idx < 0) {
		mutex_unlock(&d_tbl.idx_lock);
		return -EINVAL;
	}

	mutex_unlock(&d_tbl.idx_lock);

	mutex_lock(&d_tbl.client_info[idx].client_lock);
	dcvs_clk_info = d_tbl.client_info[idx].dcvs_clk_info;
	device_clk_info->is_active = dcvs_clk_info->is_active;
	device_clk_info->curr_clk_freq = dcvs_clk_info->curr_clk_freq;
	device_clk_info->base_clk_freq = dcvs_clk_info->base_clk_freq;
	device_clk_info->over_clked = dcvs_clk_info->over_clked;
	mutex_unlock(&d_tbl.client_info[idx].client_lock);
	return 0;
}

int cam_common_dcvs_reset_device_info(int dev_hdl)
{
	int32_t idx;
	struct cam_common_dcvs_clk_info *dcvs_clk_info;

	mutex_lock(&d_tbl.idx_lock);
	idx = cam_common_dcvs_get_index(dev_hdl);
	if (idx < 0) {
		mutex_unlock(&d_tbl.idx_lock);
		return -EINVAL;
	}
	mutex_unlock(&d_tbl.idx_lock);

	mutex_lock(&d_tbl.client_info[idx].client_lock);
	dcvs_clk_info = d_tbl.client_info[idx].dcvs_clk_info;
	memset(dcvs_clk_info, 0, sizeof(struct cam_common_dcvs_clk_info));
	mutex_unlock(&d_tbl.client_info[idx].client_lock);

	return 0;
}

int cam_common_dcvs_deregister_device(int dev_hdl)
{
	int32_t idx;
	struct cam_common_dcvs_clk_info *dcvs_clk_info;
	struct cam_common_dcvs_init_info *dcvs_init_info;

	mutex_lock(&d_tbl.idx_lock);
	idx = cam_common_dcvs_get_index(dev_hdl);
	if (idx < 0) {
		mutex_unlock(&d_tbl.idx_lock);
		return -EINVAL;
	}

	if (debug_common_dcvs)
		cam_common_dcvs_dump_monitor_array();

	mutex_unlock(&d_tbl.idx_lock);

	mutex_lock(&d_tbl.client_info[idx].client_lock);
	dcvs_clk_info = d_tbl.client_info[idx].dcvs_clk_info;
	CAM_MEM_ZFREE(dcvs_clk_info,
		sizeof(struct cam_common_dcvs_clk_info));
	d_tbl.client_info[idx].dcvs_clk_info = NULL;

	dcvs_init_info = d_tbl.client_info[idx].dcvs_init_info;
	CAM_MEM_ZFREE(dcvs_init_info,
		sizeof(struct cam_common_dcvs_init_info));
	d_tbl.client_info[idx].dcvs_init_info = NULL;

	mutex_unlock(&d_tbl.client_info[idx].client_lock);

	cam_common_dcvs_put_idx(idx);
	return 0;
}

