// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 */

#include <linux/delay.h>
#include <linux/io.h>
#include <linux/of.h>
#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/iommu.h>
#include <linux/timer.h>
#include <linux/platform_device.h>
#include <linux/videodev2.h>
#include <media/v4l2-fh.h>
#include <media/v4l2-device.h>
#include <media/v4l2-event.h>
#include <media/v4l2-ioctl.h>
#include <media/v4l2-subdev.h>
#include <media/cam_req_mgr.h>

#include "cam_pp_subdev.h"
#include "cam_node.h"
#include "cam_debug_util.h"
#include "cam_smmu_api.h"
#include "camera_main.h"
#include "cam_common_util.h"
#include "cam_context_utils.h"
#include "cam_mem_mgr_api.h"
#include "cam_req_mgr_dev.h"
#include "cam_common_dcvs_api.h"

static void __cam_pp_subdev_iommu_fault_handler(
	struct cam_smmu_pf_info *pf_smmu_info)
{
	int i, rc;
	struct cam_node *node = NULL;
	struct cam_hw_dump_pf_args pf_args = {0};

	if (!pf_smmu_info || !pf_smmu_info->token) {
		CAM_ERR(CAM_PP, "Invalid token in page handler cb for node: %s",
			node->name);
		return;
	}

	node = (struct cam_node *)pf_smmu_info->token;
	pf_args.pf_smmu_info = pf_smmu_info;

	for (i = 0; i < node->ctx_size; i++) {
		cam_context_dump_pf_info(&(node->ctx_list[i]), &pf_args);
		if (pf_args.pf_context_info.ctx_found) {
			/* Faulted ctx found */
			pf_smmu_info->fault_dev_found = true;
			break;
		}
	}

	if (i == node->ctx_size && pf_smmu_info->must_notify) {
		rc = cam_context_send_pf_evt(NULL, &pf_args);
		if (rc)
			CAM_ERR(CAM_PP,
				"Failed to notify PF event to userspace rc: %d for node: %s",
				rc, node->name);
	}
}

static int __cam_pp_subdev_open(struct v4l2_subdev *sd,
	struct v4l2_subdev_fh *fh)
{
	struct cam_subdev *subdev = container_of(sd, struct cam_subdev, sd);
	struct cam_pp_subdev *pp_subdev = container_of(subdev, struct cam_pp_subdev, sd);

	if (!pp_subdev) {
		CAM_ERR(CAM_PP, "pp_subdev: %p is NULL", pp_subdev);
		return -EINVAL;
	}

	cam_req_mgr_rwsem_read_op(CAM_SUBDEV_LOCK);

	mutex_lock(&pp_subdev->pp_mutex);
	pp_subdev->open_cnt++;
	mutex_unlock(&pp_subdev->pp_mutex);

	cam_req_mgr_rwsem_read_op(CAM_SUBDEV_UNLOCK);

	return 0;
}

static int __cam_pp_subdev_close_internal(struct v4l2_subdev *sd,
	struct v4l2_subdev_fh *fh)
{
	int rc = 0;
	struct cam_node *node = v4l2_get_subdevdata(sd);
	struct cam_subdev *subdev = container_of(sd, struct cam_subdev, sd);
	struct cam_pp_subdev *pp_subdev = container_of(subdev, struct cam_pp_subdev, sd);

	if (!node || !pp_subdev) {
		CAM_ERR(CAM_PP, "Node ptr: %p pp_subdev: %p is NULL",
			node, pp_subdev);
		rc = -EINVAL;
		goto end;
	}

	mutex_lock(&pp_subdev->pp_mutex);
	if (pp_subdev->open_cnt <= 0) {
		CAM_DBG(CAM_PP, "PP subdev [%s] is already closed", pp_subdev->subdev_cfg->name);
		rc = -EINVAL;
		goto end;
	}

