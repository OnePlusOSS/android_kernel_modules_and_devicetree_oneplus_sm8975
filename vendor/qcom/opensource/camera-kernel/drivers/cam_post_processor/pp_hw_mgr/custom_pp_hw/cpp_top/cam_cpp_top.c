// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 */

#include <linux/slab.h>
#include <linux/mutex.h>
#include <linux/spinlock_types.h>
#include "cam_cpp_top.h"
#include "cam_pp_hw_mgr_intf.h"
#include "cam_mem_mgr_api.h"

struct cam_cpp_top_data {
	uint32_t hw_version;
	struct cam_cpp_top_hw_info *top_hw_info;
	struct cam_hw_intf *hw_intf;
	struct cam_hw_soc_info *soc_info;
	struct completion reset_complete;
	struct mutex hw_mutex;
	spinlock_t hw_lock;
	struct cam_cpp_top_dependent_irq_handlers dep_handlers;
};

static int __cam_cpp_top_deinit_hw(void *priv,
	void *deinit_args, uint32_t arg_size)
{
	struct cam_cpp_top_data *cpp_top_data =
		(struct cam_cpp_top_data *)priv;
	struct cam_cpp_top_hw_info *top_hw_info =
		cpp_top_data->top_hw_info;
	struct cam_hw_soc_info *soc_info =
		cpp_top_data->soc_info;

	if (!cpp_top_data)
		return -EINVAL;

	/* Disable the interrupts */
	cam_io_w_mb(0,
		soc_info->reg_map[0].mem_base +
		top_hw_info->common_reg->top_irq_mask);
	CAM_DBG(CAM_PP, "Disabled irqs with mask: 0x%x",
		top_hw_info->common_values->subscribe_irq_mask);

	return 0;
}

static int __cam_cpp_top_init_hw(void *priv,
	void *init_args, uint32_t arg_size)
{
	struct cam_cpp_top_data *cpp_top_data =
		(struct cam_cpp_top_data *)priv;
	struct cam_cpp_top_hw_info *top_hw_info;
	struct cam_hw_soc_info *soc_info;

	if (!cpp_top_data)
		return -EINVAL;

	top_hw_info = cpp_top_data->top_hw_info;
	soc_info = cpp_top_data->soc_info;

	/* Enable the interrupts */
	cam_io_w_mb(top_hw_info->common_values->subscribe_irq_mask,
		soc_info->reg_map[0].mem_base +
		top_hw_info->common_reg->top_irq_mask);
	CAM_DBG(CAM_PP, "Enabled irqs with mask: 0x%x",
		top_hw_info->common_values->subscribe_irq_mask);

	return 0;
}

static int __cam_cpp_top_reset(void *priv,
	void *reset_args, uint32_t arg_size)
{
	int rc = 0;
	unsigned long rem_jiffies;
	struct cam_cpp_top_data *cpp_top_data =
		(struct cam_cpp_top_data *)priv;
	struct cam_cpp_top_hw_info *top_hw_info;
	struct cam_hw_soc_info *soc_info;

	if (!cpp_top_data)
		return -EINVAL;

	top_hw_info = cpp_top_data->top_hw_info;
	soc_info = cpp_top_data->soc_info;
	reinit_completion(&cpp_top_data->reset_complete);
	cam_io_w_mb(top_hw_info->common_values->rst_cmd,
		soc_info->reg_map[0].mem_base +
		top_hw_info->common_reg->rst_cmd);

	rem_jiffies = CAM_COMMON_WAIT_FOR_COMPLETION_TIMEOUT_ERRMSG(
		&cpp_top_data->reset_complete, msecs_to_jiffies(100), CAM_PP,
			"CPP SW reset failed");
	if (!rem_jiffies)
		rc = -ETIMEDOUT;

	return rc;
}

static void __cam_cpp_top_debug_check_module_status(
	uint32_t num_reg, uint64_t *reg_val,
	struct cam_cpp_top_data *cpp_top_data,
	struct cam_cpp_top_debug_reg_info (*status_list)[][8])
{
	bool found = false;
	uint32_t i, j;
	uint64_t val;
	size_t len = 0;
	uint8_t line_buf[256], log_buf[1024];

