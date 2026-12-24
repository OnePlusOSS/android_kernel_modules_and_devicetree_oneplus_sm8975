// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 */

#include <linux/irqreturn.h>

#include "cam_cpp_core.h"
#include "cam_cpp_soc.h"
#include "cam_cdm_util.h"
#include "cam_hw.h"
#include "cam_debug_util.h"
#include "cam_pp_hw_mgr_intf.h"
#include "cam_mem_mgr_api.h"
#include "cam_cpas_api.h"

static int __cam_cpp_hw_vote_update(
	struct cam_cpp_hw_core_info *core_info,
	struct cam_pp_cpas_vote *cpas_vote)
{
	int rc;
	struct cam_hw_soc_info *soc_info =
		core_info->soc_info;
	struct cam_cpp_soc_private *soc_priv =
		soc_info->soc_private;

	if (cpas_vote->ahb_vote_valid)  {
		rc = cam_cpas_update_ahb_vote(soc_priv->cpas_handle,
			&cpas_vote->ahb_vote);
		if (rc)
			CAM_ERR(CAM_PERF, "AHB vote failed rc: %d", rc);
	}

	if (likely(cpas_vote->axi_vote_valid))  {
		rc = cam_cpas_update_axi_vote(soc_priv->cpas_handle,
			&cpas_vote->axi_vote);
		if (rc)
			CAM_ERR(CAM_PERF, "AXI vote failed rc: %d", rc);
	}

	return rc;
}

static int __cam_cpp_deinit_hw_util(
	struct cam_cpp_hw_core_info *core_info)
{
	int rc;
	struct cam_hw_soc_info *soc_info = core_info->soc_info;
	struct cam_cpp_soc_private *soc_priv = soc_info->soc_private;

	if ((!soc_info) || (!soc_priv)) {
		CAM_ERR(CAM_PP, "Invalid args soc_info: %pK soc_priv: %pK",
			soc_info, soc_priv);
		return -EINVAL;
	}

	rc = cam_cpp_disable_soc_resources(soc_info, core_info->clk_en);
	if (rc)
		CAM_ERR(CAM_PP, "Failed to disable soc platform rc: %d", rc);

	if (core_info->cpas_start) {
		rc = cam_cpas_stop(soc_priv->cpas_handle);
		if (!rc)
			core_info->cpas_start = false;
	}
	core_info->clk_en = false;
	return rc;
}


static int __cam_cpp_init_hw_util(
	struct cam_cpp_hw_core_info *core_info)
{
	int rc;
	struct cam_hw_soc_info *soc_info = core_info->soc_info;
	struct cam_cpp_soc_private *soc_priv  = soc_info->soc_private;
	struct cam_ahb_vote ahb_vote;
	struct cam_axi_vote axi_vote;

	if ((!soc_info) || (!soc_priv)) {
		CAM_ERR(CAM_PP, "Invalid args soc_info: %pK soc_priv: %pK",
			soc_info, soc_priv);
		return -EINVAL;
	}

	ahb_vote.type = CAM_VOTE_ABSOLUTE;
	ahb_vote.vote.level = CAM_LOWSVS_D1_VOTE;
	axi_vote.num_paths = 1;
	axi_vote.axi_path[0].path_data_type = CAM_AXI_PATH_DATA_ALL;
	axi_vote.axi_path[0].transac_type = CAM_AXI_TRANSACTION_WRITE;
	axi_vote.axi_path[0].camnoc_bw = CAM_CPAS_DEFAULT_AXI_BW;
	axi_vote.axi_path[0].mnoc_ab_bw = CAM_CPAS_DEFAULT_AXI_BW;
	axi_vote.axi_path[0].mnoc_ib_bw = CAM_CPAS_DEFAULT_AXI_BW;

	rc = cam_cpas_start(soc_priv->cpas_handle, &ahb_vote, &axi_vote);
	if (rc) {
		CAM_ERR(CAM_PP, "CPAS start failed with rc: %d", rc);
		return rc;
	}

