/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 */

#ifndef _CAM_CPAS_COMMON_REG_V1_H_
#define _CAM_CPAS_COMMON_REG_V1_H_

#define CAM_CPAS_REG_V1_CAMNOC_SBM_MAX_ERR_FAULT  22
#define CAM_CPAS_REG_V1_CAMNOC_MAX_NIU_NUM  12
#define CAM_CPAS_REG_V1_CAMNOC_MAX_PORT_NUM 28

/*
 * NIU INDEX is formated like below
 * RDWR NIU_INDEX : [31:24]
 *   WR NIU_INDEX : [23:12]
 *   RD NIU_INDEX : [11:0]
 */
#define CAM_CAMNOC_V1_RD_NIU_START_INDEX       0
#define CAM_CAMNOC_V1_RD_NIU_END_INDEX        11

#define CAM_CAMNOC_V1_WR_NIU_START_INDEX      12
#define CAM_CAMNOC_V1_WR_NIU_END_INDEX        23

#define CAM_CAMNOC_V1_RDWR_NIU_START_INDEX    24
#define CAM_CAMNOC_V1_RDWR_NIU_END_INDEX      27

#define CAM_CPAS_REG_V1_ERL_BASE_OFFSET     0x0
#define CAM_CPAS_REG_V1_ERL_MAINCTL_LOW     (CAM_CPAS_REG_V1_ERL_BASE_OFFSET + 0x8)
#define CAM_CPAS_REG_V1_ERL_ERR_VLD_LOW     (CAM_CPAS_REG_V1_ERL_BASE_OFFSET + 0x10)
#define CAM_CPAS_REG_V1_ERL_ERR_CLR_LOW     (CAM_CPAS_REG_V1_ERL_BASE_OFFSET + 0x18)

#define CAM_CPAS_REG_V1_SBM_BASE                    0x200
#define CAM_CPAS_REG_V1_SBM_FAULT_IN_EN0_LOW        (CAM_CPAS_REG_V1_SBM_BASE + 0x40)
#define CAM_CPAS_REG_V1_SBM_FAULT_IN_STATUS0_LOW    (CAM_CPAS_REG_V1_SBM_BASE + 0x48)
#define CAM_CPAS_REG_V1_SBM_FLAGOUTCLR0_LOW         (CAM_CPAS_REG_V1_SBM_BASE + 0x80)
#define CAM_CPAS_REG_V1_SBM_FLAGOUTSET0_LOW         (CAM_CPAS_REG_V1_SBM_BASE + 0x88)
#define CAM_CPAS_REG_V1_SBM_FLAGOUTSTATUS0_LOW      (CAM_CPAS_REG_V1_SBM_BASE + 0x90)

#define CAM_CPAS_REG_V1_REFGEN_BASE                  0xC00
#define CAM_CPAS_REG_V1_WR_NIU_BASE                  0x1000
#define CAM_CPAS_REG_V1_RD_NIU_BASE                  0x2C00
#define CAM_CPAS_REG_V1_RDWR_NIU_BASE                0x5000
#define CAM_CPAS_REG_V1_NIU_SIZE                     0x400

#define CAM_CPAS_REG_V1_DEC_ID_LOW                     0x100
#define CAM_CPAS_REG_V1_DEC_IDLE_LOW                   0x128
#define CAM_CPAS_REG_V1_DEC_ERR_ID_LOW                 0x130
#define CAM_CPAS_REG_V1_ENC_ID_LOW                     0x180
#define CAM_CPAS_REG_V1_ENC_IDLE_LOW                   0x1A8
#define CAM_CPAS_REG_V1_ENC_CTL_LOW                    0x188
#define CAM_CPAS_REG_V1_ENC_ERR_STATUS_LOW             0x190
#define CAM_CPAS_REG_V1_ENC_ERR_EN_LOW                 0x1A0
#define CAM_CPAS_REG_V1_ENC_ERR_CLR_LOW                0x198
#define CAM_CPAS_REG_V1_DEC_ERR_EN_LOW                 0x120
#define CAM_CPAS_REG_V1_DEC_ERR_STATUS_LOW             0x110
#define CAM_CPAS_REG_V1_DEC_ERR_CLR_LOW                0x118
#define CAM_CPAS_REG_V1_DEC_CTL_LOW                    0x108
#define CAM_CPAS_REG_V1_MAX_RD_LOW                     0x10
#define CAM_CPAS_REG_V1_MAX_WR_LOW                     0x20
#define CAM_CPAS_REG_V1_MAX_WRCLR_LOW                  0x28
#define CAM_CPAS_REG_V1_PRIORITY_LUT_LOW               0x30
#define CAM_CPAS_REG_V1_PRIORITY_LUT_HIGH              0x34
#define CAM_CPAS_REG_V1_URGENCY_LOW                    0x38
#define CAM_CPAS_REG_V1_DANGER_LUT_LOW                 0x40
#define CAM_CPAS_REG_V1_SAFE_LUT_LOW                   0x48

/* spec agreed value; 1190 overrides to 0x8000 in cpastop_v1190_100.h */
#define CAM_CPAS_REG_V1_DYNATTR_BASE                 0x20000
#define CAM_CPAS_REG_V1_DYNATTR_SIZE                 0x80
#define CAM_CPAS_REG_V1_DYNATTR_MAINCTL_LOW          0x8

#define CAM_CPAS_REG_V1_QOSGEN_BASE                  0x7000
#define CAM_CPAS_REG_V1_QOSGEN_SIZE                  0x80
#define CAM_CPAS_REG_V1_QOSGEN_MAINCTL_LOW           0x8
#define CAM_CPAS_REG_V1_QOSGEN_SHAPING_LOW           0x20
#define CAM_CPAS_REG_V1_QOSGEN_SHAPING_HIGH          0x24

/*
 * These are constant for a given
 * generation of targets. If changed
 * Then can be overridden by target
 * specific Header file.
 */

#define CAM_CPAS_REG_V1_MAX_POSSIBLE_WR_NIU    7
#define CAM_CPAS_REG_V1_MAX_POSSIBLE_RD_NIU    9
#define CAM_CPAS_REG_V1_MAX_POSSIBLE_RDWR_NIU  4

/* CPAS Top, CAMNOC HW Query Addr offset */
#define CAM_CPAS_REG_V1_TOP_QUERY_VERSION          0x400
#define CAM_CPAS_REG_V1_TOP_QUERY_INFO             0x408

