// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 */

#include <linux/slab.h>
#include "cam_cpp_module.h"
#include "cam_pp_hw_mgr_intf.h"
#include "cam_mem_mgr_api.h"

struct cam_cpp_module_data {
	struct cam_cpp_mod_hw_info *mod_hw_info;
	struct cam_hw_intf *hw_intf;
	struct cam_hw_soc_info *soc_info;
};

/*
 * Stub for HW deinit (power off sequence)
 *
 * This function will be invoked when the HW is being deinitialized
 *
 * @priv:      Refers to the module's private data, initialized at probe
 * @init_args: Refers to the deinit args, generally null
 * @arg_size:  Refers to the size of the deinit args, generally null
 *
 * Leave it empty if no additional handling is needed
 */
static int __cam_cpp_mod_deinit_hw(void *priv,
	void *deinit_args, uint32_t arg_size)
{
	struct cam_cpp_module_data *cpp_mod_data =
		(struct cam_cpp_module_data *)priv;
	struct cam_cpp_mod_hw_info *mod_hw_info;
	struct cam_hw_soc_info *soc_info;

	if (!cpp_mod_data)
		return -EINVAL;

	mod_hw_info = cpp_mod_data->mod_hw_info;
	soc_info = cpp_mod_data->soc_info;

	/* Disable the interrupts */
	cam_io_w_mb(0,
		soc_info->reg_map[0].mem_base +
		mod_hw_info->common_reg->mod_cpp_irq_mask);

	CAM_DBG(CAM_PP, "Enabled irqs with mask: 0x%x",
		mod_hw_info->common_values->mod_err_irq_mask);

	return 0;
}

/*
 * Stub for HW init (power on sequence)
 *
 * This function will be invoked when the HW is being initialized
 *
 * @priv:      Refers to the module's private data, initialized at probe
 * @init_args: Refers to the init args, generally null
 * @arg_size:  Refers to the size of the init args, generally null
 *
 * Leave it empty if no additional handling is needed
 */
static int __cam_cpp_mod_init_hw(void *priv,
	void *init_args, uint32_t arg_size)
{
	struct cam_cpp_module_data *cpp_mod_data =
		(struct cam_cpp_module_data *)priv;
	struct cam_cpp_mod_hw_info *mod_hw_info;
	struct cam_hw_soc_info *soc_info;

	if (!cpp_mod_data)
		return -EINVAL;

	mod_hw_info = cpp_mod_data->mod_hw_info;
	soc_info = cpp_mod_data->soc_info;

	/* Enable the interrupts */
	cam_io_w_mb(mod_hw_info->common_values->intr_en_mask,
		soc_info->reg_map[0].mem_base +
		mod_hw_info->common_reg->intr_en);
	cam_io_w_mb(mod_hw_info->common_values->mod_err_irq_mask,
		soc_info->reg_map[0].mem_base +
		mod_hw_info->common_reg->mod_cpp_irq_mask);

	CAM_DBG(CAM_PP, "Enabled irqs with mask: 0x%x",
		mod_hw_info->common_values->mod_err_irq_mask);

	return 0;
}

/*
 * Stub for processing specific commands
 *
 * This function will be invoked from the HW manager for any specific
 * cmd
 *
 * @priv:      Refers to the module's private data, initialized at probe
 * @cmd_type:  Refers to the cmd type that is expected to be processed
 * @cmd_args:  Refers to the args associated for that cmd type
 * @arg_size:  Refers to the size of cmd_args
 *
 * Example usage: On IRQ_BH if required specific debug registers can be read
 * Leave it empty if no additional handling is needed
 */
static int __cam_cpp_mod_process_cmd(
	void *priv, uint32_t cmd_type, void *cmd_args, uint32_t arg_size)
{
	switch (cmd_type) {
	case CAM_PP_HW_QUERY_CAPS:
		fallthrough;
	default:
		break;
	};

	return 0;
}

static int __cam_cpp_mod_dump_debug_regs(
	struct cam_hw_soc_info *soc_info,
	struct cam_cpp_mod_hw_info *mod_hw_info)
{
	uint8_t log_buf[512];
	size_t len = 0;
	uint32_t base_addr = mod_hw_info->common_reg->debug_reg_0;

	for (int i = 0; i < mod_hw_info->common_values->num_debug; i++)
		CAM_INFO_BUF(CAM_PP, log_buf, 512, &len,
			"Debug_%d: 0x%x", i, cam_io_r(soc_info->reg_map[0].mem_base +
				base_addr + (i * 4)));

	if (len)
		CAM_INFO(CAM_PP, "CPP Debug status registers %s", log_buf);

	return 0;
}


/*
 * Stub for bottom half interrupt handler
 *
 * This function will be invoked when the module bit is set in the top
 * status register.
 *
 * @priv: Refers to the module's private data, initialized at probe
 * @data: Refers to the cam_pp_irq_th_data structure (defined in the HW
 *        interface header)
 *
 * Leave it empty if no additional handling is needed
 */
