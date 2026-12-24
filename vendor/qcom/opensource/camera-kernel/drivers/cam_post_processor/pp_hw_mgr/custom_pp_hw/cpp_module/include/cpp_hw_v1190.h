/* SPDX-License-Identifier: GPL-2.0-only
 *
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 */

#ifndef _CPP_HW_V1190_H_
#define _CPP_HW_V1190_H_

#include "cam_common_util.h"
#include "cam_cpp_top.h"
#include "cam_cpp_core.h"

static struct cam_cpp_top_viol_mod_desc cpp_v1190_top_err_desc[] = {
	{
		/* BIT(0) */
		.desc = "ccif_sim_monitor_image_y",
	},
	{
		/* BIT(1) */
		.desc = "ccif_sim_monitor_image_c",
	},
	{
		/* BIT(2) */
		.desc = "ccif_sim_monitor_image_stats_grid",
	},
	{
		/* BIT(3) */
		.desc = "ccif_sim_monitor_image_stats_frame",
	},
	{
		/* BIT(4) */
		.desc = "CLC_CROP_RND_CLAMP_Y",
	},
	{
		/* BIT(5) */
		.desc = "CLC_CROP_RND_CLAMP_C_0",
	},
	{
		/* BIT(6) */
		.desc = "CLC_CROP_RND_CLAMP_C_1",
	},
};

static struct cam_cpp_mod_irq_err_desc cpp_v1190_module_err_irq_desc[] = {
	{
		.bit_post = BIT(2),
		.desc = "RUP_UP is asserted when frame is not finished",
	},
	{
		.bit_post = BIT(3),
		.desc = "Grid size setting error",
	},
	{
		.bit_post = BIT(9),
		.desc = "Timeout error",
	},
	{
		.bit_post = BIT(10),
		.desc = "Idle is low when RUP_UP is asserted",
	},
	{
		.bit_post = BIT(11),
		.desc = "Grid data input error",
	},
	{
		.bit_post = BIT(12),
		.desc = "Image Y data input error",
	},
	{
		.bit_post = BIT(13),
		.desc = "Image UV data input error",
	},
};

static uint32_t cpp_v1190_top_debug_reg[] = {
	0x1420,
	0x1424,
	0x1428,
	0x1500,
};

static uint32_t cpp_v1190_top_core_debug_reg[] = {
	0x1480,
	0x1484,
	0x1488,
	0x148C,
	0x1490,
	0x1494,
};

static struct cam_cpp_top_debug_reg_info cpp_v1190_top_dbg_reg_info[
	ARRAY_SIZE(cpp_v1190_top_debug_reg)][8] = {
	{
		CAM_CLC_DBG_INFO(0, "bus_rd_0"),
		CAM_CLC_DBG_INFO(4, "bus_rd_1"),
		CAM_CLC_DBG_INFO(8, "bus_rd_2"),
		CAM_CLC_DBG_INFO(12, "bus_rd_3"),
		CAM_CLC_DBG_INFO(16, "reserved"),
		CAM_CLC_DBG_INFO(20, "reserved"),
		CAM_CLC_DBG_INFO(24, "reserved"),
		CAM_CLC_DBG_INFO(28, "reserved")
	},
	{
		CAM_CLC_DBG_INFO(0, "bus_wr_0"),
		CAM_CLC_DBG_INFO(4, "bus_wr_1"),
		CAM_CLC_DBG_INFO(8, "bus_wr_2"),
		CAM_CLC_DBG_INFO(12, "bus_wr_3"),
		CAM_CLC_DBG_INFO(16, "reserved"),
		CAM_CLC_DBG_INFO(20, "reserved"),
		CAM_CLC_DBG_INFO(24, "reserved"),
		CAM_CLC_DBG_INFO(28, "reserved")
	},
	{
		CAM_CLC_DBG_INFO(0, "clc_crop_rnd_clamp_y"),
		CAM_CLC_DBG_INFO(4, "clc_crop_rnd_clamp_c_0"),
		CAM_CLC_DBG_INFO(8, "clc_crop_rnd_clamp_c_1"),
		CAM_CLC_DBG_INFO(12, "reserved"),
		CAM_CLC_DBG_INFO(16, "reserved"),
		CAM_CLC_DBG_INFO(20, "reserved"),
		CAM_CLC_DBG_INFO(24, "reserved"),
		CAM_CLC_DBG_INFO(28, "reserved")
	},
	{
		CAM_CLC_DBG_INFO(32, "non_ccif_0"),
		CAM_CLC_DBG_INFO(32, "non_ccif_0"),
		CAM_CLC_DBG_INFO(32, "non_ccif_0"),
		CAM_CLC_DBG_INFO(32, "non_ccif_0"),
		CAM_CLC_DBG_INFO(32, "reserved"),
		CAM_CLC_DBG_INFO(32, "reserved"),
		CAM_CLC_DBG_INFO(32, "reserved"),
		CAM_CLC_DBG_INFO(32, "reserved"),
	},
};