#define CAM_CPAS_REG_V1_TOP_QUERY_LUT_ADDR         0x410
#define CAM_CPAS_REG_V1_TOP_QUERY_LUT_SEL          0x414
#define CAM_CPAS_REG_V1_TOP_QUERY_LUT_DATA         0x418

/*
 * Per agreed spec, HW_QUERY_LUT_CSRUNIT is at 0x6400.
 * Note: 1190 RT deviates from spec - its HW_QUERY is at 0x6200. 1190 NRT is at 0x6400 correctly
 * The 1190-specific override is in cpastop_v1190_100.h.
 */
#define CAM_CPAS_REG_V1_CAMNOC_QUERY_VERSION    0x6490
#define CAM_CPAS_REG_V1_CAMNOC_QUERY_INFO       0x6498
#define CAM_CPAS_REG_V1_CAMNOC_QUERY_LUT_ADDR   0x6408
#define CAM_CPAS_REG_V1_CAMNOC_QUERY_LUT_SEL    0x640C
#define CAM_CPAS_REG_V1_CAMNOC_QUERY_LUT_DATA   0x6410

#define CAM_CPAS_REG_V1_QUERY_COMMON_LUT           1

static struct cam_camnoc_xrt_reg_offset cam_cpas_reg_v1_offset = {
	.sbm_base         = CAM_CPAS_REG_V1_SBM_BASE,
	.sbm              = {
		.flagoutset0_low     = CAM_CPAS_REG_V1_SBM_FLAGOUTSET0_LOW,
	},
	.niu_base         = CAM_CPAS_REG_V1_WR_NIU_BASE,
	.niu_size         = CAM_CPAS_REG_V1_NIU_SIZE,
	.max_niu_num      = CAM_CPAS_REG_V1_CAMNOC_MAX_NIU_NUM,
	.max_wr_niu       = CAM_CPAS_REG_V1_MAX_POSSIBLE_WR_NIU,
	.max_rd_niu       = CAM_CPAS_REG_V1_MAX_POSSIBLE_RD_NIU,
	.max_rdwr_niu     = CAM_CPAS_REG_V1_MAX_POSSIBLE_RDWR_NIU,
	.niu_index_range  = {
		{ /* RD NIU */
			.start_index     = CAM_CAMNOC_V1_RD_NIU_START_INDEX,
			.end_index       = CAM_CAMNOC_V1_RD_NIU_END_INDEX,
		},
		{ /* WR NIU */
			.start_index     = CAM_CAMNOC_V1_WR_NIU_START_INDEX,
			.end_index       = CAM_CAMNOC_V1_WR_NIU_END_INDEX,
		},
		{ /* RDWR NIU */
			.start_index     = CAM_CAMNOC_V1_RDWR_NIU_START_INDEX,
			.end_index       = CAM_CAMNOC_V1_RDWR_NIU_END_INDEX,
		},
	},
	.niu              = {
		.enc_ctl_low         = CAM_CPAS_REG_V1_ENC_CTL_LOW,
		.enc_id_low          = CAM_CPAS_REG_V1_ENC_ID_LOW,
		.enc_idle_low        = CAM_CPAS_REG_V1_ENC_IDLE_LOW,
		.enc_err_status_low  = CAM_CPAS_REG_V1_ENC_ERR_STATUS_LOW,
		.enc_err_en_low      = CAM_CPAS_REG_V1_ENC_ERR_EN_LOW,
		.enc_err_clr_low     = CAM_CPAS_REG_V1_ENC_ERR_CLR_LOW,
		.dec_err_en_low      = CAM_CPAS_REG_V1_DEC_ERR_EN_LOW,
		.dec_ctl_low         = CAM_CPAS_REG_V1_DEC_CTL_LOW,
		.dec_err_status_low  = CAM_CPAS_REG_V1_DEC_ERR_STATUS_LOW,
		.dec_err_clr_low     = CAM_CPAS_REG_V1_DEC_ERR_CLR_LOW,
		.dec_id_low          = CAM_CPAS_REG_V1_DEC_ID_LOW,
		.dec_idle_low        = CAM_CPAS_REG_V1_DEC_IDLE_LOW,
		.dec_err_id_low      = CAM_CPAS_REG_V1_DEC_ERR_ID_LOW,
		.maxrd_low           = CAM_CPAS_REG_V1_MAX_RD_LOW,
		.maxwr_low           = CAM_CPAS_REG_V1_MAX_WR_LOW,
		.maxwrclr_low        = CAM_CPAS_REG_V1_MAX_WRCLR_LOW,
		.priority_lut_low    = CAM_CPAS_REG_V1_PRIORITY_LUT_LOW,
		.priority_lut_high   = CAM_CPAS_REG_V1_PRIORITY_LUT_HIGH,
		.urgency_low         = CAM_CPAS_REG_V1_URGENCY_LOW,
		.danger_lut_low      = CAM_CPAS_REG_V1_DANGER_LUT_LOW,
		.safe_lut_low        = CAM_CPAS_REG_V1_SAFE_LUT_LOW,
	},
	.dynattr_base     = CAM_CPAS_REG_V1_DYNATTR_BASE,
	.dynattr_size     = CAM_CPAS_REG_V1_DYNATTR_SIZE,
	.dynattr          = {
		.mainctl_low         = CAM_CPAS_REG_V1_DYNATTR_MAINCTL_LOW,
	},
	.qosgen_base      = CAM_CPAS_REG_V1_QOSGEN_BASE,
	.qosgen_size      = CAM_CPAS_REG_V1_QOSGEN_SIZE,
	.qosgen           = {
		.mainctl_low         = CAM_CPAS_REG_V1_QOSGEN_MAINCTL_LOW,
		.shaping_low         = CAM_CPAS_REG_V1_QOSGEN_SHAPING_LOW,
		.shaping_high        = CAM_CPAS_REG_V1_QOSGEN_SHAPING_HIGH,
	},
	.camnoc_rt_query  = {
		.query_version       = CAM_CPAS_REG_V1_CAMNOC_QUERY_VERSION,
		.query_lut_depth     = CAM_CPAS_REG_V1_CAMNOC_QUERY_INFO,
		.lut_sel             = CAM_CPAS_REG_V1_CAMNOC_QUERY_LUT_SEL,
		.lut_addr            = CAM_CPAS_REG_V1_CAMNOC_QUERY_LUT_ADDR,
		.lut_data            = CAM_CPAS_REG_V1_CAMNOC_QUERY_LUT_DATA,
		.lut_sel_value       = CAM_CPAS_REG_V1_QUERY_COMMON_LUT,
	},
	.camnoc_nrt_query  = {
		.query_version       = CAM_CPAS_REG_V1_CAMNOC_QUERY_VERSION,
		.query_lut_depth     = CAM_CPAS_REG_V1_CAMNOC_QUERY_INFO,
		.lut_sel             = CAM_CPAS_REG_V1_CAMNOC_QUERY_LUT_SEL,
		.lut_addr            = CAM_CPAS_REG_V1_CAMNOC_QUERY_LUT_ADDR,
		.lut_data            = CAM_CPAS_REG_V1_CAMNOC_QUERY_LUT_DATA,
		.lut_sel_value       = CAM_CPAS_REG_V1_QUERY_COMMON_LUT,
	},
};

