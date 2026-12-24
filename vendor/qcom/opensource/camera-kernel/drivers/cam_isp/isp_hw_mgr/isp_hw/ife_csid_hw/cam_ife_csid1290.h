/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 */

#ifndef _CAM_IFE_CSID_1290_H_
#define _CAM_IFE_CSID_1290_H_

#include <linux/module.h>
#include "cam_ife_csid_dev.h"
#include "camera_main.h"
#include "cam_ife_csid_common.h"
#include "cam_ife_csid_hw_ver2.h"
#include "cam_irq_controller.h"
#include "cam_isp_hw_mgr_intf.h"
#include "cam_ife_csid1190.h"

static int cam_ife_csid_1290_override_cb(void *hw_info)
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
	 * Call base (1190) override_cb via function pointer to apply 1190
	 * properties first. base is void* so cast to ver2_reg_info to access
	 * override_cb. This walks the chain: sets core_info->csid_reg to
	 * common_reg_v1 and applies 1190-specific overrides.
	 */
	base_reg = (struct cam_ife_csid_ver2_reg_info *)csid_reg->base;
	if (base_reg && base_reg->override_cb)
		base_reg->override_cb(hw_info);

	/*
	 * RDI3/RDI4 become configurable HDR slaves of RDI0 only from 1290
	 * onwards (earlier versions lack the slave shift for them).
	 */
	csid_reg->path_reg[CAM_IFE_PIX_PATH_RES_RDI_3]->capabilities |=
		CAM_IFE_CSID_CAP_CONFIGURABLE_SLAVE;
	csid_reg->path_reg[CAM_IFE_PIX_PATH_RES_RDI_4]->capabilities |=
		CAM_IFE_CSID_CAP_CONFIGURABLE_SLAVE;

	/* 1290 has two PPP paths (PPP0 + PPP1) for Dynamic PPP Switch */
	csid_reg->cmn_reg->num_ppp = 2;

	/*
	 * 1290-specific FATAL IRQ: TOP_IRQ_STATUS_2 bit[8] fires if both
	 * PPP0 and PPP1 are enabling pixel store.
	 * Add to top_err_irq_mask[1] (TOP_IRQ_2 index).
	 */
	csid_reg->cmn_reg->top_err_irq_mask[1] |= BIT(8);

	csid_reg->cmn_reg->capabilities |= CAM_IFE_CSID_CAP_DRV_IPP_GROUP;
	csid_reg->cmn_reg->capabilities |= CAM_IFE_CSID_CAP_DRV_AUTO_VOTE_UP;
	csid_reg->cmn_reg->capabilities |= CAM_IFE_CSID_CAP_SENSOR_ANALYZER;

	/*
	 * Enable illegal dt switch irq debug and also enable the illegal dt switch irq by default
	 * since the related illegal dt switch HW bug has been fixed in csid 1290.
	 */
	csid_reg->cmn_reg->capabilities |= CAM_IFE_CSID_CAP_DEBUG_MUP_AND_ILLEGAL_DT_SWITCH;
	for (res_id = CAM_IFE_PIX_PATH_RES_RDI_0; res_id < CAM_IFE_PIX_PATH_RES_MAX; res_id++) {
		switch (res_id) {
		case CAM_IFE_PIX_PATH_RES_IPP:
		case CAM_IFE_PIX_PATH_RES_IPP_1:
		case CAM_IFE_PIX_PATH_RES_IPP_2:
			reg_offsets = csid_reg->ipp_reg_info;
			break;
		case CAM_IFE_PIX_PATH_RES_RDI_0:
		case CAM_IFE_PIX_PATH_RES_RDI_1:
		case CAM_IFE_PIX_PATH_RES_RDI_2:
		case CAM_IFE_PIX_PATH_RES_RDI_3:
		case CAM_IFE_PIX_PATH_RES_RDI_4:
			reg_offsets = csid_reg->rdi_reg_info;
			break;
		case CAM_IFE_PIX_PATH_RES_PPP:
		case CAM_IFE_PIX_PATH_RES_PPP_1:
			reg_offsets = csid_reg->path_reg[res_id];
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
	/* Enable 1290+ illegal-domain-id debug/register access path */
	csid_reg->cmn_reg->capabilities |= CAM_IFE_CSID_CAP_ILLEGAL_DOMAIN_ID_DBG;
	/* 1290-specifc composite IRQ source select configuration */
	csid_reg->cmn_reg->capabilities |= CAM_IFE_CSID_CAP_IRQ_SRC_CFG_SEL;

	return 0;
}

static struct cam_ife_csid_ver2_reg_info cam_ife_csid_1290_reg_info = {
	.override_cb = cam_ife_csid_1290_override_cb,
	.base = &cam_ife_csid_1190_reg_info,
};
#endif /*_CAM_IFE_CSID_1290_H_ */