static struct cam_cpp_top_reg_offset_cmn cpp_v1190_top_common = {
	.hw_version                 = 0x1000,
	.rst_cmd                    = 0x1108,
	.top_irq_status             = 0x110C,
	.top_irq_mask               = 0x1110,
	.top_irq_clear              = 0x1114,
	.top_irq_set                = 0x1118,
	.top_irq_cmd                = 0x111C,
	.clk_cfg0                   = 0x1200,
	.clk_cfg1                   = 0x1204,
	.top_core_cfg               = 0x1220,
	.violation_status           = 0x1240,
	.num_perf_counters          = 1,
	.perf_count_reg             = {
		{
			.perf_count_cfg         = 0x1280,
			.perf_always_count      = 0x1284,
			.perf_busy_count        = 0x1288,
			.perf_stall_count       = 0x128C,
			.perf_count_status      = 0x1290,
		},
	},
	.image_y_throttle_cfg       = 0x1320,
	.image_c_throttle_cfg       = 0x1324,
	.stats_grid_throttle_cfg    = 0x1328,
	.stats_frame_throttle_cfg   = 0x132C,
	.top_dbg_idle_status        = 0x1400,
	.top_dbg_cfg                = 0x1540,
	.top_dbg_idle_override      = 0x1550,
	.top_test_bus_ctrl          = 0x17A0,
	.top_test_bus_status        = 0x17B0,
	.num_top_debug_reg          = ARRAY_SIZE(cpp_v1190_top_debug_reg),
	.num_core_debug_reg         = ARRAY_SIZE(cpp_v1190_top_core_debug_reg),
	.top_debug                  = cpp_v1190_top_debug_reg,
	.core_debug                 = cpp_v1190_top_core_debug_reg,
	.caps                       = 0x0,
};

static struct cam_cpp_top_reg_values_cmn cpp_v1190_top_reg_values = {
	.cdm_wait_for_idle_bit   = BIT(2),
	.cdm_wait_for_wr_done    = BIT(1),
	.cdm_wait_for_rup_done   = BIT(0),
	.top_err_irq_mask        = 0x20,
	.mod_err_irq_mask        = BIT(2) | BIT(3) | BIT(9) | BIT(10) | BIT(11) | BIT(12) | BIT(13),
	.top_rst_done_mask       = 0x8,
	.top_cpp_irq_mask        = 0x4,
	.top_we_irq_mask         = 0x2,
	.top_rd_irq_mask         = 0x1,
	.top_idle_irq_mask       = 0x10,
	.global_set_mask         = 0x10,
	.rst_cmd                 = 0x1,
	.subscribe_irq_mask      = 0x2F,
	.global_clear_mask       = 0x1,
};

static struct cam_cpp_top_hw_info cpp_v1190_top_hw_info = {
	.common_reg           = &cpp_v1190_top_common,
	.common_values        = &cpp_v1190_top_reg_values,
	.num_top_errors       = ARRAY_SIZE(cpp_v1190_top_err_desc),
	.top_err_desc         = cpp_v1190_top_err_desc,
	.top_debug_reg_info   = &cpp_v1190_top_dbg_reg_info,
};

static struct cam_cpp_mod_reg_offset_cmn cpp_v1190_mod_common = {
	.mod_cpp_irq_status   = 0x1120,
	.mod_cpp_irq_mask     = 0x1124,
	.mod_cpp_irq_clear    = 0x1128,
	.mod_irq_set          = 0x112C,
	.mod_irq_cmd          = 0x1130,
	.hw_version           = 0x7000,
	.hw_status            = 0x7004,
	.intr_en              = 0x7008,
	.mod_cfg              = 0x7010,
	.ip_mode              = 0x7014,
	.first_frame_sel      = 0x7018,
	.image_size           = 0x701C,
	.grid_cnt             = 0x7020,
	.grid_size            = 0x7024,
	.output_bpp           = 0x7028,
	.image_fmt            = 0x7080,
	.tone_en              = 0x7800,
	.fstats_en            = 0x7804,
	.crop_pos             = 0x7808,
	.crop_size            = 0x780C,
	.debug_reg_0          = 0x7F0C,
};