	if (!status_list)
		return;

	for (i = 0; i < num_reg; i++) {
		/* Check for ideal values */
		if (reg_val[i] == 0x55555555)
			continue;

		for (j = 0; j < 8; j++) {
			val = reg_val[i] >> (*status_list)[i][j].shift;
			val &= 0xF;
			if (val == 5)
				continue;

			snprintf(line_buf, 256, "\n\t%s [I:%llu V:%llu R:%llu]",
				(*status_list)[i][j].clc_name, ((val >> 2) & 1),
				((val >> 1) & 1), (val & 1));

			strlcat(log_buf, line_buf, 1024);
			found = true;
		}
		if (found)
			CAM_INFO_RATE_LIMIT(CAM_PP, "Check config for Debug%u - %s", i, log_buf);
		len = 0;
		found = false;
		memset(log_buf, 0, sizeof(uint8_t)*1024);
	}
}

static inline void __cam_cpp_top_dump_debug_regs(
	struct cam_cpp_top_data *cpp_top_data)
{
	int i = 0, val;
	struct cam_cpp_top_hw_info *top_hw_info =
		cpp_top_data->top_hw_info;
	struct cam_hw_soc_info *soc_info = cpp_top_data->soc_info;
	uint32_t num_regs = top_hw_info->common_reg->num_top_debug_reg;
	void __iomem *base = soc_info->reg_map[0].mem_base;
	uint64_t reg_val[CAM_CPP_NUM_TOP_DBG_REG_MAX] = {0};
	size_t len = 0;
	uint8_t log_buf[256];

	while (i < num_regs) {
		for (int j = 0; j < 4 && i < num_regs; j++, i++) {
			val = cam_io_r(base + top_hw_info->common_reg->top_debug[i]);
			reg_val[i] = (uint64_t)val;
			CAM_INFO_BUF(CAM_PP, log_buf, 256, &len,
				"status %2d : 0x%08x", i, val);
		}
		CAM_INFO(CAM_PP, "CPP Debug Status: %s", log_buf);
		len = 0;
	}

	__cam_cpp_top_debug_check_module_status(num_regs, reg_val,
		cpp_top_data, top_hw_info->top_debug_reg_info);
}

static int __cam_cpp_top_process_irq_bh(
	struct cam_cpp_top_data *cpp_top_data,
	struct cam_pp_irq_th_data *th_data)
{
	int rc;
	uint32_t violation_status;
	struct cam_hw_soc_info *soc_info = cpp_top_data->soc_info;
	struct cam_cpp_top_hw_info *top_hw_info =
		cpp_top_data->top_hw_info;
	struct cam_cpp_top_reg_values_cmn *data_cmn =
		cpp_top_data->top_hw_info->common_values;
	struct cam_common_rd_bus_irq_status  rd_irq_status = {0};
	struct cam_common_wr_bus_irq_status  wr_irq_status = {0};

	if (th_data->top_status & data_cmn->top_err_irq_mask) {
		violation_status = cam_io_r_mb(soc_info->reg_map[0].mem_base +
			top_hw_info->common_reg->violation_status);

		for (int i = 0; i < top_hw_info->num_top_errors; i++) {
			if (violation_status & BIT(i))
				CAM_ERR(CAM_PP, "Violation status: 0x%x err_desc: %s",
					violation_status, top_hw_info->top_err_desc[i].desc);
		}
		th_data->err_code = CAM_PP_ERR_TYPE_HW_VIOLATION;
		__cam_cpp_top_dump_debug_regs(cpp_top_data);
	}

	if (likely(cpp_top_data->dep_handlers.mod_bh)) {
		cpp_top_data->dep_handlers.mod_bh(cpp_top_data->dep_handlers.mod_priv,
			(void *)th_data);

		/* Dump debug for cpp mod errors */
		if (th_data->cpp_status & data_cmn->mod_err_irq_mask)
			__cam_cpp_top_dump_debug_regs(cpp_top_data);
	}

