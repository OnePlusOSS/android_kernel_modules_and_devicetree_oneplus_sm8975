/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 */

#ifndef _CAM_SFE_LITE_COMMON_REG_V1_H_
#define _CAM_SFE_LITE_COMMON_REG_V1_H_

#include "cam_sfe_core.h"
#include "cam_sfe_bus.h"
#include "cam_common_rd_bus.h"

/*
 * SFE Lite uses the common bus read (cam_common_rd_bus) instead of the
 * SFE-specific bus read (cam_sfe_bus_rd). use_common_bus = true selects
 * this path; bus_rd_version is unused and left 0.
 * SFE Lite has no bus write path.
 *
 * Register base: TITAN_A_RT_0_SFE_LITE_0_TOP (TITAN_SS + 0x7D0000)
 * Bus RD base:   TITAN_A_RT_0_SFE_LITE_0_CLC_BUS_RD (TITAN_SS + 0x7D1000)
 *                i.e. offset 0x1000 from the top base.
 */

/* =========================================================================
 * SFE Lite Top IRQ Register Configuration
 *
 * FUNC_IRQ_CMD    0xC  (global IRQ command: SET BIT[4], CLEAR BIT[0])
 * FUNC_IRQ_MASK   0x10  (mask register)
 * FUNC_IRQ_CLEAR  0x14  (clear register)
 * FUNC_IRQ_STATUS 0x18  (status register)
 * FUNC_IRQ_SET    0x1C  (set register)
 *
 * IRQ bits:
 *   BIT[0] = BUS_RD
 *   BIT[1] = BUS_RD0_CLIENT_SOF
 *   BIT[2] = BUS_RD0_CLIENT_EOF
 *   BIT[3] = BUS_RD1_CLIENT_SOF
 *   BIT[4] = BUS_RD1_CLIENT_EOF
 *   BIT[5] = BUS_RD2_CLIENT_SOF
 *   BIT[6] = BUS_RD2_CLIENT_EOF
 * =========================================================================
 */

static struct cam_irq_register_set sfe_lite_top_irq_reg_set[1] = {
	{
		.mask_reg_offset   = 0x10, /* FUNC_IRQ_MASK   */
		.clear_reg_offset  = 0x14, /* FUNC_IRQ_CLEAR  */
		.status_reg_offset = 0x18, /* FUNC_IRQ_STATUS */
		.set_reg_offset    = 0x1C, /* FUNC_IRQ_SET    */
		.test_set_val      = BIT(0),
		.test_sub_val      = BIT(0),
	},
};

static struct cam_irq_controller_reg_info sfe_lite_top_irq_reg_info = {
	.num_registers         = 1,
	.irq_reg_set           = sfe_lite_top_irq_reg_set,
	.global_irq_cmd_offset = 0xC, /* FUNC_IRQ_CMD */
	.global_clear_bitmask  = 0x1, /* CLEAR BIT[0] */
	.global_set_bitmask    = 0x10, /* SET   BIT[4] */
	.clear_all_bitmask     = 0xFFFFFFFF,
};

/* =========================================================================
 * SFE Lite Top Common Register Offsets
 * All offsets relative to TITAN_A_RT_0_SFE_LITE_0_TOP
 * =========================================================================
 */