/*
 * NIU_INDEX is a BIT position that will give info
 * about NIU_TYPE: RDWR/WR/RD.
 * NIU_INDEX: [31:24] NIU_TYPE: RDWR
 * NIU_INDEX: [23:12] NIU_TYPE: WR
 * NIU_INDEX: [11:0]  NIU_TYPE: RD
 *
 * Visualize like below:
 *
 * CAM_CPAS_REG_V1_CAMNOC_MAX_NIU_NUM = 12
 *
 * if (NIU_INDEX < 12)                           // RD NIU
 *     CAM_CPAS_REG_V1_NIU_SIZE * NIU_INDEX;
 * else if (NIU_INDEX < 24)                      // WR NIU
 *     CAM_CPAS_REG_V1_NIU_SIZE * (NIU_INDEX - 12);
 * else                                          // RDWR NIU
 *     CAM_CPAS_REG_V1_NIU_SIZE * (NIU_INDEX - 24);
 *
 * Example: Say NIU_INDEX = 13
 *
 * CAM_CPAS_REG_V1_NIU_BASE_OFFSET(13): CAM_CPAS_REG_V1_WR_NIU_BASE = 0x1000
 *
 * CAM_CPAS_GET_NIU_OFFSET(13):
 *    CAM_CPAS_REG_V1_NIU_SIZE * (13 - CAM_CPAS_REG_V1_CAMNOC_MAX_NIU_NUM) = 0x400
 *
 * CAM_CPAS_REG_V1_NIU_ENC_ERR_STATUS_LOW_OFFSET(13):
 *    0x1000 + 0x400 + 0x190 = 0x1590
 *
 */

#define CAM_CPAS_REG_V1_NIU_BASE_OFFSET(NIU_INDEX)                            \
	(((NIU_INDEX) < (CAM_CPAS_REG_V1_CAMNOC_MAX_NIU_NUM)) ?               \
		(CAM_CPAS_REG_V1_RD_NIU_BASE) :                               \
		((NIU_INDEX) < ((CAM_CPAS_REG_V1_CAMNOC_MAX_NIU_NUM) * 2)) ?  \
			(CAM_CPAS_REG_V1_WR_NIU_BASE) :                       \
			(CAM_CPAS_REG_V1_RDWR_NIU_BASE))

#define CAM_CPAS_GET_NIU_OFFSET(NIU_INDEX)                                                  \
	(((NIU_INDEX) < (CAM_CPAS_REG_V1_CAMNOC_MAX_NIU_NUM)) ?                             \
		((CAM_CPAS_REG_V1_NIU_SIZE) * (NIU_INDEX)) :                                \
		(((NIU_INDEX) < ((CAM_CPAS_REG_V1_CAMNOC_MAX_NIU_NUM) * 2)) ?               \
			((CAM_CPAS_REG_V1_NIU_SIZE) *                                       \
				((NIU_INDEX) - (CAM_CPAS_REG_V1_CAMNOC_MAX_NIU_NUM))) :     \
			((CAM_CPAS_REG_V1_NIU_SIZE) *                                       \
				((NIU_INDEX) - (CAM_CPAS_REG_V1_CAMNOC_MAX_NIU_NUM * 2)))))

#define CAM_CPAS_REG_V1_NIU_ENC_ERR_STATUS_LOW_OFFSET(NIU_INDEX)              \
	(CAM_CPAS_REG_V1_NIU_BASE_OFFSET(NIU_INDEX) +                         \
		CAM_CPAS_GET_NIU_OFFSET(NIU_INDEX) +                          \
		CAM_CPAS_REG_V1_ENC_ERR_STATUS_LOW)

#define CAM_CPAS_REG_V1_NIU_ENC_ERR_EN_LOW_OFFSET(NIU_INDEX)                  \
	(CAM_CPAS_REG_V1_NIU_BASE_OFFSET(NIU_INDEX) +                         \
		CAM_CPAS_GET_NIU_OFFSET(NIU_INDEX) +                          \
		CAM_CPAS_REG_V1_ENC_ERR_EN_LOW)

#define CAM_CPAS_REG_V1_NIU_ENC_ERR_CLR_LOW_OFFSET(NIU_INDEX)                 \
	(CAM_CPAS_REG_V1_NIU_BASE_OFFSET(NIU_INDEX) +                         \
		CAM_CPAS_GET_NIU_OFFSET(NIU_INDEX) +                          \
		CAM_CPAS_REG_V1_ENC_ERR_CLR_LOW)

#define CAM_CPAS_REG_V1_NIU_DEC_ERR_EN_LOW_OFFSET(NIU_INDEX)                  \
	(CAM_CPAS_REG_V1_NIU_BASE_OFFSET(NIU_INDEX) +                         \
		CAM_CPAS_GET_NIU_OFFSET(NIU_INDEX) +                          \
		CAM_CPAS_REG_V1_DEC_ERR_EN_LOW)

#define CAM_CPAS_REG_V1_NIU_DEC_ERR_STATUS_LOW_OFFSET(NIU_INDEX)              \
	(CAM_CPAS_REG_V1_NIU_BASE_OFFSET(NIU_INDEX) +                         \
		CAM_CPAS_GET_NIU_OFFSET(NIU_INDEX) +                          \
		CAM_CPAS_REG_V1_DEC_ERR_STATUS_LOW)

#define CAM_CPAS_REG_V1_NIU_DEC_ERR_CLR_LOW_OFFSET(NIU_INDEX)                 \
	(CAM_CPAS_REG_V1_NIU_BASE_OFFSET(NIU_INDEX) +                         \
		CAM_CPAS_GET_NIU_OFFSET(NIU_INDEX) +                          \
		CAM_CPAS_REG_V1_DEC_ERR_CLR_LOW)

