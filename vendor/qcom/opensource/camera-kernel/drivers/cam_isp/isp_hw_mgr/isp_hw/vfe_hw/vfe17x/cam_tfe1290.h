/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 */

#ifndef _CAM_TFE1290_H_
#define _CAM_TFE1290_H_

#include "cam_tfe_common_reg_v1.h"

static struct cam_vfe_top_ver4_debug_reg_info tfe1290_top_dbg_reg_info[][8] = {
	/* debug_0 — same as common_reg_v1 */
		VFE_DBG_INFO_ARRAY_4bit("test_bus_reserved",
			"test_bus_reserved",
			"test_bus_reserved",
			"test_bus_reserved",
			"test_bus_reserved",
			"test_bus_reserved",
			"test_bus_reserved",
			"test_bus_reserved"
	),
	/* debug_1 — same as common_reg_v1 */
	{
		VFE_DBG_INFO_WITH_IDLE(0, "STATS_AWB_BG_TINTLESS",
			0x530, (BIT(0) | BIT(1) | BIT(2))),
		VFE_DBG_INFO_WITH_IDLE(4, "STATS_AWB_BG_AE",
			0x530, (BIT(3) | BIT(4) | BIT(5))),
		VFE_DBG_INFO_WITH_IDLE(8, "STATS_BHIST_AEC",
			0x530, (BIT(6) | BIT(7) | BIT(8))),
		VFE_DBG_INFO_WITH_IDLE(12, "STATS_RS",
			0x530, (BIT(9) | BIT(10) | BIT(11))),
		VFE_DBG_INFO_WITH_IDLE(16, "STATS_BFW_AWB",
			0x0530, (BIT(12) | BIT(13) | BIT(14))),
		VFE_DBG_INFO_WITH_IDLE(20, "STATS_AWB_BG_AWB",
			0x530, (BIT(15) | BIT(16) | BIT(17))),
		VFE_DBG_INFO_WITH_IDLE(24, "STATS_BHIST_AF",
			0x530, (BIT(18) | BIT(19) | BIT(20))),
		VFE_DBG_INFO_WITH_IDLE(28, "STATS_AWB_BG_ALSC",
			0x530, (BIT(21) | BIT(22) | BIT(23))),
	},
	/* debug_2 — same as common_reg_v1 */
	{
		VFE_DBG_INFO_WITH_IDLE(0, "STATS_BHIST_TMC",
			0x530, (BIT(24) | BIT(25) | BIT(26))),
		VFE_DBG_INFO_WITH_IDLE(4, "demosaic",
			0x530, BIT(27)),
		VFE_DBG_INFO_WITH_IDLE(8, "compdecomp_fd",
			0x530, BIT(28)),
		VFE_DBG_INFO_WITH_IDLE(12, "bls",
			0x530, BIT(29)),
		VFE_DBG_INFO_WITH_IDLE(16, "gtm",
			0x0530, BIT(30)),
		VFE_DBG_INFO_WITH_IDLE(20, "color_correct",
			0x530, BIT(31)),
		VFE_DBG_INFO_WITH_IDLE(24, "glut",
			0x534, BIT(0)),
		VFE_DBG_INFO_WITH_IDLE(28, "color_xform",
			0x534, BIT(1)),
	},
	/* debug_3 — same as common_reg_v1 */
	{
		VFE_DBG_INFO_WITH_IDLE(0, "downscale_mn_y",
			0x534, BIT(2)),
		VFE_DBG_INFO_WITH_IDLE(4, "downscale_mn_c",
			0x534, BIT(3)),
		VFE_DBG_INFO_WITH_IDLE(8, "crop_rnd_clamp_fd_y",
			0x534, (BIT(4))),
		VFE_DBG_INFO_WITH_IDLE(12, "crop_rnd_clamp_fd_c",
			0x534, (BIT(5))),
		VFE_DBG_INFO_WITH_IDLE(16, "compdecomp_rdi",
			0x534, (BIT(6))),
		VFE_DBG_INFO_WITH_IDLE(20, "compdecomp_ppp",
			0x534, (BIT(7))),
		VFE_DBG_INFO_WITH_IDLE(24, "haf_idle0",
			0x534, (BIT(8))),
		VFE_DBG_INFO_WITH_IDLE(28, "haf_idle1",
			0x534, (BIT(9))),
	},
	/* debug_4 — 1290-specific */
	{
		VFE_DBG_INFO(0, "bayer_bds_main_fd"),
		VFE_DBG_INFO(4, "rb_demo_msb_fd"),
		VFE_DBG_INFO(8, "gtm_round_fd"),
		VFE_DBG_INFO(12, "csid_tfe_ppp"),
		VFE_DBG_INFO(16, "compdecomp_bds_mux"),
		VFE_DBG_INFO(20, "gbr_ds4_ds4"),
		VFE_DBG_INFO(24, "compdecomp_ds4"),
		VFE_DBG_INFO(28, "crop_rnd_clamp_ds4"),
	},
	/* debug_5 — 1290-specific */
	{
		VFE_DBG_INFO(0, "gbr_ds4_ds16"),
		VFE_DBG_INFO(4, "compdecomp_ds16"),
		VFE_DBG_INFO(8, "crop_rnd_clamp_ds16"),
		VFE_DBG_INFO(12, "ppp_front_end"),
		VFE_DBG_INFO_WITH_IDLE(16, "stats_awb_bg_tintless_throttle",
			0x540, (BIT(23) | BIT(24) | BIT(25))),
		VFE_DBG_INFO_WITH_IDLE(20, "stats_awb_bg_ae_throttle",
			0x538, (BIT(0) | BIT(1) | BIT(2))),
		VFE_DBG_INFO_WITH_IDLE(24, "stats_ae_bhist_throttle",
			0x538, (BIT(3) | BIT(4) | BIT(5))),
		VFE_DBG_INFO_WITH_IDLE(28, "awb_bg_alsc_throttle",
			0x53C, (BIT(27) | BIT(28) | BIT(29))),
	},
	/* debug_6 — 1290-specific */
	{
		VFE_DBG_INFO_WITH_IDLE(0, "stats_bayer_rs_throttle",
			0x538, (BIT(6) | BIT(7) | BIT(8))),
		VFE_DBG_INFO_WITH_IDLE(4, "stats_bayer_bfw_throttle",
			0x538, (BIT(9) | BIT(10) | BIT(11))),
		VFE_DBG_INFO_WITH_IDLE(8, "stats_awb_bg_awb_throttle",
			0x538, (BIT(12) | BIT(13) | BIT(14))),
		VFE_DBG_INFO_WITH_IDLE(12, "stats_bhist_af_throttle",
			0x538, (BIT(15) | BIT(16) | BIT(17))),
		VFE_DBG_INFO_WITH_IDLE(16, "full_out_y_throttle",
			0x53C, (BIT(0) | BIT(1) | BIT(2))),
		VFE_DBG_INFO_WITH_IDLE(20, "full_out_uv_throttle",
			0x53C, (BIT(3) | BIT(4) | BIT(5))),
		VFE_DBG_INFO_WITH_IDLE(24, "dc4_out_y_throttle",
			0x538, BIT(18) | BIT(19) | BIT(20)),
		VFE_DBG_INFO_WITH_IDLE(28, "dc4_out_c_throttle",
			0x538, BIT(21) | BIT(22) | BIT(23)),
	},
	/* debug_7 — 1290-specific */
	{
		VFE_DBG_INFO_WITH_IDLE(0, "dc16_out_y_throttle",
			0x538, BIT(24) | BIT(25) | BIT(26)),
		VFE_DBG_INFO_WITH_IDLE(4, "dc16_out_c_throttle",
			0x538, BIT(27) | BIT(28) | BIT(29)),
		VFE_DBG_INFO_WITH_IDLE(8, "raw_out_throttle",
			0x53C, BIT(6) | BIT(7) | BIT(8)),
		VFE_DBG_INFO_WITH_IDLE(12, "fd_out_y_throttle",
			0x53C, (BIT(9) | BIT(10) | BIT(11))),
		VFE_DBG_INFO_WITH_IDLE(16, "fd_out_c_throttle",
			0x53C, BIT(12) | BIT(13) | BIT(14)),
		VFE_DBG_INFO_WITH_IDLE(20, "pdaf_sad_throttle",
			0x538, BIT(30)),
		VFE_DBG_INFO_WITH_IDLE(24, "stats_caf_throttle",
			0x538, BIT(31)),
		VFE_DBG_INFO_WITH_IDLE(28, "haf_parsed_to_bus",
			0x53C, BIT(15)),
	},
	/* debug_8 — 1290-specific */
	{
		VFE_DBG_INFO_WITH_IDLE(0, "haf_pre_processed_to_bus",
			0x53C, BIT(16)),
		VFE_DBG_INFO_WITH_IDLE(4, "haf_pre_processed2_to_bus",
			0x53C, BIT(17)),
		VFE_DBG_INFO(8, "full_out_y_to_bus"),
		VFE_DBG_INFO(12, "full_out_uv_to_bus"),
		VFE_DBG_INFO(16, "ds4_out_y_to_bus"),
		VFE_DBG_INFO(20, "ds4_out_uv_to_bus"),
		VFE_DBG_INFO(24, "ds16_out_y_to_bus"),
		VFE_DBG_INFO(28, "ds16_out_uv_to_bus"),
	},
	{
	/* debug_9 — 1290-specific */
		VFE_DBG_INFO(0, "fd_out_y_to_bus"),
		VFE_DBG_INFO(4, "fd_out_uv_to_bus"),
		VFE_DBG_INFO(8, "raw_out_to_bus"),
		VFE_DBG_INFO(12, "stats_awb_bg_ae_to_bus"),
		VFE_DBG_INFO(16, "stats_ae_bhist_to_bus"),
		VFE_DBG_INFO(20, "stats_awb_bg_tintless_to_bus"),
		VFE_DBG_INFO(24, "stats_awb_bg_awb_to_bus"),
		VFE_DBG_INFO(28, "stats_bayer_bfw_to_bus"),
	},
	/* debug_10 — 1290-specific */
	{
		VFE_DBG_INFO(0, "stats_bhist_af_to_bus"),
		VFE_DBG_INFO(4, "stats_awb_bg_alsc_to_bus"),
		VFE_DBG_INFO(8, "stats_bayer_rs_to_bus"),
		VFE_DBG_INFO(12, "stats_bhist_tmc_to_bus"),
		VFE_DBG_INFO(16, "stats_sad_to_bus"),
		VFE_DBG_INFO(20, "stats_haf_processed_to_bus"),
		VFE_DBG_INFO(24, "stats_haf_processed2_to_bus"),
		VFE_DBG_INFO(28, "stats_haf_parsed_to_bus"),
	},
	/* debug_11 — 1290-specific */
	{
		VFE_DBG_INFO(0, "stats_caf_to_bus"),
		VFE_DBG_INFO(4, "rdi_0_splitter_to_bus"),
		VFE_DBG_INFO(8, "rdi_1_splitter_to_bus"),
		VFE_DBG_INFO(12, "rdi_2_splitter_to_bus"),
		VFE_DBG_INFO(16, "rdi_3_splitter_to_bus"),
		VFE_DBG_INFO(20, "rdi_4_splitter_to_bus"),
		VFE_DBG_INFO_WITH_IDLE(24, "stats_bhist_tmc_to_bus",
			0x540, (BIT(5) | BIT(6) | BIT(7))),
		VFE_DBG_INFO(28, "csid_tfe_ipp"),
	},
	/* debug_12 — 1290-specific */
	{
		VFE_DBG_INFO(0, "bayer_rcs_full_out_y"),
		VFE_DBG_INFO(4, "bayer_bds_fd"),
		VFE_DBG_INFO(8, "bayer_ds4"),
		VFE_DBG_INFO(12, "bayer_rcs_raw"),
		VFE_DBG_INFO(16, "reserved"),
		VFE_DBG_INFO(20, "reserved"),
		VFE_DBG_INFO(24, "reserved"),
		VFE_DBG_INFO(28, "reserved"),
	},
	{
		/* needs to be parsed separately, doesn't conform to I, V, R */
		VFE_DBG_INFO(32, "non_ccif_0"),
		VFE_DBG_INFO(32, "non_ccif_0"),
		VFE_DBG_INFO(32, "non_ccif_0"),
		VFE_DBG_INFO(32, "non_ccif_0"),
		VFE_DBG_INFO(32, "non_ccif_0"),
		VFE_DBG_INFO(32, "non_ccif_0"),
		VFE_DBG_INFO(32, "non_ccif_0"),
		VFE_DBG_INFO(32, "non_ccif_0"),
	},
	{
		/* needs to be parsed separately, doesn't conform to I, V, R */
		VFE_DBG_INFO(32, "non_ccif_1"),
		VFE_DBG_INFO(32, "non_ccif_1"),
		VFE_DBG_INFO(32, "non_ccif_1"),
		VFE_DBG_INFO(32, "non_ccif_1"),
		VFE_DBG_INFO(32, "non_ccif_1"),
		VFE_DBG_INFO(32, "non_ccif_1"),
		VFE_DBG_INFO(32, "non_ccif_1"),
		VFE_DBG_INFO(32, "non_ccif_1"),
	},
	{
		/* needs to be parsed separately, doesn't conform to I, V, R */
		VFE_DBG_INFO(32, "non_ccif_2"),
		VFE_DBG_INFO(32, "non_ccif_2"),
		VFE_DBG_INFO(32, "non_ccif_2"),
		VFE_DBG_INFO(32, "non_ccif_2"),
		VFE_DBG_INFO(32, "non_ccif_2"),
		VFE_DBG_INFO(32, "non_ccif_2"),
		VFE_DBG_INFO(32, "non_ccif_2"),
		VFE_DBG_INFO(32, "non_ccif_2"),
	},
	{
		/* needs to be parsed separately, doesn't conform to I, V, R */
		VFE_DBG_INFO(32, "non_ccif_3"),
		VFE_DBG_INFO(32, "non_ccif_3"),
		VFE_DBG_INFO(32, "non_ccif_3"),
		VFE_DBG_INFO(32, "non_ccif_3"),
		VFE_DBG_INFO(32, "non_ccif_3"),
		VFE_DBG_INFO(32, "non_ccif_3"),
		VFE_DBG_INFO(32, "non_ccif_3"),
		VFE_DBG_INFO(32, "non_ccif_3"),
	},
};

