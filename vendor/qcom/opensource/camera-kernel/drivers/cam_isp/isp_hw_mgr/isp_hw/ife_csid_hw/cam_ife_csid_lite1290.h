/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 */

#ifndef _CAM_IFE_CSID_LITE_1290_H_
#define _CAM_IFE_CSID_LITE_1290_H_

#include <linux/module.h>
#include "cam_ife_csid_dev.h"
#include "camera_main.h"
#include "cam_ife_csid_common.h"
#include "cam_ife_csid_hw_ver2.h"
#include "cam_irq_controller.h"
#include "cam_isp_hw_mgr_intf.h"

static int cam_ife_csid_lite_1290_override_cb(void *hw_info)
{
	struct cam_ife_csid_core_info          *core_info =
		(struct cam_ife_csid_core_info *)hw_info;
	struct cam_ife_csid_ver2_reg_info      *csid_reg;
	struct cam_ife_csid_ver2_reg_info      *base_reg;
	struct cam_ife_csid_ver2_path_reg_info *reg_offsets;
	enum cam_ife_pix_path_res_id            res_id;

	csid_reg = (struct cam_ife_csid_ver2_reg_info *)core_info->csid_reg;
	core_info->csid_reg = csid_reg->base;

	/*
	 * Call base (lite_common_reg_v1) override_cb if present.
	 * lite_common_reg_v1 has override_cb = NULL, so this is a no-op.
	 * Pattern is kept symmetric with non-lite 1290 for consistency.
	 * Note: there is no lite 1190 intermediate; lite 1290 is based
	 * directly on lite_common_reg_v1.
	 */
	base_reg = (struct cam_ife_csid_ver2_reg_info *)csid_reg->base;
	if (base_reg && base_reg->override_cb)
		base_reg->override_cb(hw_info);

	/* Override values over the base values */
	csid_reg = (struct cam_ife_csid_ver2_reg_info *)core_info->csid_reg;

	/* Enable 1290+ illegal-domain-id debug/register access path */
	csid_reg->cmn_reg->capabilities |= CAM_IFE_CSID_CAP_ILLEGAL_DOMAIN_ID_DBG;

	/*
	 * Enable illegal dt switch irq debug and also enable the illegal dt switch irq by default
	 * since the related illegal dt switch HW bug has been fixed in csid 1290.
	 */
	csid_reg->cmn_reg->capabilities |= CAM_IFE_CSID_CAP_DEBUG_MUP_AND_ILLEGAL_DT_SWITCH;
	for (res_id = CAM_IFE_PIX_PATH_RES_RDI_0; res_id < CAM_IFE_PIX_PATH_RES_MAX; res_id++) {
		switch (res_id) {
		case CAM_IFE_PIX_PATH_RES_IPP:
			reg_offsets = csid_reg->ipp_reg_info;
			break;
		case CAM_IFE_PIX_PATH_RES_RDI_0:
		case CAM_IFE_PIX_PATH_RES_RDI_1:
		case CAM_IFE_PIX_PATH_RES_RDI_2:
		case CAM_IFE_PIX_PATH_RES_RDI_3:
		case CAM_IFE_PIX_PATH_RES_RDI_4:
			reg_offsets = csid_reg->rdi_reg_info;
			break;
		default:
			reg_offsets = NULL;
			break;
		}

		if (!reg_offsets)
			continue;

		reg_offsets->fatal_err_mask |=
			reg_offsets->illegal_dt_irq_mask;
	}

	return 0;
}

static struct cam_ife_csid_ver2_reg_info cam_ife_csid_lite_1290_reg_info = {
	.override_cb = cam_ife_csid_lite_1290_override_cb,
	.base = &cam_ife_csid_lite_common_reg_v1_reg_info,
};
#endif /* _CAM_IFE_CSID_LITE_1290_H_ */