	pp_subdev->open_cnt--;
	if (pp_subdev->open_cnt == 0)
		cam_node_shutdown(node);

end:
	mutex_unlock(&pp_subdev->pp_mutex);
	return rc;
}

static int __cam_pp_subdev_close(struct v4l2_subdev *sd,
	struct v4l2_subdev_fh *fh)
{
	bool crm_active = cam_req_mgr_is_open();

	if (crm_active) {
		CAM_DBG(CAM_PP, "CRM is ACTIVE, close should be from CRM");
		return 0;
	}
	return __cam_pp_subdev_close_internal(sd, fh);
}

static const struct v4l2_subdev_internal_ops cam_pp_subdev_internal_ops = {
	.close = __cam_pp_subdev_close,
	.open = __cam_pp_subdev_open,
};

static inline int __cam_pp_identify_subdev_type(
	const struct cam_pp_subdev_cfg *subdev_cfg,
	struct cam_pp_subdev *pp_subdev)
{
	switch (subdev_cfg->type) {
	case CAM_CPP_SUBDEV_TYPE:
		pp_subdev->subdev_type = CAM_CPP_DEVICE_TYPE;
		break;
	default:
		CAM_ERR(CAM_PP, "Unsupported subdev type: %d", subdev_cfg->type);
		return -EINVAL;
	}

	pp_subdev->subdev_cfg = subdev_cfg;
	return 0;
}

static int __cam_pp_subdev_component_bind(struct device *dev,
	struct device *master_dev, void *data)
{
	int                            rc;
	int                            i;
	struct cam_hw_mgr_intf         hw_mgr_intf = {0};
	struct cam_node               *node;
	struct cam_pp_subdev          *subdev = NULL;
	struct platform_device        *pdev = to_platform_device(dev);
	int                            iommu_hdl = -1;
	struct timespec64              ts_start, ts_end;
	long                           microsec = 0;

	CAM_GET_TIMESTAMP(ts_start);
	subdev = platform_get_drvdata(pdev);
	if (!subdev) {
		CAM_ERR(CAM_PP,
			"Failed to retrieve drv data for %s", dev_name(dev));
		return -EINVAL;
	}

	subdev->sd.internal_ops = &cam_pp_subdev_internal_ops;
	subdev->sd.close_seq_prior = CAM_SD_CLOSE_MEDIUM_PRIORITY;

	rc = cam_subdev_node_create(&subdev->sd);
	if (rc) {
		CAM_ERR(CAM_PP, "Post processor node create failed for %s",
			subdev->subdev_cfg->name);
		goto err;
	}

	node = (struct cam_node *) subdev->sd.token;
	subdev->ctx = CAM_MEM_ZALLOC_ARRAY(subdev->subdev_cfg->max_supported_streams,
		sizeof(struct cam_context), GFP_KERNEL);
	if (!subdev->ctx) {
		CAM_ERR(CAM_PP,
			"Mem Allocation failed for PP base context for %s max_contexts: %u",
			subdev->subdev_cfg->name, subdev->subdev_cfg->max_supported_streams);
		goto free_node;
	}

	subdev->ctx_pp = CAM_MEM_ZALLOC_ARRAY(subdev->subdev_cfg->max_supported_streams,
		sizeof(struct cam_pp_context), GFP_KERNEL);
	if (!subdev->ctx_pp) {
		CAM_ERR(CAM_PP,
			"Mem Allocation failed for private context data for %s max contexts: %u",
			subdev->subdev_cfg->name, subdev->subdev_cfg->max_supported_streams);
		CAM_MEM_FREE(subdev->ctx);
		subdev->ctx = NULL;
		goto free_node;
	}

	rc = cam_pp_hw_mgr_init(subdev->subdev_cfg, pdev->dev.of_node,
		&hw_mgr_intf, &subdev->hw_mgr, &iommu_hdl);
	if (rc) {
		CAM_ERR(CAM_PP, "Failed to initialize PP HW manager for %s with rc: %d",
			subdev->subdev_cfg->name, rc);
		goto free_ctx_data;
	}

