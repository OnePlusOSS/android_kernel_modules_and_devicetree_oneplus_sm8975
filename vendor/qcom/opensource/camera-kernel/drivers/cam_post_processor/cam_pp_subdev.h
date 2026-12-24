/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 */

#ifndef _CAM_PP_SUBDEV_H_
#define _CAM_PP_SUBDEV_H_

#include <linux/of.h>

#include "cam_subdev.h"
#include "cam_hw_mgr_intf.h"
#include "cam_pp_hw_mgr_intf.h"
#include "cam_context.h"
#include "cam_pp_context.h"

/**
 * struct cam_pp_subdev - Camera PP V4l2 subdevice node
 *
 * @sd:                    Common camera subdevice node
 * @ctx:                   PP base context storage
 * @ctx_pp:                PP private context storage
 * @subdev_cfg:            PP subdev static config
 * @hw_mgr:                PP HW Mgr
 * @pp_mutex:              PP dev lock
 * @open_cnt:              Open device count
 * @subdev_type:           Determines the subdev type
 */
struct cam_pp_subdev {
	struct cam_subdev                sd;
	struct cam_context              *ctx;
	struct cam_pp_context           *ctx_pp;
	const struct cam_pp_subdev_cfg  *subdev_cfg;
	void                            *hw_mgr;
	struct mutex                     pp_mutex;
	int32_t                          open_cnt;
	int32_t                          subdev_type;
};

/**
 * @brief : API to register PP dev to platform framework.
 * @return struct platform_device pointer on success, or ERR_PTR() on error.
 */
int cam_pp_subdev_init_module(void);

/**
 * @brief : API to remove PP dev from platform framework.
 */
void cam_pp_subdev_exit_module(void);

#endif /* _CAM_PP_SUBDEV_H_ */