static struct cam_cpp_mod_reg_values_cmn cpp_v1190_mod_cmn_values = {
	.mod_err_irq_mask  = BIT(2) | BIT(3) | BIT(9) | BIT(10) | BIT(11) | BIT(12) | BIT(13),
	.num_debug         = 12,
	.intr_en_mask      = 0xffff,
	.core_clear_mask   = 1,
	.core_set_mask     = 16,
};

static struct cam_cpp_mod_hw_info cpp_v1190_mod_hw_info = {
	.common_reg = &cpp_v1190_mod_common,
	.common_values = &cpp_v1190_mod_cmn_values,
	.num_module_errors = ARRAY_SIZE(cpp_v1190_module_err_irq_desc),
	.module_error_desc = cpp_v1190_module_err_irq_desc,
};

static struct cam_common_rd_bus_reg_offset_common rd_bus_cmn_offsets = {
	.hw_version = 0x0,
	.irq_mask0 = 0x4,
	.irq_mask1 = 0x8,
	.irq_clr0 = 0xC,
	.irq_clr1 = 0x10,
	.irq_status0 = 0x18,
	.irq_status1 = 0x1C,
	.irq_cmd = 0x14,
	.input_if_cmd = 0x20,
	.irq_set0 = 0x24,
	.irq_set1 = 0x28,
	.misr_reset = 0x2C,
	.iso_cfg = 0x34,
	.iso_seed = 0x38,
	.test_bus_ctrl = 0x3C,
	.cons_violation_status = 0x40,
	.ccif_violation_status = 0x44,
	.query_version = 0x1C8,
	.query_info = 0x1CC,
};

static struct cam_common_rd_bus_reg_offset_bus_client rd_bus_client_offsets = {
	.core_cfg = 0x0,
	.ccif_meta = 0x4,
	.image_addr = 0x8,
	.width = 0xC,
	.height = 0x10,
	.stride = 0x14,
	.unpacker_cfg = 0x18,
	.ubwc_addr = 0x20,
	.ubwc_stride = 0x24,
	.ubwc_mode_cfg0 = 0x28,
	.ubwc_mode_cfg1 = 0x2C,
	.lat_buff_alloc = 0x30,
	.ubwc_lat_buf_alloc = 0x34,
	.misr_cfg0 = 0x38,
	.misr_cfg1 = 0x3C,
	.misr_rd_val = 0x40,
	.sys_cache = 0x44,
	.buffer_cfg = 0x48,
	.addr_cfg = 0x4C,
	.debug_cfg = 0x60,
	.debug_status0 = 0x64,
	.debug_status1 = 0x68,
};

static struct cam_common_rd_bus_shift_mask_info rd_bus_shift_masks = {
	.cons_violation_bit = 0x1E,
	.ccif_violation_bit = 0x1F,
	.rup_done_bit = 0x0,
	.ica_en_shift = 0x1,
	.go_cmd_shift = 0x0,
	.pwr_iso_bpp_sel_shift = 0x5,
	.pwr_iso_bpp_sel_mask = 0x3,
	.pwr_iso_bpp_patgen_shift = 0x2,
	.pwr_iso_bpp_patgen_mask = 0x3,
	.pwr_iso_en_shift = 0x0,
	.test_bus_internal_sel_shift = 0x10,
	.test_bus_internal_sel_mask = 0x7F,
	.test_bus_client_sel_shift = 0x4,
	.test_bus_client_sel_mask = 0x1F,
	.test_bus_en_shift = 0x0,
	.client_en_bit = 0x0,
	.client_cons_en_bit = 0x4,
	.stripe_loc_en_shift = 0x0,
	.stripe_loc_en_mask = 0x3,
	.pix_pattern_en_shift = 0x2,
	.pix_pattern_en_mask = 0x3F,
	.mode_shift = 0x0,
	.mode_mask = 0x1F,
	.alignment_bit = 0x8,
	.ubwc_en_bit = 0,
	.ubwc_ver_shift = 0x4,
	.ubwc_ver_mask = 0xF,
	.ubwc_format_shift = 0xC,
	.ubwc_format_mask = 0x1F,
	.ubwc_bankspread_en_shift = 0x0,
	.ubwc_8channel_en_shift = 0x1,
	.ubwc_highestbank_en_shift = 0x2,
	.ubwc_highestbank_lv1_en_shift = 0x3,
	.ubwc_highestbank_lv2_en_shift = 0x4,
	.ubwc_highestbank_lv3_en_shift = 0x5,
	.ubwc_highestbank_val_shift = 0x8,
	.ubwc_highestbank_val_mask = 0x1F,
	.misr_en_bit = 0x4,
	.misr_samp_mode_shift = 0x0,
	.misr_samp_mode_mask = 0x3,
	.syscache_alloc_shift = 0x0,
	.syscache_alloc_mask = 0xF,
	.syscache_trtype_shift = 0x4,
	.syscache_trtype_mask = 0x7,
	.syscache_index_shift = 0x8,
	.syscache_index_mask = 0x3F,
	.syscache_min_foot_print_bit = 0x10,
	.x_init_shift = 0x0,
	.x_init_mask = 0xFFFF,
	.y_init_shift = 0x10,
	.y_init_mask = 0xFFFF,
	.debug_status_0_sel_shift = 0x0,
	.debug_status_0_sel_mask = 0xFF,
	.debug_status_1_sel_shift = 0x8,
	.debug_status_1_sel_mask = 0xFF,
};

