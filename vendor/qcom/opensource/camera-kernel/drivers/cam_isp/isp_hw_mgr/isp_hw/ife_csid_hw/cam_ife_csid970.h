/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 */

#ifndef _CAM_IFE_CSID_970_H_
#define _CAM_IFE_CSID_970_H_

#include <linux/module.h>
#include "cam_ife_csid980.h"
#include "cam_ife_csid_hw_ver2.h"

#define CAM_CSID_VERSION_V970                 0x90070000

static int cam_ife_csid_970_override_cb(void *hw_info)
{
	struct cam_ife_csid_core_info     *core_info = (struct cam_ife_csid_core_info *)hw_info;
	struct cam_ife_csid_ver2_reg_info *csid_reg;
	struct cam_ife_csid_ver2_reg_info *base_reg;
	int i = 0;

	csid_reg = (struct cam_ife_csid_ver2_reg_info *)core_info->csid_reg;
	core_info->csid_reg = csid_reg->base;

	/*
	 * Call base (980_reg) override_cb if present.
	 * 980_reg has override_cb = NULL, so this is a no-op.
	 */
	base_reg = (struct cam_ife_csid_ver2_reg_info *)csid_reg->base;
	if (base_reg && base_reg->override_cb)
		base_reg->override_cb(hw_info);

	/* Override values over the base values */
	csid_reg = (struct cam_ife_csid_ver2_reg_info *)core_info->csid_reg;
	csid_reg->path_irq_reg_info[CAM_IFE_PIX_PATH_RES_IPP_2] = NULL;
	csid_reg->path_irq_reg_info[CAM_IFE_PIX_PATH_RES_RDI_4] = NULL;
	csid_reg->path_reg[CAM_IFE_PIX_PATH_RES_IPP_2] = NULL;
	csid_reg->path_reg[CAM_IFE_PIX_PATH_RES_RDI_4] = NULL;
	csid_reg->cmn_reg->num_pix = 2;
	csid_reg->cmn_reg->num_rdis = 4;

	/* Override fields related to DRV */
	for (i = 0; i < CAM_IFE_PIX_PATH_RES_MAX; i++)
		csid_reg->cmn_reg->drv_rup_en_val_map[i] = 0;

	for (i = 0; i < CAM_ISP_MAX_PATHS; i++)
		csid_reg->cmn_reg->drv_path_idle_en_val_map[i] = 0;

	csid_reg->dynamic_drv_supported = false;

	CAM_DBG(CAM_ISP, "CSID v970 Override successful");

	return 0;
}

static struct cam_ife_csid_ver2_reg_info cam_ife_csid_970_reg_info = {
	.override_cb = cam_ife_csid_970_override_cb,
	.base = &cam_ife_csid_980_reg_info,
};

#endif /*_CAM_IFE_CSID_970_H_ */
