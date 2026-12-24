/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (c) 2017-2021, The Linux Foundation. All rights reserved.
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 */

#ifndef _CAM_CPAS_HW_H_
#define _CAM_CPAS_HW_H_

#include <dt-bindings/msm-camera.h>

#include <linux/spinlock_types.h>
#include <linux/hashtable.h>
#include "cam_cpas_api.h"
#include "cam_cpas_hw_intf.h"
#include "cam_common_util.h"
#include "cam_soc_bus.h"
#include "camera_top_query_header.h"
#include "camnoc_common_query_header.h"

#define CAM_CPAS_INFLIGHT_WORKS              5
#define CAM_CPAS_WORKER_NUM_TASK             60
#define CAM_CPAS_MAX_CLIENTS                 43
#define CAM_CPAS_MAX_AXI_PORTS               6
#define CAM_CPAS_MAX_DRV_PORTS               4
#define CAM_CPAS_MAX_TREE_LEVELS             4
#define CAM_CPAS_MAX_RT_WR_NIU_NODES         10
#define CAM_CPAS_MAX_GRAN_PATHS_PER_CLIENT   32
#define CAM_CPAS_PATH_DATA_MAX               42
#define CAM_CPAS_TRANSACTION_MAX             2
#define CAM_CAMNOC_FILL_LVL_REG_INFO_MAX     12
#define CAM_CPAS_MAX_SLOPE_FACTOR            100
#define CAM_CPAS_MAX_STRESS_INDICATOR        100

/* Number of camera (CAM_SS) instances */
#define CAM_CPAS_CAMERA_INSTANCES            1

#define CAM_CPAS_AXI_MIN_MNOC_AB_BW   (2048 * 1024)
#define CAM_CPAS_AXI_MIN_MNOC_IB_BW   (2048 * 1024)
#define CAM_CPAS_AXI_MIN_CAMNOC_AB_BW (2048 * 1024)
#define CAM_CPAS_AXI_MIN_CAMNOC_IB_BW (3000000000UL)

#define CAM_CPAS_GET_CLIENT_IDX(handle) (handle)
#define CAM_CPAS_GET_CLIENT_HANDLE(indx) (indx)

#define CAM_CPAS_WORKER_NAME "cam-cpas"

#define CAM_CPAS_CLIENT_VALID(indx) \
	((indx >= 0) && (indx < CAM_CPAS_MAX_CLIENTS))
#define CAM_CPAS_CLIENT_REGISTERED(cpas_core, indx)        \
	((CAM_CPAS_CLIENT_VALID(indx)) && \
	(cpas_core->cpas_client[indx]->registered))
#define CAM_CPAS_CLIENT_STARTED(cpas_core, indx)          \
	((CAM_CPAS_CLIENT_REGISTERED(cpas_core, indx)) && \
	(cpas_core->cpas_client[indx]->started))

/* Array indices to represent corresponding RPMH BCM info */
#define CAM_RPMH_NUMBER_OF_BCMS 0
#define CAM_RPMH_BCM_FE_OFFSET  1
#define CAM_RPMH_BCM_BE_OFFSET  2
#define CAM_RPMH_BCM_DDR_INDEX  3
#define CAM_RPMH_BCM_MNOC_INDEX 4
#define CAM_RPMH_BCM_INFO_MAX   5

#define CAM_CPAS_MONITOR_MAX_ENTRIES   100
#define CAM_CPAS_INC_MONITOR_HEAD(head, ret) \
	div_u64_rem(atomic64_add_return(1, head),\
	CAM_CPAS_MONITOR_MAX_ENTRIES, (ret))
#define CAM_CPAS_MAX_CESTA_VCD_NUM 9

#define CAM_CPAS_DUMP_NUM_WORDS_COMM              20
#define CAM_CPAS_DUMP_NUM_WORDS_VOTE_TYEP_DRV     4
#define CAM_CPAS_DUMP_NUM_WORDS_VOTE_TYEP_HLOS    2
#define CAM_CPAS_DUMP_NUM_WORDS_RT_WR_NIUS        2
#define CAM_CPAS_DUMP_NUM_WORDS_VCD_CURR_LVL      2

/* MAX number of qchannel*/
#define CAM_CAMNOC_QCHANNEL_MAX      4

#define CAM_CPAS_LOG_BUF_LEN         512

/* Maximum we have 28 niu_index and 8 port mappings per NIU
 * overall maximum we have (8 * 28 = 224), 224 entries of hash
 * map. Then nearest bucket size that fits this requirement is
 * 2^8 = 256, with this CPAS_HASHTABLE_BITS = 8 we can hit a
 * good balance that is lower collisions and optimum memory usage.
 * Also, load_factor = 224 entries / 256 buckets = 0.875, is within
 * the acceptable range for a hast table/map.
 */