static struct cam_common_rd_bus_res_hw_info cpp_rd_hw_res_info[] = {
	{
		.csl_res = CAM_CPP_IN_RES_FULL,
		.max_num_planes = 2,
		.rm_idx = {0, 1},
		.latency_buf_alloc = {0x1300, 0x1200},
		.meta_latency_buf_alloc = 0x400,
	},
	{
		.csl_res = CAM_CPP_IN_RES_GRID_STATS,
		.max_num_planes = 1,
		.rm_idx = {2},
		.latency_buf_alloc = {0x300},
	},
	{
		.csl_res = CAM_CPP_IN_RES_FRAME_STATS,
		.max_num_planes = 1,
		.rm_idx = {3},
		.latency_buf_alloc = {0x300},
	},
	{
		.csl_res = CAM_CPP_IN_RES_GRID_2_STATS,
		.max_num_planes = 1,
		.rm_idx = {4},
		.latency_buf_alloc = {0x300},
	},
};

static struct cam_common_rd_bus_hw_info rd_bus_hw_info = {
	.log_type = CAM_PP,
	.rd_bus_base = 0x2000,
	.common_reg = &rd_bus_cmn_offsets,
	.bus_client_reg = &rd_bus_client_offsets,
	.client_reg_base = 0x400,
	.client_reg_size = 0x100,
	.is_res_sharing = true,
	.irq_mask = {0xC0000000, 0, 0, 0},
	.core_caps = {
		.valid_rm_client_mask = 0xF,
		.cap_mask = CAM_COMMON_RD_BUS_GO_CMD,
	},
	.in_res_base = CAM_CPP_IN_RES_FULL,
	.rd_hw_res_info = cpp_rd_hw_res_info,
	.num_in_res = ARRAY_SIZE(cpp_rd_hw_res_info),
	.client_caps = {
		{
			/* Client 0 - Full Y */
			.linear_max_width = 0x0,
			.linear_max_height = 0x0,
			.ubwc_max_width = 0x0,
			.ubwc_max_height = 0x0,
			.mid = NULL,
			.num_mid = 0x0,
			.is_ubwc_supported = 0x0,
			.ica_preset = 0x0,
			.msf_meta_fetch_disable = 0x0,
			.sys_cache_hint = 0x0,
			.supported_formats = BIT_ULL(CAM_FORMAT_TP10) |
				BIT_ULL(CAM_FORMAT_UBWC_TP10) |
				BIT_ULL(CAM_FORMAT_UBWC_P010) |
				BIT_ULL(CAM_FORMAT_PLAIN8) |
				BIT_ULL(CAM_FORMAT_PLAIN128) |
				BIT_ULL(CAM_FORMAT_PLAIN16_10) |
				BIT_ULL(CAM_FORMAT_PLAIN16_12) |
				BIT_ULL(CAM_FORMAT_PLAIN16_14) |
				BIT_ULL(CAM_FORMAT_PLAIN16_16),
		},
		{
			/* Client 1 - Full C */
			.linear_max_width = 0x0,
			.linear_max_height = 0x0,
			.ubwc_max_width = 0x0,
			.ubwc_max_height = 0x0,
			.mid = NULL,
			.num_mid = 0x0,
			.is_ubwc_supported = 0x0,
			.ica_preset = 0x0,
			.msf_meta_fetch_disable = 0x0,
			.sys_cache_hint = 0x0,
			.supported_formats = BIT_ULL(CAM_FORMAT_TP10) |
				BIT_ULL(CAM_FORMAT_UBWC_TP10) |
				BIT_ULL(CAM_FORMAT_UBWC_P010) |
				BIT_ULL(CAM_FORMAT_PLAIN8) |
				BIT_ULL(CAM_FORMAT_PLAIN128) |
				BIT_ULL(CAM_FORMAT_PLAIN16_10) |
				BIT_ULL(CAM_FORMAT_PLAIN16_12) |
				BIT_ULL(CAM_FORMAT_PLAIN16_14) |
				BIT_ULL(CAM_FORMAT_PLAIN16_16),
		},
		{
			/* Client 2 - STATS_GRID */
			.linear_max_width = 0x0,
			.linear_max_height = 0x0,
			.ubwc_max_width = 0x0,
			.ubwc_max_height = 0x0,
			.mid = NULL,
			.num_mid = 0x0,
			.is_ubwc_supported = 0x0,
			.ica_preset = 0x0,
			.msf_meta_fetch_disable = 0x0,
			.supported_formats = BIT_ULL(CAM_FORMAT_PLAIN64) |
				BIT_ULL(CAM_FORMAT_PLAIN128),
		},
		{
			/* Client 3 - STATS_FRAME */
			.linear_max_width = 0x0,
			.linear_max_height = 0x0,
			.ubwc_max_width = 0x0,
			.ubwc_max_height = 0x0,
			.mid = NULL,
			.num_mid = 0x0,
			.is_ubwc_supported = 0x0,
			.ica_preset = 0x0,
			.msf_meta_fetch_disable = 0x0,
			.supported_formats = BIT_ULL(CAM_FORMAT_PLAIN64) |
				BIT_ULL(CAM_FORMAT_PLAIN128),
		},
		{
			/* Client 4 - STATS_GRID_2 */
			.linear_max_width = 0x0,
			.linear_max_height = 0x0,
			.ubwc_max_width = 0x0,
			.ubwc_max_height = 0x0,
			.mid = NULL,
			.num_mid = 0x0,
			.is_ubwc_supported = 0x0,
			.ica_preset = 0x0,
			.msf_meta_fetch_disable = 0x0,
			.supported_formats = BIT_ULL(CAM_FORMAT_PLAIN64) |
				BIT_ULL(CAM_FORMAT_PLAIN128),
		},
	},
	.num_cons_err = 8,
	.cons_err = {
		{
			.bitmask = BIT(0),
			.error_description = "image_addr_unalign_latch",
		},
		{
			.bitmask = BIT(1),
			.error_description = "ubwc_addr_unalign_latch",
		},
		{
			.bitmask = BIT(2),
			.error_description = "stride_unalign_latch",
		},
		{
			.bitmask = BIT(3),
			.error_description = "y_init_unalign_latch",
		},
		{
			.bitmask = BIT(4),
			.error_description = "x_init_unalign_latch",
		},
		{
			.bitmask = BIT(5),
			.error_description = "image_width_unalign_latch",
		},
		{
			.bitmask = BIT(6),
			.error_description = "image_height_unalign_latch",
		},
		{
			.bitmask = BIT(7),
			.error_description = "meta_stride_unalign_latch",
		},
	},
	.shift_mask_info = &rd_bus_shift_masks,
	.is_hw_query_supported = false,
	.max_supported_passes = 2,
	.ubwc_static_ctrl = 0xF037,
};

