/* SPDX-License-Identifier: GPL-2.0-only
 *
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 */

#ifndef _CAM_CPP_MODULE_H_
#define _CAM_CPP_MODULE_H_

#include "cam_hw_intf.h"


/*
 * @brief: Holds register offsets for the CPP module
 *
 * @mod_cpp_irq_status     : IRQ status register offset
 * @mod_cpp_irq_mask       : IRQ mask register offset
 * @mod_cpp_irq_clear      : IRQ clear register offset
 * @mod_irq_set            : IRQ set register offset
 * @mod_irq_cmd            : IRQ cmd register offset
 * @hw_version             : Hardware version register offset
 * @hw_status              : Hardware status register offset
 * @intr_en                : Interrupt enable register offset
 * @mod_cfg                : Module configuration register offset
 * @ip_mode                : IP mode selection register offset
 * @first_frame_sel        : First frame selection register offset
 * @image_size             : Image size configuration register offset
 * @grid_cnt               : Grid count register offset
 * @grid_size              : Grid size register offset
 * @output_bpp             : Output bits per pixel register offset
 * @image_fmt              : Image format register offset
 * @tone_en                : Tone mapping enable register offset
 * @fstats_en              : Frame statistics enable register offset
 * @crop_pos               : Crop position register offset
 * @crop_size              : Crop size register offset
 * @debug_reg_0            : Debug status register offset
 */
struct cam_cpp_mod_reg_offset_cmn {
	uint32_t mod_cpp_irq_status;
	uint32_t mod_cpp_irq_mask;
	uint32_t mod_cpp_irq_clear;
	uint32_t mod_irq_set;
	uint32_t mod_irq_cmd;
	uint32_t hw_version;
	uint32_t hw_status;
	uint32_t intr_en;
	uint32_t mod_cfg;
	uint32_t ip_mode;
	uint32_t first_frame_sel;
	uint32_t image_size;
	uint32_t grid_cnt;
	uint32_t grid_size;
	uint32_t output_bpp;
	uint32_t image_fmt;
	uint32_t tone_en;
	uint32_t fstats_en;
	uint32_t crop_pos;
	uint32_t crop_size;
	uint32_t debug_reg_0;
};


/*
 * @brief: Holds constant values for the CPP module
 *
 * @mod_err_irq_mask       : Error IRQ mask value
 * @num_debug              : Number of debug registers available
 * @intr_en_mask           : Mask to enable module events
 * @core_clear_mask        : Clear all core specified irq bits
 * @core_set_mask          : Set all core specified irq bits
 */
struct cam_cpp_mod_reg_values_cmn {
	uint32_t mod_err_irq_mask;
	uint32_t num_debug;
	uint32_t intr_en_mask;
	uint32_t core_clear_mask;
	uint32_t core_set_mask;
};

/*
 * @brief: Holds hardware information for CPP module
 *
 * @common_reg           : Pointer to common register offsets
 * @common_values        : Pointer to common register values
 * @num_module_errors    : Number of module-level errors
 * @module_error_desc    : Pointer to module error descriptors
 */
struct cam_cpp_mod_hw_info {
	struct cam_cpp_mod_reg_offset_cmn *common_reg;
	struct cam_cpp_mod_reg_values_cmn *common_values;
	uint32_t num_module_errors;
	struct cam_cpp_mod_irq_err_desc *module_error_desc;
};

typedef int (*cam_cpp_irq_module_handler)(void *priv, void *data);

struct cam_cpp_module {
	void *module_data;
	struct cam_hw_ops hw_ops;
	cam_cpp_irq_module_handler mod_th;
	cam_cpp_irq_module_handler mod_bh;
};


/*
 * @brief: Holds irq error desc from post processor core
 *
 * @bit_post: Interrupt status bit postion for the corresponding err event
 * @desc:     Error description
 */
struct cam_cpp_mod_irq_err_desc {
	uint32_t bit_post;
	uint8_t *desc;
};

/**
 * @brief : API to initialize any custom module specific ops
 *
 * @soc_info         : Pointer to the soc HW info
 * @hw_intf          : Pointer to the hardware intf for the CPP module
 * @cpp_mod_hw_info  : Pointer to the CPP module HW specific info
 * @cpp_mod_init     : Double pointer to the CPP module structure to be initialized
 *
 * @return           : 0 on success, negative error code on failure
 */
int cam_cpp_module_init(struct cam_hw_soc_info *soc_info,
	struct cam_hw_intf *hw_intf, struct cam_cpp_mod_hw_info *cpp_mod_hw_info,
	struct cam_cpp_module **cpp_mod_init);

/**
 * @brief : API to deinitialize custom module specific ops
 *
 * @cpp_mod_init     : Double pointer to the CPP module structure to be deinitialized
 */
void cam_cpp_module_deinit(struct cam_cpp_module **cpp_mod_init);
#endif /* _CAM_CPP_MODULE_H_ */