	for (i = 0; i < subdev->subdev_cfg->max_supported_streams; i++) {
		subdev->ctx_pp[i].base = &subdev->ctx[i];
		rc = cam_pp_context_init(subdev->subdev_cfg->name,
			subdev->subdev_cfg->max_requests_per_stream, &subdev->ctx_pp[i],
			&node->hw_mgr_intf, i, iommu_hdl);
		if (rc) {
			CAM_ERR(CAM_PP, "PP context_%d init failed for %s with rc: %d",
				i, subdev->subdev_cfg->name, rc);
			goto ctx_deinit;
		}
	}

	rc = cam_node_init(node, &hw_mgr_intf, subdev->ctx,
		subdev->subdev_cfg->max_supported_streams, subdev->subdev_cfg->name);
	if (rc) {
		CAM_ERR(CAM_PP, "PP node init failed for %s with rc: %d",
			subdev->subdev_cfg->name, rc);
		goto ctx_deinit;
	}

	node->sd_handler = __cam_pp_subdev_close_internal;
	cam_smmu_set_client_page_fault_handler(iommu_hdl,
		__cam_pp_subdev_iommu_fault_handler, node);

	mutex_init(&subdev->pp_mutex);

	rc = cam_subdev_probe(&subdev->sd, pdev, subdev->subdev_cfg->name, subdev->subdev_type);
	if (rc) {
		CAM_ERR(CAM_PP, "Post processor subdev probe failed for %s",
			subdev->subdev_cfg->name);
		goto probe_fail;
	}

	CAM_DBG(CAM_PP, "%s component bound successfully", subdev->subdev_cfg->name);
	CAM_GET_TIMESTAMP(ts_end);
	CAM_GET_TIMESTAMP_DIFF_IN_MICRO(ts_start, ts_end, microsec);
	cam_record_bind_latency(pdev->name, microsec);

	return 0;

probe_fail:
	cam_node_deinit((struct cam_node *)subdev->sd.token);
ctx_deinit:
	for (--i; i >= 0; i--)
		cam_pp_context_deinit(&subdev->ctx_pp[i]);
	cam_pp_hw_mgr_deinit(subdev->hw_mgr);
free_ctx_data:
	CAM_MEM_FREE(subdev->ctx);
	CAM_MEM_FREE(subdev->ctx_pp);
	subdev->ctx = NULL;
	subdev->ctx_pp = NULL;
free_node:
	cam_subdev_node_destroy(&subdev->sd);
err:
	return rc;
}

static void __cam_pp_subdev_component_unbind(struct device *dev,
	struct device *master_dev, void *data)
{
	int rc, i;
	struct platform_device *pdev = to_platform_device(dev);
	struct cam_pp_subdev *subdev = NULL;

	subdev = platform_get_drvdata(pdev);
	if (!subdev) {
		CAM_ERR(CAM_PP,
			"Failed to retrieve drv data for %s", dev_name(dev));
		return;
	}

	cam_pp_hw_mgr_deinit(subdev->hw_mgr);
	for (i = 0; i < subdev->subdev_cfg->max_supported_streams; i++) {
		rc = cam_pp_context_deinit(&subdev->ctx_pp[i]);
		if (rc)
			CAM_ERR(CAM_PP, "PP context %d deinit failed for %s",
				i, subdev->subdev_cfg->name);
	}

	CAM_MEM_FREE(subdev->ctx);
	CAM_MEM_FREE(subdev->ctx_pp);
	subdev->ctx = NULL;
	subdev->ctx_pp = NULL;

	rc = cam_subdev_remove(&subdev->sd);
	if (rc)
		CAM_ERR(CAM_PP,
			"Unregister failed rc: %d for %s", rc, subdev->subdev_cfg->name);

	CAM_DBG(CAM_PP, "%s component unbound successfully", subdev->subdev_cfg->name);
}