	core_info->cpas_start = true;
	rc = cam_cpp_enable_soc_resources(soc_info);
	if (rc)
		goto cpas_stop;

	core_info->clk_en = true;
	return rc;

cpas_stop:
	cam_cpas_stop(soc_priv->cpas_handle);
	return rc;
}


irqreturn_t cam_cpp_isr(int irq_num, void *data)
{
	int need_bh = 0;
	struct cam_hw_info *cpp_hw;
	struct cam_cpp_top *cpp_top;
	struct cam_cpp_hw_core_info *core_info;
	struct cam_pp_irq_th_data cpp_irq_data = {0};

	if (!data)
		return IRQ_NONE;

	cpp_hw = (struct cam_hw_info *)data;
	core_info = (struct cam_cpp_hw_core_info *)cpp_hw->core_info;
	cpp_top = core_info->cpp_top;

	/* Read top status */
	if (likely(cpp_top->cam_cpp_top_irq_th))
		need_bh = cpp_top->cam_cpp_top_irq_th(cpp_top->top_data, &cpp_irq_data);

	/* Handle test interrupt for top */
	if (core_info->irq_test_en) {
		CAM_INFO(CAM_PP, "CPP Test IRQ validated");
		core_info->irq_test_en = false;
		complete(&cpp_hw->hw_complete);
		return IRQ_HANDLED;
	}

	cpp_irq_data.hw_type = CAM_PP_HW_TYPE_DEFAULT;
	spin_lock(&cpp_hw->hw_lock);
	if ((need_bh || cpp_irq_data.is_err) && core_info->irq_cb_args.hw_mgr_th)
		core_info->irq_cb_args.hw_mgr_th(core_info->irq_cb_args.priv,
			&cpp_irq_data);
	spin_unlock(&cpp_hw->hw_lock);

	return IRQ_HANDLED;
}

int cam_cpp_core_init(struct cam_cpp_hw_core_info *core_info,
	struct cam_hw_soc_info *soc_info, struct cam_hw_intf *hw_intf,
	struct cam_cpp_hw_info *hw_info)
{
	int rc;
	struct cam_cpp_top_dependent_irq_handlers dependent_handlers = {0};

	core_info->soc_info = soc_info;
	if (hw_info->override_cb) {
		rc = hw_info->override_cb((void *)core_info);
		if (rc) {
			CAM_ERR(CAM_PP, "CPP[%u] override init failed with rc: %d",
				hw_intf->hw_idx, rc);
			return rc;
		}

		if (!core_info->hw_info || !core_info->hw_info->rd_bus_hw_info ||
			!core_info->hw_info->wr_bus_hw_info) {
			CAM_ERR(CAM_PP, "CPP[%u] override resulted in invalid hw_info",
				hw_intf->hw_idx);
			return -EINVAL;
		}

		CAM_DBG(CAM_PP, "CPP[%u] hw_info overridden", hw_intf->hw_idx);
	}

	/* Power on the core */
	__cam_cpp_init_hw_util(core_info);

	/* Bus Rd init */
	core_info->common_bus_rd = cam_common_rd_bus_init(hw_info->rd_bus_hw_info,
		soc_info->reg_map[0].mem_base, hw_intf->hw_idx);
	if (IS_ERR_OR_NULL(core_info->common_bus_rd))  {
		rc = -EINVAL;
		goto bus_rd_init_failed;
	}

	/* Bus Wr init */
	core_info->common_bus_wr = cam_common_wr_bus_init(hw_info->wr_bus_hw_info,
		soc_info->reg_map[0].mem_base, hw_intf->hw_idx);
	if (IS_ERR_OR_NULL(core_info->common_bus_wr)) {
		rc = -EINVAL;
		goto bus_wr_init_failed;
	}

