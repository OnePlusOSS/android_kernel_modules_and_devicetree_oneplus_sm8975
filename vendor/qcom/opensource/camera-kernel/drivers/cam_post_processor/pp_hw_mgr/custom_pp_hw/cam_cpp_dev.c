// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 */

#include <linux/slab.h>
#include <linux/mod_devicetable.h>
#include <linux/of_device.h>
#include <linux/component.h>
#include <dt-bindings/msm-camera.h>

#include "cam_cpp_dev.h"
#include "cam_cpp_core.h"
#include "cam_cpp_soc.h"
#include "cam_debug_util.h"
#include "cam_mem_mgr_api.h"
#include "cam_req_mgr_dev.h"
#include "cpp_hw_v1190.h"
#include "cpp_hw_v1290.h"

static struct cam_pp_hw_intf_data cam_cpp_hw_list[1];

static int cam_cpp_dev_component_bind(struct device *dev,
	struct device *master_dev, void *data)
{
	struct cam_hw_info                *cpp_hw = NULL;
	struct cam_hw_intf                *cpp_hw_intf = NULL;
	const struct of_device_id         *match_dev = NULL;
	struct cam_cpp_hw_core_info       *core_info = NULL;
	struct cam_cpp_hw_info            *hw_info = NULL;
	int                                rc = 0;
	struct platform_device            *pdev = to_platform_device(dev);
	struct cam_cpp_soc_private        *cpp_soc_priv;
	uint32_t                           hw_idx, i;
	struct timespec64                  ts_start, ts_end;
	long                               microsec = 0;

	CAM_GET_TIMESTAMP(ts_start);

	rc = of_property_read_u32(pdev->dev.of_node, "cell-index", &hw_idx);
	if (rc) {
		CAM_ERR(CAM_PP,
			"Failed to read cell-index of custom post processor HW rc: %d", rc);
		goto end;
	}

	cpp_hw_intf = CAM_MEM_ZALLOC(sizeof(struct cam_hw_intf), GFP_KERNEL);
	if (!cpp_hw_intf) {
		rc = -ENOMEM;
		goto end;
	}

	cpp_hw = CAM_MEM_ZALLOC(sizeof(struct cam_hw_info), GFP_KERNEL);
	if (!cpp_hw) {
		rc = -ENOMEM;
		goto free_cpp_hw_intf;
	}

	cpp_hw->soc_info.pdev = pdev;
	cpp_hw->soc_info.dev = &pdev->dev;
	cpp_hw->soc_info.dev_name = pdev->name;
	cpp_hw_intf->hw_priv = cpp_hw;
	cpp_hw_intf->hw_idx = hw_idx;
	cpp_hw_intf->hw_ops.get_hw_caps = cam_cpp_get_hw_caps;
	cpp_hw_intf->hw_ops.init = cam_cpp_init_hw;
	cpp_hw_intf->hw_ops.deinit = cam_cpp_deinit_hw;
	cpp_hw_intf->hw_ops.reset = cam_cpp_reset;
	cpp_hw_intf->hw_ops.reserve = cam_cpp_reserve;
	cpp_hw_intf->hw_ops.release = cam_cpp_release;
	cpp_hw_intf->hw_ops.start = cam_cpp_start;
	cpp_hw_intf->hw_ops.stop = cam_cpp_stop;
	cpp_hw_intf->hw_ops.flush = cam_cpp_flush;
	cpp_hw_intf->hw_ops.process_cmd = cam_cpp_process_cmd;
	cpp_hw_intf->hw_ops.test_irq_line = cam_cpp_test_irq_line;
	cpp_hw_intf->hw_idx = hw_idx;

	CAM_DBG(CAM_PP, "Custom post processor bind hw_index: %d",
		cpp_hw_intf->hw_idx);

	platform_set_drvdata(pdev, cpp_hw_intf);

	cpp_hw->core_info = CAM_MEM_ZALLOC(sizeof(struct cam_cpp_hw_core_info), GFP_KERNEL);
	if (!cpp_hw->core_info) {
		CAM_DBG(CAM_PP, "Failed to allocate for core info");
		rc = -ENOMEM;
		goto free_cpp_hw;
	}
	core_info = (struct cam_cpp_hw_core_info *)cpp_hw->core_info;