static struct cam_sfe_top_common_reg_offset sfe_lite_top_common_reg = {
	.hw_version                    = 0x0, /* HW_VERSION                     */
	.hw_capability                 = 0, /* Not present in SFE Lite */
	.stats_feature                 = 0, /* Not present in SFE Lite */
	.core_cgc_ctrl                 = 0x4, /* CORE_CLK_CGC_CTRL              */
	.ahb_clk_ovd                   = 0x8, /* AHB_CLK_OVERRIDE               */
	.core_cfg                      = 0x60, /* CTRL_CFG                       */
	.ipp_violation_status          = 0, /* Not present in SFE Lite */
	.diag_config                   = 0x2C, /* DIAG_CFG_0                     */
	.diag_sensor_status_0          = 0x34, /* DIAG_SENSOR_STATUS_0           */
	.diag_sensor_status_1          = 0x38, /* DIAG_SENSOR_STATUS_1           */
	.diag_sensor_frame_cnt_status0 = 0x3C, /* DIAG_SENSOR_FRM_COUNT_STATUS_0 */
	.diag_sensor_frame_cnt_status1 = 0, /* Not present in SFE Lite */
	.stats_ch2_throttle_cfg        = 0, /* Not present in SFE Lite */
	.stats_ch1_throttle_cfg        = 0, /* Not present in SFE Lite */
	.stats_ch0_throttle_cfg        = 0, /* Not present in SFE Lite */
	.lcr_throttle_cfg              = 0, /* Not present in SFE Lite */
	.hdr_throttle_cfg              = 0, /* Not present in SFE Lite */
	.sfe_op_throttle_cfg           = 0, /* Not present in SFE Lite */
	.irc_throttle_cfg              = 0, /* Not present in SFE Lite */
	.sfe_single_dual_cfg           = 0, /* Not present in SFE Lite */
	.bus_overflow_status           = 0, /* Not present in SFE Lite */
	.num_perf_counters             = 1,
	.perf_count_reg = {
		{
			.perf_count_cfg    = 0x40, /* PERF_COUNT_CFG_0    */
			.perf_pix_count    = 0x44, /* PERF_BUSY_COUNT_0   */
			.perf_line_count   = 0, /* Not present */
			.perf_stall_count  = 0x48, /* PERF_STALL_COUNT_0  */
			.perf_always_count = 0x4C, /* PERF_ALWAYS_COUNT_0 */
			.perf_count_status = 0x50, /* PERF_COUNT_STATUS_0 */
		},
	},
	.top_debug_cfg                  = 0x28, /* DEBUG_CFG     */
	.top_cc_test_bus_ctrl           = 0x1F4, /* TEST_BUS_CTRL */
	.lcr_supported                  = false,
	.ir_supported                   = false,
	.qcfa_only                      = false,
	.num_sfe_mode                   = 0,
	.sfe_mode                       = NULL,
	.ipp_violation_mask             = 0,
	.top_debug_testbus_reg          = 0,
	.top_debug_nonccif_regstart_idx = 0,
	.top_cc_test_bus_supported      = false,
	.num_debug_registers            = 2,
	.top_debug = {
		0x20, /* DEBUG_0 */
		0x24, /* DEBUG_1 */
	},
};

static struct cam_sfe_modules_common_reg_offset sfe_lite_modules_common_reg = {
	.demux_module_cfg           = 0,
	.demux_xcfa_cfg             = 0,
	.demux_hdr_cfg              = 0,
	.demux_lcr_sel              = 0,
	.hdrc_remo_mod_cfg          = 0,
	.hdrc_remo_xcfa_bin_cfg     = 0,
	.xcfa_hdrc_remo_out_mux_cfg = 0,
	.fcg_module_info            = NULL,
	.fcg_supported              = false,
};

static struct cam_sfe_top_common_reg_data sfe_lite_top_common_reg_data = {
	.error_irq_mask       = 0,   /* No error IRQs in SFE Lite top */
	.enable_diagnostic_hw = 0x1,
	.top_debug_cfg_en     = 0x1,
	.sensor_sel_shift     = 0x1,
};

/*
 * SFE Lite has no sensor-facing input paths (num_inputs == 0), so there
 * are no per-path cam_sfe_path_common_reg_data structs needed here.
 *
 * bus_rd_sof_eof_irq_mask covers the per-client SOF/EOF bits in the
 * top-level FUNC_IRQ register (BIT[1..6]).  cam_sfe_top_init_hw()
 * subscribes to these bits when SFE_DEBUG_ENABLE_SOF_EOF_IRQ is set,
 * providing frame-timing visibility without a sensor input path.
 * BIT[0] (aggregated BUS_RD) is subscribed separately by
 * cam_sfe_cmn_bus_rd_start() via bus_rd_top_irq_shift.
 */

static struct cam_sfe_top_hw_info sfe_lite_top_hw_info = {
	.common_reg            = &sfe_lite_top_common_reg,
	.modules_hw_info       = &sfe_lite_modules_common_reg,
	.common_reg_data       = &sfe_lite_top_common_reg_data,
	.ipp_module_desc       = NULL,
	.wr_client_desc        = NULL,
	.pix_reg_data          = NULL,
	.rdi_reg_data[0]       = NULL,
	.rdi_reg_data[1]       = NULL,
	.rdi_reg_data[2]       = NULL,
	.rdi_reg_data[3]       = NULL,
	.rdi_reg_data[4]       = NULL,
	.num_inputs            = 0,
	.input_type            = {},
	.num_top_errors        = 0,
	.top_err_desc          = NULL,
	.num_clc_module        = 0,
	.clc_dbg_mod_info      = NULL,
	.num_of_testbus        = 0,
	/*
	 * BIT[1] = BUS_RD0_CLIENT_SOF
	 * BIT[2] = BUS_RD0_CLIENT_EOF
	 * BIT[3] = BUS_RD1_CLIENT_SOF
	 * BIT[4] = BUS_RD1_CLIENT_EOF
	 * BIT[5] = BUS_RD2_CLIENT_SOF
	 * BIT[6] = BUS_RD2_CLIENT_EOF
	 */
	.bus_rd_sof_eof_irq_mask = 0x7E,
};