#define CPAS_HASHTABLE_BITS            8

/* Internal profile mask passed to CPASTOP programming functions. */
#define CAM_CPAS_QOS_PROFILE_MASK_DEFAULT             0U
#define CAM_CPAS_QOS_PROFILE_MASK_NRT_DYN_DISABLE     BIT(0)
#define CAM_CPAS_QOS_PROFILE_MASK_LOWSVSD2            BIT(1)

static const char * const g_niu_type_names[] = {
	"RD_0",
	"RD_1",
	"RD_2",
	"RD_3",
	"RD_4",
	"RD_5",
	"RD_6",
	"RD_7",
	"RD_8",
	"RD_9",
	"RD_10",
	"RD_11",
	"WR_0",
	"WR_1",
	"WR_2",
	"WR_3",
	"WR_4",
	"WR_5",
	"WR_6",
	"WR_7",
	"WR_8",
	"WR_9",
	"WR_10",
	"WR_11",
	"RDWR_0",
	"RDWR_1",
	"RDWR_2",
	"RDWR_3",
};

/*
 *Core Type Definitions
 */
static const char * const g_camera_top_core_type_names[] = {
	"TFE",             /* 1  */
	"ICP",             /* 2  */
	"IFE_LITE",        /* 3  */
	"IPE",             /* 4  */
	"OFE",             /* 5  */
	"CPP",             /* 6  */
	"JPEG_ENC",        /* 7  */
	"JPEG_DMA",        /* 8  */
	"CRE",             /* 9  */
	"CSID",            /* 10 */
	"TPG",             /* 11 */
	"CCI",             /* 12 */
	"CDM",             /* 13 */
	"RSCC",            /* 14 */
	"CAMNOC_RT",       /* 15 */
	"CAMNOC_NRT",      /* 16 */
	"CAMNOC_PDX",      /* 17 */
	"CAM_CC",          /* 18 */
	"XPU",             /* 19 */
	"PHY",             /* 20 */
};

/*
 * Core ID definitions
 */
static const char * const g_camera_top_core_id_names[] = {
	"TFE_0",             /* 0, */
	"TFE_1",             /* 1, */
	"TFE_2",             /* 2, */
	"ICP_0",             /* 3, */
	"ICP_1",             /* 4, */
	"IFE_LITE_0",        /* 5, */
	"IFE_LITE_1",        /* 6, */
	"CSID_0",            /* 7, */
	"CSID_1",            /* 8, */
	"CSID_2",            /* 9, */
	"TPG_0",             /* 10,*/
	"TPG_1",             /* 11,*/
	"TPG_2",             /* 12,*/
	"CDM_0",             /* 13,*/
	"CDM_1",             /* 14,*/
	"CDM_2",             /* 15,*/
	"CDM_3",             /* 16,*/
	"CDM_4",             /* 17,*/
	"CCI",               /* 18,*/
	"CCI_1",             /* 19,*/
	"CCI_2",             /* 20,*/
	"JPEG_ENC",          /* 21,*/
	"JPEC_DMA",          /* 22,*/
	"IPE",               /* 23,*/
	"OFE",               /* 24,*/
	"CPP",               /* 25,*/
	"CRE",               /* 26,*/
	"RSCC",              /* 27,*/
	"CAMNOC_RT",         /* 28,*/
	"CAMNOC_NRT",        /* 29,*/
	"CAMNOC_PDX",        /* 30,*/
	"CAM_CC",            /* 31,*/
	"XPU",               /* 32,*/
	"PHY_0",             /* 33,*/
	"PHY_1",             /* 34,*/
	"PHY_2",             /* 35,*/
	"PHY_3",             /* 36,*/
	"PHY_4",             /* 37,*/
	"PHY_5",             /* 38,*/
	"UNDEFINED",
	"UNDEFINED",
	"UNDEFINED",
	"UNDEFINED",
	"UNDEFINED",
	"UNDEFINED",
	"UNDEFINED",
	"UNDEFINED",
	"UNDEFINED",
	"UNDEFINED",
	"UNDEFINED",
	"UNDEFINED",
	"UNDEFINED",
	"UNDEFINED",
	"UNDEFINED",
	"UNDEFINED",
	"UNDEFINED",
	"UNDEFINED",
	"UNDEFINED",
	"UNDEFINED",
	"UNDEFINED",
	"UNDEFINED",
	"UNDEFINED",
	"UNDEFINED",
	"UNDEFINED",
	"UNDEFINED",
	"UNDEFINED",
	"UNDEFINED",
	"UNDEFINED",
	"UNDEFINED",
	"CAMERA_TOP_SECURE", /* 69,*/
	"CAMERA_TOP",        /* 70 */
};

/*
 * NIU NRT Port type
 */
