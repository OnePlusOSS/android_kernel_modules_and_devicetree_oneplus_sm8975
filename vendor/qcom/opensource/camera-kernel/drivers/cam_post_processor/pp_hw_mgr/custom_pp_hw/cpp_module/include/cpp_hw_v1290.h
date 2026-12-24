/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 */

#ifndef _CPP_HW_V1290_H_
#define _CPP_HW_V1290_H_

#include "cam_common_util.h"
#include "cam_cpp_top.h"
#include "cam_cpp_core.h"

static int cam_cpp_v1290_override_cb(void *hw_info)
{
	struct cam_cpp_hw_core_info *core_info = (struct cam_cpp_hw_core_info *)hw_info;
	struct cam_cpp_hw_info *cpp_hw = NULL;
	struct cam_common_rd_bus_hw_info *rd_bus = NULL;
	struct cam_common_wr_bus_hw_info *wr_bus = NULL;

	cpp_hw = (struct cam_cpp_hw_info *)core_info->hw_info;
	core_info->hw_info = cpp_hw->base;

	/* Override values over the base values */
	cpp_hw = cpp_hw->base;
	if (cpp_hw && cpp_hw->override_cb)
		cpp_hw->override_cb(cpp_hw);

	rd_bus = cpp_hw->rd_bus_hw_info;
	wr_bus = cpp_hw->wr_bus_hw_info;

	/* RD bus CLIENT_4 added */
	rd_bus->core_caps.valid_rm_client_mask = 0x1F;

	/* WR bus CLIENT_4 added */
	wr_bus->core_caps.valid_wm_client_mask = 0x1F;

	return 0;
}

static struct cam_cpp_hw_info cpp_v1290_hw_info = {
	.override_cb = cam_cpp_v1290_override_cb,
	.base = &cpp_v1190_hw_info,
};

#endif /* _CPP_HW_V1290_H_ */