/* =========================================================================
 * SFE Lite Common Bus Read Configuration
 *
 * Bus RD module: TITAN_A_RT_0_SFE_LITE_0_CLC_BUS_RD
 *   Offset from top base: 0x1000
 *
 * All common register offsets below are relative to the bus_rd base (0x1000).
 *
 * Client layout (relative to bus_rd base):
 *   Client 0 (FE0_IN): 0x400  (CLIENT_0_CORE_CFG at absolute offset 0x1400)
 *   Client 1 (FE1_IN): 0x500  (CLIENT_1_CORE_CFG at absolute offset 0x1500)
 *   Client 2 (FE2_IN): 0x600  (CLIENT_2_CORE_CFG at absolute offset 0x1600)
 *   client_reg_size = 0x100 (each client occupies 0x100 bytes)
 * =========================================================================
 */

/*
 * Common registers (relative to bus_rd base):
 *
 *   HW_VERSION            0x0
 *   INPUT_IF_IRQ_MASK_0   0x4  INFO_CCIF_VIOLATION[31], INFO_CONS_VIOLATION[30],
 *                                  INFO_REG_UPDATE_DONE[0]
 *   INPUT_IF_IRQ_MASK_1   0x8  INFO_RD_CLIENT_BUF_DONE[2:0]
 *   INPUT_IF_IRQ_CLEAR_0  0xC
 *   INPUT_IF_IRQ_CLEAR_1  0x10
 *   INPUT_IF_IRQ_CMD      0x14  SET[4], CLEAR[0]
 *   INPUT_IF_IRQ_STATUS_0 0x18
 *   INPUT_IF_IRQ_STATUS_1 0x1C
 *   INPUT_IF_CMD          0x20  ICA_EN[1]
 *   INPUT_IF_IRQ_SET_0    0x24
 *   INPUT_IF_IRQ_SET_1    0x28
 *   INPUT_IF_MISR_RESET   0x2C  RESET[0]
 *   INPUT_IF_SECURITY_CFG 0x30  DOMAIN_ID[4:0]
 *   PWR_ISO_CFG           0x34  PWR_ISO_BPP_SELECT[6:5], PWR_ISO_PATGEN_SELECT[3:2],
 *                                  PWR_ISO_EN[0]
 *   PWR_ISO_SEED          0x38  PWR_ISO_PATGEN_SEED[31:0]
 *   TEST_BUS_CTRL         0x3C  TEST_BUS_INTERNAL_SEL[22:16], TEST_BUS_CLIENT_SEL[8:4],
 *                                  TEST_BUS_EN[0]
 *   CONS_VIOLATION        0x40  STATUS[2:0]
 *   CCIF_VIOLATION        0x44  STATUS[2:0]
 *   SPARE                 0x48
 *   DMI_CFG               0x180  ADDR[19:0]
 *   DMI_LUT_CFG           0x184  LUT_SEL[3:0]
 *   DMI_DATA              0x188  DATA[31:0]
 *   QUERY_VERSION         0x1C8
 *   QUERY_INFO            0x1CC  QUERY_COMMON_LUT_DEPTH[15:0]
 */
