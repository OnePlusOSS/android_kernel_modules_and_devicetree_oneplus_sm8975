/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 */

#ifndef _CAM_CPP_SOC_H_
#define _CAM_CPP_SOC_H_

#include "cam_soc_util.h"

/*
 * struct cam_cpp_soc_private:
 *
 * @Brief:                   Private SOC data specific to CPP HW Driver
 *
 * @cpas_handle:             Handle returned on registering with CPAS driver.
 *                           This handle is used for all further interface
 *                           with CPAS.
 * @cpas_version:            Camera HW version
 * @num_pid:                 Number of pids pertaining to custom post processor
 * @pid:                     PID list
 */
struct cam_cpp_soc_private {
	uint32_t  cpas_handle;
	uint32_t  cpas_version;
	uint32_t  num_pid;
	uint32_t *pid;
};

int cam_cpp_init_soc_resources(struct cam_hw_soc_info *soc_info,
	irq_handler_t cpp_irq_handler, void *irq_data);

int cam_cpp_enable_soc_resources(struct cam_hw_soc_info *soc_info);

int cam_cpp_disable_soc_resources(struct cam_hw_soc_info *soc_info,
	bool disable_clk);

int cam_cpp_update_clk_rate(struct cam_hw_soc_info *soc_info,
	uint32_t clk_rate);

int cam_cpp_toggle_clk(struct cam_hw_soc_info *soc_info, bool clk_enable);

void cam_cpp_deinit_soc_resources(struct cam_hw_soc_info *soc_info);
#endif /* _CAM_CPP_SOC_H_*/