	/* Submodule init */
	rc =  cam_cpp_module_init(soc_info, hw_intf, hw_info->mod_hw_info,
		&core_info->cpp_mod);
	if (rc)
		goto mod_init_failed;

	/* Initialized with common bus output settings after core setup */
	rc = cam_common_wr_bus_get_handlers(core_info->common_bus_wr,
		&dependent_handlers.wr_th, &dependent_handlers.wr_bh);
	if (rc) {
		CAM_ERR(CAM_PP, "Failed to get WR bus handlers rc=%d", rc);
		goto mod_init_failed;
	}
	dependent_handlers.common_bus_wr = core_info->common_bus_wr;

	rc = cam_common_rd_bus_get_handlers(core_info->common_bus_rd,
		&dependent_handlers.rd_th, &dependent_handlers.rd_bh);
	if (rc) {
		CAM_ERR(CAM_PP, "Failed to get RD bus handlers rc=%d", rc);
		goto mod_init_failed;
	}
	dependent_handlers.common_bus_rd = core_info->common_bus_rd;

	dependent_handlers.mod_th = core_info->cpp_mod->mod_th;
	dependent_handlers.mod_bh = core_info->cpp_mod->mod_bh;
	dependent_handlers.mod_priv = core_info->cpp_mod;

	rc = cam_cpp_top_init(soc_info, hw_intf, &dependent_handlers, hw_info->top_hw_info,
		&core_info->cpp_top);
	if (rc)
		goto top_init_failed;

	/* Power off the core */
	__cam_cpp_deinit_hw_util(core_info);
	return rc;

top_init_failed:
	cam_cpp_module_deinit(&core_info->cpp_mod);
	core_info->cpp_top = NULL;
mod_init_failed:
	cam_common_wr_bus_deinit(core_info->common_bus_wr);
	core_info->common_bus_wr = NULL;
bus_wr_init_failed:
	cam_common_rd_bus_deinit(core_info->common_bus_rd);
	core_info->common_bus_rd = NULL;
bus_rd_init_failed:
	__cam_cpp_deinit_hw_util(core_info);
	return rc;
}

int cam_cpp_core_deinit(struct cam_cpp_hw_core_info *core_info)
{
	cam_common_rd_bus_deinit(core_info->common_bus_rd);
	cam_common_wr_bus_deinit(core_info->common_bus_wr);
	core_info->common_bus_wr = NULL;
	core_info->common_bus_rd = NULL;
	cam_cpp_top_deinit(&core_info->cpp_top);
	return 0;
}

int cam_cpp_get_hw_caps(void *hw_priv,
	void *get_hw_cap_args, uint32_t arg_size)
{
	return 0;
}

int cam_cpp_init_hw(void *hw_priv,
	void *init_hw_args, uint32_t arg_size)
{
	int rc = 0;
	struct cam_hw_info *cpp_dev = hw_priv;
	struct cam_cpp_hw_core_info *core_info;
	struct cam_hw_soc_info *soc_info;
	struct cam_cpp_soc_private *soc_priv;
	struct cam_cpp_top *cpp_top;
	struct cam_cpp_module *cpp_mod;

	if (!hw_priv) {
		CAM_ERR(CAM_PP, "Invalid hw priv %pK", hw_priv);
		return -EINVAL;
	}

	core_info = (struct cam_cpp_hw_core_info *)cpp_dev->core_info;
	soc_info = core_info->soc_info;
	soc_priv = soc_info->soc_private;
	cpp_top = core_info->cpp_top;
	cpp_mod = core_info->cpp_mod;

	rc = __cam_cpp_init_hw_util(core_info);
	if (rc)
		return rc;

	if (cpp_top->hw_ops.init) {
		rc = cpp_top->hw_ops.init(cpp_top->top_data, NULL, 0x0);
		if (rc)
			goto disable_soc;
	}

	if (cpp_mod->hw_ops.init) {
		rc = cpp_mod->hw_ops.init(cpp_mod->module_data, NULL, 0x0);
		if (rc)
			goto deinit_top;
	}

	if (core_info->common_bus_rd) {
		rc = cam_common_bus_rd_init_hw(core_info->common_bus_rd);
		if (rc)
			goto deinit_mod;
	}

	if (core_info->common_bus_wr) {
		rc = cam_common_bus_wr_init_hw(core_info->common_bus_wr);
		if (rc)
			goto deinit_rd;
	}

	return rc;

deinit_rd:
	if (core_info->common_bus_rd)
		cam_common_bus_rd_deinit_hw(core_info->common_bus_rd);
deinit_mod:
	if (cpp_mod->hw_ops.deinit)
		cpp_mod->hw_ops.deinit(cpp_mod->module_data, NULL, 0x0);
deinit_top:
	if (cpp_top->hw_ops.deinit)
		cpp_top->hw_ops.deinit(cpp_top->top_data, NULL, 0x0);
disable_soc:
	__cam_cpp_deinit_hw_util(core_info);
	return rc;
}