static struct cam_common_rd_bus_reg_offset_common sfe_lite_bus_rd_cmn_reg = {
	.hw_version            = 0x0, /* HW_VERSION            */
	.irq_mask0             = 0x4, /* INPUT_IF_IRQ_MASK_0   */
	.irq_mask1             = 0x8, /* INPUT_IF_IRQ_MASK_1   */
	.irq_clr0              = 0xC, /* INPUT_IF_IRQ_CLEAR_0  */
	.irq_clr1              = 0x10, /* INPUT_IF_IRQ_CLEAR_1  */
	.irq_cmd               = 0x14, /* INPUT_IF_IRQ_CMD      */
	.irq_status0           = 0x18, /* INPUT_IF_IRQ_STATUS_0 */
	.irq_status1           = 0x1C, /* INPUT_IF_IRQ_STATUS_1 */
	.input_if_cmd          = 0x20, /* INPUT_IF_CMD          */
	.irq_set0              = 0x24, /* INPUT_IF_IRQ_SET_0    */
	.irq_set1              = 0x28, /* INPUT_IF_IRQ_SET_1    */
	.misr_reset            = 0x2C, /* INPUT_IF_MISR_RESET   */
	.iso_cfg               = 0x34, /* PWR_ISO_CFG           */
	.iso_seed              = 0x38, /* PWR_ISO_SEED          */
	.test_bus_ctrl         = 0x3C, /* TEST_BUS_CTRL         */
	.cons_violation_status = 0x40, /* CONS_VIOLATION        */
	.ccif_violation_status = 0x44, /* CCIF_VIOLATION        */
	.dmi_cfg               = 0x180, /* DMI_CFG               */
	.dmi_lut_cfg           = 0x184, /* DMI_LUT_CFG           */
	.dmi_data              = 0x188, /* DMI_DATA              */
	.query_version         = 0x1C8, /* QUERY_VERSION         */
	.query_info            = 0x1CC, /* QUERY_INFO            */
};

/*
 * Per-client register offsets (relative to each client's base address):
 *
 *   CLIENT_x_CORE_CFG              0x0  CONS_CHK_EN[2], ADDR_REUSE_EN[1], CLIENT_EN[0]
 *   CLIENT_x_CCIF_META_DATA        0x4  CONTEXT_ID[21:18], PIXEL_PATTERN[7:2],
 *                                           STRIPE_LOCATION[1:0]
 *   CLIENT_x_ADDR_IMAGE            0x8  ADDR[31:0]
 *   CLIENT_x_RD_BUFFER_WIDTH       0xC  WIDTH[23:0]
 *   CLIENT_x_RD_BUFFER_HEIGHT      0x10  HEIGHT[15:0]
 *   CLIENT_x_RD_STRIDE             0x14  STRIDE[23:0]
 *   CLIENT_x_UNPACK_CFG_0          0x18  ALIGNMENT[8], MODE[4:0]
 *   CLIENT_x_LATENCY_BUFF_ALLOC    0x30  BUFF_SIZE[15:0]  (reset: 0x1000)
 *   CLIENT_x_MISR_CFG_0            0x38  EN[2], SAMP_MODE[1:0]
 *   CLIENT_x_MISR_CFG_1            0x3C  RD_WORD_SEL[1:0]
 *   CLIENT_x_MISR_RD_VAL           0x40  MISR_VAL[31:0]
 *   CLIENT_x_SYSTEM_CACHE_CFG      0x44  CACHE_MIN_FOOT_PRINT[16], CACHE_INDEX[13:8],
 *                                           CACHE_TRTYPE[6:4], CACHE_ALLOC[3:0]
 *   CLIENT_x_RD_BUFFER_CFG         0x48  X_INIT[15:0]
 *   CLIENT_x_ADDR_CFG              0x4C  BYTE_OFFSET[7:0]
 *   CLIENT_x_DEBUG_STATUS_CFG      0x60  STATUS_1_SEL[15:8], STATUS_0_SEL[7:0]
 *   CLIENT_x_DEBUG_STATUS_0        0x64  VAL[31:0]
 *   CLIENT_x_DEBUG_STATUS_1        0x68  VAL[31:0]
 */
static struct cam_common_rd_bus_reg_offset_bus_client sfe_lite_bus_rd_client_reg = {
	.core_cfg           = 0x0, /* CLIENT_x_CORE_CFG           */
	.ccif_meta          = 0x4, /* CLIENT_x_CCIF_META_DATA     */
	.image_addr         = 0x8, /* CLIENT_x_ADDR_IMAGE         */
	.width              = 0xC, /* CLIENT_x_RD_BUFFER_WIDTH    */
	.height             = 0x10, /* CLIENT_x_RD_BUFFER_HEIGHT   */
	.stride             = 0x14, /* CLIENT_x_RD_STRIDE          */
	.unpacker_cfg       = 0x18, /* CLIENT_x_UNPACK_CFG_0       */
	.ubwc_addr          = 0, /* Not present in SFE Lite */
	.ubwc_stride        = 0, /* Not present in SFE Lite */
	.ubwc_mode_cfg0     = 0, /* Not present in SFE Lite */
	.ubwc_mode_cfg1     = 0, /* Not present in SFE Lite */
	.lat_buff_alloc     = 0x30, /* CLIENT_x_LATENCY_BUFF_ALLOCATION */
	.ubwc_lat_buf_alloc = 0, /* Not present in SFE Lite */
	.misr_cfg0          = 0x38, /* CLIENT_x_MISR_CFG_0         */
	.misr_cfg1          = 0x3C, /* CLIENT_x_MISR_CFG_1         */
	.misr_rd_val        = 0x40, /* CLIENT_x_MISR_RD_VAL        */
	.sys_cache          = 0x44, /* CLIENT_x_SYSTEM_CACHE_CFG   */
	.buffer_cfg         = 0x48, /* CLIENT_x_RD_BUFFER_CFG      */
	.addr_cfg           = 0x4C, /* CLIENT_x_ADDR_CFG           */
	.debug_cfg          = 0x60, /* CLIENT_x_DEBUG_STATUS_CFG   */
	.debug_status0      = 0x64, /* CLIENT_x_DEBUG_STATUS_0     */
	.debug_status1      = 0x68, /* CLIENT_x_DEBUG_STATUS_1     */
};

