/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 */

#ifndef _CAM_TFE972_H_
#define _CAM_TFE972_H_

#include "cam_tfe970.h"

static int cam_tfe972_override_cb(void *hw_info)
{
	struct cam_vfe_hw_info *base;
	struct cam_vfe_hw_info *vfe_hw_info;
	struct cam_vfe_bus_ver3_hw_info *bus_hw_info;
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
	if (!vfe_hw_info->bus_hw_info) {
		CAM_ERR(CAM_ISP, "BUS HW Info is NULL");
		return -EINVAL;
	}

	bus_hw_info = (struct cam_vfe_bus_ver3_hw_info *)vfe_hw_info->bus_hw_info;

	/* Enable 24th bit in WM mask as PIXEL RAW port is added in v972*/
	bus_hw_info->valid_wm_mask |= (1 << TFE_BUS_970_CLIENT_PIXEL_RAW);

	CAM_DBG(CAM_ISP, "v972 tfe Override Complete!");
	return 0;
}

static struct cam_vfe_hw_info cam_tfe972_hw_info = {
	.base          = &cam_tfe970_hw_info,
	.override_cb   = cam_tfe972_override_cb,
};

#endif /* _CAM_TFE972_H_ */
