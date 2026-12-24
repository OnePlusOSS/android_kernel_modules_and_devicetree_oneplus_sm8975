/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 */

#include "cam_cdm.h"

static struct cam_cdm_bl_pending_req_reg_params cdm_hw_3_0_bl_pending_req0 = {
	.rb_offset = 0x6c,
	.rb_mask = 0x7ff,
	.rb_num_fifo = 0x2,
	.rb_next_fifo_shift = 0x10,
};

static struct cam_cdm_bl_pending_req_reg_params cdm_hw_3_0_bl_pending_req1 = {
	.rb_offset = 0x70,
	.rb_mask = 0x7ff,
	.rb_num_fifo = 0x2,
	.rb_next_fifo_shift = 0x10,
};

static struct cam_cdm_irq_regs cdm_hw_3_0_irq0 = {
	.irq_mask = 0x30,
	.irq_clear = 0x34,
	.irq_clear_cmd = 0x38,
	.irq_set = 0x3c,
	.irq_set_cmd = 0x40,
	.irq_status = 0x44,
};

static struct cam_cdm_irq_regs cdm_hw_3_0_irq1 = {
	.irq_mask = 0x130,
	.irq_clear = 0x134,
	.irq_clear_cmd = 0x138,
	.irq_set = 0x13c,
	.irq_set_cmd = 0x140,
	.irq_status = 0x144,
};

static struct cam_cdm_irq_regs cdm_hw_3_0_irq2 = {
	.irq_mask = 0x230,
	.irq_clear = 0x234,
	.irq_clear_cmd = 0x238,
	.irq_set = 0x23c,
	.irq_set_cmd = 0x240,
	.irq_status = 0x244,
};

static struct cam_cdm_irq_regs cdm_hw_3_0_irq3 = {
	.irq_mask = 0x330,
	.irq_clear = 0x334,
	.irq_clear_cmd = 0x338,
	.irq_set = 0x33c,
	.irq_set_cmd = 0x340,
	.irq_status = 0x344,
};

static struct cam_cdm_irq_regs cdm_hw_3_0_irq4 = {
	.irq_mask = 0x430,
	.irq_clear = 0x434,
	.irq_clear_cmd = 0x438,
	.irq_set = 0x43c,
	.irq_set_cmd = 0x440,
	.irq_status = 0x444,
};

static struct cam_cdm_irq_regs cdm_hw_3_0_irq5 = {
	.irq_mask = 0x530,
	.irq_clear = 0x534,
	.irq_clear_cmd = 0x538,
	.irq_set = 0x53c,
	.irq_set_cmd = 0x540,
	.irq_status = 0x544,
};

static struct cam_cdm_irq_regs cdm_hw_3_0_irq6 = {
	.irq_mask = 0x630,
	.irq_clear = 0x634,
	.irq_clear_cmd = 0x638,
	.irq_set = 0x63c,
	.irq_set_cmd = 0x640,
	.irq_status = 0x644,
};

static struct cam_cdm_irq_regs cdm_hw_3_0_irq7 = {
	.irq_mask = 0x730,
	.irq_clear = 0x734,
	.irq_clear_cmd = 0x738,
	.irq_set = 0x73c,
	.irq_set_cmd = 0x740,
	.irq_status = 0x744,
};

static struct cam_cdm_irq_regs cdm_hw_3_0_irq8 = {
	.irq_mask = 0x830,
	.irq_clear = 0x834,
	.irq_clear_cmd = 0x838,
	.irq_set = 0x83c,
	.irq_set_cmd = 0x840,
	.irq_status = 0x844,
};

static struct cam_cdm_irq_regs cdm_hw_3_0_irq9 = {
	.irq_mask = 0x930,
	.irq_clear = 0x934,
	.irq_clear_cmd = 0x938,
	.irq_set = 0x93c,
	.irq_set_cmd = 0x940,
	.irq_status = 0x944,
};

static struct cam_cdm_bl_fifo_regs cdm_hw_3_0_bl_fifo0 = {
	.bl_fifo_base = 0x50,
	.bl_fifo_len = 0x54,
	.bl_fifo_store = 0x58,
	.bl_fifo_cfg = 0x5c,
};

static struct cam_cdm_bl_fifo_regs cdm_hw_3_0_bl_fifo1 = {
	.bl_fifo_base = 0x150,
	.bl_fifo_len = 0x154,
	.bl_fifo_store = 0x158,
	.bl_fifo_cfg = 0x15c,
};