/*
 * Shift/mask information for SFE Lite bus read registers.
 *
 * IRQ_STATUS_0 bits:
 *   BIT[31] = INFO_CCIF_VIOLATION
 *   BIT[30] = INFO_CONS_VIOLATION
 *   BIT[0]  = INFO_REG_UPDATE_DONE (RUP done)
 *
 * IRQ_STATUS_1 bits:
 *   BIT[2:0] = INFO_RD_CLIENT_BUF_DONE (one bit per client)
 *
 * INPUT_IF_CMD:
 *   BIT[1] = ICA_EN
 *
 * PWR_ISO_CFG:
 *   BIT[6:5] = PWR_ISO_BPP_SELECT
 *   BIT[3:2] = PWR_ISO_PATGEN_SELECT
 *   BIT[0]   = PWR_ISO_EN
 *
 * TEST_BUS_CTRL:
 *   BIT[22:16] = TEST_BUS_INTERNAL_SEL
 *   BIT[8:4]   = TEST_BUS_CLIENT_SEL
 *   BIT[0]     = TEST_BUS_EN
 *
 * CLIENT_x_CORE_CFG:
 *   BIT[2] = CONS_CHK_EN
 *   BIT[1] = ADDR_REUSE_EN
 *   BIT[0] = CLIENT_EN
 *
 * CLIENT_x_CCIF_META_DATA:
 *   BIT[21:18] = CONTEXT_ID
 *   BIT[7:2]   = PIXEL_PATTERN
 *   BIT[1:0]   = STRIPE_LOCATION
 *
 * CLIENT_x_UNPACK_CFG_0:
 *   BIT[8]   = ALIGNMENT (1=MSB_ALIGNED, 0=LSB_ALIGNED)
 *   BIT[4:0] = MODE
 *
 * CLIENT_x_MISR_CFG_0:
 *   BIT[2]   = EN
 *   BIT[1:0] = SAMP_MODE
 *
 * CLIENT_x_SYSTEM_CACHE_CFG:
 *   BIT[16]  = CACHE_MIN_FOOT_PRINT
 *   BIT[13:8]= CACHE_INDEX
 *   BIT[6:4] = CACHE_TRTYPE
 *   BIT[3:0] = CACHE_ALLOC
 *
 * CLIENT_x_RD_BUFFER_CFG:
 *   BIT[15:0] = X_INIT
 *
 * CLIENT_x_DEBUG_STATUS_CFG:
 *   BIT[15:8] = STATUS_1_SEL
 *   BIT[7:0]  = STATUS_0_SEL
 */