static struct cam_common_wr_bus_reg_offset_common wr_bus_cmn_offets = {
	.hw_version = 0x0,
	.cgc_ovd = 0x4,
	.irq_mask0 = 0xC,
	.irq_mask1 = 0x10,
	.irq_mask2 = 0x14,
	.irq_clr0 = 0x20,
	.irq_clr1 = 0x24,
	.irq_clr2 = 0x28,
	.irq_status0 = 0x34,
	.irq_status1 = 0x38,
	.irq_status2 = 0x3C,
	.irq_cmd = 0x48,
	.frame_header_cfg = 0x8C,
	.irq_set0 = 0x90,
	.irq_set1 = 0x94,
	.irq_set2 = 0x98,
	.ubwc_static_ctrl = 0xA4,
	.iso_cfg =  0xA8,
	.violation_status = 0xB0,
	.image_violation_status = 0xC0,
	.debug_status_top_cfg = 0x12C,
	.debug_status_top = 0x130,
	.query_version = 0xDC8,
	.query_info = 0xDCC,
	.perf_counter_base = 0xC8,
};

static struct cam_common_wr_bus_reg_offset_bus_client wr_bus_client_offsets = {
	.core_cfg = 0x0,
	.image_addr = 0x4,
	.image_cfg_0 = 0xC,
	.image_cfg_1 = 0x10,
	.image_cfg_2 = 0x14,
	.packer_cfg = 0x18,
	.bw_limit_cfg = 0x1C,
	.frame_header_addr = 0x20,
	.irq_subsample_period = 0x30,
	.irq_subsample_pattern = 0x34,
	.ubwc_meta_addr = 0x40,
	.ubwc_meta_cfg = 0x44,
	.ubwc_mode_cfg = 0x48,
	.ubwc_stats_ctrl = 0x4C,
	.ubwc_ctrl_2 = 0x50,
	.ubwc_threshold_lossy_0 = 0x54,
	.ubwc_threshold_lossy_1 = 0x58,
	.ubwc_threshold_lossy_2 = 0x5C,
	.ubwc_offset_variance_lossy = 0x60,
	.system_cache_cfg = 0x6C,
	.addr_cfg = 0x70,
	.debug_status_cfg = 0x78,
	.debug_status_0 = 0x7C,
	.debug_status_1 = 0x80,
};

