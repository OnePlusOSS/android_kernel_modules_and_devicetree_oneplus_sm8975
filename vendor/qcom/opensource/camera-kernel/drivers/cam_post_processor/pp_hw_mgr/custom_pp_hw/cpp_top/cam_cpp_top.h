/* SPDX-License-Identifier: GPL-2.0-only
 *
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 */

#ifndef _CAM_CPP_TOP_H_
#define _CAM_CPP_TOP_H_

#include "cam_hw_intf.h"
#include "cam_cpp_module.h"
#include "cam_common_rd_bus.h"
#include "cam_common_wr_bus.h"

#define CAM_CPP_NUM_PERF_CNTR_MAX 1
#define CAM_CPP_NUM_TOP_DBG_REG_MAX 4

/* Replace with common bus th */
typedef int (*cam_cpp_irq_bus_th)(void *priv, void *data);

/*
 * @brief: Holds violation error descriptions
 *
 * @desc:     Violation module description
 */
struct cam_cpp_top_viol_mod_desc {
	uint8_t *desc;
};


/*
 * @brief: Holds debug register information for CPP top module
 *
 * @shift:     Bit shift value used for register extraction
 * @clc_name:  Name of the CLC
 */
struct cam_cpp_top_debug_reg_info {
	uint32_t  shift;
	char     *clc_name;
};

/*
 * @brief: Holds performance counter register offsets for CPP top module
 *
 * @perf_count_cfg      : Configuration register for performance counter
 * @perf_always_count   : Register to count always-on cycles
 * @perf_busy_count     : Register to count busy cycles
 * @perf_stall_count    : Register to count stall cycles
 * @perf_count_status   : Status register for performance counter
 */
struct cam_cpp_top_perf_count_reg_offset {
	uint32_t perf_count_cfg;
	uint32_t perf_always_count;
	uint32_t perf_busy_count;
	uint32_t perf_stall_count;
	uint32_t perf_count_status;
};

/*
 * @brief: Holds common register offsets for CPP top module
 *
 * @hw_version                  : Hardware version register
 * @rst_cmd                     : Reset command register
 * @top_irq_status              : Top-level IRQ status register
 * @top_irq_mask                : Top-level IRQ mask register
 * @top_irq_clear               : Top-level IRQ clear register
 * @top_irq_set                 : Top-level IRQ set register
 * @top_irq_cmd                 : Top-level IRQ command register
 * @clk_cfg0                    : Clock configuration register 0
 * @clk_cfg1                    : Clock configuration register 1
 * @top_core_cfg                : Top core configuration register
 * @violation_status            : Violation status register
 * @num_perf_counters           : Number of performance counters
 * @perf_count_reg              : Array of performance counter register offsets
 * @image_y_throttle_cfg        : Y image throttle configuration register
 * @image_c_throttle_cfg        : C image throttle configuration register
 * @stats_grid_throttle_cfg     : Stats grid throttle configuration register
 * @stats_frame_throttle_cfg    : Stats frame throttle configuration register
 * @top_dbg_idle_status         : Debug idle status register
 * @top_dbg_cfg                 : Debug configuration register
 * @top_dbg_idle_override       : Debug idle override register
 * @top_test_bus_ctrl           : Test bus control register
 * @top_test_bus_status         : Test bus status register
 * @num_top_debug_reg           : Number of top debug registers
 * @num_core_debug_reg          : Number of core debug registers
 * @top_debug                   : Pointer to top debug register array
 * @core_debug                  : Pointer to core debug register array
 * @caps                        : CPP HW Capabilities
 */
struct cam_cpp_top_reg_offset_cmn {
	uint32_t hw_version;
	uint32_t rst_cmd;
	uint32_t top_irq_status;
	uint32_t top_irq_mask;
	uint32_t top_irq_clear;
	uint32_t top_irq_set;
	uint32_t top_irq_cmd;
	uint32_t clk_cfg0;
	uint32_t clk_cfg1;
	uint32_t top_core_cfg;
	uint32_t violation_status;
	uint32_t num_perf_counters;
	struct cam_cpp_top_perf_count_reg_offset
		perf_count_reg[CAM_CPP_NUM_PERF_CNTR_MAX];
	uint32_t image_y_throttle_cfg;
	uint32_t image_c_throttle_cfg;
	uint32_t stats_grid_throttle_cfg;
	uint32_t stats_frame_throttle_cfg;
	uint32_t top_dbg_idle_status;
	uint32_t top_dbg_cfg;
	uint32_t top_dbg_idle_override;
	uint32_t top_test_bus_ctrl;
	uint32_t top_test_bus_status;
	uint32_t num_top_debug_reg;
	uint32_t num_core_debug_reg;
	uint32_t *top_debug;
	uint32_t *core_debug;
	uint32_t caps;
};