static struct cam_cdm_bl_fifo_regs cdm_hw_3_0_bl_fifo2 = {
	.bl_fifo_base = 0x250,
	.bl_fifo_len = 0x254,
	.bl_fifo_store = 0x258,
	.bl_fifo_cfg = 0x25c,
};

static struct cam_cdm_bl_fifo_regs cdm_hw_3_0_bl_fifo3 = {
	.bl_fifo_base = 0x350,
	.bl_fifo_len = 0x354,
	.bl_fifo_store = 0x358,
	.bl_fifo_cfg = 0x35c,
};

static struct cam_cdm_bl_fifo_regs cdm_hw_3_0_bl_fifo4 = {
	.bl_fifo_base = 0x450,
	.bl_fifo_len = 0x454,
	.bl_fifo_store = 0x458,
	.bl_fifo_cfg = 0x45c,
};

static struct cam_cdm_bl_fifo_regs cdm_hw_3_0_bl_fifo5 = {
	.bl_fifo_base = 0x550,
	.bl_fifo_len = 0x554,
	.bl_fifo_store = 0x558,
	.bl_fifo_cfg = 0x55c,
};

static struct cam_cdm_bl_fifo_regs cdm_hw_3_0_bl_fifo6 = {
	.bl_fifo_base = 0x650,
	.bl_fifo_len = 0x654,
	.bl_fifo_store = 0x658,
	.bl_fifo_cfg = 0x65c,
};

static struct cam_cdm_bl_fifo_regs cdm_hw_3_0_bl_fifo7 = {
	.bl_fifo_base = 0x750,
	.bl_fifo_len = 0x754,
	.bl_fifo_store = 0x758,
	.bl_fifo_cfg = 0x75c,
};

static struct cam_cdm_bl_fifo_regs cdm_hw_3_0_bl_fifo8 = {
	.bl_fifo_base = 0x850,
	.bl_fifo_len = 0x854,
	.bl_fifo_store = 0x858,
	.bl_fifo_cfg = 0x85c,
};

static struct cam_cdm_bl_fifo_regs cdm_hw_3_0_bl_fifo9 = {
	.bl_fifo_base = 0x950,
	.bl_fifo_len = 0x954,
	.bl_fifo_store = 0x958,
	.bl_fifo_cfg = 0x95c,
};

static struct cam_cdm_scratch_reg cdm_3_0_scratch_reg0 = {
	.scratch_reg = 0x90,
};

static struct cam_cdm_scratch_reg cdm_3_0_scratch_reg1 = {
	.scratch_reg = 0x94,
};

static struct cam_cdm_scratch_reg cdm_3_0_scratch_reg2 = {
	.scratch_reg = 0x98,
};

static struct cam_cdm_scratch_reg cdm_3_0_scratch_reg3 = {
	.scratch_reg = 0x9c,
};

static struct cam_cdm_scratch_reg cdm_3_0_scratch_reg4 = {
	.scratch_reg = 0xa0,
};

static struct cam_cdm_scratch_reg cdm_3_0_scratch_reg5 = {
	.scratch_reg = 0xa4,
};

static struct cam_cdm_scratch_reg cdm_3_0_scratch_reg6 = {
	.scratch_reg = 0xa8,
};

static struct cam_cdm_scratch_reg cdm_3_0_scratch_reg7 = {
	.scratch_reg = 0xac,
};

static struct cam_cdm_scratch_reg cdm_3_0_scratch_reg8 = {
	.scratch_reg = 0xb0,
};

static struct cam_cdm_scratch_reg cdm_3_0_scratch_reg9 = {
	.scratch_reg = 0xb4,
};

static struct cam_cdm_scratch_reg cdm_3_0_scratch_reg10 = {
	.scratch_reg = 0xb8,
};

static struct cam_cdm_scratch_reg cdm_3_0_scratch_reg11 = {
	.scratch_reg = 0xbc,
};

static struct cam_cdm_perf_mon_regs cdm_3_0_perf_mon0 = {
	.perf_mon_ctrl = 0x110,
	.perf_mon_0 = 0x114,
	.perf_mon_1 = 0x118,
	.perf_mon_2 = 0x11c,
};

static struct cam_cdm_perf_mon_regs cdm_3_0_perf_mon1 = {
	.perf_mon_ctrl = 0x120,
	.perf_mon_0 = 0x124,
	.perf_mon_1 = 0x128,
	.perf_mon_2 = 0x12c,
};

static struct cam_cdm_comp_wait_status cdm_3_0_comp_wait_status0 = {
	.comp_wait_status = 0x88,
};