static const char * const g_camnoc_niu_port_type_names[] = {
	"RD",             /* 0, */
	"WR",             /* 1, */
	"RD_WR",          /* 2, */
	"RESERVE",        /* 3, */
};

/**
 * enum cam_cpas_hw_info_version - CPAS HW info version
 * @CAM_CPAS_HW_INFO_VER1: CPAS HW Info version 1 - camnoc registers with combined register
 *                         offsets, values.
 * @CAM_CPAS_HW_INFO_VER2: CPAS HW Info version 2 - Register info and values populated in separate
 *                         data structures.
 */
enum cam_cpas_hw_info_version {
	CAM_CPAS_HW_INFO_VER1,
	CAM_CPAS_HW_INFO_VER2,
};

/**
 * enum cam_camnoc_domain_type - Enum for different camnoc domains
 * @CAM_CAMNOC_HW_COMBINED: refer to legacy camnoc info that combines RT/NRT HW
 * @CAM_CAMNOC_HW_RT: type for camnoc RT info
 * @CAM_CAMNOC_HW_NRT: type for camnoc NRT info
 * @CAM_CAMNOC_HW_TRACENOC: type for tracenoc info
 * @CAM_CAMNOC_HW_TYPE_MAX: camnoc info maximum type
 */
enum cam_camnoc_hw_type {
	CAM_CAMNOC_HW_COMBINED,
	CAM_CAMNOC_HW_RT,
	CAM_CAMNOC_HW_NRT,
	CAM_CAMNOC_HW_PDX,
	CAM_CAMNOC_HW_TRACENOC,
	CAM_CAMNOC_HW_TYPE_MAX,
};

/**
 * enum cam_cpas_access_type - Enum for Register access type
 */
enum cam_cpas_access_type {
	CAM_REG_TYPE_READ,
	CAM_REG_TYPE_WRITE,
	CAM_REG_TYPE_READ_WRITE,
};

/**
 * struct cam_cpas_vdd_ahb_mapping : Voltage to ahb level mapping
 *
 * @vdd_corner : Voltage corner value
 * @ahb_level : AHB vote level corresponds to this vdd_corner
 *
 */
struct cam_cpas_vdd_ahb_mapping {
	unsigned int vdd_corner;
	enum cam_vote_level ahb_level;
};

/**
 * struct cam_cpas_bw_vote : AXI bw vote
 *
 * @ab:     AB bw value
 * @ib:     IB bw value
 * @camnoc: CAMNOC bw value
 *
 */
struct cam_cpas_bw_vote {
	uint64_t ab;
	uint64_t ib;
	uint64_t camnoc;
};

/**
 * struct cam_cpas_drv_vote : DRV bw vote
 *
 * @high: Active bw values
 * @low:  Sleep bw values
 *
 */
struct cam_cpas_drv_vote {
	struct cam_cpas_bw_vote high;
	struct cam_cpas_bw_vote low;
};

/**
 * struct cam_cpas_axi_bw_info : AXI bw info
 *
 * @vote_type:  HLOS or DRV vote type
 * @hlos_vote: HLOS bw values
 * @drv_vote:  DRV bw values
 *
 */
struct cam_cpas_axi_bw_info {
	enum cam_cpas_vote_type vote_type;
	union {
		struct cam_cpas_bw_vote hlos_vote;
		struct cam_cpas_drv_vote drv_vote;
	};
};

/**
 * struct cam_cpas_axi_consolidate_per_path_bw_vote - Internal per path bandwidth vote after
 *                                                    consolidation. Consolidation is agnostic
 *                                                    of actual vote that will be done (HLOS or DRV)
 *
 * @transac_type:            Transaction type on the path (read/write)
 * @path_data_type:          Path for which vote is given (video, display, rdi)
 * @drv_vote:                Consolidated BW values for high and low level vote.
 *                           Low level also contains VOTE_LEVEL_NONE for backward
 *                           compatibility.
 */
struct cam_cpas_axi_consolidate_per_path_bw_vote {
	uint32_t                      transac_type;
	uint32_t                      path_data_type;
	struct cam_cpas_drv_vote      drv_vote;

};

/**
 * struct cam_axi_consolidate_vote : Consolidated AXI vote
 *
 * @num_paths: Number of paths on which BW vote is to be applied after consolidation
 * @axi_path: Per path consolidate BW vote info
 *
 */
struct cam_axi_consolidate_vote {
	uint32_t num_paths;
	struct cam_cpas_axi_consolidate_per_path_bw_vote axi_path[CAM_CPAS_MAX_PATHS_PER_CLIENT];
};

/**
 * struct cam_cpas_kobj_map: wrapper structure for base kobject
 *                               and cam cpas private soc info
 * @base_kobj: kernel object for camera sysfs
 * @cpas_hw: pointer to cam_hw_info structure
 */
struct cam_cpas_kobj_map {
	struct kobject base_kobj;
	struct cam_hw_info *cpas_hw;
};