static struct cam_common_rd_bus_shift_mask_info sfe_lite_bus_rd_shift_masks = {
	.cons_violation_bit             = 0x1E, /* BIT[30] in IRQ_STATUS_0 */
	.ccif_violation_bit             = 0x1F, /* BIT[31] in IRQ_STATUS_0 */
	.rup_done_bit                   = 0x0,  /* BIT[0]  in IRQ_STATUS_0 */
	.ica_en_shift                   = 0x1,  /* ICA_EN BIT[1] in INPUT_IF_CMD */
	.go_cmd_shift                   = 0x0,
	.pwr_iso_bpp_sel_shift          = 0x5,  /* PWR_ISO_BPP_SELECT BIT[6:5] */
	.pwr_iso_bpp_sel_mask           = 0x3,
	.pwr_iso_bpp_patgen_shift       = 0x2,  /* PWR_ISO_PATGEN_SELECT BIT[3:2] */
	.pwr_iso_bpp_patgen_mask        = 0x3,
	.pwr_iso_en_shift               = 0x0,  /* PWR_ISO_EN BIT[0] */
	.test_bus_internal_sel_shift    = 0x10, /* TEST_BUS_INTERNAL_SEL BIT[22:16] */
	.test_bus_internal_sel_mask     = 0x7F,
	.test_bus_client_sel_shift      = 0x4,  /* TEST_BUS_CLIENT_SEL BIT[8:4] */
	.test_bus_client_sel_mask       = 0x1F,
	.test_bus_en_shift              = 0x0,  /* TEST_BUS_EN BIT[0] */
	.client_en_bit                  = 0x0,  /* CLIENT_EN BIT[0] */
	.client_cons_en_bit             = 0x2,  /* CONS_CHK_EN BIT[2] */
	.stripe_loc_en_shift            = 0x0,  /* STRIPE_LOCATION BIT[1:0] */
	.stripe_loc_en_mask             = 0x3,
	.pix_pattern_en_shift           = 0x2,  /* PIXEL_PATTERN BIT[7:2] */
	.pix_pattern_en_mask            = 0x3F,
	.mode_shift                     = 0x0,  /* MODE BIT[4:0] */
	.mode_mask                      = 0x1F,
	.alignment_bit                  = 0x8,  /* ALIGNMENT BIT[8] */
	.ubwc_en_bit                    = 0,    /* UBWC not supported */
	.ubwc_ver_shift                 = 0x4,
	.ubwc_ver_mask                  = 0xF,
	.ubwc_format_shift              = 0xC,
	.ubwc_format_mask               = 0x1F,
	.ubwc_bankspread_en_shift       = 0x0,
	.ubwc_8channel_en_shift         = 0x1,
	.ubwc_highestbank_en_shift      = 0x2,
	.ubwc_highestbank_lv1_en_shift  = 0x3,
	.ubwc_highestbank_lv2_en_shift  = 0x4,
	.ubwc_highestbank_lv3_en_shift  = 0x5,
	.ubwc_highestbank_val_shift     = 0x8,
	.ubwc_highestbank_val_mask      = 0x1F,
	.misr_en_bit                    = 0x2,  /* EN BIT[2] in MISR_CFG_0 */
	.misr_samp_mode_shift           = 0x0,  /* SAMP_MODE BIT[1:0] */
	.misr_samp_mode_mask            = 0x3,
	.syscache_alloc_shift           = 0x0,  /* CACHE_ALLOC BIT[3:0] */
	.syscache_alloc_mask            = 0xF,
	.syscache_trtype_shift          = 0x4,  /* CACHE_TRTYPE BIT[6:4] */
	.syscache_trtype_mask           = 0x7,
	.syscache_index_shift           = 0x8,  /* CACHE_INDEX BIT[13:8] */
	.syscache_index_mask            = 0x3F,
	.syscache_min_foot_print_bit    = 0x10, /* CACHE_MIN_FOOT_PRINT BIT[16] */
	.x_init_shift                   = 0x0,  /* X_INIT BIT[15:0] */
	.x_init_mask                    = 0xFFFF,
	.y_init_shift                   = 0x10,
	.y_init_mask                    = 0xFFFF,
	.debug_status_0_sel_shift       = 0x0,  /* STATUS_0_SEL BIT[7:0] */
	.debug_status_0_sel_mask        = 0xFF,
	.debug_status_1_sel_shift       = 0x8,  /* STATUS_1_SEL BIT[15:8] */
	.debug_status_1_sel_mask        = 0xFF,
	.context_id_shift               = 0x12, /* CONTEXT_ID BIT[21:18] */
	.context_id_mask                = 0xF,
};

static struct cam_common_rd_bus_res_hw_info sfe_lite_bus_rd_res_hw_info[] = {
	/* Resource 0: maps to CAM_ISP_SFE_IN_RD_0 -> Client 0 (FE0_IN) */
	{
		.csl_res           = CAM_ISP_SFE_IN_RD_0,
		.max_num_planes    = 1,
		.rm_idx            = {0},
		.latency_buf_alloc = {0xF00},
	},
	/* Resource 1: maps to CAM_ISP_SFE_IN_RD_1 -> Client 1 (FE1_IN) */
	{
		.csl_res           = CAM_ISP_SFE_IN_RD_1,
		.max_num_planes    = 1,
		.rm_idx            = {1},
		.latency_buf_alloc = {0xF00},
	},
	/* Resource 2: maps to CAM_ISP_SFE_IN_RD_2 -> Client 2 (FE2_IN) */
	{
		.csl_res           = CAM_ISP_SFE_IN_RD_2,
		.max_num_planes    = 1,
		.rm_idx            = {2},
		.latency_buf_alloc = {0x700},
	},
};

