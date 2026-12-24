// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (c) 2020-2021, The Linux Foundation. All rights reserved.
 */

#include <linux/clk.h>
#include <linux/clk/qcom.h>
#include <linux/delay.h>
#include "mmrm_clk_rsrc_mgr.h"
#include "mmrm_debug.h"

/* sw clk mgr ops */
static struct mmrm_clk_mgr_ops sw_clk_mgr_ops = {
	.init_clk_mgr = mmrm_init_sw_clk_mgr,
	.destroy_clk_mgr = mmrm_destroy_sw_clk_mgr,
};

int mmrm_get_clk_mgr_ops(void *driver_data)
{
	int rc = 0;
	struct mmrm_driver_data *drv_data =
		(struct mmrm_driver_data *)driver_data;

	if (drv_data->clk_res.scheme == CLK_MGR_SCHEME_SW) {
		drv_data->clk_mgr_ops = &sw_clk_mgr_ops;
	} else if (drv_data->clk_res.scheme == CLK_MGR_SCHEME_CXIPEAK) {
		d_mpr_e("%s: cxipeak is not supported with mmrm\n", __func__);
		rc = -EINVAL;
		goto err_exit;
	} else {
		d_mpr_e("%s: unsupported clk mgr scheme\n", __func__);
		goto err_exit;
	}

	return rc;

err_exit:
	return rc;
}

struct mmrm_client *mmrm_clk_client_register(struct mmrm_clk_mgr *clk_mgr,
	struct mmrm_client_desc *client_desc)
{
	if (!clk_mgr || !clk_mgr->clk_client_ops ||
		!clk_mgr->clk_client_ops->clk_client_reg) {
		d_mpr_e("%s: invalid clk mgr\n", __func__);
		return NULL;
	}

	return clk_mgr->clk_client_ops->clk_client_reg(clk_mgr,
			client_desc->client_info.desc,
			client_desc->priority,
			client_desc->pvt_data,
			client_desc->notifier_callback_fn);
}

int mmrm_clk_client_deregister(struct mmrm_clk_mgr *clk_mgr,
	struct mmrm_client *client)
{
	if (!clk_mgr || !clk_mgr->clk_client_ops ||
		!clk_mgr->clk_client_ops->clk_client_dereg) {
		d_mpr_e("%s: invalid clk mgr\n", __func__);
		return -EINVAL;
	}

	return clk_mgr->clk_client_ops->clk_client_dereg(clk_mgr, client);
}