	if (th_data->rd_th_payload && (likely(cpp_top_data->dep_handlers.rd_bh))) {
		rc = cpp_top_data->dep_handlers.rd_bh(cpp_top_data->dep_handlers.common_bus_rd,
			th_data->rd_th_payload, &rd_irq_status);
		if (!rc && rd_irq_status.error_type) {
			th_data->is_err = true;
			th_data->err_code |= rd_irq_status.error_type;
		}
	}

	if (th_data->wr_th_payload && (likely(cpp_top_data->dep_handlers.wr_bh))) {
		rc = cpp_top_data->dep_handlers.wr_bh(cpp_top_data->dep_handlers.common_bus_wr,
			th_data->wr_th_payload, &wr_irq_status);
		if (!rc && wr_irq_status.error_type) {
			th_data->is_err = true;
			th_data->err_code |= wr_irq_status.error_type;
		}
	}

	return 0;
}

static int __cam_cpp_top_irq_top_half(void *priv, void *data)
{
	int need_bh = 0, rc;
	struct cam_cpp_top_data *cpp_top_data = (struct cam_cpp_top_data *)priv;
	struct cam_pp_irq_th_data *th_data = (struct cam_pp_irq_th_data *)data;
	struct cam_cpp_top_hw_info *top_hw_info = cpp_top_data->top_hw_info;
	struct cam_common_rd_bus_th_payload *rd_th_payload;
	struct cam_common_wr_bus_th_payload *wr_th_payload;
	struct cam_hw_soc_info *soc_info = cpp_top_data->soc_info;

	/* Read status */
	th_data->top_status = cam_io_r_mb(soc_info->reg_map[0].mem_base +
		top_hw_info->common_reg->top_irq_status);

	/* Clear status */
	cam_io_w_mb(th_data->top_status, soc_info->reg_map[0].mem_base +
		top_hw_info->common_reg->top_irq_clear);

	if (th_data->top_status & top_hw_info->common_values->top_rst_done_mask)
		complete_all(&cpp_top_data->reset_complete);

	if (th_data->top_status & top_hw_info->common_values->top_err_irq_mask)
		th_data->is_err = true;

	/* Read write status */
	if (likely(cpp_top_data->dep_handlers.wr_th)) {
		rc = cpp_top_data->dep_handlers.wr_th(cpp_top_data->dep_handlers.common_bus_wr,
			(void **)&wr_th_payload);
		if (!rc) {
			th_data->wr_th_payload = wr_th_payload;
			need_bh = 1;
		}
	}

	/* Read fetch status */
	if (likely(cpp_top_data->dep_handlers.rd_th)) {
		rc = cpp_top_data->dep_handlers.rd_th(cpp_top_data->dep_handlers.common_bus_rd,
			(void **)&rd_th_payload);
		if (!rc) {
			th_data->rd_th_payload = rd_th_payload;
			need_bh = 1;
		}
	}

	if (likely(cpp_top_data->dep_handlers.mod_th))
		cpp_top_data->dep_handlers.mod_th(cpp_top_data->dep_handlers.mod_priv, data);

	/* Issue global clear */
	cam_io_w_mb(top_hw_info->common_values->global_clear_mask,
		soc_info->reg_map[0].mem_base + top_hw_info->common_reg->top_irq_cmd);

	CAM_DBG(CAM_PP,
		"Top status: 0x%x mod_status: 0x%x need_bh: %s",
		th_data->top_status, th_data->cpp_status, CAM_BOOL_TO_YESNO(need_bh));

	return need_bh;
}

static int __cam_cpp_top_process_cmd(void *priv, uint32_t cmd_type,
	void *cmd_args, uint32_t arg_size)
{
	int rc = 0;
	struct cam_cpp_top_data *cpp_top_data = priv;

	if (!priv || !cmd_args) {
		CAM_ERR(CAM_PP, "Invalid priv: %pK cmd_args: %pK for cmd: %u",
			priv, cmd_args, cmd_type);
		return -EINVAL;
	}

	/* Validations for cmds done at core level - safe to use */
	switch (cmd_type) {
	case CAM_PP_HW_PROCESS_IRQ_BH:
		rc = __cam_cpp_top_process_irq_bh(cpp_top_data,
			(struct cam_pp_irq_th_data *)cmd_args);
		break;
	case CAM_PP_HW_QUERY_CAPS: {
		struct cam_pp_hw_capability *caps =
			(struct cam_pp_hw_capability *)cmd_args;

		caps->version = cpp_top_data->hw_version;
	}
		break;
	default:
		CAM_ERR(CAM_PP, "Unsupported cmd type: %u", cmd_type);
		return -EINVAL;

	}

	return rc;
}

