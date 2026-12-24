/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 */

#ifndef _CAM_PP_CONTEXT_H_
#define _CAM_PP_CONTEXT_H_

#include "cam_context.h"

/* Default max requests in queue per stream */
#define CAM_CTX_PP_REQ_MAX_DEFAULT 10

/**
 * struct cam_pp_context - Post processor context
 *
 * @base:          base context object
 * @state_machine: state machine for PP context
 * @req_base:      common request structure
 * @max_requests:  max requests supported per context
 * @state:         context state
 */
struct cam_pp_context {
	struct cam_context *base;
	struct cam_ctx_ops *state_machine;
	struct cam_ctx_request *req_base;
	int64_t max_requests;
	uint32_t state;
};

/**
 * cam_pp_context_init() - PP context init
 *
 * @drv_name:      Driver name associated with the contexts
 * @max_reqs:      Maximum number of requested supported per ctx
 *                 for this given driver
 * @ctx:           Pointer to context
 * @hw_intf:       Pointer to CPP hardware interface
 * @ctx_id:        ID for this context
 * @img_iommu_hdl: IOMMU HDL for image buffers
 */
int cam_pp_context_init(char *drv_name, int64_t max_reqs,
	struct cam_pp_context *ctx, struct cam_hw_mgr_intf *hw_intf,
	uint32_t ctx_id, int img_iommu_hdl);

/**
 * cam_pp_context_deinit() - PP context deinit
 *
 * @ctx: Pointer to context
 */
int cam_pp_context_deinit(struct cam_pp_context *ctx);

#endif /* _CAM_PP_CONTEXT_H_ */