/**
 * struct cam_cpas_reg : CPAS register info
 *
 * @enable: Whether this reg info need to be enabled
 * @access_type: Register access type
 * @masked_value: Whether this register write/read is based on mask, shift
 * @mask: Mask for this register value
 * @shift: Shift for this register value
 * @value: Register value
 *
 */
struct cam_cpas_reg {
	bool enable;
	enum cam_cpas_access_type access_type;
	bool masked_value;
	uint32_t offset;
	uint32_t mask;
	uint32_t shift;
	uint32_t value;
};

/**
 * struct cam_cpas_client : CPAS Client structure info
 *
 * @data: Client register params
 * @registered: Whether client has registered with cpas
 * @started: Whether client has streamed on
 * @tree_node_valid: Indicates whether tree node has at least one valid node
 * @is_drv_dyn: Indicates whether this client is DRV dynamic voting client
 * @ahb_level: Determined/Applied ahb level for the client
 * @axi_level: Determined/Applied axi level for the client
 * @axi_vote: Determined/Applied consolidate axi vote for the client
 * @axi_port: Client's parent axi port
 * @tree_node: All granular path voting nodes for the client
 *
 */
struct cam_cpas_client {
	struct cam_cpas_register_params data;
	bool registered;
	bool started;
	bool tree_node_valid;
	bool is_drv_dyn;
	enum cam_vote_level ahb_level;
	enum cam_vote_level axi_level;
	struct cam_axi_consolidate_vote cons_axi_vote;
	struct cam_cpas_axi_port *axi_port;
	struct cam_cpas_tree_node *tree_node[CAM_CPAS_PATH_DATA_MAX]
		[CAM_CPAS_TRANSACTION_MAX];
};

/**
 * struct cam_cpas_bus_client : Bus client information
 *
 * @valid: Whether bus client is valid
 * @name: Name of the bus client
 * @lock: Mutex lock used while voting on this client
 * @curr_vote_level: current voted index
 * @common_data: Common data fields for bus client
 * @soc_bus_client: Bus client private information
 * @use_cam_icc_path_str: Use string for Interconnects
 */
struct cam_cpas_bus_client {
	bool valid;
	struct mutex lock;
	unsigned int curr_vote_level;
	struct cam_soc_bus_client_common_data common_data;
	void *soc_bus_client;
	bool use_cam_icc_path_str;
};

/**
 * struct cam_cpas_axi_port : AXI port information
 *
 * @axi_port_name: Name of this AXI port
 * @bus_client: bus client info for this port
 * @ib_bw_voting_needed: if this port can update ib bw dynamically
 * @is_rt: if this port represents a real time axi port
 * @axi_port_node: Node representing AXI Port info in device tree
 * @drv_idx: DRV index for axi port node
 * @cam_rsc_dev: Cam RSC device for DRV
 * @is_drv_started: Indicates if DRV started for RSC device corresponding to port
 * @curr_bw: Current voted bw after cpas consolidation
 * @additional_bw: Additional bandwidth to cover non-hw cpas clients
 * @applied_bw: Actual applied bw to port
 */
struct cam_cpas_axi_port {
	const char *axi_port_name;
	struct cam_cpas_bus_client bus_client;
	bool ib_bw_voting_needed;
	bool is_rt;
	struct device_node *axi_port_node;
	uint32_t drv_idx;
	const struct device *cam_rsc_dev;
	bool is_drv_started;
	struct cam_cpas_axi_bw_info curr_bw;
	uint64_t additional_bw;
	struct cam_cpas_axi_bw_info applied_bw;
};

/**
 * struct cam_cpas_axi_port_debug_info : AXI port information
 *
 * @axi_port_name: Name of this AXI port
 * @curr_bw: Current voted bw after cpas consolidation
 * @camnoc_bw: CAMNOC bw value for this port
 * @applied_bw: Actual applied bw to port
 * @is_drv_started: Indicates if DRV started for RSC device corresponding to port
 */
struct cam_cpas_axi_port_debug_info {
	const char *axi_port_name;
	struct cam_cpas_axi_bw_info curr_bw;
	uint64_t camnoc_bw;
	struct cam_cpas_axi_bw_info applied_bw;
	bool is_drv_started;
};

struct cam_cpas_cesta_vcd_curr_lvl_debug_info {
	uint8_t index;
	uint32_t reg_value;
};

/**
 * struct cam_cpas_cesta_vcd_reg_debug_info : to hold all cesta register information
 *
 * @vcd_currol: vcd control reg info
 *
 */
struct cam_cpas_cesta_vcd_reg_debug_info {
	struct cam_cpas_cesta_vcd_curr_lvl_debug_info
		vcd_curr_lvl_debug_info[CAM_CPAS_MAX_CESTA_VCD_NUM];
};


