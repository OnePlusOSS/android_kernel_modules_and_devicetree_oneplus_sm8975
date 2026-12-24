/* SPDX-License-Identifier: GPL-2.0-only
 *
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 */

#ifndef _CAM_CPP_DEV_H_
#define _CAM_CPP_DEV_H_

#include "cam_pp_hw_mgr_intf.h"

/**
 * @brief : API to retrieve cpp HW intf
 * @return struct cpp_hw_intf_data * on success, or ERR_PTR() on error
 *
 */
int cam_cpp_hw_init(struct cam_pp_hw_intf_data **cpp_hw_intf_data,
	uint32_t hw_idx);

/**
 * @brief : API to register custom postfilter HW interface to platform framework
 * @return struct platform_device pointer on success, or ERR_PTR() on error
 */
int cam_cpp_dev_init_module(void);

/**
 * @brief : API to remove custom postfilter HW interface from platform framework
 */
void cam_cpp_dev_exit_module(void);
#endif /* _CAM_CPP_DEV_H_ */