int cam_cpp_top_init(struct cam_hw_soc_info *soc_info,
	struct cam_hw_intf *hw_intf, struct cam_cpp_top_dependent_irq_handlers *dependent_handlers,
	struct cam_cpp_top_hw_info *top_hw_info,
	struct cam_cpp_top **cpp_top_init)
{
	struct cam_cpp_top *cpp_top;
	struct cam_cpp_top_data *cpp_top_data;

	cpp_top = CAM_MEM_ZALLOC(sizeof(struct cam_cpp_top), GFP_KERNEL);
	if (!cpp_top)
		return -ENOMEM;

	cpp_top_data =  CAM_MEM_ZALLOC(sizeof(struct cam_cpp_top_data), GFP_KERNEL);
	if (!cpp_top_data) {
		CAM_MEM_FREE(cpp_top);
		return -ENOMEM;
	}

	cpp_top_data->soc_info = soc_info;
	cpp_top_data->top_hw_info = top_hw_info;
	cpp_top_data->hw_intf = hw_intf;
	mutex_init(&cpp_top_data->hw_mutex);
	spin_lock_init(&cpp_top_data->hw_lock);
	init_completion(&cpp_top_data->reset_complete);

	cpp_top->top_data = (void *)cpp_top_data;
	*cpp_top_init = cpp_top;

	/* Read HW version */
	cpp_top_data->hw_version = cam_io_r(
		soc_info->reg_map[0].mem_base + top_hw_info->common_reg->hw_version);
	cpp_top->hw_ops.reset = __cam_cpp_top_reset;
	cpp_top->hw_ops.init = __cam_cpp_top_init_hw;
	cpp_top->hw_ops.deinit = __cam_cpp_top_deinit_hw;
	cpp_top->hw_ops.process_cmd = __cam_cpp_top_process_cmd;
	cpp_top->cam_cpp_top_irq_th = __cam_cpp_top_irq_top_half;


	if (likely(dependent_handlers->wr_th)) {
		cpp_top_data->dep_handlers.wr_th = dependent_handlers->wr_th;
		cpp_top_data->dep_handlers.wr_bh = dependent_handlers->wr_bh;
		cpp_top_data->dep_handlers.common_bus_wr = dependent_handlers->common_bus_wr;
	}

	if (likely(dependent_handlers->rd_th))  {
		cpp_top_data->dep_handlers.rd_th = dependent_handlers->rd_th;
		cpp_top_data->dep_handlers.rd_bh = dependent_handlers->rd_bh;
		cpp_top_data->dep_handlers.common_bus_rd = dependent_handlers->common_bus_rd;
	}

	if (likely(dependent_handlers->mod_th)) {
		cpp_top_data->dep_handlers.mod_th = dependent_handlers->mod_th;
		cpp_top_data->dep_handlers.mod_bh = dependent_handlers->mod_bh;
		cpp_top_data->dep_handlers.mod_priv = dependent_handlers->mod_priv;
	}

	CAM_DBG(CAM_PP, "CPP top ver: 0x%x initialized", cpp_top_data->hw_version);
	return 0;
}

void cam_cpp_top_deinit(struct cam_cpp_top **cpp_top_deinit)
{
	struct cam_cpp_top *cpp_top = *cpp_top_deinit;
	struct cam_cpp_top_data *cpp_top_data = (struct cam_cpp_top_data *)cpp_top->top_data;

	mutex_destroy(&cpp_top_data->hw_mutex);
	CAM_MEM_FREE(cpp_top_data);
	CAM_MEM_FREE(cpp_top);
}