/**
 * struct cam_cpas_monitor : CPAS monitor array
 *
 * @timestamp: Timestamp at which this monitor entry is saved
 * @identifier_string: String passed by caller
 * @identifier_value: Identifier value passed by caller
 * @axi_info: AXI port information
 * @applied_camnoc_clk: Applied camnoc axi clock rate with sw, hw clients
 * @applied_ahb_level: Applied camcc ahb level
 * @fe_ddr: RPMH DDR BCM FE (front-end) status register value.
 *          This indicates requested clock plan
 * @be_ddr: RPMH DDR BCM BE (back-end) status register value.
 *          This indicates actual current clock plan
 * @fe_mnoc: RPMH MNOC BCM FE (front-end) status register value.
 *           This indicates requested clock plan
 * @be_mnoc: RPMH MNOC BCM BE (back-end) status register value.
 *           This indicates actual current clock plan
 * @be_shub: RPMH SHUB BCM BE (back-end) status register value.
 *           This indicates actual current clock plan
 * @num_camnoc_lvl_regs: Number of enabled camnoc fill level
 *           monitoring registers
 * @camnoc_port_name: Camnoc port names
 * @camnoc_fill_level: Camnoc fill level register info
 * @rt_wr_niu_pri_lut_low: priority lut low values of RT Wr NIUs
 * @rt_wr_niu_pri_lut_high: priority lut high values of RT Wr NIUs
 * @vcd_reg_debug_info: vcd reg debug information
 */
struct cam_cpas_monitor {
	struct timespec64   timestamp;
	char                identifier_string[128];
	int32_t             identifier_value;
	struct cam_cpas_axi_port_debug_info axi_info[CAM_CPAS_MAX_AXI_PORTS];
	struct cam_soc_util_clk_rates       applied_camnoc_clk;
	unsigned int        applied_ahb_level;
	uint32_t            fe_ddr;
	uint32_t            be_ddr;
	uint32_t            fe_mnoc;
	uint32_t            be_mnoc;
	uint32_t            be_shub;
	uint32_t            num_camnoc_lvl_regs[CAM_CAMNOC_HW_TYPE_MAX];
	const char          *camnoc_port_name[CAM_CAMNOC_HW_TYPE_MAX]
		[CAM_CAMNOC_FILL_LVL_REG_INFO_MAX];
	uint32_t            camnoc_fill_level[CAM_CAMNOC_HW_TYPE_MAX]
		[CAM_CAMNOC_FILL_LVL_REG_INFO_MAX];
	uint32_t            rt_wr_niu_pri_lut_low[CAM_CPAS_MAX_RT_WR_NIU_NODES];
	uint32_t            rt_wr_niu_pri_lut_high[CAM_CPAS_MAX_RT_WR_NIU_NODES];
	struct cam_cpas_cesta_vcd_reg_debug_info vcd_reg_debug_info;
	struct cam_hw_info  *cpas_hw;
};


/**
 * struct cam_cpas_internal_ops - CPAS Hardware layer internal ops
 *
 * @get_hw_info: Function pointer for get hw info
 * @init_hw_version: Function pointer for hw init based on version
 * @handle_irq: Function poniter for irq handling
 * @setup_regbase: Function pointer for setup rebase indices
 * @power_on: Function pointer for hw core specific power on settings
 * @power_off: Function pointer for hw core specific power off settings
 * @setup_qos_settings: Function pointer for hw to select a specific qos header
 * @print_poweron_settings: Function pointer for hw to print poweron settings
 * @qchannel_handshake: Function pointer for hw core specific qchannel
 *                      handshake settings
 * @set_tpg_mux_sel: Set tpg mux select on CPAS TOP register
 * @dump_camnoc_buff_fill_info: Function to print camnoc buff fill levels
 * @save_camnoc_buff_fill_info: Function to save camnoc buff fill levels into cpas monitor entry
 * @apply_camnoc_qos_profiles: based on DT qos profiles we update respective registers
 *
 */
struct cam_cpas_internal_ops {
	int (*get_hw_info)(struct cam_hw_info *cpas_hw,
		struct cam_cpas_hw_caps *hw_caps);
	int (*init_hw_version)(struct cam_hw_info *cpas_hw,
		struct cam_cpas_hw_caps *hw_caps);
	irqreturn_t (*handle_irq)(int irq_num, void *data);
	int (*setup_regbase)(struct cam_hw_soc_info *soc_info,
		int32_t regbase_index[], int32_t num_reg_map);
	int (*power_on)(struct cam_hw_info *cpas_hw, enum cam_vote_level applied_level);
	int (*power_off)(struct cam_hw_info *cpas_hw);
	int (*setup_qos_settings)(struct cam_hw_info *cpas_hw,
		uint32_t selection_mask);
	int (*print_poweron_settings)(struct cam_hw_info *cpas_hw);
	int (*qchannel_handshake)(struct cam_hw_info *cpas_hw, bool power_on, bool force_on);
	int (*set_tpg_mux_sel)(struct cam_hw_info *cpas_hw, uint32_t tpg_num);
	void (*dump_camnoc_buff_fill_info)(struct cam_hw_info *cpas_hw);
	void (*save_camnoc_buff_fill_info)(struct cam_hw_info *cpas_hw,
		struct cam_cpas_monitor *entry);
	int (*apply_camnoc_qos_profiles)(struct cam_hw_info *cpas_hw,
		int camnoc_hw_type, uint32_t new_mask);
};

