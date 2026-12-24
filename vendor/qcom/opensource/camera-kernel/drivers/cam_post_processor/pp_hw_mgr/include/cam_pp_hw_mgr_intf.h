/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 */

#ifndef _CAM_PP_HW_MGR_INTF_H_
#define _CAM_PP_HW_MGR_INTF_H_

#include <linux/of.h>
#include <media/cam_custom_postprocessor.h>
#include "cam_hw_mgr_intf.h"
#include "cam_cpas_api.h"
#include "cam_packet_util.h"
#include "cam_common_rd_bus.h"
#include "cam_common_wr_bus.h"

#define CAM_PP_DEF_CTX_MAX 15
#define CAM_CPP_CTX_MAX    10

enum cam_pp_subdev_type {
	CAM_CPP_SUBDEV_TYPE = 1,
};

#define CAM_PP_HW_REQ_MAX_STRIPES   1
#define CAM_PP_HW_REQ_MAX_PASSES    2

/*
 * Default refers to the primary HW core supported by a given PP hw_mgr.
 * If the hw_mgr supports multiple cores, a new type should be
 * added to this enumeration to represent each additional core explicitly
 */
enum cam_pp_hw_type {
	CAM_PP_HW_TYPE_DEFAULT,
	CAM_PP_HW_TYPE_MAX,
};

enum cam_pp_hw_event_type {
	CAM_PP_EVT_ID_FRAME_DONE = 1,
	CAM_PP_EVT_ID_ERROR,
	CAM_PP_EVT_ID_INJECT_EVENT,
};

enum cam_pp_hw_cmd_type {
	CAM_PP_HW_QUERY_CAPS = 1,
	CAM_PP_HW_COMMON_BUS_ACQ_CMD,
	CAM_PP_HW_COMMON_BUS_REL_CMD,
	CAM_PP_HW_ACQUIRE_CMD,
	CAM_PP_HW_RELEASE_CMD,
	CAM_PP_HW_READ_CFG_UPD,
	CAM_PP_HW_WRITE_CFG_UPD,
	CAM_PP_HW_PREPARE_CDM_BL,
	CAM_PP_HW_SET_IRQ_CB,
	CAM_PP_HW_PROCESS_IRQ_BH,
	CAM_PP_HW_CLK_CONTROL,
	CAM_PP_HW_BW_VOTE,
};

enum cam_pp_hw_error_type {
	CAM_PP_ERR_TYPE_NONE,
	CAM_PP_ERR_TYPE_CDM_ERROR,
	CAM_PP_ERR_TYPE_HW_VIOLATION,
	CAM_PP_ERR_TYPE_HW_CFG_ERROR,
	CAM_PP_ERR_TYPE_HW_STARVATION,
};

/**
 * struct cam_pp_suddev_dcvs_params : dcvs init information
 * @brief                           : PP subdev specific parameters
 *
 * @max_pending_rt_req            : represents a threshold for pending rt
 *                                  requests that may trigger scaling.
 * @max_pending_nrt_req           : represents a threshold for pending nrt
 *                                  requests that may trigger scaling.
 * @max_pending_srt_req           : represents a threshold for pending srt
 *                                  requests that may trigger scaling.
 * @pending_req_scaling_factor    : pending factor to decide the clk bump up
 * @overclocking_threshold        : over clked threshold value
 * @scaling_type                  : DCVS algo type
 *
 */
struct cam_pp_suddev_dcvs_params {
	uint32_t max_pending_rt_req;
	uint32_t max_pending_nrt_req;
	uint32_t max_pending_srt_req;
	uint32_t pending_req_scaling_factor;
	uint32_t overclocking_threshold;
	uint32_t scaling_type;
};