#define CAM_CAMNOC_SBM_NIU_0_WR_ENC_ERR_BIT  7
#define CAM_CAMNOC_SBM_NIU_0_RD_DEC_ERR_BIT  14

#define CAM_CPAS_IRQ_SBM_INIT(enable_value) {                                 \
	.sbm_enable = {                                                       \
		.access_type = CAM_REG_TYPE_READ_WRITE,                       \
		.enable = true,                                               \
		.offset = CAM_CPAS_REG_V1_SBM_FAULT_IN_EN0_LOW,               \
		.value = (enable_value),                                      \
	},                                                                    \
	.sbm_status = {                                                       \
		.access_type = CAM_REG_TYPE_READ,                             \
		.enable = true,                                               \
		.offset = CAM_CPAS_REG_V1_SBM_FAULT_IN_STATUS0_LOW,           \
	},                                                                    \
	.sbm_clear = {                                                        \
		.access_type = CAM_REG_TYPE_WRITE,                            \
		.enable = true,                                               \
		.offset = CAM_CPAS_REG_V1_SBM_FLAGOUTCLR0_LOW,                \
		.value = 0x1,                                                 \
	}                                                                     \
}


#define SBM_FAULT_BIT_SLAVE_ERROR                 BIT(0)
#define SBM_FAULT_BIT_SW_TRIGGER_ERROR            BIT(1)
#define SBM_FAULT_BIT_RT_QCHANNEL_TIMEOUT_ERROR   BIT(2)
#define SBM_FAULT_BIT_NRT_QCHANNEL_TIMEOUT_ERROR  BIT(3)
#define SBM_FAULT_BIT_NRT_AHB_TIMEOUT_ERROR       BIT(2)

#define SBM_FAULT_BIT_WR_NIU_ENC_ERROR(NIU_INDEX)                            \
	BIT(7 + (NIU_INDEX - CAM_CPAS_REG_V1_CAMNOC_MAX_NIU_NUM))
#define SBM_FAULT_BIT_RD_NIU_DEC_ERROR(NIU_INDEX) BIT(14 + (NIU_INDEX))

enum cam_cpas_sbm_err_faultin_index {
	SBM_RT_SLAVE_ERR_INDEX = 0,
	SBM_RT_SW_TRIGGERED_ERR_INDEX,
	SBM_NRT_AHB_TIMEOUT_ERR_INDEX = 2,
	SBM_RT_QCHANNEL_TIMEOUT_ERR_INDEX = 2,
	SBM_NRT_QCHANNEL_TIMEOUT_ERR_INDEX = 3,
	SBM_RESERVED_0_INDEX,
	SBM_RESERVED_1_INDEX,
	SBM_RESERVED_2_INDEX,
	SBM_UBWC_ENC_ERR_WR0_INDEX,
	SBM_UBWC_ENC_ERR_WR1_INDEX,
	SBM_UBWC_ENC_ERR_WR2_INDEX,
	SBM_UBWC_ENC_ERR_WR3_INDEX,
	SBM_UBWC_ENC_ERR_WR4_INDEX,
	SBM_UBWC_ENC_ERR_WR5_INDEX,
	SBM_UBWC_ENC_ERR_WR6_INDEX,
	SBM_UBWC_DEC_ERR_RD0_INDEX,
	SBM_UBWC_DEC_ERR_RD1_INDEX,
	SBM_UBWC_DEC_ERR_RD2_INDEX,
	SBM_UBWC_DEC_ERR_RD3_INDEX,
	SBM_UBWC_DEC_ERR_RD4_INDEX,
	SBM_UBWC_DEC_ERR_RD5_INDEX,
	SBM_UBWC_DEC_ERR_RD6_INDEX,
	SBM_UBWC_DEC_ERR_RD7_INDEX,
	SBM_UBWC_DEC_ERR_RD8_INDEX,
	SBM_FAULTIN_MAX_INDEX,
};

#define CAM_CPAS_SBM_IRQ_BIT_0 {                                        \
	.irq_type = CAM_CAMNOC_HW_IRQ_SLAVE_ERROR,                      \
	.enable = true,                                                 \
	.sbm_port = SBM_FAULT_BIT_SLAVE_ERROR,                          \
	.err_enable = {                                                 \
		.access_type = CAM_REG_TYPE_READ_WRITE,                 \
		.enable = true,                                         \
		.offset = CAM_CPAS_REG_V1_ERL_MAINCTL_LOW,              \
		.value = 0x1,                                           \
	},                                                              \
	.err_status = {                                                 \
		.access_type = CAM_REG_TYPE_READ,                       \
		.enable = true,                                         \
		.offset = CAM_CPAS_REG_V1_ERL_ERR_VLD_LOW,              \
	},                                                              \
	.err_clear = {                                                  \
		.access_type = CAM_REG_TYPE_WRITE,                      \
		.enable = true,                                         \
		.offset = CAM_CPAS_REG_V1_ERL_ERR_CLR_LOW,              \
		.value = 0x1,                                           \
	},                                                              \
}

#define CAM_CPAS_SBM_IRQ_BIT_1 {                                        \
	.irq_type = CAM_CAMNOC_HW_IRQ_CAMNOC_TEST,                      \
	.enable = false,                                                \
	.sbm_port = SBM_FAULT_BIT_SW_TRIGGER_ERROR,                     \
	.err_enable = {                                                 \
		.access_type = CAM_REG_TYPE_READ_WRITE,                 \
		.enable = true,                                         \
		.offset = CAM_CPAS_REG_V1_SBM_FAULT_IN_EN0_LOW,          \
		.value = 0x1,                                           \
	},                                                              \
	.err_status = {                                                 \
		.access_type = CAM_REG_TYPE_READ,                       \
		.enable = true,                                         \
		.offset = CAM_CPAS_REG_V1_SBM_FAULT_IN_STATUS0_LOW,       \
	},                                                              \
	.err_clear = {                                                  \
		.enable = false, /* CAM_NOC_RT_SBM_FLAGOUTCLR0_LOW */   \
	},                                                              \
}