int cam_cpp_deinit_hw(void *hw_priv,
	void *deinit_hw_args, uint32_t arg_size)
{
	struct cam_hw_info *cpp_dev = hw_priv;
	struct cam_cpp_top *cpp_top;
	struct cam_cpp_hw_core_info *core_info = NULL;
	struct cam_cpp_module *cpp_mod;

	if (!hw_priv) {
		CAM_ERR(CAM_PP, "Invalid hw priv %pK", hw_priv);
		return -EINVAL;
	}

	core_info = (struct cam_cpp_hw_core_info *)cpp_dev->core_info;
	cpp_top = core_info->cpp_top;
	cpp_mod = core_info->cpp_mod;

	if (cpp_top->hw_ops.deinit)
		cpp_top->hw_ops.deinit(cpp_top->top_data, NULL, 0x0);

	if (cpp_mod->hw_ops.deinit)
		cpp_mod->hw_ops.deinit(cpp_mod->module_data, NULL, 0x0);

	if (core_info->common_bus_rd)
		cam_common_bus_rd_deinit_hw(core_info->common_bus_rd);

	if (core_info->common_bus_wr)
		cam_common_bus_wr_deinit_hw(core_info->common_bus_wr);

	return __cam_cpp_deinit_hw_util(core_info);
}

int cam_cpp_reset(void *hw_priv,
	void *reset_core_args, uint32_t arg_size)
{
	int rc = -EOPNOTSUPP;
	struct cam_hw_info *cpp_dev = hw_priv;
	struct cam_cpp_hw_core_info *core_info;
	struct cam_cpp_top *cpp_top;

	if (!hw_priv) {
		CAM_ERR(CAM_PP, "Invalid hw priv %pK", hw_priv);
		return -EINVAL;
	}

	core_info = (struct cam_cpp_hw_core_info *)cpp_dev->core_info;
	cpp_top = core_info->cpp_top;

	if (likely(cpp_top->hw_ops.reset))
		rc = cpp_top->hw_ops.reset(cpp_top->top_data, NULL, 0x0);

	return rc;
}

int cam_cpp_reserve(void *device_priv,
	void *reserve_args, uint32_t arg_size)
{
	return -EOPNOTSUPP;
}

int cam_cpp_release(void *device_priv,
	void *reserve_args, uint32_t arg_size)
{
	return -EOPNOTSUPP;
}
int cam_cpp_start(void *device_priv,
	void *start_args, uint32_t arg_size)
{
	return -EOPNOTSUPP;
}

int cam_cpp_stop(void *device_priv,
	void *stop_args, uint32_t arg_size)
{
	return -EOPNOTSUPP;
}