/**
 * struct cam_pp_subdev_cfg - Camera PP subdevice driver config
 *
 * @name:                    PP subdev name
 * @max_requests_per_stream: Maximum requests per context
 * @dcvs_params:             DCVS initialization parameters for this HW driver
 * @max_supported_streams:   Maximum supported contexts
 * @max_passes_supported:    Maximum number of passes supported by this HW driver
 * @subdev_type:             Determines the subdev type
 * @striping_en:             Determines if striping is enabled for this HW driver
 */
struct cam_pp_subdev_cfg {
	char *name;
	int64_t max_requests_per_stream;
	struct cam_pp_suddev_dcvs_params dcvs_params;
	uint32_t max_supported_streams;
	uint32_t max_passes_supported;
	enum cam_pp_subdev_type type;
	bool striping_en;
};

/**
 * struct cam_pp_hw_frame_done_evt_data
 * @buf_done_data: buf done payload
 * @frame_status: frame status (success/cancel/error)
 */
struct cam_pp_hw_frame_done_evt_data {
	void      *buf_done_data;
	uint32_t   frame_status;
};

/**
 * struct cam_pp_hw_error_evt_data
 *
 * @err_type: type of error (hang/overflow/violation etc.)
 * @req_id: request id on which error was flagged
 */
struct cam_pp_hw_error_evt_data {
	enum cam_pp_hw_error_type err_type;
	uint64_t req_id;
};

/**
 * struct cam_pp_hw_intf_data - PP hw intf data
 *
 * @Brief:    PP hw intf pointer and pid list data
 *
 * @hw_intf:          PP hw intf pointer
 * @num_pid:          Number of pids for given hw
 * @pid:              HW pid values
 * @wait_for_idle:    wait for_idle select
 * @wait_for_wr_done: wait for rup done select
 */
struct cam_pp_hw_intf_data {
	struct cam_hw_intf *hw_intf;
	uint32_t            num_pid;
	uint32_t           *pid;
	uint32_t            wait_for_idle;
	uint32_t            wait_for_rup_done;
};

/**
 * struct cam_pp_hw_capability
 *
 * @version:            Device HW version
 * @num_out_ports:      Output port index SPAN = fls64(valid_out_mask).
 *                      This is the highest valid client index + 1, used to
 *                      size all arrays indexed by (res_type % out_base).
 *                      NOT the count of valid clients; use
 *                      hweight64(valid_out_mask) for that.
 * @out_base:           Output port base definition
 * @valid_out_res_mask: Bitmask of present output clients.  Bit N is set when
 *                      client index N is valid.  Used for per-port validation
 *                      and for counting valid ports via hweight64().
 * @num_in_ports:       Input port index SPAN = fls64(valid_in_mask).
 *                      Same semantics as num_out_ports.
 * @in_base:            Input port base definition
 * @valid_in_res_mask:  Bitmask of present input clients.  Same semantics as
 *                      valid_out_mask.
 */
struct cam_pp_hw_capability {
	uint32_t version;
	uint32_t num_out_ports;
	uint32_t out_base;
	uint64_t valid_out_res_mask;
	uint32_t num_in_ports;
	uint32_t in_base;
	uint64_t valid_in_res_mask;
};


/**
 * TH handler prototype
 */
typedef int (*cam_pp_irq_hw_mgr_th)(void *priv, void *data);

/**
 * struct cam_pp_irq_th_data
 *
 * @hw_type:    Hardware type identifier for the PP module
 * @top_status: Status register value for the top module
 * @rd_status:  Status register value for the read module
 * @wr_status:  Status register value for the write module
 * @cpp_status: Status register value for the CPP module
 * @err_code:   Error code to indicate the type of error
 * @is_err:     Error flag indicating if an error occurred
 */
struct cam_pp_irq_th_data {
	enum cam_pp_hw_type hw_type;
	void  *rd_th_payload;
	void  *wr_th_payload;
	uint32_t top_status;
	uint32_t rd_status;
	uint32_t wr_status;
	uint32_t cpp_status;
	uint32_t err_code;
	uint8_t is_err;
};