static struct cam_vfe_top_ver4_debug_reg_info tfe1290_bayer_dbg_reg_info[][8] = {
	/* debug_0 — same as common_reg_v1 */
	VFE_DBG_INFO_ARRAY_4bit("test_bus_reserved",
		"test_bus_reserved",
		"test_bus_reserved",
		"test_bus_reserved",
		"test_bus_reserved",
		"test_bus_reserved",
		"test_bus_reserved",
		"test_bus_reserved"
	),
	/* debug_1 — same as common_reg_v1 */
	{
		VFE_DBG_INFO_WITH_IDLE(0, "clc_demux",
			0x51C, (BIT(0) | BIT(1) | BIT(2))),
		VFE_DBG_INFO_WITH_IDLE(4, "clc_univ_channel_gains",
			0x51C, (BIT(3) | BIT(4) | BIT(5))),
		VFE_DBG_INFO_WITH_IDLE(8, "clc_qpd_pdpc_bpc",
			0x51C, (BIT(6) | BIT(7) | BIT(8))),
		VFE_DBG_INFO_WITH_IDLE(12, "clc_qpdr_pdpc_combo",
			0x51C, (BIT(9) | BIT(10) | BIT(11))),
		VFE_DBG_INFO_WITH_IDLE(16, "clc_pdpc_bpc_1d",
			0x51C, (BIT(12) | BIT(13) | BIT(14))),
		VFE_DBG_INFO_WITH_IDLE(20, "clc_abf_binc",
			0x51C, (BIT(15) | BIT(16) | BIT(17))),
		VFE_DBG_INFO_WITH_IDLE(24, "clc_channel_gains",
			0x51C, (BIT(18) | BIT(19) | BIT(20))),
		VFE_DBG_INFO_WITH_IDLE(28, "clc_lsc",
			0x51C, (BIT(21) | BIT(22) | BIT(23))),
	},
	/* debug_2 — 1290-specific */
	{
		VFE_DBG_INFO_WITH_IDLE(0, "clc_fcg",
			0x51C, (BIT(24) | BIT(25) | BIT(26))),
		VFE_DBG_INFO_WITH_IDLE(4, "clc_wb_gain",
			0x51C, (BIT(27) | BIT(28) | BIT(29))),
		VFE_DBG_INFO_WITH_IDLE(8, "clc_compdecomp_bayer",
			0x520, (BIT(0) | BIT(1) | BIT(2))),
		VFE_DBG_INFO_WITH_IDLE(12, "clc_bds",
			0x520, (BIT(3) | BIT(4) | BIT(5))),
		VFE_DBG_INFO_WITH_IDLE(16, "clc_compdecomp_bds_mux",
			0x520, (BIT(6) | BIT(7) | BIT(8))),
		VFE_DBG_INFO_WITH_IDLE(20, "clc_crop_rnd_clamp_bds",
			0x520, (BIT(9) | BIT(10) | BIT(11))),
		VFE_DBG_INFO_WITH_IDLE(24, "clc_punch_bds",
			0x520, (BIT(12) | BIT(13) | BIT(14))),
		VFE_DBG_INFO_WITH_IDLE(28, "clc_compdecomp_bypass",
			0x520, (BIT(15) | BIT(16) | BIT(17))),
	},
	/* debug_3 — 1290-specific */
	{
		VFE_DBG_INFO_WITH_IDLE(0, "clc_crop_rnd_clamp_bypass",
			0x520, (BIT(18) | BIT(19) | BIT(20))),
		VFE_DBG_INFO_WITH_IDLE(4, "clc_rcs_full_out",
			0x520, (BIT(21) | BIT(22) | BIT(23))),
		VFE_DBG_INFO_WITH_IDLE(8, "clc_rcs_raw_out",
			0x520, (BIT(24) | BIT(25) | BIT(26))),
		VFE_DBG_INFO(12, "reserved"),
		VFE_DBG_INFO(16, "reserved"),
		VFE_DBG_INFO(20, "reserved"),
		VFE_DBG_INFO(24, "reserved"),
		VFE_DBG_INFO(28, "reserved"),
	},
	/* debug_4 — 1290-specific */
	VFE_DBG_INFO_ARRAY_4bit(
		"reserved",
		"reserved",
		"reserved",
		"reserved",
		"reserved",
		"reserved",
		"reserved",
		"reserved"
	),
	/* debug_5 — same as common_reg_v1 */
	VFE_DBG_INFO_ARRAY_4bit(
		"reserved",
		"reserved",
		"reserved",
		"reserved",
		"reserved",
		"reserved",
		"reserved",
		"reserved"
	),
	/* debug_6 — same as common_reg_v1 */
	VFE_DBG_INFO_ARRAY_4bit(
		"reserved",
		"reserved",
		"reserved",
		"reserved",
		"reserved",
		"reserved",
		"reserved",
		"reserved"
	),
	/* debug_7 — same as common_reg_v1 */
	VFE_DBG_INFO_ARRAY_4bit(
		"reserved",
		"reserved",
		"reserved",
		"reserved",
		"reserved",
		"reserved",
		"reserved",
		"reserved"
	),
	{
		/* needs to be parsed separately, doesn't conform to I, V, R */
		VFE_DBG_INFO(32, "non_ccif_0"),
		VFE_DBG_INFO(32, "non_ccif_0"),
		VFE_DBG_INFO(32, "non_ccif_0"),
		VFE_DBG_INFO(32, "non_ccif_0"),
		VFE_DBG_INFO(32, "non_ccif_0"),
		VFE_DBG_INFO(32, "non_ccif_0"),
		VFE_DBG_INFO(32, "non_ccif_0"),
		VFE_DBG_INFO(32, "non_ccif_0"),
	},
	{
		/* needs to be parsed separately, doesn't conform to I, V, R */
		VFE_DBG_INFO(32, "non_ccif_1"),
		VFE_DBG_INFO(32, "non_ccif_1"),
		VFE_DBG_INFO(32, "non_ccif_1"),
		VFE_DBG_INFO(32, "non_ccif_1"),
		VFE_DBG_INFO(32, "non_ccif_1"),
		VFE_DBG_INFO(32, "non_ccif_1"),
		VFE_DBG_INFO(32, "non_ccif_1"),
		VFE_DBG_INFO(32, "non_ccif_1"),
	},
	{
		/* needs to be parsed separately, doesn't conform to I, V, R */
		VFE_DBG_INFO(32, "non_ccif_2"),
		VFE_DBG_INFO(32, "non_ccif_2"),
		VFE_DBG_INFO(32, "non_ccif_2"),
		VFE_DBG_INFO(32, "non_ccif_2"),
		VFE_DBG_INFO(32, "non_ccif_2"),
		VFE_DBG_INFO(32, "non_ccif_2"),
		VFE_DBG_INFO(32, "non_ccif_2"),
		VFE_DBG_INFO(32, "non_ccif_2"),
	},
	{
		/* needs to be parsed separately, doesn't conform to I, V, R */
		VFE_DBG_INFO(32, "non_ccif_3"),
		VFE_DBG_INFO(32, "non_ccif_3"),
		VFE_DBG_INFO(32, "non_ccif_3"),
		VFE_DBG_INFO(32, "non_ccif_3"),
		VFE_DBG_INFO(32, "non_ccif_3"),
		VFE_DBG_INFO(32, "non_ccif_3"),
		VFE_DBG_INFO(32, "non_ccif_3"),
		VFE_DBG_INFO(32, "non_ccif_3"),
	},
};