int cam_cpp_process_cmd(void *dev_priv, uint32_t cmd_type,
	void *cmd_args, uint32_t cmd_arg_size)
{
	int rc = 0;
	struct cam_hw_info *cpp_dev = dev_priv;
	struct cam_hw_soc_info *soc_info = NULL;
	struct cam_cpp_hw_core_info *core_info = NULL;

	if (!dev_priv || !cmd_args) {
		CAM_ERR(CAM_PP, "Invalid dev_args: %pK cmd_args: %pK for cmd: %u",
			dev_priv, cmd_args, cmd_type);
		return -EINVAL;
	}

	soc_info = &cpp_dev->soc_info;
	core_info = (struct cam_cpp_hw_core_info *)cpp_dev->core_info;
	if ((!soc_info) || (!core_info)) {
		CAM_ERR(CAM_PP, "Invalid args soc_info: %pK core_info: %pK",
			soc_info, core_info);
		return -EINVAL;
	}

	switch (cmd_type) {
	case CAM_PP_HW_SET_IRQ_CB: {
		struct cam_pp_set_irq_cb_args *irq_cb_args =
			(struct cam_pp_set_irq_cb_args *)cmd_args;

		if (cmd_arg_size < sizeof(struct cam_pp_set_irq_cb_args)) {
			CAM_ERR(CAM_PP, "Invalid cmd args size: %u", cmd_arg_size);
			return -EINVAL;
		}

		spin_lock(&cpp_dev->hw_lock);
		core_info->irq_cb_args.hw_mgr_th = irq_cb_args->hw_mgr_th;
		core_info->irq_cb_args.priv = irq_cb_args->priv;
		spin_unlock(&cpp_dev->hw_lock);
	}
		break;
	case CAM_PP_HW_PROCESS_IRQ_BH: {
		struct cam_cpp_top *cpp_top = core_info->cpp_top;
		struct cam_pp_irq_th_data *th_data =
			(struct cam_pp_irq_th_data *)cmd_args;

		if (cmd_arg_size < sizeof(struct cam_pp_irq_th_data)) {
			CAM_ERR(CAM_PP, "Invalid cmd args size: %u", cmd_arg_size);
			return -EINVAL;
		}

		if (likely(cpp_top->hw_ops.process_cmd))
			rc = cpp_top->hw_ops.process_cmd(cpp_top->top_data,
				CAM_PP_HW_PROCESS_IRQ_BH, th_data, cmd_arg_size);
	}
		break;
	case CAM_PP_HW_QUERY_CAPS: {
		struct cam_cpp_top *cpp_top = core_info->cpp_top;
		struct cam_pp_hw_capability *caps =
			(struct cam_pp_hw_capability *)cmd_args;
		struct cam_common_rd_bus_hw_info *rd_hw =
			core_info->hw_info->rd_bus_hw_info;
		struct cam_common_wr_bus_hw_info *wr_hw =
			core_info->hw_info->wr_bus_hw_info;
		uint64_t valid_in = 0, valid_out = 0, valid_wm_mask;
		int i, j;

		if (cmd_arg_size < sizeof(struct cam_pp_hw_capability)) {
			CAM_ERR(CAM_PP, "Invalid cmd args size: %u", cmd_arg_size);
			return -EINVAL;
		}

		if (likely(cpp_top->hw_ops.process_cmd))
			rc = cpp_top->hw_ops.process_cmd(cpp_top->top_data,
				CAM_PP_HW_QUERY_CAPS, caps, cmd_arg_size);

		/*
		 * num_in/out_ports = num_in/out_res: the number of logical
		 * resource entries defined in rd/wr_hw_res_info[].  This is
		 * the index SPAN for arrays indexed by (res_type - base) and
		 * is the same across SoC variants that share the same hw_info
		 * table
		 *
		 * valid_in/out_mask is a bitmask of LOGICAL resources that are
		 * actually available on this SoC.  It is derived by checking
		 * whether every HW RM/WM used by each logical resource
		 * is present in valid_rm/wm_mask.
		 */
		for (i = 0; i < rd_hw->num_in_res; i++) {
			struct cam_common_rd_bus_res_hw_info *res =
				&rd_hw->rd_hw_res_info[i];
			bool ok = true;

			for (j = 0; j < res->max_num_planes; j++) {
				if (!(BIT_ULL(res->rm_idx[j]) &
					rd_hw->core_caps.valid_rm_client_mask)) {
					ok = false;
					break;
				}
			}
			if (ok)
				valid_in |= BIT_ULL(res->csl_res - rd_hw->in_res_base);
		}

		/* Count unique output resources; only plane 0 to avoid duplicates */
		valid_wm_mask = wr_hw->core_caps.valid_wm_client_mask;
		while (valid_wm_mask) {
			i = __ffs64(valid_wm_mask);
			valid_wm_mask &= ~BIT_ULL(i);

			if (!wr_hw->client_caps[i].csl_res)
				continue;

			if (wr_hw->client_caps[i].plane_idx == 0)
				valid_out |= BIT_ULL(wr_hw->client_caps[i].csl_res -
					wr_hw->out_res_base);
		}

		caps->num_in_ports   = rd_hw->num_in_res;
		caps->num_out_ports  = hweight64(valid_out);
		caps->valid_in_res_mask  = valid_in;
		caps->valid_out_res_mask = valid_out;
		CAM_DBG(CAM_PP,
			"CPP num_ports [in: %u out: %u] valid_res_mask [in: %u out: %u]",
			caps->num_in_ports, caps->num_out_ports,
			caps->valid_in_res_mask, caps->valid_out_res_mask);
	}
		break;
	case CAM_PP_HW_BW_VOTE: {
		struct cam_pp_cpas_vote *cpas_vote =
			(struct cam_pp_cpas_vote *)cmd_args;

		if (cmd_arg_size < sizeof(struct cam_pp_cpas_vote)) {
			CAM_ERR(CAM_PP, "Invalid cmd args size: %u", cmd_arg_size);
			return -EINVAL;
		}

		rc = __cam_cpp_hw_vote_update(core_info, cpas_vote);
	}
		break;
	case CAM_PP_HW_CLK_CONTROL: {
		struct cam_pp_clk_update_cmd *clk_upd_cmd =
			(struct cam_pp_clk_update_cmd *)cmd_args;
		struct cam_cpp_soc_private *soc_priv = soc_info->soc_private;
		struct cam_ahb_vote ahb_vote;
		uint32_t clk_rate;
		int32_t err, clk_level;

		if (cmd_arg_size < sizeof(struct cam_pp_clk_update_cmd)) {
			CAM_ERR(CAM_PP, "Invalid cmd args size: %u", cmd_arg_size);
			return -EINVAL;
		}

		clk_rate = clk_upd_cmd->req_clk_rate;
		CAM_DBG(CAM_PERF|CAM_PP, "CPP src clk rate = %d", clk_rate);

		/* Check for clk disable */
		if (clk_upd_cmd->clk_disable) {
			if (core_info->clk_en) {
				rc = cam_cpp_toggle_clk(soc_info, false);
				core_info->clk_en = false;
			}
			break;
		}

		if (!core_info->clk_en) {
			cam_cpp_toggle_clk(soc_info, true);
			core_info->clk_en = true;
		}

		rc = cam_cpp_update_clk_rate(soc_info, clk_rate);
		if (unlikely(rc))
			CAM_ERR(CAM_PERF, "Failed to update clk %d", clk_rate);

		err = cam_soc_util_get_clk_level(soc_info,
			clk_rate, soc_info->src_clk_idx,
			&clk_level);

		if (!err) {
			ahb_vote.type = CAM_VOTE_ABSOLUTE;
			ahb_vote.vote.level = clk_level;

			rc = cam_cpas_update_ahb_vote(soc_priv->cpas_handle, &ahb_vote);
			if (rc) {
				CAM_ERR(CAM_PERF, "Failed at updating ahb vote level rc: %d", rc);
				return rc;
			}

			rc = cam_cpas_update_axi_floor_lvl(soc_priv->cpas_handle, clk_level);
			if (rc) {
				CAM_ERR(CAM_PERF,
					"Failed at updating axi vote level clk_level: %d rc: %d",
					clk_level, rc);
				return rc;
			}
		}
	}
		break;
	case CAM_PP_HW_READ_CFG_UPD: {
		struct cam_pp_common_bus_config_update *bus_config_upd =
			(struct cam_pp_common_bus_config_update *)cmd_args;

		if (cmd_arg_size < sizeof(struct cam_pp_common_bus_config_update)) {
			CAM_ERR(CAM_PP, "Invalid cmd args size: %u", cmd_arg_size);
			return -EINVAL;
		}

		rc = cam_common_rd_bus_config_update(bus_config_upd->bus_ctx_hdl,
			bus_config_upd->config_update);
	}
		break;
	case CAM_PP_HW_WRITE_CFG_UPD: {
		struct cam_pp_common_bus_config_update *bus_config_upd =
			(struct cam_pp_common_bus_config_update *)cmd_args;

		if (cmd_arg_size < sizeof(struct cam_pp_common_bus_config_update)) {
			CAM_ERR(CAM_PP, "Invalid cmd args size: %u", cmd_arg_size);
			return -EINVAL;
		}

		rc = cam_common_wr_bus_config_update(bus_config_upd->bus_ctx_hdl,
			bus_config_upd->config_update);
	}
		break;
	case CAM_PP_HW_COMMON_BUS_ACQ_CMD: {
		struct cam_pp_common_bus_acquire_release *common_bus_acq =
			(struct cam_pp_common_bus_acquire_release *)cmd_args;

		if (cmd_arg_size < sizeof(struct cam_pp_common_bus_acquire_release)) {
			CAM_ERR(CAM_PP, "Invalid cmd args size: %u", cmd_arg_size);
			return -EINVAL;
		}

		if (common_bus_acq->read_instance)
			common_bus_acq->bus_ctx_hdl =
				cam_common_rd_bus_top_acquire(core_info->common_bus_rd,
					common_bus_acq->ctx_id);
		else
			common_bus_acq->bus_ctx_hdl =
				cam_common_wr_bus_top_acquire(core_info->common_bus_wr,
					common_bus_acq->ctx_id);

		if (IS_ERR_OR_NULL(common_bus_acq->bus_ctx_hdl)) {
			rc = PTR_ERR(common_bus_acq->bus_ctx_hdl);
			common_bus_acq->bus_ctx_hdl = NULL;
		}
	}
		break;
	case CAM_PP_HW_COMMON_BUS_REL_CMD: {
		struct cam_pp_common_bus_acquire_release *common_bus_acq =
			(struct cam_pp_common_bus_acquire_release *)cmd_args;

		if (cmd_arg_size < sizeof(struct cam_pp_common_bus_acquire_release)) {
			CAM_ERR(CAM_PP, "Invalid cmd args size: %u", cmd_arg_size);
			return -EINVAL;
		}

		if (common_bus_acq->read_instance)
			cam_common_rd_bus_top_release(common_bus_acq->bus_ctx_hdl);
		else
			cam_common_wr_bus_top_release(common_bus_acq->bus_ctx_hdl);
	}
		break;
	case CAM_PP_HW_ACQUIRE_CMD: {
		struct cam_common_rd_bus_acquire rd_acq = {0};
		struct cam_common_wr_bus_acquire wr_acq = {0};
		struct cam_pp_common_bus_port_acquire_release *port_acq =
			(struct cam_pp_common_bus_port_acquire_release *)cmd_args;

		if (cmd_arg_size < sizeof(struct cam_pp_common_bus_port_acquire_release)) {
			CAM_ERR(CAM_PP, "Invalid cmd args size: %u", cmd_arg_size);
			return -EINVAL;
		}

		if (port_acq->read_port) {
			rd_acq.csl_res = port_acq->res_type;
			rd_acq.format = port_acq->format;
			rc = cam_common_rd_bus_acquire(port_acq->bus_ctx_hdl, &rd_acq);
		} else {
			wr_acq.csl_res = port_acq->res_type;
			wr_acq.format = port_acq->format;
			rc = cam_common_wr_bus_acquire(port_acq->bus_ctx_hdl, &wr_acq);
		}
	}
		break;
	case CAM_PP_HW_RELEASE_CMD: {
		struct cam_pp_common_bus_port_acquire_release *port_rel =
			(struct cam_pp_common_bus_port_acquire_release *)cmd_args;

		if (cmd_arg_size < sizeof(struct cam_pp_common_bus_port_acquire_release)) {
			CAM_ERR(CAM_PP, "Invalid cmd args size: %u", cmd_arg_size);
			return -EINVAL;
		}

		if (port_rel->read_port)
			rc = cam_common_rd_bus_release(port_rel->bus_ctx_hdl, port_rel->res_type);
		else
			rc = cam_common_wr_bus_release(port_rel->bus_ctx_hdl, port_rel->res_type);
	}
		break;
	default:
		CAM_ERR(CAM_PP, "Unsupported cmd_type: %u", cmd_type);
		return -EINVAL;
	}

	return rc;
}

