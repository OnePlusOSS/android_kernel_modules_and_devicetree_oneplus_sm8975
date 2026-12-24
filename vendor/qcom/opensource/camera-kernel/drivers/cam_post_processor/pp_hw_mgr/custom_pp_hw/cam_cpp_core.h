/* SPDX-License-Identifier: GPL-2.0-only
 *
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 */

#ifndef _CAM_CPP_CORE_H_
#define _CAM_CPP_CORE_H_

#include "cam_subdev.h"
#include "cam_cpp_top.h"
#include "cam_cpp_module.h"
#include "cam_hw_mgr_intf.h"
#include "cam_hw_intf.h"
#include "cam_context.h"
#include "cam_soc_util.h"
#include "cam_pp_hw_mgr_intf.h"
#include "cam_common_rd_bus.h"
#include "cam_common_wr_bus.h"

#define CAM_CUSTOM_POST_PROCESSORS_DEV_MAX  1

/*
 * struct cam_cpp_hw_info
 *
 * @brief: CPP Static HW config and caps
 *
 * @top_hw_info:     CPP top HW info
 * @mod_hw_info:     CPP mod HW info
 * @rd_bus_hw_info:  Common bus rd hw info
 * @wr_bus_hw_info:  Common bus wr hw info
 * @override_cb:     Callback used to override and update HW information
 * @base:            Pointer to the base HW information to be overriddden
 */
struct cam_cpp_hw_info {
	struct cam_cpp_top_hw_info *top_hw_info;
	struct cam_cpp_mod_hw_info *mod_hw_info;
	struct cam_common_rd_bus_hw_info *rd_bus_hw_info;
	struct cam_common_wr_bus_hw_info *wr_bus_hw_info;
	int (*override_cb)(void *cpp_hw_core_info);
	void *base;
};

/*
 * struct cam_cpp_hw_core_info
 *
 * @brief: Core structure for managing the Camera Post-Processing (CPP) hardware context.
 *
 * @soc_info:      SoC-specific hardware info
 * @hw_info:       Static hardware config and capabilities for the CPP block.
 * @cpp_top:       CPP top HW interface
 * @common_bus_wr: Common bus write intf
 * @common_bus_rd: Common bus read intf
 * @cpp_mod:       Module-level config
 * @irq_cb_args:   IRQ callback registration arguments for handling CPP interrupts
 * @cpas_start:    Flag indicating whether CPAS has been initialized
 * @clk_en:        Flag indicating whether the CPP clock is currently enabled
 * @irq_test_en:   Flag to enable IRQ test mode for validation and debugging
 */
struct cam_cpp_hw_core_info {
	struct cam_hw_soc_info *soc_info;
	struct cam_cpp_hw_info *hw_info;
	struct cam_cpp_top *cpp_top;
	uint32_t *common_bus_wr;
	uint32_t *common_bus_rd;
	struct cam_cpp_module *cpp_mod;
	struct cam_pp_set_irq_cb_args irq_cb_args;
	bool cpas_start;
	bool clk_en;
	bool irq_test_en;
};


int cam_cpp_get_hw_caps(void *device_priv,
	void *get_hw_cap_args, uint32_t arg_size);
int cam_cpp_init_hw(void *device_priv,
	void *init_hw_args, uint32_t arg_size);
int cam_cpp_deinit_hw(void *hw_priv,
	void *deinit_hw_args, uint32_t arg_size);
int cam_cpp_reset(void *device_priv,
	void *reset_core_args, uint32_t arg_size);
int cam_cpp_reserve(void *device_priv,
	void *reserve_args, uint32_t arg_size);
int cam_cpp_release(void *device_priv,
	void *reserve_args, uint32_t arg_size);
int cam_cpp_start(void *device_priv,
	void *start_args, uint32_t arg_size);
int cam_cpp_stop(void *device_priv,
	void *stop_args, uint32_t arg_size);
int cam_cpp_process_cmd(void *device_priv, uint32_t cmd_type,
	void *cmd_args, uint32_t arg_size);
int cam_cpp_flush(void *device_priv,
	void *flush_args, uint32_t arg_size);

int cam_cpp_test_irq_line(void *hw_priv);

irqreturn_t cam_cpp_isr(int irq_num, void *data);

int cam_cpp_core_init(struct cam_cpp_hw_core_info *core_info,
	struct cam_hw_soc_info *soc_info, struct cam_hw_intf *hw_intf,
	struct cam_cpp_hw_info *hw_info);

int cam_cpp_core_deinit(struct cam_cpp_hw_core_info *core_info);

#endif /* _CAM_CPP_CORE_H */