static struct cam_cdm_comp_wait_status cdm_3_0_comp_wait_status1 = {
	.comp_wait_status = 0x8c,
};

static struct cam_cdm_icl_data_regs cdm_3_0_icl_data = {
	.icl_last_data_0 = 0x1c0,
	.icl_last_data_1 = 0x1c4,
	.icl_last_data_2 = 0x1c8,
	.icl_inv_data = 0x1cc,
};

static struct cam_cdm_icl_misc_regs cdm_3_0_icl_misc = {
	.icl_inv_bl_addr = 0x1d0,
	.icl_status = 0x1d8,
};

static struct cam_cdm_icl_regs cdm_3_0_icl = {
	.data_regs = &cdm_3_0_icl_data,
	.misc_regs = &cdm_3_0_icl_misc,
};

/* NB_WAIT status registers - one set per context, stride 0x100 */
static struct cam_cdm_nb_wait_regs cdm_3_0_nb_wait0 = {
	.nb_wait_status0 = 0x74,
	.nb_wait_status1 = 0x78,
	.nb_wait_status2 = 0x7c,
};

static struct cam_cdm_nb_wait_regs cdm_3_0_nb_wait1 = {
	.nb_wait_status0 = 0x174,
	.nb_wait_status1 = 0x178,
	.nb_wait_status2 = 0x17c,
};

static struct cam_cdm_nb_wait_regs cdm_3_0_nb_wait2 = {
	.nb_wait_status0 = 0x274,
	.nb_wait_status1 = 0x278,
	.nb_wait_status2 = 0x27c,
};

static struct cam_cdm_nb_wait_regs cdm_3_0_nb_wait3 = {
	.nb_wait_status0 = 0x374,
	.nb_wait_status1 = 0x378,
	.nb_wait_status2 = 0x37c,
};

static struct cam_cdm_nb_wait_regs cdm_3_0_nb_wait4 = {
	.nb_wait_status0 = 0x474,
	.nb_wait_status1 = 0x478,
	.nb_wait_status2 = 0x47c,
};

static struct cam_cdm_nb_wait_regs cdm_3_0_nb_wait5 = {
	.nb_wait_status0 = 0x574,
	.nb_wait_status1 = 0x578,
	.nb_wait_status2 = 0x57c,
};

static struct cam_cdm_nb_wait_regs cdm_3_0_nb_wait6 = {
	.nb_wait_status0 = 0x674,
	.nb_wait_status1 = 0x678,
	.nb_wait_status2 = 0x67c,
};

static struct cam_cdm_nb_wait_regs cdm_3_0_nb_wait7 = {
	.nb_wait_status0 = 0x774,
	.nb_wait_status1 = 0x778,
	.nb_wait_status2 = 0x77c,
};

static struct cam_cdm_nb_wait_regs cdm_3_0_nb_wait8 = {
	.nb_wait_status0 = 0x874,
	.nb_wait_status1 = 0x878,
	.nb_wait_status2 = 0x87c,
};

static struct cam_cdm_nb_wait_regs cdm_3_0_nb_wait9 = {
	.nb_wait_status0 = 0x974,
	.nb_wait_status1 = 0x978,
	.nb_wait_status2 = 0x97c,
};

static struct cam_cdm_ctx_flush_regs cdm_3_0_ctx_flush = {
	.ctx_flush_cfg = 0xe50,
	.ctx_flush_en = 0xe54,
	.last_ctx_flush_bl_base = 0xe60,
	.last_ctx_flush_bl_len = 0xe64,
	.last_ctx_flush_bl_cid = 0xe68,
};

static struct cam_cdm_arb_priority_regs cdm_3_0_arb_priority = {
	.arb_priority_cfg0 = 0xe40,
	.arb_priority_cfg1 = 0xe44,
};