/**
 * struct cam_pp_set_irq_cb_args
 *
 * @hw_mgr_th: Callback handler for IRQ events
 * @priv:      Private data pointer passed to the callback
 */
struct cam_pp_set_irq_cb_args {
	cam_pp_irq_hw_mgr_th hw_mgr_th;
	void *priv;
};

/**
 * struct cam_pp_cpas_vote
 *
 * @ahb_vote: AHB vote info
 * @axi_vote: AXI vote info
 * @ahb_vote_valid: If set ahb vote vld
 * @axi_vote_valid: If set axi vote vld
 */
struct cam_pp_cpas_vote {
	struct cam_ahb_vote ahb_vote;
	struct cam_axi_vote axi_vote;
	bool ahb_vote_valid;
	bool axi_vote_valid;
};


/**
 * struct cam_pp_clk_update_cmd - Payload for clk upd command
 *
 * @req_clk_rate: Requested clk rate to HW
 * @clk_disable: If set disable clk
 */
struct cam_pp_clk_update_cmd {
	uint32_t req_clk_rate;
	bool clk_disable;
};

/**
 * struct cam_pp_common_bus_config_update - Common bus config update
 *
 * @bus_ctx_hdl:       Handle to the common bus instance
 * @config_update: Write/Read config update
 */
struct cam_pp_common_bus_config_update {
	uint32_t *bus_ctx_hdl;
	void *config_update;
};

/**
 * struct cam_pp_common_bus_acquire_release - Common bus acquire/release instance
 *
 * @ctx_id:         Context ID acquiring the instance
 * @bus_ctx_hdl:    Handle returned for the given context
 * @read_instance:  Set if it's read instance, write otherwise
 */
struct cam_pp_common_bus_acquire_release {
	uint32_t ctx_id;
	uint32_t *bus_ctx_hdl;
	bool read_instance;
};

/**
 * struct cam_pp_common_bus_port_acquire_release - Common bus port acquire/release
 *
 * @bus_ctx_hdl:  Handle returned for the given context
 * @res_type:     Resource Type
 * @format:       Format
 * @read_port:    Set if it's read port, write otherwise
 */
struct cam_pp_common_bus_port_acquire_release {
	uint32_t *bus_ctx_hdl;
	uint32_t res_type;
	uint32_t format;
	bool read_port;
};


/**
 * cam_cpp_hw_init()
 *
 * @brief:              Initialize the CPP dev intf
 *
 * @pp_hw_intf_data:    Device interface to be populated
 * @hw_idx:             Hardware Index
 */
int cam_cpp_hw_init(struct cam_pp_hw_intf_data **pp_hw_intf_data,
	uint32_t hw_idx);

/**
 * cam_pp_hw_mgr_init()
 *
 * @brief:              Initialize the PP hardware manager. This is the
 *                      entry functinon for the PP HW manager.
 *
 * @dev_cfg:            Device specific config pertaining to this hw_mgr
 * @of_node:            Device node to determine HW instances
 * @hw_mgr_intf:        Hardware manager object returned (o/p)
 * @pp_hw_mgr:          PP HW mgr that is initialized for a given subdevice (o/p)
 * @iommu_hdl:          Iommu handle to be returned (o/p)
 */
int cam_pp_hw_mgr_init(const struct cam_pp_subdev_cfg *dev_cfg,
	struct device_node *of_node, struct cam_hw_mgr_intf *hw_mgr_intf,
	void **pp_hw_mgr, int *iommu_hdl);

/**
 * cam_pp_hw_mgr_deinit()
 *
 * @brief:              Deinitialize the PP hardware manager. This is the
 *                      exit functinon for the PP HW manager.
 *
 * @hw_mgr:             HW mgr to deinit
 */
void cam_pp_hw_mgr_deinit(void *pp_hw_mgr);

#endif /* _CAM_PP_HW_MGR_INTF_H_ */
