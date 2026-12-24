/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 */

#ifndef _CPASTOP_V1290_100_H_
#define _CPASTOP_V1290_100_H_

/**
 * cam_cpas_hw_info_1290_override_cb - Override callback for CAM CPAS HW info
 * @hw_info: Pointer to the derived hardware info structure
 *
 * This function overrides the current CPAS hardware info with CAM1290-specific
 * values. It copies the base structure into the derived structure and applies
 * 1290-specific register address and configuration overrides.
 *
 * Return: 0 on success, -EINVAL on invalid input
 */
static int cam_cpas_hw_info_1290_override_cb(void *hw_info)
{
	struct cam_cpas_hw_info *curr_hw_info;
	struct cam_cpas_hw_info *base;

	if (!hw_info || !((struct cam_cpas_hw_info *)hw_info)->base) {
		CAM_ERR(CAM_CPAS, "Invalid Derived structure: %pK or base: %pK",
			hw_info, (hw_info && ((struct cam_cpas_hw_info *)hw_info)->base));
		return -EINVAL;
	}

	curr_hw_info  = (struct cam_cpas_hw_info *)hw_info;
	base          = ((struct cam_cpas_hw_info *)hw_info)->base;
	/* Populate Derived structure with base structure elements */
	*curr_hw_info = *base;

	/*
	 * 1290 RT overrides:
	 * - ubwc_enc_mask: WR_0+WR_1 (0x3000) vs common WR_0 only (0x1000)
	 * - niu_present_mask: RD_0,1 + WR_0,1,2 + RDWR_0 vs common RD_0 + WR_0,1,2
	 */
	curr_hw_info->camnoc_info[CAM_CAMNOC_HW_RT]->ubwc_enc_mask    = 0x3000;
	curr_hw_info->camnoc_info[CAM_CAMNOC_HW_RT]->niu_present_mask = 0x1007003;

	/*
	 * 1290 NRT overrides:
	 * - ubwc_enc_mask: WR_0+WR_1+WR_2 (0x7000) vs common WR_0+WR_2 (0x5000)
	 * - niu_present_mask: 5 WR NIUs vs common 4 WR NIUs
	 */
	curr_hw_info->camnoc_info[CAM_CAMNOC_HW_NRT]->ubwc_enc_mask    = 0x7000;
	curr_hw_info->camnoc_info[CAM_CAMNOC_HW_NRT]->niu_present_mask = 0x701F03F;

	/*
	 * 1290 CESTA VCD overrides:
	 * - vcd_currol.reg_offset:  0x486C vs common 0x266C (TITAN_VCDm_CURR_PERF_OL)
	 */
	curr_hw_info->cesta_info->cesta_reg_info->vcd_currol.reg_offset   = 0x486C;

	/*
	 * 1290 LLCC override:
	 * - llcc_reg_info.base_offset: 0x10000 vs common 0x1000
	 */
	curr_hw_info->llcc_reg_info->base_offset = 0x10000;

	return 0;
}

static struct cam_cpas_hw_info cam1290_cpas100_hw_info = {
	.override_cb = cam_cpas_hw_info_1290_override_cb,
	.base = &cam_cpas_common_hw_info,
};

#endif /* _CPASTOP_V1290_100_H_ */