struct __packed _cam_niu_reg_enable {
	uint32_t  priority_lut_low           : 1;  /* [0] */
	uint32_t  priority_lut_high          : 1;  /* [1] */
	uint32_t  urgency                    : 1;  /* [2] */
	uint32_t  danger_lut                 : 1;  /* [3] */
	uint32_t  safe_lut                   : 1;  /* [4] */
	uint32_t  ubwc_enc_ctl_low           : 1;  /* [5] */
	uint32_t  ubwc_dec_ctl_low           : 1;  /* [6] */
	uint32_t  flag_out_set0_low          : 1;  /* [7] */
	uint32_t  qosgen_mainctl             : 1;  /* [8] */
	uint32_t  qosgen_shaping_low         : 1;  /* [9] */
	uint32_t  qosgen_shaping_high        : 1;  /* [10] */
	uint32_t  maxwr_low                  : 1;  /* [11] */
	uint32_t  maxwrclr_low               : 1;  /* [12] */
	uint32_t  maxrd_low                  : 1;  /* [13] */
	uint32_t  dynattr_mainctl            : 1;  /* [14] */
	uint32_t  invalid                    : 17; /* [31:15] */
};

union niu_reg_enable_flag {
	struct _cam_niu_reg_enable bits;
	uint32_t  u32all;
};

/**
 * struct camnoc_niu_qos_profile
 *
 * @reg_enable: Each Bit position represents the enable/disable of QOS Reg
 *                   config, till NIU_MAX_REG bit position.
 * @value: QOS value for given NIU (from DT Node)
 * @valid: DT entry exists and parsed for this NIU
 */
struct camnoc_niu_qos_profile {
	union niu_reg_enable_flag reg_enable;
	uint32_t value[CAM_CPAS_NIU_REG_INDEX_MAX];
	bool valid;
};

/**
 * struct camnoc_niu_qos_node
 *
 * @node_name: Name of the NIU given (from Device Tree node)
 * @base: Baseline QoS register values (qos-values)
 * @nrt_dyn_disable: Optional alternate baseline values (qos-values-nrt-dyn-disable)
 * @cond_lowsvsd2: Optional LowSVS_D2 overlay values (qos-values-cond-lowsvsd2)
 * @lowsvsd2: Resolved LowSVS_D2 profile (base merged with cond_lowsvsd2)
 * @nrt_dyn_disable_lowsvsd2: Resolved LowSVS_D2 profile for NRT dyn-disable baseline
 * @reg_enable_union: Union of all reg_enable masks across profiles (debug dump helper)
 */
struct camnoc_niu_qos_node {
	const char *node_name;
	struct camnoc_niu_qos_profile base;
	struct camnoc_niu_qos_profile *nrt_dyn_disable;
	struct camnoc_niu_qos_profile *cond_lowsvsd2;
	struct camnoc_niu_qos_profile *lowsvsd2;
	struct camnoc_niu_qos_profile *nrt_dyn_disable_lowsvsd2;
	uint32_t reg_enable_union;
};

/**
 * struct camnoc_qos_values
 *
 * @niu_enable_bit_mask: Each Bit position represents the enable/disable of NIU
 *                   config, till MAX_NIU_INDEX:28 bit position.
 * @niu_qos: QOS Config for NIU (from Device Tree Node)
 */
struct camnoc_qos_values {
	uint32_t niu_enable_bit_mask;
	struct camnoc_niu_qos_node *niu_qos[CAM_CPAS_NIU_INDEX_MAX];
};

enum cam_cpas_hw_query_type {
	CPAS_TOP_QUERY        = 0,
	CPAS_CAMNOC_RT_QUERY  = 1,
	CPAS_CAMNOC_NRT_QUERY = 2,
	CPAS_INVALID_QUERY    = 4,
};

/**
 * struct camera_top_query_info
 *
 * @version: CPAS HW Query version.
 * @lut_depth: CPAS HW Query LUT Depth.
 * @cam_top_lut: camera top query lut values
 */
struct camera_top_query_info {
	uint32_t    version;
	uint32_t    lut_depth;
	struct CAMERA_TOP_QUERY cam_top_lut;
};