static struct cam_common_wr_bus_shift_mask_info wr_bus_shift_masks = {
	.image_size_violation_bit = 0x1F,
	.violation_bit = 0x1E,
	.cons_violation_bit = 0x1C,
	.ubwc_microtile_channels_bit = 0xC,
	.ubwc_max_bank_shift = 0x4,
	.ubwc_max_bank_mask = 0x7,
	.ubwc_lv3_bank_swiz_en_bit = 0x4,
	.ubwc_lv2_bank_swiz_en_bit = 0x2,
	.ubwc_lv1_bank_swiz_en_bit = 0x1,
	.perf_counter_start_cmd_bit = 0x1,
	.perf_counter_stop_cmd_bit = 0x2,
	.perf_counter_continous_mode_bit = 0x4,
	.perf_counter_event_sel_shift = 0x4,
	.perf_counter_event_sel_mask = 0x7,
	.perf_counter_client_sel_shift = 0x8,
	.perf_counter_client_sel_mask = 0xFF,
	.perf_counter_window_start_shift = 0x10,
	.perf_counter_window_start_mask = 0xF,
	.perf_counter_window_end_shift = 0x14,
	.perf_counter_window_end_mask = 0xF,
	.perf_counter_num_window_shift = 0x18,
	.perf_counter_num_window_mask = 0xFF,
	.test_bus_en_bit = 0x1,
	.test_bus_source_sel_shift = 0x4,
	.test_bus_source_sel_mask = 0xFF,
	.test_bus_internal_sel_shift = 0xC,
	.test_bus_internal_sel_mask = 0xFF,

