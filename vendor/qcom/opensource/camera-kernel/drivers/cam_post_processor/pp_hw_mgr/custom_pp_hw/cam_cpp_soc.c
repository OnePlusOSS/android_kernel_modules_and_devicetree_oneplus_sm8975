// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 */

#include <linux/io.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <media/cam_defs.h>
#include "cam_cpp_soc.h"
#include "cam_cpas_api.h"
#include "cam_soc_util.h"
#include "cam_debug_util.h"
#include "cam_mem_mgr_api.h"

static int cam_cpp_get_dt_properties(struct cam_hw_soc_info *soc_info)
{
	int rc = 0, num_pid, i;
	struct platform_device *pdev = soc_info->pdev;
	struct device_node *of_node = pdev->dev.of_node;
	struct cam_cpp_soc_private *cpp_soc_private = soc_info->soc_private;

	rc = cam_soc_util_get_dt_properties(soc_info);
	if (rc < 0) {
		CAM_ERR(CAM_PP, "Failed to get cpp dt properties");
		goto end;
	}

	num_pid = of_property_count_u32_elems(of_node, "cam_hw_pid");
	CAM_DBG(CAM_PP, "CPP pid count: %d", num_pid);

	if (num_pid <= 0)
		goto end;

	cpp_soc_private->pid = CAM_MEM_ZALLOC_ARRAY(num_pid, sizeof(uint32_t), GFP_KERNEL);
	if (!cpp_soc_private->pid) {
		CAM_ERR(CAM_PP, "Failed in allocating memory for CPP hw pids");
		rc = -ENOMEM;
		goto end;
	}

	for (i = 0; i < num_pid; i++)
		of_property_read_u32_index(of_node, "cam_hw_pid", i, &cpp_soc_private->pid[i]);

	cpp_soc_private->num_pid = num_pid;

end:
	return rc;
}

static int cam_cpp_request_platform_resource_util(
	struct cam_hw_soc_info *soc_info,
	irq_handler_t cpp_irq_handler, void *data)
{
	int rc = 0, i;
	void *irq_data[CAM_SOC_MAX_IRQ_LINES_PER_DEV] = {0};

	for (i = 0; i < soc_info->irq_count; i++)
		irq_data[i] = data;

	rc = cam_soc_util_request_platform_resource(soc_info,
		cpp_irq_handler, &(irq_data[0]));

	return rc;
}

static bool cam_cpp_cpas_cb(uint32_t client_handle, void *userdata,
	struct cam_cpas_irq_data *irq_data)
{
	return false;
}

int cam_cpp_init_soc_resources(struct cam_hw_soc_info *soc_info,
	irq_handler_t cpp_irq_handler, void *irq_data)
{
	struct cam_cpp_soc_private *soc_private;
	struct cam_cpas_register_params cpas_register_param;
	int rc = 0;

	soc_private = CAM_MEM_ZALLOC(sizeof(struct cam_cpp_soc_private), GFP_KERNEL);
	if (!soc_private) {
		CAM_DBG(CAM_PP, "Failed at allocating CPP soc_private info");
		return -ENOMEM;
	}
	soc_info->soc_private = soc_private;

	rc = cam_cpp_get_dt_properties(soc_info);
	if (rc < 0)
		goto free_soc_private;

	rc = cam_cpp_request_platform_resource_util(soc_info,
		cpp_irq_handler, irq_data);
	if (rc < 0)
		goto free_soc_private;

	strscpy(cpas_register_param.identifier, "cpp", CAM_HW_IDENTIFIER_LENGTH);
	cpas_register_param.cell_index = soc_info->index;
	cpas_register_param.dev = soc_info->dev;
	cpas_register_param.cam_cpas_client_cb = cam_cpp_cpas_cb;
	cpas_register_param.userdata = soc_info;

	rc = cam_cpas_register_client(&cpas_register_param);
	if (rc) {
		CAM_ERR(CAM_PP, "CPAS registration failed rc: %d", rc);
		goto release_soc;
	} else {
		soc_private->cpas_handle = cpas_register_param.client_handle;
	}

	return rc;

release_soc:
	cam_soc_util_release_platform_resource(soc_info);
free_soc_private:
	CAM_MEM_FREE(soc_private);
	return rc;
}

void cam_cpp_deinit_soc_resources(struct cam_hw_soc_info *soc_info)
{
	int rc = 0;
	struct cam_cpp_soc_private *soc_private;

	soc_private = soc_info->soc_private;
	if (soc_private) {
		if (soc_private->pid) {
			CAM_MEM_FREE(soc_private->pid);
			soc_private->pid = NULL;
		}

		rc = cam_cpas_unregister_client(soc_private->cpas_handle);
		if (rc)
			CAM_ERR(CAM_PP, "CPAS unregistration failed rc: %d", rc);

		CAM_MEM_FREE(soc_private);
		soc_private = NULL;
	}

	rc = cam_soc_util_release_platform_resource(soc_info);
	if (rc)
		CAM_WARN(CAM_PP, "release platform resources failed");
}

int cam_cpp_enable_soc_resources(struct cam_hw_soc_info *soc_info)
{
	int rc;

	rc = cam_soc_util_enable_platform_resource(soc_info, CAM_CLK_SW_CLIENT_IDX,
		true, CAM_SVS_VOTE, true);
	if (rc)
		CAM_ERR(CAM_PP, "custom post processor soc disable failed with rc: %d", rc);

	return rc;
}

int cam_cpp_disable_soc_resources(
	struct cam_hw_soc_info *soc_info, bool disable_clk)
{
	int rc;

	rc = cam_soc_util_disable_platform_resource(soc_info, CAM_CLK_SW_CLIENT_IDX,
		disable_clk, true);
	if (rc)
		CAM_ERR(CAM_PP,
			"custom post processor soc disable failed with rc: %d", rc);

	return rc;
}

int cam_cpp_update_clk_rate(struct cam_hw_soc_info *soc_info,
	uint32_t clk_rate)
{
	int32_t src_clk_idx;

	if (!soc_info)
		return -EINVAL;

	src_clk_idx = soc_info->src_clk_idx;

	if ((soc_info->clk_level_valid[CAM_TURBO_VOTE] == true) &&
		(soc_info->clk_rate[CAM_TURBO_VOTE][src_clk_idx] != 0) &&
		(clk_rate > soc_info->clk_rate[CAM_TURBO_VOTE][src_clk_idx])) {
		CAM_DBG(CAM_PERF|CAM_PP, "clk_rate %d greater than max, reset to %d",
			clk_rate,
			soc_info->clk_rate[CAM_TURBO_VOTE][src_clk_idx]);
		clk_rate = soc_info->clk_rate[CAM_TURBO_VOTE][src_clk_idx];
	}

	return cam_soc_util_set_src_clk_rate(soc_info, CAM_CLK_SW_CLIENT_IDX, clk_rate, 0);
}

int cam_cpp_toggle_clk(struct cam_hw_soc_info *soc_info, bool clk_enable)
{
	int rc = 0;

	if (clk_enable)
		rc = cam_soc_util_clk_enable_default(soc_info, CAM_CLK_SW_CLIENT_IDX, CAM_SVS_VOTE);
	else
		cam_soc_util_clk_disable_default(soc_info, CAM_CLK_SW_CLIENT_IDX);

	CAM_DBG(CAM_PP, "Custom post processor clock en: %s", CAM_BOOL_TO_YESNO(clk_enable));

	return rc;
}
