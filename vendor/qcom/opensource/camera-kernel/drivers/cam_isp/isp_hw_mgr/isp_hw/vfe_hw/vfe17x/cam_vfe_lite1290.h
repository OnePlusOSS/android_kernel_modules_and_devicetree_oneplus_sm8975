/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 */

#ifndef _CAM_VFE_LITE1290_H_
#define _CAM_VFE_LITE1290_H_

#include "cam_vfe_lite_common_reg_v1.h"

static int cam_vfe_lite_129x_override_cb(void *hw_info)
{
	struct cam_vfe_hw_info *vfe_hw_info;
	struct cam_vfe_hw_info *base;
	struct cam_vfe_top_ver4_hw_info *top_hw_info;
	int rc = 0;

	if (!hw_info) {
		CAM_ERR(CAM_ISP, "HW INFO is NULL");
		return -EINVAL;
	}

	vfe_hw_info = (struct cam_vfe_hw_info *)hw_info;
	if (!vfe_hw_info->base) {
		CAM_ERR(CAM_ISP, "no base found");
		return -EINVAL;
	}

	base = vfe_hw_info->base;
	if (base->override_cb) {
		rc = base->override_cb(base);
		if (rc) {
			CAM_ERR(CAM_ISP, "Base override callback failed: %d", rc);
			return rc;
		}
	}

	cam_vfe_core_copy_base_params(base, vfe_hw_info);
	if (!vfe_hw_info->top_hw_info) {
		CAM_ERR(CAM_ISP, "Top HW Info is NULL");
		return -EINVAL;
	}

	top_hw_info = (struct cam_vfe_top_ver4_hw_info *)vfe_hw_info->top_hw_info;
	if (!top_hw_info->query_reg) {
		CAM_ERR(CAM_ISP, "Query reg is NULL");
		return -EINVAL;
	}

	/* Override values over the base values */
	top_hw_info->top_hm_base = 0x10000;
	top_hw_info->bus_wr_base = 0x10800;

	top_hw_info->query_reg->dmi_cfg = 0x10024;
	top_hw_info->query_reg->dmi_lut_cfg = 0x10028;
	top_hw_info->query_reg->dmi_data = 0x1002C;

	CAM_DBG(CAM_ISP, "v1290 lite Override Complete!");
	return 0;
}

static struct cam_vfe_hw_info cam_vfe_lite_129x_hw_info = {
	.base                          = &cam_vfe_lite_common_reg_v1_hw_info,
	.override_cb                   = cam_vfe_lite_129x_override_cb,
};
#endif /* _CAM_VFE_LITE1290_H_ */