static struct cam_cdm_common_regs cdm_hw_3_0_cmn_reg_offset = {
	.cdm_hw_version = 0x0,
	.cam_version = NULL,
	.rst_cmd = 0x10,
	.cgc_cfg = 0x14,
	.core_cfg = 0x18,
	.core_en = 0x1c,
	.fe_cfg = 0x20,
	.cdm_status = 0x28,
	.irq_context_status = 0x2c,
	.bl_fifo_rb = 0x60,
	.bl_fifo_base_rb = 0x64,
	.bl_fifo_len_rb = 0x68,
	.usr_data = 0x80,
	.wait_status = 0x84,
	.last_ahb_addr = 0xd0,
	.last_ahb_data = 0xd4,
	.core_debug = 0xd8,
	.last_ahb_err_addr = 0xe0,
	.last_ahb_err_data = 0xe4,
	.current_bl_base = 0xe8,
	.current_bl_len = 0xec,
	.current_used_ahb_base = 0xf0,
	.debug_status = 0xf4,
	.bus_misr_cfg0 = 0x100,
	.bus_misr_cfg1 = 0x104,
	.bus_misr_rd_val = 0x108,
	.pending_req = {
			&cdm_hw_3_0_bl_pending_req0,
			&cdm_hw_3_0_bl_pending_req1,
		},
	.comp_wait = {
			&cdm_3_0_comp_wait_status0,
			&cdm_3_0_comp_wait_status1,
		},
	.perf_mon = {
			&cdm_3_0_perf_mon0,
			&cdm_3_0_perf_mon1,
		},
	.scratch = {
			&cdm_3_0_scratch_reg0,
			&cdm_3_0_scratch_reg1,
			&cdm_3_0_scratch_reg2,
			&cdm_3_0_scratch_reg3,
			&cdm_3_0_scratch_reg4,
			&cdm_3_0_scratch_reg5,
			&cdm_3_0_scratch_reg6,
			&cdm_3_0_scratch_reg7,
			&cdm_3_0_scratch_reg8,
			&cdm_3_0_scratch_reg9,
			&cdm_3_0_scratch_reg10,
			&cdm_3_0_scratch_reg11,
		},
	.perf_reg = NULL,
	.icl_reg = &cdm_3_0_icl,
	.spare = 0xe7c,
	.priority_group_bit_offset = 0,
	.core_enable_mask = 0x1,
	.pause_core_done_mask = 0x2,
	.pause_core_enable_mask = 0x2,
	.current_bl_cid = 0xf8,
	.ctx_flush_reg = &cdm_3_0_ctx_flush,
	.arb_priority_reg = &cdm_3_0_arb_priority,
	.err_status_nb_wait = 0xe70,
	.err_status_event_cntr_overflow = 0xe74,
};

static struct cam_cdm_common_reg_data cdm_hw_3_0_cmn_reg_data = {
	.num_bl_fifo = 0xa,
	.num_bl_fifo_irq = 0xa,
	.num_bl_pending_req_reg = 0x2,
	.num_scratch_reg = 0xc,
	.capabilities = CAM_CDM_CAP_PAUSE_CORE | CAM_CDM_CAP_NB_WAIT |
			CAM_CDM_CAP_EVENT_CNTR | CAM_CDM_CAP_CTX_FLUSH,
	.reset_val = 0x1,
	.fifo_id_shift = 0x4,
	.version = CAM_CDM_VERSION_3_0,
};

struct cam_cdm_hw_reg_offset cam_cdm_3_0_reg_offset = {
	.cmn_reg = &cdm_hw_3_0_cmn_reg_offset,
	.bl_fifo_reg = {
			&cdm_hw_3_0_bl_fifo0,
			&cdm_hw_3_0_bl_fifo1,
			&cdm_hw_3_0_bl_fifo2,
			&cdm_hw_3_0_bl_fifo3,
			&cdm_hw_3_0_bl_fifo4,
			&cdm_hw_3_0_bl_fifo5,
			&cdm_hw_3_0_bl_fifo6,
			&cdm_hw_3_0_bl_fifo7,
			&cdm_hw_3_0_bl_fifo8,
			&cdm_hw_3_0_bl_fifo9,
		},
	.irq_reg = {
			&cdm_hw_3_0_irq0,
			&cdm_hw_3_0_irq1,
			&cdm_hw_3_0_irq2,
			&cdm_hw_3_0_irq3,
			&cdm_hw_3_0_irq4,
			&cdm_hw_3_0_irq5,
			&cdm_hw_3_0_irq6,
			&cdm_hw_3_0_irq7,
			&cdm_hw_3_0_irq8,
			&cdm_hw_3_0_irq9,
		},
	.nb_wait = {
			&cdm_3_0_nb_wait0,
			&cdm_3_0_nb_wait1,
			&cdm_3_0_nb_wait2,
			&cdm_3_0_nb_wait3,
			&cdm_3_0_nb_wait4,
			&cdm_3_0_nb_wait5,
			&cdm_3_0_nb_wait6,
			&cdm_3_0_nb_wait7,
			&cdm_3_0_nb_wait8,
			&cdm_3_0_nb_wait9,
		},
	.reg_data = &cdm_hw_3_0_cmn_reg_data,
};