#define CAM_CPAS_NRT_SBM_IRQ_BIT_2 {                                    \
	.irq_type = CAM_CAMNOC_HW_IRQ_AHB_TIMEOUT,                      \
	.enable = true,                                                 \
	.sbm_port = SBM_FAULT_BIT_NRT_AHB_TIMEOUT_ERROR,                \
	.err_enable = {                                                 \
		.access_type = CAM_REG_TYPE_READ_WRITE,                 \
		.enable = true,                                         \
		.offset = CAM_CPAS_REG_V1_SBM_FAULT_IN_EN0_LOW,          \
		.value = 0xE,                                           \
	},                                                              \
	.err_status = {                                                 \
		.access_type = CAM_REG_TYPE_READ,                       \
		.enable = true,                                         \
		.offset = CAM_CPAS_REG_V1_SBM_FAULT_IN_STATUS0_LOW,       \
	},                                                              \
	.err_clear = {                                                  \
		.access_type = CAM_REG_TYPE_WRITE,                      \
		.enable = false,                                        \
		.offset = CAM_CPAS_REG_V1_SBM_FLAGOUTCLR0_LOW,          \
		.value = 0x1,                                           \
	},                                                              \
}

#define CAM_CPAS_SBM_IRQ_QCHANNEL_TIMEOUT(PORT) {                       \
	.irq_type = CAM_CAMNOC_HW_IRQ_CAMNOC_TEST,                      \
	.enable = true,                                                 \
	.sbm_port = BIT(PORT),                                          \
	.err_enable = {                                                 \
		.access_type = CAM_REG_TYPE_READ_WRITE,                 \
		.enable = true,                                         \
		.offset = CAM_CPAS_REG_V1_SBM_FAULT_IN_EN0_LOW,          \
		.value = 1,                                     \
	},                                                              \
	.err_status = {                                                 \
		.access_type = CAM_REG_TYPE_READ,                       \
		.enable = true,                                         \
		.offset = CAM_CPAS_REG_V1_SBM_FAULT_IN_STATUS0_LOW,       \
	},                                                              \
	.err_clear = {                                                  \
		.enable = false, /* CAM_NOC_RT_SBM_FLAGOUTCLR0_LOW */   \
	},                                                              \
}

#define CAM_CPAS_SBM_IRQ_BIT_7_13(NIU_INDEX) {                                       \
	.irq_type = (CAM_CAMNOC_HW_IRQ_NIU0_WR_ENCODE_ERROR +                        \
		(NIU_INDEX - CAM_CPAS_REG_V1_CAMNOC_MAX_NIU_NUM)),                   \
	.enable = false,                                                             \
	.sbm_port = SBM_FAULT_BIT_WR_NIU_ENC_ERROR(NIU_INDEX),                       \
	.err_enable = {                                                              \
		.access_type = CAM_REG_TYPE_READ_WRITE,                              \
		.enable = true,                                                      \
		.offset = CAM_CPAS_REG_V1_NIU_ENC_ERR_EN_LOW_OFFSET(NIU_INDEX),      \
		.value = 0xF,                                                        \
	},                                                                           \
	.err_status = {                                                              \
		.access_type = CAM_REG_TYPE_READ,                                    \
		.enable = true,                                                      \
		.offset = CAM_CPAS_REG_V1_NIU_ENC_ERR_STATUS_LOW_OFFSET(NIU_INDEX),  \
	},                                                                           \
	.err_clear = {                                                               \
		.access_type = CAM_REG_TYPE_WRITE,                                   \
		.enable = true,                                                      \
		.offset = CAM_CPAS_REG_V1_NIU_ENC_ERR_CLR_LOW_OFFSET(NIU_INDEX),     \
		.value = 0x1,                                                        \
	},                                                                           \
}

#define CAM_CPAS_SBM_IRQ_BIT_14_22(NIU_INDEX) {                                      \
	.irq_type = (CAM_CAMNOC_HW_IRQ_NIU0_RD_DECODE_ERROR + NIU_INDEX),            \
	.enable = false,                                                             \
	.sbm_port = SBM_FAULT_BIT_RD_NIU_DEC_ERROR(NIU_INDEX),                       \
	.err_enable = {                                                              \
		.access_type = CAM_REG_TYPE_READ_WRITE,                              \
		.enable = true,                                                      \
		.offset = CAM_CPAS_REG_V1_NIU_DEC_ERR_EN_LOW_OFFSET(NIU_INDEX),      \
		.value = 0xFF,                                                       \
	},                                                                           \
	.err_status = {                                                              \
		.access_type = CAM_REG_TYPE_READ,                                    \
		.enable = true,                                                      \
		.offset = CAM_CPAS_REG_V1_NIU_DEC_ERR_STATUS_LOW_OFFSET(NIU_INDEX),  \
	},                                                                           \
	.err_clear = {                                                               \
		.access_type = CAM_REG_TYPE_WRITE,                                   \
		.enable = true,                                                      \
		.offset = CAM_CPAS_REG_V1_NIU_DEC_ERR_CLR_LOW_OFFSET(NIU_INDEX),     \
		.value = 0x1,                                                        \
	},                                                                           \
}

static struct cam_camnoc_irq_sbm cam_cpas_irq_sbm_rt =
	CAM_CPAS_IRQ_SBM_INIT(0x1 | 0x4);
static struct cam_camnoc_irq_sbm cam_cpas_irq_sbm_nrt =
	CAM_CPAS_IRQ_SBM_INIT(0x1 | 0x4 | 0x8);

static struct cam_camnoc_irq_err cam_cpas_irq_err_rt[] = {
	CAM_CPAS_SBM_IRQ_BIT_0, /* Slave Error */
	CAM_CPAS_SBM_IRQ_BIT_1, /* SW Trigger Error */
	CAM_CPAS_SBM_IRQ_QCHANNEL_TIMEOUT(2), /* QChannel Timeout IRQ */
	{0}, /* Reserved */
	{0}, /* Reserved */
	{0}, /* Reserved */
	{0}, /* Reserved */
	CAM_CPAS_SBM_IRQ_BIT_7_13(CAM_CAMNOC_V1_WR_NIU_START_INDEX), /* ENC Err WR_NIU */
	CAM_CPAS_SBM_IRQ_BIT_7_13(CAM_CAMNOC_V1_WR_NIU_START_INDEX + 1),
	CAM_CPAS_SBM_IRQ_BIT_7_13(CAM_CAMNOC_V1_WR_NIU_START_INDEX + 2),
	CAM_CPAS_SBM_IRQ_BIT_7_13(CAM_CAMNOC_V1_WR_NIU_START_INDEX + 3),
	CAM_CPAS_SBM_IRQ_BIT_7_13(CAM_CAMNOC_V1_WR_NIU_START_INDEX + 4),
	CAM_CPAS_SBM_IRQ_BIT_7_13(CAM_CAMNOC_V1_WR_NIU_START_INDEX + 5),
	CAM_CPAS_SBM_IRQ_BIT_7_13(CAM_CAMNOC_V1_WR_NIU_START_INDEX + 6),
	{0}, /* Dec Err RD_NIU */
	{0},
	{0},
	{0},
	{0},
	{0},
	{0},
	{0},
	{0},
};