/*
 * @brief: Holds common register values for CPP top module
 *
 * @cdm_wait_for_idle_bit   : Bit mask to wait for CDM idle
 * @cdm_wait_for_wr_done    : Bit mask to wait for CDM write done
 * @cdm_wait_for_rup_done   : Bit mask to wait for CDM rup done
 * @top_err_irq_mask        : Mask for top error IRQ
 * @mod_err_irq_mask        : Mask for mod error IRQ
 * @top_rst_done_mask       : Mask for reset done IRQ
 * @top_cpp_irq_mask        : Mask for CIP IRQ
 * @top_we_irq_mask         : Mask for write engine IRQ
 * @top_rd_irq_mask         : Mask for read engine IRQ
 * @top_idle_irq_mask       : Mask for top idle irq
 * @global_set_mask         : Global set mask
 * @rst_cmd                 : Reset command value
 * @subscribe_irq_mask      : IRQ subscription mask
 * @global_clear_mask       : Global clear mask
 */
struct cam_cpp_top_reg_values_cmn {
	uint32_t cdm_wait_for_idle_bit;
	uint32_t cdm_wait_for_wr_done;
	uint32_t cdm_wait_for_rup_done;
	uint32_t top_err_irq_mask;
	uint32_t mod_err_irq_mask;
	uint32_t top_mod_irq_mask;
	uint32_t top_rst_done_mask;
	uint32_t top_cpp_irq_mask;
	uint32_t top_we_irq_mask;
	uint32_t top_rd_irq_mask;
	uint32_t top_idle_irq_mask;
	uint32_t global_set_mask;
	uint32_t rst_cmd;
	uint32_t subscribe_irq_mask;
	uint32_t global_clear_mask;
};

/*
 * @brief: Holds hardware information for CPP top module
 *
 * @common_reg           : Pointer to common register offsets
 * @common_values        : Pointer to common register values
 * @num_top_errors       : Number of top-level errors
 * @top_err_desc         : Pointer to top error descriptors
 * @top_debug_reg_info   : Pointer to top debug register information
 */
struct cam_cpp_top_hw_info {
	struct cam_cpp_top_reg_offset_cmn *common_reg;
	struct cam_cpp_top_reg_values_cmn *common_values;
	uint32_t num_top_errors;
	struct cam_cpp_top_viol_mod_desc *top_err_desc;
	struct cam_cpp_top_debug_reg_info (*top_debug_reg_info)[][8];
};

/*
 * @brief: Holds dependent irq handlers information for CPP top module
 *
 * @rd_th          : Read th handler
 * @rd_bh          : Read bh handler
 * @common_bus_rd  : Read private data
 * @wr_th          : Write th handler
 * @wr_bh          : Write bh handler
 * @common_bus_wr  : Write private data
 * @mod_th         : Module th handler
 * @@mod_bh        : Module bh handler
 * @mod_priv       : Module private data
 */
struct cam_cpp_top_dependent_irq_handlers {
	/* Common bus read handlers */
	CAM_COMMON_RD_BUS_TOP_HALF rd_th;
	CAM_COMMON_RD_BUS_BOTTOM_HALF rd_bh;
	void *common_bus_rd;

	/* Common bus write handlers */
	CAM_COMMON_WR_BUS_TOP_HALF wr_th;
	CAM_COMMON_WR_BUS_BOTTOM_HALF wr_bh;
	void *common_bus_wr;

	cam_cpp_irq_module_handler mod_th;
	cam_cpp_irq_module_handler mod_bh;
	void *mod_priv;
};

/*
 * @brief: Main structure for CPP top module
 *
 * @top_data           : Pointer to top module data
 * @hw_ops             : Hardware operations
 * @cam_cpp_top_irq_th : IRQ th handler for CPP top module
 */
struct cam_cpp_top {
	void *top_data;
	struct cam_hw_ops hw_ops;
	int (*cam_cpp_top_irq_th)(void *priv, void *data);
};

/*
 * @brief:  Initializes the CPP top module with provided HW info
 *
 * @soc_info:        Pointer to the SoC information structure.
 * @hw_intf:         Pointer to the hardware interface structure.
 * @dependent_th:    Pointer to the structure containing dependent th handlers.
 * @top_hw_info:     Pointer to the structure containing top hardware information.
 * @cpp_top_init:    CPP top structure to be initialized.
 *
 * @return: 0 on success, negative error code on failure.
 */
int cam_cpp_top_init(struct cam_hw_soc_info *soc_info,
	struct cam_hw_intf *hw_intf, struct cam_cpp_top_dependent_irq_handlers *dependent_th,
	struct cam_cpp_top_hw_info *top_hw_info, struct cam_cpp_top **cpp_top_init);

/*
 * @brief:  Deinitializes the CPP top module and releases associated resources.
 *
 * @cpp_top_deinit: CPP top structure to be deinitialized.
 */
void cam_cpp_top_deinit(struct cam_cpp_top **cpp_top_deinit);

#endif /* _CAM_CPP_TOP_H_ */