	match_dev = of_match_device(pdev->dev.driver->of_match_table, &pdev->dev);
	if (!match_dev) {
		CAM_ERR(CAM_PP, "Failed in Of_match for data");
		rc = -EINVAL;
		goto free_core_info;
	}

	hw_info = (struct cam_cpp_hw_info *)match_dev->data;
	core_info->hw_info = hw_info;

	rc = cam_cpp_init_soc_resources(&cpp_hw->soc_info, cam_cpp_isr, cpp_hw);
	if (rc < 0) {
		CAM_ERR(CAM_PP, "Failed to init soc rc: %d", rc);
		goto free_core_info;
	}

	rc = cam_cpp_core_init(core_info, &cpp_hw->soc_info, cpp_hw_intf, hw_info);
	if (rc < 0) {
		CAM_ERR(CAM_PP, "Failed to init core rc: %d", rc);
		goto deinit_soc;
	}

	cpp_hw->hw_state = CAM_HW_STATE_POWER_DOWN;
	mutex_init(&cpp_hw->hw_mutex);
	spin_lock_init(&cpp_hw->hw_lock);
	init_completion(&cpp_hw->hw_complete);

	if (cpp_hw_intf->hw_idx < CAM_CUSTOM_POST_PROCESSORS_DEV_MAX)
		cam_cpp_hw_list[cpp_hw_intf->hw_idx].hw_intf = cpp_hw_intf;

	cpp_soc_priv = cpp_hw->soc_info.soc_private;
	cam_cpp_hw_list[cpp_hw_intf->hw_idx].num_pid = cpp_soc_priv->num_pid;
	cam_cpp_hw_list[cpp_hw_intf->hw_idx].pid = CAM_MEM_ZALLOC_ARRAY(cpp_soc_priv->num_pid,
		sizeof(uint32_t), GFP_KERNEL);
	if (!cam_cpp_hw_list[cpp_hw_intf->hw_idx].pid) {
		CAM_ERR(CAM_PP, "Failed to allocate memory for PIDs");
		cam_cpp_hw_list[cpp_hw_intf->hw_idx].hw_intf = NULL;
		rc = -ENOMEM;
		goto deinit_soc;
	}

	for (i = 0; i < cpp_soc_priv->num_pid; i++)
		cam_cpp_hw_list[cpp_hw_intf->hw_idx].pid[i] = cpp_soc_priv->pid[i];

	cam_cpp_hw_list[cpp_hw_intf->hw_idx].wait_for_idle =
		hw_info->top_hw_info->common_values->cdm_wait_for_idle_bit;
	cam_cpp_hw_list[cpp_hw_intf->hw_idx].wait_for_rup_done =
		hw_info->top_hw_info->common_values->cdm_wait_for_rup_done;

	CAM_DBG(CAM_PP,
		"Custom post processor[%d] component bound successfully", cpp_hw_intf->hw_idx);
	CAM_GET_TIMESTAMP(ts_end);
	CAM_GET_TIMESTAMP_DIFF_IN_MICRO(ts_start, ts_end, microsec);
	cam_record_bind_latency(pdev->name, microsec);
	return rc;

deinit_soc:
	cam_cpp_deinit_soc_resources(&cpp_hw->soc_info);
free_core_info:
	CAM_MEM_FREE(cpp_hw->core_info);
free_cpp_hw:
	CAM_MEM_FREE(cpp_hw);
free_cpp_hw_intf:
	CAM_MEM_FREE(cpp_hw_intf);
end:
	return rc;
}

static void cam_cpp_dev_component_unbind(struct device *dev,
	struct device *master_dev, void *data)
{
	int rc;
	struct cam_hw_info		     *cpp_hw = NULL;
	struct cam_hw_intf		     *cpp_hw_intf = NULL;
	struct cam_cpp_hw_core_info	 *core_info = NULL;
	struct platform_device *pdev = to_platform_device(dev);

	cpp_hw_intf = platform_get_drvdata(pdev);
	if (!cpp_hw_intf) {
		CAM_ERR(CAM_PP, "Failed to get drv data");
		return;
	}

	CAM_DBG(CAM_PP, "Custom post processor[%d] component unbind begins",
		cpp_hw_intf->hw_idx);