static struct cam_camnoc_irq_err cam_cpas_irq_err_nrt[] = {
	CAM_CPAS_SBM_IRQ_BIT_0, /* Slave Error */
	CAM_CPAS_SBM_IRQ_BIT_1, /* SW Trigger Error */
	CAM_CPAS_NRT_SBM_IRQ_BIT_2, /* AHB Timeout */
	CAM_CPAS_SBM_IRQ_QCHANNEL_TIMEOUT(3), /* QChannel Timeout IRQ */
	{0}, /* Reserved */
	{0}, /* Reserved */
	{0}, /* Reserved */
	CAM_CPAS_SBM_IRQ_BIT_7_13(CAM_CAMNOC_V1_WR_NIU_START_INDEX), /* ENC Err WR_NIU */
	CAM_CPAS_SBM_IRQ_BIT_7_13(CAM_CAMNOC_V1_WR_NIU_START_INDEX + 1),
	CAM_CPAS_SBM_IRQ_BIT_7_13(CAM_CAMNOC_V1_WR_NIU_START_INDEX + 2),
	CAM_CPAS_SBM_IRQ_BIT_7_13(CAM_CAMNOC_V1_WR_NIU_START_INDEX + 3),
	CAM_CPAS_SBM_IRQ_BIT_7_13(CAM_CAMNOC_V1_WR_NIU_START_INDEX + 4),
	CAM_CPAS_SBM_IRQ_BIT_7_13(CAM_CAMNOC_V1_WR_NIU_START_INDEX + 5),
	CAM_CPAS_SBM_IRQ_BIT_7_13(CAM_CAMNOC_V1_WR_NIU_START_INDEX + 6),
	CAM_CPAS_SBM_IRQ_BIT_14_22(CAM_CAMNOC_V1_RD_NIU_START_INDEX), /* Dec Err RD_NIU */
	CAM_CPAS_SBM_IRQ_BIT_14_22(CAM_CAMNOC_V1_RD_NIU_START_INDEX + 1),
	CAM_CPAS_SBM_IRQ_BIT_14_22(CAM_CAMNOC_V1_RD_NIU_START_INDEX + 2),
	CAM_CPAS_SBM_IRQ_BIT_14_22(CAM_CAMNOC_V1_RD_NIU_START_INDEX + 3),
	CAM_CPAS_SBM_IRQ_BIT_14_22(CAM_CAMNOC_V1_RD_NIU_START_INDEX + 4),
	CAM_CPAS_SBM_IRQ_BIT_14_22(CAM_CAMNOC_V1_RD_NIU_START_INDEX + 5),
	CAM_CPAS_SBM_IRQ_BIT_14_22(CAM_CAMNOC_V1_RD_NIU_START_INDEX + 6),
	CAM_CPAS_SBM_IRQ_BIT_14_22(CAM_CAMNOC_V1_RD_NIU_START_INDEX + 7),
	CAM_CPAS_SBM_IRQ_BIT_14_22(CAM_CAMNOC_V1_RD_NIU_START_INDEX + 8),
};

static int32_t cam_cpas_enable_sbm_irq_flag(
	struct cam_camnoc_info *camnoc_info)
{
	uint32_t ubwc_enc_mask;
	uint32_t ubwc_dec_mask;
	struct cam_camnoc_irq_err *irq_err = NULL;
	struct cam_camnoc_irq_sbm *irq_sbm = NULL;
	uint32_t sbm_niu_index = 0;

	if (!camnoc_info || !camnoc_info->irq_err || !camnoc_info->irq_err_size) {
		CAM_WARN(CAM_CPAS,
			"Bypass sbm_irq_flag: camnoc_info:%pK irq_err:%pK irq_err_size:%d",
			camnoc_info, camnoc_info->irq_err, camnoc_info->irq_err_size);
		return 0;
	}

	ubwc_enc_mask = camnoc_info->ubwc_enc_mask;
	ubwc_dec_mask = camnoc_info->ubwc_dec_mask;
	irq_err = camnoc_info->irq_err;
	irq_sbm = camnoc_info->irq_sbm;

	ubwc_enc_mask = ubwc_enc_mask >> CAM_CAMNOC_V1_WR_NIU_START_INDEX;
	ubwc_dec_mask = ubwc_dec_mask &
		((1 << CAM_CAMNOC_V1_WR_NIU_START_INDEX) - 1);

	sbm_niu_index = SBM_UBWC_ENC_ERR_WR0_INDEX;
	while (ubwc_enc_mask &&
		(sbm_niu_index < SBM_UBWC_DEC_ERR_RD0_INDEX)) {
		if (ubwc_enc_mask & 0x1) {
			irq_err[sbm_niu_index].enable = true;
			irq_sbm->sbm_enable.value |= BIT(sbm_niu_index);
		}
		ubwc_enc_mask >>= 1;
		sbm_niu_index++;
	}

	sbm_niu_index = SBM_UBWC_DEC_ERR_RD0_INDEX;
	while (ubwc_dec_mask &&
		(sbm_niu_index < SBM_FAULTIN_MAX_INDEX)) {
		if (ubwc_dec_mask & 0x1) {
			irq_err[sbm_niu_index].enable = true;
			irq_sbm->sbm_enable.value |= BIT(sbm_niu_index);
		}
		ubwc_dec_mask >>= 1;
		sbm_niu_index++;
	}

	return 0;
}