	.client_en_bit = 0x0,
	.virtual_frame_en_bit  = 0x2,
	.frame_header_en_bit = 0x4,
	.cons_chk_en_bit = 0x40,
	.client_rate_ctrl_en_bit = 0x400,
	.client_mode_shift = 0x10,
	.client_mode_mask = 0x3,
	.width_shift = 0x0,
	.width_mask = 0xFFFF,
	.height_shift = 0x10,
	.height_mask = 0xFFFF,
	.format_shift = 0x0,
	.format_mask = 0x1F,
	.alignment_bit = 0x100,
	.bw_limit_en_bit = 0x1,
	.bw_counter_limit_shift = 0x1,
	.bw_counter_limit_mask = 0xFF,
	.ubwc_en_bit = 0,
	.ubwc_compress_en_bit = 0x1,
	.ubwc_format_shift = 0x4,
	.ubwc_format_mask = 0x1F,
	.ubwc_bpp_indicator_shift = 0xC,
	.ubwc_bpp_indicator_mask = 0x7,
	.ubwc_format_desc_shift = 0x10,
	.ubwc_format_desc_mask = 0xF,
	.ubwc_gen_stats_bit = 0x0,
	.ubwc_stats_rst_bit = 0x1,
	.ubwc_ver_shift = 0x0,
	.ubwc_ver_mask = 0xF,
	.ubwc_lossy_mode_bit = 0x4,
	.ubwc_min_delta_dark0_shift = 0x0,
	.ubwc_min_delta_dark0_mask = 0x3,
	.ubwc_min_delta_dark1_shift = 0x8,
	.ubwc_min_delta_dark1_mask = 0x3,
	.ubwc_min_delta_dark2_shift = 0x10,
	.ubwc_min_delta_dark2_mask = 0x3,
	.ubwc_min_delta_bright0_shift = 0x0,
	.ubwc_min_delta_bright0_mask = 0xF,
	.ubwc_min_delta_bright1_shift = 0x8,
	.ubwc_min_delta_bright1_mask = 0xF,
	.ubwc_min_delta_bright2_shift = 0x10,
	.ubwc_min_delta_bright2_mask = 0xF,
	.ubwc_count_thresh_min_shift = 0x0,
	.ubwc_count_thresh_min_mask = 0x7,
	.ubwc_lossy_init_val_shift = 0x8,
	.ubwc_lossy_init_val_mask = 0xF,
	.ubwc_pix_sum_depth_shift = 0x10,
	.ubwc_pix_sum_depth_mask = 0xF,
	.ubwc_offset_table_var_option_id_shift = 0x0,
	.ubwc_offset_table_var_option_id_mask = 0x7,
	.ubwc_offset_table_var_th_luma_shift = 0x8,
	.ubwc_offset_table_var_th_luma_mask = 0x3F,
	.ubwc_offset_table_var_th_chroma_shift = 0x10,
	.ubwc_offset_table_var_th_chroma_mask = 0x3F,
	.syscache_alloc_shift = 0x0,
	.syscache_alloc_mask = 0xF,
	.syscache_trtype_shift = 0x4,
	.syscache_trtype_mask = 0x7,
	.syscache_index_shift = 0x8,
	.syscache_index_mask = 0x3F,
	.syscache_min_foot_print_bit = 0x10000,
	.debug_status_0_sel_shift = 0x0,
	.debug_status_0_sel_mask = 0xFF,
	.debug_status_1_sel_shift = 0x8,
	.debug_status_1_sel_mask = 0xFF,
	.hw_ctxt_shift = 16,
};

static struct cam_common_wr_bus_client_hw_caps cpp_wr_client_caps[] = {
	{
		/* Client 0 - Full Y */
		.csl_res = CAM_CPP_OUT_RES_FULL,
		.plane_idx = 0,
		.is_ubwc_supported = true,
	},
	{
		/* Client 1 - Full C */
		.csl_res = CAM_CPP_OUT_RES_FULL,
		.plane_idx = 1,
		.is_ubwc_supported = true,
	},
	{
		/* Client 2 - STATS_GRID */
		.csl_res = CAM_CPP_OUT_RES_GRID_STATS,
	},
	{
		/* Client 3 - STATS_FRAME */
		.csl_res = CAM_CPP_OUT_RES_FRAME_STATS,
	},
	{
		/* Client 4 - STATS_GRID_2 */
		.csl_res = CAM_CPP_OUT_RES_GRID_2_STATS,
	},
};