static uint32_t sfe_lite_bus_rd_mid[3] = { 0, 1, 2 };

static struct cam_common_rd_bus_hw_info sfe_lite_bus_rd_hw_info = {
	.hw_type         = "SFE_LITE_BUS_RD",
	.log_type        = CAM_SFE,
	.rd_bus_base     = 0x1000,            /* CLC_BUS_RD offset from top base */
	.common_reg      = &sfe_lite_bus_rd_cmn_reg,
	.bus_client_reg  = &sfe_lite_bus_rd_client_reg,
	.client_reg_base = 0x400,            /* CLIENT_0 offset from bus_rd base */
	.client_reg_size = 0x100,            /* Each client occupies 0x100 bytes */
	.num_in_res      = ARRAY_SIZE(sfe_lite_bus_rd_res_hw_info),
	.is_res_sharing  = 0,
	/*
	 * Default IRQ mask values:
	 *   irq_mask[0]: INFO_CCIF_VIOLATION BIT[31] | INFO_CONS_VIOLATION BIT[30]
	 *                | INFO_REG_UPDATE_DONE BIT[0]
	 *   irq_mask[1]: INFO_RD_CLIENT_BUF_DONE BIT[2:0] (all 3 clients)
	 */
	.irq_mask        = {0xC0000001, 0x7, 0, 0},
	.core_caps = {
		.valid_rm_client_mask = 0x7,  /* 3 read masters: clients 0, 1, 2 */
		.cap_mask             = 0,
	},
	.in_res_base     = CAM_ISP_SFE_IN_RD_0,
	.rd_hw_res_info  = sfe_lite_bus_rd_res_hw_info,
	/*
	 * Client capabilities: SFE Lite supports linear formats only (no UBWC).
	 * Supported formats (same for all 3 clients):
	 *   PLAIN128(0x0), PLAIN16_10(0x2), PLAIN16_12(0x3), PLAIN16_14(0x4),
	 *   TP10(0xb), MIPI10(0xd), MIPI12(0xe), MIPI14(0xf), PLAIN16_16(0x10)
	 */
	.client_caps = {
		/* Client 0 (FE0_IN) */
		{
			.linear_max_width       = 0,
			.linear_max_height      = 0,
			.ubwc_max_width         = 0,
			.ubwc_max_height        = 0,
			.mid                    = &sfe_lite_bus_rd_mid[0],
			.num_mid                = 1,
			.is_ubwc_supported      = false,
			.ica_preset             = false,
			.msf_meta_fetch_disable = false,
			.sys_cache_hint         = false,
			.supported_formats      =
				BIT_ULL(CAM_FORMAT_PLAIN128)    | /* MODE 0x0  */
				BIT_ULL(CAM_FORMAT_PLAIN16_10)  | /* MODE 0x2  */
				BIT_ULL(CAM_FORMAT_PLAIN16_12)  | /* MODE 0x3  */
				BIT_ULL(CAM_FORMAT_PLAIN16_14)  | /* MODE 0x4  */
				BIT_ULL(CAM_FORMAT_TP10)        | /* MODE 0xb  */
				BIT_ULL(CAM_FORMAT_MIPI_RAW_10) | /* MODE 0xd  */
				BIT_ULL(CAM_FORMAT_MIPI_RAW_12) | /* MODE 0xe  */
				BIT_ULL(CAM_FORMAT_MIPI_RAW_14) | /* MODE 0xf  */
				BIT_ULL(CAM_FORMAT_PLAIN16_16),   /* MODE 0x10 */
		},
		/* Client 1 (FE1_IN) */
		{
			.linear_max_width       = 0,
			.linear_max_height      = 0,
			.ubwc_max_width         = 0,
			.ubwc_max_height        = 0,
			.mid                    = &sfe_lite_bus_rd_mid[1],
			.num_mid                = 1,
			.is_ubwc_supported      = false,
			.ica_preset             = false,
			.msf_meta_fetch_disable = false,
			.sys_cache_hint         = false,
			.supported_formats      =
				BIT_ULL(CAM_FORMAT_PLAIN128)    | /* MODE 0x0  */
				BIT_ULL(CAM_FORMAT_PLAIN16_10)  | /* MODE 0x2  */
				BIT_ULL(CAM_FORMAT_PLAIN16_12)  | /* MODE 0x3  */
				BIT_ULL(CAM_FORMAT_PLAIN16_14)  | /* MODE 0x4  */
				BIT_ULL(CAM_FORMAT_TP10)        | /* MODE 0xb  */
				BIT_ULL(CAM_FORMAT_MIPI_RAW_10) | /* MODE 0xd  */
				BIT_ULL(CAM_FORMAT_MIPI_RAW_12) | /* MODE 0xe  */
				BIT_ULL(CAM_FORMAT_MIPI_RAW_14) | /* MODE 0xf  */
				BIT_ULL(CAM_FORMAT_PLAIN16_16),   /* MODE 0x10 */
		},
		/* Client 2 (FE2_IN) */
		{
			.linear_max_width       = 0,
			.linear_max_height      = 0,
			.ubwc_max_width         = 0,
			.ubwc_max_height        = 0,
			.mid                    = &sfe_lite_bus_rd_mid[2],
			.num_mid                = 1,
			.is_ubwc_supported      = false,
			.ica_preset             = false,
			.msf_meta_fetch_disable = false,
			.sys_cache_hint         = false,
			.supported_formats      =
				BIT_ULL(CAM_FORMAT_PLAIN128)    | /* MODE 0x0  */
				BIT_ULL(CAM_FORMAT_PLAIN16_10)  | /* MODE 0x2  */
				BIT_ULL(CAM_FORMAT_PLAIN16_12)  | /* MODE 0x3  */
				BIT_ULL(CAM_FORMAT_PLAIN16_14)  | /* MODE 0x4  */
				BIT_ULL(CAM_FORMAT_TP10)        | /* MODE 0xb  */
				BIT_ULL(CAM_FORMAT_MIPI_RAW_10) | /* MODE 0xd  */
				BIT_ULL(CAM_FORMAT_MIPI_RAW_12) | /* MODE 0xe  */
				BIT_ULL(CAM_FORMAT_MIPI_RAW_14) | /* MODE 0xf  */
				BIT_ULL(CAM_FORMAT_PLAIN16_16),   /* MODE 0x10 */
		},
	},
	.num_cons_err = 8,
	.cons_err = {
		{
			.bitmask           = BIT(0),
			.error_description = "Image Addr Unalign Latch",
		},
		{
			.bitmask           = BIT(1),
			.error_description = "Ubwc Addr Unalign Latch",
		},
		{
			.bitmask           = BIT(2),
			.error_description = "Stride Unalign Latch",
		},
		{
			.bitmask           = BIT(3),
			.error_description = "Y Unit Unalign Latch",
		},
		{
			.bitmask           = BIT(4),
			.error_description = "X Unit Unalign Latch",
		},
		{
			.bitmask           = BIT(5),
			.error_description = "Image Width Unalign Latch",
		},
		{
			.bitmask           = BIT(6),
			.error_description = "Image Height Unalign Latch",
		},
		{
			.bitmask           = BIT(7),
			.error_description = "Meta Stride Unalign Latch",
		},
	},
	.shift_mask_info       = &sfe_lite_bus_rd_shift_masks,
	.is_hw_query_supported = false,
	.max_supported_passes  = 1,
	.ubwc_static_ctrl      = 0,
};