int cam_cpp_flush(void *device_priv,
	void *flush_args, uint32_t arg_size)
{
	return -EOPNOTSUPP;
}

int cam_cpp_test_irq_line(void *hw_priv)
{
	int rc = 0;
	unsigned long rem_jiffies;
	struct cam_hw_info *cpp_dev = hw_priv;
	struct cam_cpp_hw_core_info *core_info;
	struct cam_hw_soc_info *soc_info;

	if (!hw_priv) {
		CAM_ERR(CAM_PP, "Invalid hw priv %pK", hw_priv);
		return -EINVAL;
	}

	core_info = (struct cam_cpp_hw_core_info *)cpp_dev->core_info;
	soc_info = core_info->soc_info;

	rc = __cam_cpp_init_hw_util(core_info);
	if (rc)
		goto err;

	reinit_completion(&cpp_dev->hw_complete);
	core_info->irq_test_en = true;

	/* Test for top interrupt */
	cam_io_w(core_info->hw_info->top_hw_info->common_values->top_idle_irq_mask,
		soc_info->reg_map[0].mem_base +
		core_info->hw_info->top_hw_info->common_reg->top_irq_mask);
	cam_io_w(core_info->hw_info->top_hw_info->common_values->top_idle_irq_mask,
		soc_info->reg_map[0].mem_base +
		core_info->hw_info->top_hw_info->common_reg->top_irq_set);
	cam_io_w(core_info->hw_info->top_hw_info->common_values->global_set_mask,
		soc_info->reg_map[0].mem_base +
		core_info->hw_info->top_hw_info->common_reg->top_irq_cmd);

	rem_jiffies = cam_common_wait_for_completion_timeout(&cpp_dev->hw_complete,
		msecs_to_jiffies(1000));
	if (!rem_jiffies) {
		CAM_ERR(CAM_PP,
			"CPP%d IRQ verification timed out - top_status: 0x%x",
			soc_info->index,
			cam_io_r(soc_info->reg_map[0].mem_base +
				core_info->hw_info->top_hw_info->common_reg->top_irq_status));
		rc = -ETIMEDOUT;
	}

	core_info->irq_test_en = false;
	cam_io_w(0x0, soc_info->reg_map[0].mem_base +
		core_info->hw_info->top_hw_info->common_reg->top_irq_mask);
	rc |= __cam_cpp_deinit_hw_util(core_info);
	if (rc)
		goto err;

	return rc;

err:
	CAM_ERR(CAM_PP,
		"CPP%d IRQ verification failed", soc_info->index);

	return rc;
}