int mmrm_clk_client_start(void *driver_data)
{
	struct mmrm_driver_data *drv_data =
		(struct mmrm_driver_data *)driver_data;
	struct mmrm_clk_mgr *clk_mgr = drv_data->clk_mgr;
	struct mmrm_sw_clk_mgr_info *sw_info = &clk_mgr->data.sw_info;
	struct mmrm_sw_clk_client_tbl_entry *tbl_entry;
	int i, new_vdd_level, delta_cu_ma, rc, retry_count = 0;
	const int max_retries = 3;
	u32 now_cur_ma, min_cur_ma;
	u64 actual_rate, requested_rate;
	struct mmrm_sw_peak_current_data *peak_data;
	struct mmrm_client_notifier_data notifier_data;

	if (!drv_data->platform_data ||
	    (drv_data->platform_data->target_type != MMRM_TARGET_ART &&
	     drv_data->platform_data->target_type != MMRM_TARGET_PEBBLE)) {
		d_mpr_h("%s: Throttling not applicable for this target\n", __func__);
		return 0;
	}
	for (i = 0; i < sw_info->tot_clk_clients; i++) {
		tbl_entry = &sw_info->clk_client_tbl[i];

		/* Process non-camera clients only */
		if (tbl_entry->client_domain == MMRM_CLIENT_DOMAIN_CAMERA)
			continue;

		if (drv_data->platform_data->target_type == MMRM_TARGET_ART ||
		    drv_data->platform_data->target_type == MMRM_TARGET_PEBBLE) {
			/* ART/PEBBLE: Throttle non-camera clients at > NOM */
			if (tbl_entry->vdd_level <= MMRM_VDD_LEVEL_NOM)
				continue;
			new_vdd_level = MMRM_VDD_LEVEL_NOM;
		} else {
			continue;
		}

		retry_count = 0;
		peak_data = &sw_info->peak_cur_data;
		/* Calculate current difference */
		now_cur_ma = tbl_entry->current_ma[tbl_entry->vdd_level][peak_data->aggreg_level];
		min_cur_ma = tbl_entry->current_ma[new_vdd_level][peak_data->aggreg_level];
		delta_cu_ma = now_cur_ma - min_cur_ma;
		d_mpr_h("%s: Throttling non-camera client %s from %s to %s\n",
			__func__, tbl_entry->name,
			(drv_data->platform_data->target_type == MMRM_TARGET_ART) ?
				"TURBO_L3" : mmrm_vdd_level_name(tbl_entry->vdd_level),
			(drv_data->platform_data->target_type == MMRM_TARGET_PEBBLE) ?
				"NOM" : "LOW_SVS");
		d_mpr_h("%s: now_cur_ma(%u) min_cur_ma(%u) delta_cu_ma(%d)\n",
			__func__, now_cur_ma, min_cur_ma, delta_cu_ma);
		/* Setup notifier */
		notifier_data.cb_type = MMRM_CLIENT_RESOURCE_VALUE_CHANGE;
		notifier_data.cb_data.val_chng.old_val = tbl_entry->freq[tbl_entry->vdd_level];
		notifier_data.cb_data.val_chng.new_val = tbl_entry->freq[new_vdd_level];
		notifier_data.pvt_data = tbl_entry->pvt_data;
		/* Call notifier callback */
		if (tbl_entry->notifier_cb_fn) {
			rc = tbl_entry->notifier_cb_fn(&notifier_data);
			if (rc) {
				d_mpr_e("%s: Client failed to send SUCCESS in callback(%d)\n",
					__func__, tbl_entry->clk_src_id);
				return rc;
			}
		}
		/* Set clock rate to new level */
		rc = clk_set_rate(tbl_entry->clk, tbl_entry->freq[new_vdd_level]);
		if (rc) {
			d_mpr_e("%s: Failed to throttle the clk csid(%d)\n",
				__func__, tbl_entry->clk_src_id);
			return rc;
		}
		/* Verify the clock rate was actually set with retry logic */
		actual_rate = clk_get_rate(tbl_entry->clk);
		requested_rate = tbl_entry->freq[new_vdd_level];
		while (actual_rate != requested_rate && retry_count < max_retries) {
			d_mpr_w("%s: clk rate mismatch for %s req %llu, actual %llu, retries %d\n",
				__func__, tbl_entry->name,
				requested_rate, actual_rate,
				retry_count);
			usleep_range(100, 200); /* 100 - 200 microseconds delay */
			actual_rate = clk_get_rate(tbl_entry->clk);
			retry_count++;
		}
		if (actual_rate != requested_rate) {
			d_mpr_e("%s: Clk mismatch for %s after %d retries: req %llu, act %llu\n",
				__func__, tbl_entry->name, max_retries,
				tbl_entry->freq[new_vdd_level], actual_rate);
			return -EINVAL;
		}
		d_mpr_h("%s: %s throttled to %llu\n",
			__func__, tbl_entry->name, tbl_entry->freq[new_vdd_level]);
		/* Update client state */
		tbl_entry->clk_rate = tbl_entry->freq[new_vdd_level];
		tbl_entry->vdd_level = new_vdd_level;
		tbl_entry->reserve = false;
	}
	return 0;
}

int mmrm_clk_client_setval(struct mmrm_clk_mgr *clk_mgr,
	struct mmrm_client *client,
	struct mmrm_client_data *client_data,
	unsigned long val)
{
	if (!clk_mgr || !clk_mgr->clk_client_ops ||
		!clk_mgr->clk_client_ops->clk_client_setval) {
		d_mpr_e("%s: invalid clk mgr\n", __func__);
		return -EINVAL;
	}

	return clk_mgr->clk_client_ops->clk_client_setval(
		clk_mgr, client, client_data, val);
}

int mmrm_clk_client_setval_inrange(struct mmrm_clk_mgr *clk_mgr,
	struct mmrm_client *client,
	struct mmrm_client_data *client_data,
	struct mmrm_client_res_value *val)
{
	if (!clk_mgr || !clk_mgr->clk_client_ops ||
		!clk_mgr->clk_client_ops->clk_client_setval_inrange) {
		d_mpr_e("%s: invalid clk mgr\n", __func__);
		return -EINVAL;
	}

	return clk_mgr->clk_client_ops->clk_client_setval_inrange(
		clk_mgr, client, client_data, val);
}

int mmrm_clk_client_getval(struct mmrm_clk_mgr *clk_mgr,
	struct mmrm_client *client,
	struct mmrm_client_res_value *val)
{
	if (!clk_mgr || !clk_mgr->clk_client_ops ||
		!clk_mgr->clk_client_ops->clk_client_getval) {
		d_mpr_e("%s: invalid clk mgr\n", __func__);
		return -EINVAL;
	}

	return clk_mgr->clk_client_ops->clk_client_getval(
		clk_mgr, client, val);
}

int mmrm_clk_print_enabled_client_info(struct mmrm_clk_mgr *clk_mgr,
	char *buf, int sz)
{
	if (!clk_mgr || !clk_mgr->clk_client_ops ||
		!clk_mgr->clk_client_ops->clk_print_enabled_client_info) {
		d_mpr_e("%s: invalid clk mgr\n", __func__);
		return -EINVAL;
	}

	return clk_mgr->clk_client_ops->clk_print_enabled_client_info(
		clk_mgr, buf, sz);
}