/**
 * struct camnoc_xrt_query_info
 *
 * @version: CPAS HW Query version.
 * @lut_depth: CPAS HW Query LUT Depth.
 * @camnoc_lut: camera top query lut values
 */
struct camnoc_xrt_query_info {
	uint32_t    version;
	uint32_t    lut_depth;
	struct CAMNOC_COMMON_QUERY camnoc_lut;
};

/**
 * struct camnoc_query_port_hash_map
 *
 * @port_map_key: camnoc port mapping from Query table.
 * @port_name:    Name formatted like {core_type, core_instance, msf_id, niu_type(RD/WR/RDWR),
 *                niu_instance}
 * @initid:       Evaluated INITD_BASE + port_index
 * @mid:          Evaluated MIDBASE + port_index
 * @node:         hash map node
 */
struct camnoc_query_port_hash_map {
	uint32_t             port_map_key;
	char                 port_name[32];
	uint32_t             initid;
	uint32_t             mid_base;
	struct hlist_node    node;
};
/**
 * struct cam_cpas : CPAS core data structure info
 *
 * @hw_info: CPAS hw register information
 * @dt_match_based_hw_info: Whether cpas hw_info is populated using dt match table or manual
 *                          assignment based on chipset id table inside driver.
 *                          If true, those chipset IDs need not to be defined in
 *                          enum cam_cpas_camera_version, cam_cpas_version,
 *                          cam_cpas_camera_version_map_id, cam_cpas_version_map_id,
 *                          cam_cpas_hw_version
 * @hw_caps: CPAS hw capabilities
 * @cpas_client: Array of pointers to CPAS clients info
 * @client_mutex: Mutex for accessing client info
 * @tree_lock: Mutex lock for accessing CPAS node tree
 * @num_clients: Total number of clients that CPAS supports
 * @num_axi_ports: Total number of axi ports found in device tree
 * @num_camnoc_axi_ports: Total number of camnoc axi ports found in device tree
 * @registered_clients: Number of Clients registered currently
 * @streamon_clients: Number of Clients that are in start state currently
 * @slave_err_irq_idx: Index of slave error in irq error data structure,
 *                     avoids iterating the entire structure to find this
 *                     idx in irq th
 * @regbase_index: Register base indices for CPAS register base IDs
 * @ahb_bus_client: AHB Bus client info
 * @axi_port: AXI port info for a specific axi index
 * @camnoc_axi_port: CAMNOC AXI port info for a specific camnoc axi index
 * @subpart_info_valid: Whether subpart info is valid or not
 * @internal_ops: CPAS HW internal ops
 * @worker_ctx: Worker context
 * @soc_access_count: atomic soc_access_count count
 * @soc_access_count_wq: wait variable to ensure CPAS is not stop,
 *						 while accessing hw through CPAS
 * @dentry: debugfs file entry
 * @ahb_bus_scaling_disable: ahb scaling based on src clk corner for bus
 * @applied_camnoc_axi_rate: applied camnoc axi clock rate through sw, hw clients
 * @applied_hlos_rt_camnoc_axi_rate: applied hlos RT camnoc axi clock rate
 * @monitor_head: Monitor array head
 * @monitor_entries: cpas monitor array
 * @camnoc_rt_idx: index to real time camnoc info array
 * @disable_dcd_div_program: Whether to explicitly disable dcd div programming
 * @full_state_dump: Whether to enable full cpas state dump or not
 * @smart_qos_dump: Whether to dump smart qos information on update
 * @slave_err_irq_en: Whether slave error irq is enabled to detect memory
 *                    config issues
 * @smmu_fault_handled: Handled address decode error, on fault at SMMU
 * @force_hlos_drv: Whether to force disable DRV voting
 * @force_cesta_sw_client: Whether to force voting through cesta sw client
 * @force_core_secure: Whether to force ife and cdm core to secure access mode
 * @enable_nrt_qos: Whether NRT QoS modulation is enabled or disabled
 * @hlos_axi_floor_lvl: Determined hlos axi floor level across all clients
 * @hlos_full_tree_axi_clk_lvl: Determined/applied hlos full tree axi clk level
 * @hlos_rt_tree_axi_clk_lvl: Determined/applied hlos axi RT clk rate
 * @hlos_nrt_tree_axi_clk_lvl: Determined/applied hlos axi NRT / ICP clk level
 * @struct camnoc_data: data structure holds QOS Values per NIU
 * @cpas_header_dump: Debugfs flag to enable/disable header dump
 * @cpas_query_dump: Debugfs flag to enable/disable HW Query dump
 * @cam_top_query: data structure to hold CPASTOP Query params
 * @camnoc_query: data structure to hold CAMNOC Query params
 * @query_spin_lock: Synchronize multiple clients query initid from cpas
 * @query_hash_map: Hash map for holding ports and initid info
 * @enable_tracenoc_qchannel: based on debufs this varibale will be enbale and disable to device 
                              tracenoc qchannel handshae is needed or not
 * @curr_ahb_vote_level: Current AHB vote level
 * @camnoc_qos_overlays_present: Bitmask of optional QoS profile DT properties present per CAMNOC type
 *                               (overlays and alternate baselines).
 * @camnoc_qos_applied_mask: Current applied QoS profile mask per CAMNOC type.
 *                           This tracks what the driver has programmed so updates
 *                           are applied only on transitions.
 */