static int cam_tfe1290_override_cb(void *hw_info)
{
	struct cam_vfe_hw_info *base;
	struct cam_vfe_hw_info *vfe_hw_info;
	struct cam_vfe_top_ver4_hw_info *top_hw_info;
	struct cam_vfe_bus_ver3_hw_info *bus_hw_info;
	int rc = 0;

	if (!hw_info) {
		CAM_ERR(CAM_ISP, "HW INFO is NULL");
		return -EINVAL;
	}

	vfe_hw_info = (struct cam_vfe_hw_info *)hw_info;
	if (!vfe_hw_info->base) {
		CAM_ERR(CAM_ISP, "no base found");
		return -EINVAL;
	}

	base = vfe_hw_info->base;
	if (base->override_cb) {
		rc = base->override_cb(base);
		if (rc) {
			CAM_ERR(CAM_ISP, "Base override callback failed: %d", rc);
			return rc;
		}
	}

	cam_vfe_core_copy_base_params(base, vfe_hw_info);
	if (!vfe_hw_info->bus_hw_info || !vfe_hw_info->top_hw_info) {
		CAM_ERR(CAM_ISP, "BUS or TOP HW Info is NULL");
		return -EINVAL;
	}

	bus_hw_info = (struct cam_vfe_bus_ver3_hw_info *)vfe_hw_info->bus_hw_info;

	/* Override values over the base values */
	bus_hw_info->common_reg.capabilities |= CAM_VFE_COMMON_CAP_LAST_FRMHDR_LOCALID;

	if (hweight64(bus_hw_info->valid_wm_mask) <= TFE_BUS_CLIENT_PIXEL_RAW) {
		CAM_ERR(CAM_ISP, "Invalid client index %d", TFE_BUS_CLIENT_PIXEL_RAW);
		return -EINVAL;
	}

	/* Update UBWC Supported Client mask for Bus Client 8 */
	bus_hw_info->ubwc_clients_mask |= BIT_ULL(TFE_BUS_CLIENT_PIXEL_RAW);

	/* Bus client 8 (PIXEL_RAW): TP_10 packer format is 1290-specific */
	bus_hw_info->bus_client_reg[TFE_BUS_CLIENT_PIXEL_RAW].supported_pack_formats |=
		BIT_ULL(PACKER_FMT_VER3_TP_10);

	top_hw_info = (struct cam_vfe_top_ver4_hw_info *)vfe_hw_info->top_hw_info;
	top_hw_info->top_debug_reg_info = &tfe1290_top_dbg_reg_info;
	top_hw_info->bayer_debug_reg_info = &tfe1290_bayer_dbg_reg_info;

	CAM_DBG(CAM_ISP, "v1290 tfe Override Complete!");
	return 0;
}

static struct cam_vfe_hw_info cam_tfe1290_hw_info = {
	.base          = &cam_tfe_common_reg_v1_hw_info,
	.override_cb   = cam_tfe1290_override_cb,
};

#endif /* _CAM_TFE1290_H_ */
