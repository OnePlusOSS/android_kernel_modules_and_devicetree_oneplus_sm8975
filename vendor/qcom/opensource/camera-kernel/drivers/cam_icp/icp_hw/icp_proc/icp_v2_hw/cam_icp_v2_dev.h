/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (c) 2021, The Linux Foundation. All rights reserved.
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 */

#ifndef _CAM_ICP_V2_DEV_H_
#define _CAM_ICP_V2_DEV_H_

int cam_icp_v2_init_module(void);
void cam_icp_v2_exit_module(void);

uint32_t cam_icp_v2_get_device_num(void);

#endif /* _CAM_ICP_V2_DEV_H_ */