struct cam_cpas {
	struct cam_cpas_hw_info *hw_info;
	bool dt_match_based_hw_info;
	struct cam_cpas_hw_caps hw_caps;
	struct cam_cpas_client *cpas_client[CAM_CPAS_MAX_CLIENTS];
	struct mutex client_mutex[CAM_CPAS_MAX_CLIENTS];
	struct mutex tree_lock;
	uint32_t num_clients;
	uint32_t num_axi_ports;
	uint32_t num_camnoc_axi_ports;
	uint32_t registered_clients;
	uint32_t streamon_clients;
	uint32_t slave_err_irq_idx[CAM_CAMNOC_HW_TYPE_MAX];
	int32_t regbase_index[CAM_CPAS_REG_MAX];
	struct cam_cpas_bus_client ahb_bus_client;
	struct cam_cpas_axi_port axi_port[CAM_CPAS_MAX_AXI_PORTS];
	struct cam_cpas_axi_port camnoc_axi_port[CAM_CPAS_MAX_AXI_PORTS];
	bool subpart_info_valid;
	struct cam_cpas_internal_ops internal_ops;
	void *worker_ctx;
	atomic_t soc_access_count;
	wait_queue_head_t soc_access_count_wq;
	struct dentry *dentry;
	bool ahb_bus_scaling_disable;
	struct cam_soc_util_clk_rates applied_camnoc_axi_rate;
	unsigned long applied_hlos_rt_camnoc_axi_rate;
	atomic64_t  monitor_head;
	struct cam_cpas_monitor monitor_entries[CAM_CPAS_MONITOR_MAX_ENTRIES];
	int8_t camnoc_rt_idx;
	bool disable_dcd_div_program;
	bool full_state_dump;
	bool smart_qos_dump;
	bool slave_err_irq_en[CAM_CAMNOC_HW_TYPE_MAX];
	bool smmu_fault_handled;
	bool force_hlos_drv;
	bool force_cesta_sw_client;
	bool force_core_secure;
	bool enable_nrt_qos;
	enum cam_vote_level hlos_axi_floor_lvl;
	enum cam_vote_level hlos_full_tree_axi_clk_lvl;
	int64_t             hlos_rt_tree_axi_clk_rate;
	enum cam_vote_level hlos_nrt_tree_axi_clk_lvl;
	struct camnoc_qos_values  *camnoc_data[CAM_CAMNOC_HW_TYPE_MAX];
	bool cpas_header_dump;
	bool cpas_query_dump;
	struct camera_top_query_info   *cam_top_query;
	struct camnoc_xrt_query_info   *camnoc_query[CAM_CAMNOC_HW_TYPE_MAX];
	spinlock_t   query_spin_lock;
	struct hlist_head query_hash_map[1 << CPAS_HASHTABLE_BITS];
	bool enable_tracenoc_qchannel;
	enum cam_vote_level curr_ahb_vote_level;
	uint32_t camnoc_qos_overlays_present[CAM_CAMNOC_HW_TYPE_MAX];
	uint32_t camnoc_qos_applied_mask[CAM_CAMNOC_HW_TYPE_MAX];
};

int cam_camsstop_get_internal_ops(struct cam_cpas_internal_ops *internal_ops);
int cam_cpastop_get_internal_ops(struct cam_cpas_internal_ops *internal_ops);

int cam_cpas_util_reg_update(struct cam_hw_info *cpas_hw,
	enum cam_cpas_reg_base reg_base, struct cam_cpas_reg *reg_info);
int cam_cpas_util_reg_read(struct cam_hw_info *cpas_hw,
	enum cam_cpas_reg_base reg_base, struct cam_cpas_reg *reg_info);

int cam_cpas_util_client_cleanup(struct cam_hw_info *cpas_hw);

int cam_cpas_util_vote_default_ahb_axi(struct cam_hw_info *cpas_hw,
	int enable);

int cam_cpas_read_llcc_reg(void *hw_priv,
	uint32_t scid, uint32_t *llcc_config,
	uint32_t *llcc_status);

struct camnoc_query_port_hash_map  *cam_cpas_util_query_get_portmap(struct cam_cpas *cpas_core,
	uint32_t key);
#endif /* _CAM_CPAS_HW_H_ */