static int __cam_cpp_mod_irq_bottom_half(void *priv, void *data)
{
	struct cam_cpp_module *cpp_mod = (struct cam_cpp_module *)priv;
	struct cam_cpp_module_data *cpp_mod_data =
		(struct cam_cpp_module_data *)cpp_mod->module_data;
	struct cam_pp_irq_th_data *th_data = (struct cam_pp_irq_th_data *)data;
	struct cam_cpp_mod_hw_info *mod_hw_info = cpp_mod_data->mod_hw_info;
	struct cam_hw_soc_info *soc_info = cpp_mod_data->soc_info;

	if (th_data->is_err) {
		for (int i = 0; i < mod_hw_info->num_module_errors; i++) {
			if (th_data->cpp_status & mod_hw_info->module_error_desc[i].bit_post)
				CAM_ERR(CAM_PP, "Error desc: %s",
					mod_hw_info->module_error_desc[i].desc);
				th_data->err_code = CAM_PP_ERR_TYPE_HW_CFG_ERROR;
		}
		__cam_cpp_mod_dump_debug_regs(soc_info, mod_hw_info);
	}

	/* Handle Non Errors */
	return 0;
}


/*
 * Stub for top half interrupt handler
 *
 * This function will be invoked when the module bit is set in the top
 * status register.
 *
 * @priv: Refers to the module's private data, initialized at probe
 * @data: Refers to the cam_pp_irq_th_data structure (defined in the HW
 *        interface header)
 *
 * At the minimum, implement the irq clear. Leave it empty if no additional
 * handling is needed
 */
static int __cam_cpp_mod_irq_top_half(void *priv, void *data)
{
	struct cam_cpp_module *cpp_mod = (struct cam_cpp_module *)priv;
	struct cam_pp_irq_th_data *th_data = (struct cam_pp_irq_th_data *)data;
	struct cam_cpp_module_data *cpp_mod_data =
		(struct cam_cpp_module_data *)cpp_mod->module_data;
	struct cam_cpp_mod_hw_info *mod_hw_info = cpp_mod_data->mod_hw_info;
	struct cam_hw_soc_info *soc_info = cpp_mod_data->soc_info;

	/* Read status */
	th_data->cpp_status = cam_io_r(soc_info->reg_map[0].mem_base +
		mod_hw_info->common_reg->mod_cpp_irq_status);

	/* Clear status */
	cam_io_w(th_data->cpp_status, soc_info->reg_map[0].mem_base +
		mod_hw_info->common_reg->mod_cpp_irq_clear);

	/* Process status */
	if (th_data->cpp_status & mod_hw_info->common_values->mod_err_irq_mask) {
		CAM_ERR(CAM_PP, "CPP error encountered status: 0x%x", th_data->cpp_status);
		th_data->is_err = true;
	}

	/* Core Clear */
	cam_io_w(mod_hw_info->common_values->core_clear_mask,
		soc_info->reg_map[0].mem_base + mod_hw_info->common_reg->mod_irq_cmd);

	return 0;
}

/*
 * Stub for module initialize at probe
 *
 * This function will be invoked when the driver is probed
 *
 * @soc_info:        Refers to the HW's SOC info
 * @hw_intf:         Refers to HW intf ptr
 * @cip_mod_hw_info: Refers to module specific HW info
 * @mod_init:        Refers to module initialization parameters, to be used by top
 *
 * Leave it empty if no additional handling is needed
 */
int cam_cpp_module_init(
	struct cam_hw_soc_info *soc_info,
	struct cam_hw_intf *hw_intf,
	struct cam_cpp_mod_hw_info *cpp_mod_hw_info,
	struct cam_cpp_module **mod_init)
{
	struct cam_cpp_module *cpp_mod;
	struct cam_cpp_module_data *mod_data;

	cpp_mod = CAM_MEM_ZALLOC(sizeof(struct cam_cpp_module), GFP_KERNEL);
	if (!cpp_mod)
		return -ENOMEM;

	mod_data =  CAM_MEM_ZALLOC(sizeof(struct cam_cpp_module_data), GFP_KERNEL);
	if (!mod_data) {
		CAM_MEM_FREE(cpp_mod);
		return -ENOMEM;
	}

	mod_data->soc_info = soc_info;
	mod_data->mod_hw_info = cpp_mod_hw_info;
	mod_data->hw_intf = hw_intf;


	cpp_mod->module_data = (void *)mod_data;
	*mod_init = cpp_mod;

	cpp_mod->hw_ops.init = __cam_cpp_mod_init_hw;
	cpp_mod->hw_ops.deinit = __cam_cpp_mod_deinit_hw;
	cpp_mod->hw_ops.process_cmd = __cam_cpp_mod_process_cmd;
	cpp_mod->mod_th = __cam_cpp_mod_irq_top_half;
	cpp_mod->mod_bh = __cam_cpp_mod_irq_bottom_half;

	return 0;
}

/*
 * Stub for module deinitialize at probe
 *
 * This function will be invoked when the driver is removed
 * @mod_init: Refers to module initialization parameters, that were previously setup
 *
 * Leave it empty if no additional handling is needed
 */
void cam_cpp_module_deinit(struct cam_cpp_module **mod_init)
{
	struct cam_cpp_module *cpp_mod = *mod_init;
	struct cam_cpp_module_data *mod_data = (struct cam_cpp_module_data *)cpp_mod->module_data;

	CAM_MEM_FREE(mod_data);
	CAM_MEM_FREE(cpp_mod);
}