static struct cam_common_wr_bus_hw_info wr_bus_hw_info = {
	.log_type = CAM_PP,
	.wr_bus_base = 0x3000,
	.common_reg = &wr_bus_cmn_offets,
	.bus_client_reg = &wr_bus_client_offsets,
	.is_res_sharing = true,
	.core_caps = {
		.valid_wm_client_mask = 0xF,
	},
	.irq_mask = {0, 0xD0000000, 0, 0},
	.shift_mask_info = &wr_bus_shift_masks,
	.client_reg_base = 0x1000,
	.client_reg_size = 0x200,
	.max_supported_passes = 2,
	.out_res_base = CAM_CPP_OUT_RES_FULL,
	.ubwc_static_ctrl = 0x1036,
	.ubwc_cfa_format_val = { 0x0, 0x1, 0x2, 0x3 },
	.bpp_indicator_val   = { 0x0, 0x1, 0x2, 0x3 },
	.lossy_mode_val      = { 0x0, 0x1 },
	.ubwc_ver_supported.bits = {
		.ver_3_0 = 1, .ver_4_0 = 1,
		.ver_4_4 = 1, .ver_5_0 = 1,
		.ver_6_0 = 1, .ver_7_0 = 1,
		.ver_7_1 = 0,
	},
	.ubwc_format_supported.bits = {
		.nv12_y     = 1, .nv12_uv    = 1,
		.tp10_y     = 1, .tp10_uv    = 1,
		.nv12_4r_Y  = 1, .nv12_4r_UV = 1,
		.p010_y     = 1, .p010_uv    = 1,
		.p016_y     = 1, .p016_uv    = 1,
		.bayer_tP10 = 1, .p012_y     = 1,
		.p012_uv    = 1, .g016_y     = 1,
		.g016_uv    = 1, .bayer16    = 1,
	},
	.client_caps = cpp_wr_client_caps,
	.num_cons_err = 32,
	.cons_err = {
		{
			.bitmask = BIT(0),
			.error_description = "PPC 1x1 input Not Supported"
		},
		{
			.bitmask = BIT(1),
			.error_description = "PPC 1x2 input Not Supported"
		},
		{
			.bitmask = BIT(2),
			.error_description = "PPC 2x1 input Not Supported"
		},
		{
			.bitmask = BIT(3),
			.error_description = "PPC 2x2 input Not Supported"
		},
		{
			.bitmask = BIT(4),
			.error_description = "Pack 8 BPP format Not Supported"
		},
		{
			.bitmask = BIT(5),
			.error_description = "Pack 16 BPP format Not Supported"
		},
		{
			.bitmask = BIT(6),
			.error_description = "Pack 24 BPP format Not Supported"
		},
		{
			.bitmask = BIT(7),
			.error_description = "Pack 32 BPP format Not Supported"
		},
		{
			.bitmask = BIT(8),
			.error_description = "Pack 64 BPP format Not Supported"
		},
		{
			.bitmask = BIT(9),
			.error_description = "Pack MIPI 20 format Not Supported"
		},
		{
			.bitmask = BIT(10),
			.error_description = "Pack MIPI 14 format Not Supported"
		},
		{
			.bitmask = BIT(11),
			.error_description = "Pack MIPI 12 format Not Supported"
		},
		{
			.bitmask = BIT(12),
			.error_description = "Pack MIPI 10 format Not Supported"
		},
		{
			.bitmask = BIT(13),
			.error_description = "Pack 128 BPP format Not Supported"
		},
		{
			.bitmask = BIT(14),
			.error_description = "UBWC P016 format Not Supported"
		},
		{
			.bitmask = BIT(15),
			.error_description = "UBWC P010 format Not Supported"
		},
		{
			.bitmask = BIT(16),
			.error_description = "UBWC NV12 format Not Supported"
		},
		{
			.bitmask = BIT(17),
			.error_description = "UBWC NV12 4R format Not Supported"
		},
		{
			.bitmask = BIT(18),
			.error_description = "UBWC TP10 format Not Supported"
		},
		{
			.bitmask = BIT(19),
			.error_description = "Frame based Mode Not Supported"
		},
		{
			.bitmask = BIT(20),
			.error_description = "Index based Mode Not Supported"
		},
		{
			.bitmask = BIT(21),
			.error_description = "FIFO image addr unalign"
		},
		{
			.bitmask = BIT(22),
			.error_description = "FIFO ubwc addr unalign"
		},
		{
			.bitmask = BIT(23),
			.error_description = "FIFO framehdr addr unalign"
		},
		{
			.bitmask = BIT(24),
			.error_description = "Image address unalign"
		},
		{
			.bitmask = BIT(25),
			.error_description = "UBWC address unalign"
		},
		{
			.bitmask = BIT(26),
			.error_description = "Frame Header address unalign"
		},
		{
			.bitmask = BIT(27),
			.error_description = "Stride unalign"
		},
		{
			.bitmask = BIT(28),
			.error_description = "X Initialization unalign"
		},
		{
			.bitmask = BIT(29),
			.error_description = "Image Width unalign",
		},
		{
			.bitmask = BIT(30),
			.error_description = "Image Height unalign",
		},
		{
			.bitmask = BIT(31),
			.error_description = "Meta Stride unalign",
		},
	},
	.is_hw_query_supported = false,
};

static struct cam_cpp_hw_info cpp_v1190_hw_info = {
	.top_hw_info = &cpp_v1190_top_hw_info,
	.mod_hw_info = &cpp_v1190_mod_hw_info,
	.rd_bus_hw_info = &rd_bus_hw_info,
	.wr_bus_hw_info = &wr_bus_hw_info,
};
#endif /* _CPP_HW_V1190_H_ */