	if (cpp_hw_intf->hw_idx < CAM_CUSTOM_POST_PROCESSORS_DEV_MAX) {
		cam_cpp_hw_list[cpp_hw_intf->hw_idx].hw_intf = NULL;
		CAM_MEM_FREE(cam_cpp_hw_list[cpp_hw_intf->hw_idx].pid);
	}

	cpp_hw = cpp_hw_intf->hw_priv;
	if (!cpp_hw) {
		CAM_ERR(CAM_PP, "Failed to retrieve HW data");
		goto free_cpp_hw_intf;
	}

	core_info = (struct cam_cpp_hw_core_info *)cpp_hw->core_info;
	if (!core_info) {
		CAM_ERR(CAM_PP, "Failed to retrieve HW core info");
		goto deinit_soc;
	}

	rc = cam_cpp_core_deinit(core_info);
	if (rc < 0)
		CAM_ERR(CAM_PP, "Failed to deinit core rc: %d", rc);

	CAM_MEM_FREE(cpp_hw->core_info);

deinit_soc:
	cam_cpp_deinit_soc_resources(&cpp_hw->soc_info);
	mutex_destroy(&cpp_hw->hw_mutex);
	CAM_MEM_FREE(cpp_hw);

free_cpp_hw_intf:
	CAM_MEM_FREE(cpp_hw_intf);
	CAM_DBG(CAM_PP, "Custom post processor[%d] component unbind complete",
		cpp_hw_intf->hw_idx);
}

static const struct component_ops cam_cpp_dev_component_ops = {
	.bind = cam_cpp_dev_component_bind,
	.unbind = cam_cpp_dev_component_unbind,
};

int cam_cpp_hw_init(struct cam_pp_hw_intf_data **cpp_hw_intf_data,
	uint32_t hw_idx)
{
	int rc = 0;

	if (cam_cpp_hw_list[hw_idx].hw_intf) {
		*cpp_hw_intf_data = &cam_cpp_hw_list[hw_idx];
	} else {
		CAM_ERR(CAM_PP, "CPP:%u does not exist", hw_idx);
		*cpp_hw_intf_data = NULL;
		rc = -ENODEV;
	}
	return rc;
}

static void cam_cpp_dev_remove(struct platform_device *pdev)
{
	component_del(&pdev->dev, &cam_cpp_dev_component_ops);
	cam_soc_util_uninitialize_power_domain(&pdev->dev);
}

static int cam_cpp_dev_probe(struct platform_device *pdev)
{
	int rc;

	cam_soc_util_initialize_power_domain(&pdev->dev);

	CAM_DBG(CAM_PP, "Adding Custom post processor device component");
	rc = component_add(&pdev->dev, &cam_cpp_dev_component_ops);
	if (rc)
		CAM_ERR(CAM_PP, "failed to add component rc: %d", rc);

	return rc;
}

static const struct of_device_id cam_cpp_dt_match[] = {
	{
		.compatible = "qcom,cam-custom-pp-v1190",
		.data = &cpp_v1190_hw_info,
	},
	{
		.compatible = "qcom,cam-custom-pp-v1290",
		.data = &cpp_v1290_hw_info,
	},
	{}
};
MODULE_DEVICE_TABLE(of, cam_cpp_dt_match);

struct platform_driver cam_cpp_driver = {
	.probe = cam_cpp_dev_probe,
	.remove = cam_cpp_dev_remove,
	.driver = {
		.name = "cam-custom-postprocessor",
		.owner = THIS_MODULE,
		.of_match_table = cam_cpp_dt_match,
		.suppress_bind_attrs = true,
	},
};

int cam_cpp_dev_init_module(void)
{
	if (!cam_cpas_is_feature_supported(CAM_CPAS_PP_FUSE,
		CAM_CPAS_HW_IDX_ANY, NULL)) {
		CAM_DBG(CAM_PP, "CPP fuse blown, skipping driver registration");
		return 0;
	}

	return platform_driver_register(&cam_cpp_driver);
}

void cam_cpp_dev_exit_module(void)
{
	if (cam_cpas_is_feature_supported(CAM_CPAS_PP_FUSE,
		CAM_CPAS_HW_IDX_ANY, NULL))
		platform_driver_unregister(&cam_cpp_driver);
	else
		CAM_DBG(CAM_PP, "CPP fuse blown, skipping driver unregistration");
}

MODULE_DESCRIPTION("CUSTOM POST PROCESSING driver");
MODULE_LICENSE("GPL");