static uint32_t cam_cpas_ubwc_niu_get_field_v1(uint32_t field_id, uint32_t reg_val)
{
	switch (field_id) {
	case CAM_CPAS_UBWC_NIU_V1_ID_MAJ:
		return (reg_val >> 28) & 0xF;
	case CAM_CPAS_UBWC_NIU_V1_ID_MIN:
		return (reg_val >> 16) & 0xFFF;
	case CAM_CPAS_UBWC_NIU_V1_ID_STEP:
		return reg_val & 0xFFFF;
	case CAM_CPAS_UBWC_NIU_V1_CTL_EN:
		return reg_val & 0x1;
	case CAM_CPAS_UBWC_NIU_V1_CTL_MALSIZE:
		return (reg_val >> 1) & 0x1;
	case CAM_CPAS_UBWC_NIU_V1_CTL_INPUT_TYPE:
		return (reg_val >> 2) & 0x1;
	case CAM_CPAS_UBWC_NIU_V1_CTL_KEEPA7:
		return (reg_val >> 3) & 0x1;
	case CAM_CPAS_UBWC_NIU_V1_IDLE:
		return reg_val & 0x1;
	case CAM_CPAS_UBWC_NIU_V1_ERRID_SID:
		return reg_val & 0x1F;
	case CAM_CPAS_UBWC_NIU_V1_ERRID_AID:
		return (reg_val >> 8) & 0x7;
	default:
		return 0;
	}
}

static struct cam_camnoc_err_logger_info cpas_err_logger_offsets = {
	.mainctrl     =  0x08, /* NOC_ERL_MAINCTL_LOW */
	.errvld       =  0x10, /* NOC_ERL_ERRVLD_LOW */
	.errlog0_low  =  0x20, /* NOC_ERL_ERRLOG0_LOW */
	.errlog0_high =  0x24, /* NOC_ERL_ERRLOG0_HIGH */
	.errlog1_low  =  0x28, /* NOC_ERL_ERRLOG1_LOW */
	.errlog1_high =  0x2C, /* NOC_ERL_ERRLOG1_HIGH */
	.errlog2_low  =  0x30, /* NOC_ERL_ERRLOG2_LOW */
	.errlog2_high =  0x34, /* NOC_ERL_ERRLOG2_HIGH */
	.errlog3_low  =  0x38, /* NOC_ERL_ERRLOG3_LOW */
	.errlog3_high =  0x3C, /* NOC_ERL_ERRLOG3_HIGH */
};

static struct cam_cpas_hw_errata_wa_list cpas_errata_wa_list = {
	.camnoc_flush_slave_pending_trans = {
		.enable = false,
		.data.reg_info = {
			.access_type = CAM_REG_TYPE_READ,
			.offset = 0x300, /* sbm_SenseIn0_Low */
			.mask = 0xE0000, /* Bits 17, 18, 19 */
			.value = 0, /* expected to be 0 */
		},
	},
	.enable_icp_clk_for_qchannel = {
		.enable = false,
	},
};

/*
 * 1290 addr_trans (icp1) values — RD_WR_2 AT at 0x25080.
 * 1190 overrides to 0xF080-based in cpastop_v1190_100.h.
 */
static struct cam_camnoc_addr_trans_client_info
	cpas_addr_trans_client_info[] = {
	{
		.client_name = "icp1",
		.reg_enable  = 0x25088,    /* NRT_RD_WR_2_AddressTranslator_Enable_Low */
		.reg_offset0 = 0x25098,    /* NRT_RD_WR_2_AddressTranslator_Offset0_Low */
		.reg_base1   = 0x250A0,    /* NRT_RD_WR_2_AddressTranslator_Base1_Low */
		.reg_offset1 = 0x250A8,    /* NRT_RD_WR_2_AddressTranslator_Offset1_Low */
		.reg_base2   = 0x250B0,    /* NRT_RD_WR_2_AddressTranslator_Base2_Low */
		.reg_offset2 = 0x250B8,    /* NRT_RD_WR_2_AddressTranslator_Offset2_Low */
		.reg_base3   = 0x250C0,    /* NRT_RD_WR_2_AddressTranslator_Base3_Low */
		.reg_offset3 = 0x250C8,    /* NRT_RD_WR_2_AddressTranslator_Offset3_Low */
	},
};

static struct cam_cpas_cesta_vcd_reg_info cam_cpas_common_cesta_reg_info = {
	.vcd_currol = {
		.reg_offset = 0x266C,  /* TITAN_CRMC: TITAN_VCDm_CURR_PERF_OL */
		.vcd_base_inc = 0x198, /* TITAN_CRMC: */
		.num_vcds = 9,
	},
};

static struct cam_cpas_vcd_info cam_common_vcd_info[] = {
	{
		.index = 0, .type = CAM_CESTA_CRMC, .clk = "cam_cc_tfe_0_clk_src",
	},
	{
		.index = 1, .type = CAM_CESTA_CRMC, .clk = "cam_cc_tfe_1_clk_src",
	},
	{
		.index = 2, .type = CAM_CESTA_CRMC, .clk = "cam_cc_tfe_2_clk_src",
	},
	{
		.index = 6, .type = CAM_CESTA_CRMC, .clk = "cam_cc_csid_clk_src",
	},
	{
		.index = 7, .type = CAM_CESTA_CRMC, .clk = "cam_cc_cphy_rx_clk_src",
	},
	{
		.index = 8, .type = CAM_CESTA_CRMB, .clk = "cam_cc_camnoc_axi_rt_clk_src",
	},
};

static struct cam_cpas_cesta_info cam_cesta_info = {
	.vcd_info = &cam_common_vcd_info[0],
	.num_vcds = ARRAY_SIZE(cam_common_vcd_info),
	.cesta_reg_info = &cam_cpas_common_cesta_reg_info,
};

static struct cam_camnoc_addr_trans_info cpas_addr_trans_info = {
	.num_supported_clients = ARRAY_SIZE(cpas_addr_trans_client_info),
	.addr_trans_client_info = &cpas_addr_trans_client_info[0],
};

static struct cam_camnoc_info cpas_camnoc_info_rt = {
	.camnoc_type = CAM_CAMNOC_HW_RT,
	.reg_base = CAM_CPAS_REG_CAMNOC_RT,
	.irq_sbm = &cam_cpas_irq_sbm_rt,
	.irq_err = &cam_cpas_irq_err_rt[0],
	.irq_err_size = ARRAY_SIZE(cam_cpas_irq_err_rt),
	.err_logger = &cpas_err_logger_offsets,
	.errata_wa_list = &cpas_errata_wa_list,
	.test_irq_info = {
		.sbm_enable_mask = 0x2,
		.sbm_clear_mask = 0x1,
	},
	.reg_offset = &cam_cpas_reg_v1_offset,
	.ubwc_enc_mask = 0x1000,
	.ubwc_dec_mask = 0x0,
	.niu_present_mask = 0x7001,
	.ubwc_niu_get_field = cam_cpas_ubwc_niu_get_field_v1,
	.enable_sbm_irq_flag = cam_cpas_enable_sbm_irq_flag,
};