static const struct cam_pp_subdev_cfg cpp_subdev_cfg = {
	.name = "cam-custom-pp",
	.max_supported_streams = 10,
	.max_requests_per_stream = 10,
	.max_passes_supported = 2,
	.striping_en = false,
	.type = CAM_CPP_SUBDEV_TYPE,
	.dcvs_params = {
		.max_pending_rt_req = 1,
		.max_pending_nrt_req = 1,
		.max_pending_srt_req = 1,
		.overclocking_threshold = 5,
		.scaling_type = CAM_COMMON_DCVS_REMAINING_REQ_NUM,
	},
};

static const struct of_device_id cam_pp_subdev_dt_match[] = {
	{
		.compatible = "qcom,cam-cpp-subdev",
		.data = &cpp_subdev_cfg
	},
	{}
};

static const struct component_ops cam_pp_dev_component_ops = {
	.bind = __cam_pp_subdev_component_bind,
	.unbind = __cam_pp_subdev_component_unbind,
};

static void __cam_pp_subdev_remove(struct platform_device *pdev)
{
	component_del(&pdev->dev, &cam_pp_dev_component_ops);
	cam_soc_util_uninitialize_power_domain(&pdev->dev);
}

static int __cam_pp_subdev_probe(struct platform_device *pdev)
{
	int rc;
	struct device *dev = &pdev->dev;
	const struct cam_pp_subdev_cfg *subdev_cfg = device_get_match_data(dev);
	struct cam_pp_subdev *pp_subdev;

	if (!subdev_cfg) {
		CAM_ERR(CAM_PP,
			"Failed to retrieve subdev config for pdev: %s, probe failed",
			dev_name(dev));
		return -EINVAL;
	}

	pp_subdev = devm_kzalloc(&pdev->dev, sizeof(struct cam_pp_subdev), GFP_KERNEL);
	if (!pp_subdev) {
		CAM_ERR(CAM_PP, "Failed to allocate pp subdev for %s",
			dev_name(dev));
		return -ENOMEM;
	}

	rc = __cam_pp_identify_subdev_type(subdev_cfg, pp_subdev);
	if (rc)
		return rc;

	platform_set_drvdata(pdev, pp_subdev);
	cam_soc_util_initialize_power_domain(&pdev->dev);

	CAM_DBG(CAM_PP, "Adding post processor device [%s] component", subdev_cfg->name);
	rc = component_add(&pdev->dev, &cam_pp_dev_component_ops);
	if (rc)
		CAM_ERR(CAM_PP, "Failed to add component rc: %d for %s", rc, subdev_cfg->name);

	return rc;
}

struct platform_driver cam_pp_subdev_driver = {
	.probe = __cam_pp_subdev_probe,
	.remove = __cam_pp_subdev_remove,
	.driver = {
		.name = "cam_pp_subdev",
		.owner = THIS_MODULE,
		.of_match_table = cam_pp_subdev_dt_match,
		.suppress_bind_attrs = true,
	},
};

int cam_pp_subdev_init_module(void)
{
	if (!cam_cpas_is_feature_supported(CAM_CPAS_PP_FUSE,
		CAM_CPAS_HW_IDX_ANY, NULL)) {
		CAM_DBG(CAM_PP, "PP fuse blown, skipping PP subdev driver registration");
		return 0;
	}

	return platform_driver_register(&cam_pp_subdev_driver);
}

void cam_pp_subdev_exit_module(void)
{
	if (cam_cpas_is_feature_supported(CAM_CPAS_PP_FUSE,
		CAM_CPAS_HW_IDX_ANY, NULL))
		platform_driver_unregister(&cam_pp_subdev_driver);
	else
		CAM_DBG(CAM_PP, "PP fuse blown, skipping PP subdev driver unregistration");
}

MODULE_DESCRIPTION("MSM POST PROCESSING driver");
MODULE_LICENSE("GPL");