/* =========================================================================
 * SFE Lite HW Info
 * =========================================================================
 */

struct cam_sfe_hw_info cam_sfe_lite_common_hw_info = {
	.irq_reg_info   = &sfe_lite_top_irq_reg_info,

	.bus_wr_version = 0,    /* SFE Lite has no bus write path */
	.bus_wr_hw_info = NULL,

	.bus_rd_version      = 0,
	.bus_rd_hw_info      = &sfe_lite_bus_rd_hw_info,
	.use_common_bus      = true,

	/*
	 * bus_rd_top_irq_shift: BIT[0] = BUS_RD (aggregated bus RD interrupt).
	 * cam_sfe_cmn_bus_rd_start() subscribes BIT(bus_rd_top_irq_shift) = BIT(0)
	 * to receive the aggregated fetch-engine done interrupt.
	 * The per-client SOF/EOF bits (BIT[1..6]) are handled separately via
	 * sfe_lite_top_hw_info.bus_rd_sof_eof_irq_mask = 0x7E.
	 */
	.bus_rd_top_irq_shift = 0,

	.top_version    = CAM_SFE_TOP_LITE_VER_1_0,
	.top_hw_info    = &sfe_lite_top_hw_info,
};

#endif /* _CAM_SFE_LITE_COMMON_REG_V1_H_ */