static struct cam_camnoc_info cpas_camnoc_info_nrt = {
	.camnoc_type = CAM_CAMNOC_HW_NRT,
	.reg_base = CAM_CPAS_REG_CAMNOC_NRT,
	.irq_sbm = &cam_cpas_irq_sbm_nrt,
	.irq_err = &cam_cpas_irq_err_nrt[0],
	.irq_err_size = ARRAY_SIZE(cam_cpas_irq_err_nrt),
	.err_logger = &cpas_err_logger_offsets,
	.errata_wa_list = &cpas_errata_wa_list,
	.test_irq_info = {
		.sbm_enable_mask = 0x2,
		.sbm_clear_mask = 0x1,
	},
	.addr_trans_info = &cpas_addr_trans_info,
	.reg_offset = &cam_cpas_reg_v1_offset,
	.ubwc_enc_mask = 0x5000,
	.ubwc_dec_mask = 0x3C,
	.niu_present_mask = 0x700f03f,
	.ubwc_niu_get_field = cam_cpas_ubwc_niu_get_field_v1,
	.enable_sbm_irq_flag = cam_cpas_enable_sbm_irq_flag,
	/* spec agreed value; 1190 overrides to 0x6B08 in cpastop_v1190_100.h */
	.dcd_div_offset = 0x8408,
};

static struct cam_camnoc_info cpas_camnoc_info_pdx = {
	.camnoc_type = CAM_CAMNOC_HW_PDX,
	.reg_base = CAM_CPAS_REG_CAMNOC_PDX,
	.test_irq_info = {
		.sbm_enable_mask = 0x2,
		.sbm_clear_mask = 0x1,
	},
};

static struct cam_camnoc_info cpas_camnoc_info_tracenoc = {
	.camnoc_type = CAM_CAMNOC_HW_TRACENOC,
	.reg_base = CAM_CPAS_REG_CAMNOC_TRACENOC,
	.test_irq_info = {
		.sbm_enable_mask = 0x1,
		.sbm_clear_mask = 0x1,
	},
};

static struct cam_cpas_llcc_reg_info cam_llcc_reg_info = {
	.base_offset = 0x1000, /* MACHX_AND_BCAST_LLCC_TRP_SCID_n_ATTRIBUTE_CFG1 */
	.config_offset = 0x10,
	.status_offset = 0x4, /* MACHX_AND_BCAST_LLCC_TRP_SCID_n_STATUS */
};

static struct cam_cpas_camnoc_qchannel cpas_qchannel_info_rt = {
	.camnoc_info = &cpas_camnoc_info_rt,
	.qchannel_ctrl   = 0xEC,
	.qchannel_status = 0xF0,
};

static struct cam_cpas_camnoc_qchannel cpas_qchannel_info_nrt = {
	.camnoc_info = &cpas_camnoc_info_nrt,
	.qchannel_ctrl   = 0xF4,
	.qchannel_status = 0xF8,
};

static struct cam_cpas_camnoc_qchannel cpas_qchannel_info_pdx = {
	.camnoc_info = &cpas_camnoc_info_pdx,
	.qchannel_ctrl   = 0x130,
	.qchannel_status = 0x12C,
};

static struct cam_cpas_camnoc_qchannel cpas_qchannel_info_tracenoc = {
	.camnoc_info = &cpas_camnoc_info_tracenoc,
	.qchannel_ctrl   = 0x108,
	.qchannel_status = 0x104,
};

/*
 * struct cam_cpas_secure_info: CPAS secure information are used only for
 * debug purpose, Register access is restricted in normal builds.
 *
 */
static struct cam_cpas_secure_info cpas_secure_info = {
	.secure_access_ctrl_offset = 0x1C,
	.secure_access_ctrl_value = 0xFFFFFFFF,
};

static struct cam_cpas_subpart_info camera_subpart_info = {
	.num_bits = 3,
	/*
	 * Below fuse indexing is based on software fuse definition which is in SMEM and provided
	 * by XBL team.
	 */
	.hw_bitmap_mask = {
		{CAM_CPAS_ISP_FUSE, BIT(0)},
		{CAM_CPAS_ISP_FUSE, BIT(1)},
		{CAM_CPAS_ISP_FUSE, BIT(2)},
	}
};

static struct cam_cpas_info cam_cpas_info = {
	.hw_caps_info = {
		.num_caps_registers = 2,
		.hw_caps_offsets = {0x8, 0xDC},
	},
	.qchannel_info = {&cpas_qchannel_info_rt,
		&cpas_qchannel_info_nrt,
		&cpas_qchannel_info_pdx,
		&cpas_qchannel_info_tracenoc},
	.num_qchannel = 4,
	.hw_caps_secure_info = &cpas_secure_info,
	.cpastop_query    = {
		.query_version       = CAM_CPAS_REG_V1_TOP_QUERY_VERSION,
		.query_lut_depth     = CAM_CPAS_REG_V1_TOP_QUERY_INFO,
		.lut_sel             = CAM_CPAS_REG_V1_TOP_QUERY_LUT_SEL,
		.lut_addr            = CAM_CPAS_REG_V1_TOP_QUERY_LUT_ADDR,
		.lut_data            = CAM_CPAS_REG_V1_TOP_QUERY_LUT_DATA,
		.lut_sel_value       = CAM_CPAS_REG_V1_QUERY_COMMON_LUT,
	},
	.subpart_info = &camera_subpart_info,
};

static struct cam_cpas_hw_info cam_cpas_common_hw_info = {
	.hw_info_version                = CAM_CPAS_HW_INFO_VER2,
	.camnoc_info[CAM_CAMNOC_HW_RT]  = &cpas_camnoc_info_rt,
	.camnoc_info[CAM_CAMNOC_HW_NRT] = &cpas_camnoc_info_nrt,
	.camnoc_info[CAM_CAMNOC_HW_PDX] = &cpas_camnoc_info_pdx,
	.camnoc_info[CAM_CAMNOC_HW_TRACENOC] = &cpas_camnoc_info_tracenoc,
	.cpas_info                      = &cam_cpas_info,
	.cesta_info                     = &cam_cesta_info,
	.llcc_reg_info                  = &cam_llcc_reg_info,
	.hw_query_supported = {
		.bits = {
			.cam_top       = 0x1,
			.camnoc_rt     = 0x1,
			.camnoc_nrt    = 0x1,
			.reserved      = 0x0,
		},
	},
};

#endif /* _CPASTOP_COMMON_H_ */
