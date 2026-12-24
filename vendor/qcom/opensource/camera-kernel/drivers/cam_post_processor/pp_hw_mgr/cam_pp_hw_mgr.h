/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 */

#ifndef _CAM_PP_HW_MGR_H_
#define _CAM_PP_HW_MGR_H_

#include <linux/types.h>
#include <linux/completion.h>
#include "cam_pp_hw_mgr_intf.h"
#include "cam_pp_packet_builder.h"
#include "cam_cpas_api.h"

#define CAM_PP_HW_MGR_NAME_LMT        256
#define CAM_PP_WORKER_NUM_TASK_MAX     50
#define CAM_PP_WORKER_NUM_TASK_MIN     10

#define CAM_PP_REQUEST_WORK_TYPE  1
#define CAM_PP_IRQ_BH_WORK_TYPE   2
#define CAM_PP_RESULT_WORK_TYPE   3
#define CAM_PP_TIMER_WORK_TYPE    4

#define CAM_PP_CTX_STATE_UNINIT    0x1
#define CAM_PP_CTX_STATE_ACQUIRED  0x2
#define CAM_PP_CTX_STATE_RELEASE   0x3

/* Stream request estimated timeouts in ms */
#define CAM_PP_REQ_RT_TIMEOUT      200
#define CAM_PP_REQ_SRT_TIMEOUT     300
#define CAM_PP_REQ_NRT_TIMEOUT     400
#define CAM_PP_DEV_IDLE_TIMEOUT    500

/*
 * The post processor driver supports only CAM_AXI_PATH_DATA_ALL
 * Only two vote types are expected: DATA_ALL (write) and DATA_ALL (read)
 */
#define CAM_PP_MAX_PER_PATH_VOTES  2

#define CAM_PP_IO_CFG_PORT_ID_MASK   0xFFFFFFF
#define CAM_PP_IO_CFG_PASS_IDX_SHIFT 28

#define CAM_PP_HW_MGR_REQUEUE_REQ_TIMEOUT msecs_to_jiffies(100)

enum cam_pp_hw_mgr_req_states {
	CAM_PP_REQ_INVALID_STATE,
	CAM_PP_REQ_PREPARED_STATE,
	CAM_PP_REQ_APPLIED_STATE,
	CAM_PP_REQ_REAPPLIED_STATE,
	CAM_PP_REQ_SERVICED_STATE,
};

/**
 * struct cam_pp_irq_bh_work_data
 *
 * @type:       Task Type
 * @th_payload: TH payload
 */
struct cam_pp_irq_bh_work_data {
	uint32_t type;
	struct cam_pp_irq_th_data th_payload;
};

/**
 * struct cam_pp_request_work_data
 *
 * @type:   Task Type
 * @data:   Private data
 * @req_id: Request Id
 */
struct cam_pp_request_work_data {
	uint32_t type;
	void *data;
	int64_t req_id;
};

/**
 * struct cam_pp_idle_monitor_work_data
 *
 * @type: Task type
 * @data: Private data
 */
struct cam_pp_idle_monitor_work_data {
	uint32_t type;
	void *data;
};

/**
 * struct cam_pp_dev_clk_bw_info
 *
 * @hw_type:                 Post process default, or other
 * @accum_base_clk:          Accumulated base clock required
 * @running_clk:             Current running clock of hadrware
 * @prev_clk:                Previous running clock of hardware
 * @threshold:               Threshold for overclk count
 * @over_clked:              Set if over clocked
 * @num_paths:               Number of AXI vote paths
 * @axi_path:                Current per path bw vote info
 * @watch_dog:               watchdog timer handle
 * @watch_dog_reset_counter: Counter for watch dog reset
 * @timeout_cb_data:         private cb data to be used when device times out
 */
struct cam_pp_dev_clk_bw_info {
	enum cam_pp_hw_type hw_type;
	uint32_t accum_base_clk;
	uint32_t running_clk;
	uint32_t prev_running_clk;
	uint32_t num_paths;
	struct cam_cpas_axi_per_path_bw_vote axi_path[CAM_PP_MAX_PER_PATH_VOTES];
	struct cam_req_mgr_timer *watch_dog;
	uint32_t watch_dog_reset_counter;
	void *timeout_cb_data;
};

/**
 * struct cam_pp_ctx_clk_bw_info
 *
 * @ctx_base_clk:      Base clock contribution from this stream
 * @ctx_curr_fc:       Frame cycle contribution from this stream
 * @max_dev_clk_rate:  Max clk rate for the device associated with this stream
 * @num_paths:         Number of valid AXI paths
 * @axi_path:          ctx based per path bw vote
 * @bw_included:       Whether bw of this context is included in overall voting
 */
struct cam_pp_ctx_clk_bw_info {
	uint32_t ctx_base_clk;
	uint32_t ctx_curr_fc;
	uint64_t max_dev_clk_rate;
	uint32_t num_paths;
	struct cam_cpas_axi_per_path_bw_vote axi_path[CAM_PP_MAX_PER_PATH_VOTES];
	bool bw_included;
};

/*
 * struct cam_pp_generic_blob_info
 *
 * @prepare: Payload for prepare command
 * @pp_req:  Req placehold data struct associated with the blob
 */
struct cam_pp_generic_blob_info {
	struct cam_hw_prepare_update_args *prepare;
	struct cam_pp_hw_mgr_ctx_request *pp_req;
};

/*
 * struct cam_pp_hw_mgr_req_hangdump
 *
 * @mem_handle: Mem handle
 * @offset:     Cmd buffer offset
 * @len:        length of the hangdump buffer
 * @is_valid:   If set hangdump buf for this req has been
 *              populated
 */
struct cam_pp_hw_mgr_req_hangdump {
	int32_t mem_handle;
	uint32_t offset;
	size_t len;
	bool is_valid;
};

/**
 * struct cam_pp_hw_mgr_clk_bw_update
 *
 * Consolidated structure from UAPI & capping number of paths
 */
struct cam_pp_hw_mgr_clk_bw_update {
	uint64_t budget_ns;
	uint32_t frame_cycles;
	uint32_t rt_flag;
	uint32_t num_paths;
	struct cam_cpas_axi_per_path_bw_vote axi_path[
		CAM_PP_MAX_PER_PATH_VOTES];
};

/**
 * struct cam_pp_hw_mgr_request
 *
 * @list:              List head for linking this req to different lists
 * @request_id:        Request Id
 * @list_entry_idx:    Index in the ctx req list
 * @state:             Request state
 * @submit_timestamp:  Submit timestamp to hw
 * @batch_size:        Number of frames in the batch
 * @num_passes:        Number of passes per frame
 * @num_stripes:       Number of stripes per pass
 * @setting_chk_mask:  Mask to check for different cmd buf
 *                     settings (batch/frame/pass etc)
 * @kmd_cmd_buf_info:  KMD cmd buffer info
 * @cdm_cmd:           CDM cmd placeholder
 * @hangdump_buf:      Hangdump buffer
 * @rd_io_mask:        Represent which read clients have been provided a buffer
 *                     using a bitmask
 * @wr_io_mask:        Represent which read clients have been provided a buffer
 *                     using a bitmask
 * @wr_io_cfg:         Write IO config associated with this request
 * @rd_io_cfg:         Read IO config associated with this request
 * @merged_ip_fence:   Merged input fence if any associated with this request
 * @config_meta:       Primary config meta cmd buffer associated with this request
 * @packet:            Packet data structure for presil infra
 * @clk_bw_update:     Clock & BW update for this request
 */
struct cam_pp_hw_mgr_ctx_request {
	struct list_head list;
	uint64_t request_id;
	uint8_t list_entry_idx;
	enum cam_pp_hw_mgr_req_states state;
	struct timespec64 submit_timestamp;
	uint8_t batch_size;
	uint8_t num_passes;
	uint8_t *num_stripes;
	uint8_t setting_chk_mask[CAM_PP_MAX_BATCH_SIZE];
	struct cam_kmd_buf_info kmd_cmd_buf_info;
	struct cam_cdm_bl_request *cdm_cmd;
	struct cam_pp_hw_mgr_req_hangdump hangdump_buf;
	uint8_t rd_io_mask;
	uint8_t wr_io_mask;
	struct cam_pp_hw_io_config *wr_io_cfg;
	struct cam_pp_hw_io_config *rd_io_cfg;
	int merged_ip_fence;
	struct cam_pp_config_meta *config_meta;
	void *packet;
	struct cam_pp_hw_mgr_clk_bw_update clk_bw_update;
};

/**
 * struct cam_pp_ctx_acquire_data
 *
 * @nrt_stripes_arb: Number of stripes for arbitration for nrt stream
 * @stream_mode:     Secure/Non-Secure
 * @batch_size:      Number of frames in the batch
 * @feature_flag:    Feature bitmask flag to indicate different properties
 */
struct cam_pp_ctx_acquire_data {
	uint32_t nrt_stripes_arb;
	uint32_t stream_mode;
	uint32_t batch_size;
	uint32_t feature_flag;
};

/**
 * struct cam_pp_hw_ctx_data
 *
 * @ctx_id:                  ID associated with this stream/ctx
 * @ctx_state:               State of the ctx - acquired/inactive etc.
 * @requeue_in_progress:     Requeue in progress
 * @requeue_complete:        Completion variable to confirm requeue is done
 * @active_req_list:         List of requests submitted to HW
 * @last_flush_req:          Last flushed request in this stream
 * @last_applied_req:        Last applied request in this stream
 * @last_req_received_time:  Time of the last received request
 * @stream_type:             RT/NRT/SRT etc.
 * @last_flush_req:          Last request that was flushed for this stream
 * @context_priv:            Private data associated with core context
 * @hw_mgr_priv:             Private data associated with the HW manager
 * @ctx_id_string:           Stream/context name
 * @num_in_res:              Number of input resources
 * @in_res:                  Info on input resources acquired for this stream
 * @num_out_res:             Number of output resources
 * @out_res:                 Info on output resources acquired for this stream
 * @ctxt_event_cb:           Event callback for core context
 * @device_info:             Device info associated with this context
 * @watch_dog:               Watchdog context timer
 * @watch_dog_reset_counter: Watchdog reset counter
 * @frame_timeout:           Frame timeout value computed based on stream type
 * @bitmap:                  Bitmap to find free request slot
 * @bits:                    Size of bitmap
 * @cdm_handle:              Handle associated with the acquired CDM
 * @bus_wr_hdl:              Handle associated with the acquired write engine instance
 * @bus_rd_hdl:              Handle associated with the acquired read engine instance
 * @cdm_ops:                 CDM-specific operations obtained post-acquire
 * @ctx_clk_info:            Clock info for this stream/context
 * @acq_inputs:              Specific acquire parameters
 * @src_tbl:                 Unique buffer handle table for source buffers to
 *                           accelerate patching process
 * @dst_tbl:                 Unique buffer handle table for destination buffers to
 *                           accelerate patching process
 * @req_list:                Request list maintained for this stream/context
 */
struct cam_pp_hw_ctx_data {
	int ctx_id;
	int ctx_state;
	atomic_t requeue_in_progress;
	struct completion requeue_complete;
	struct list_head active_req_list;
	uint64_t last_flush_req;
	uint64_t last_applied_req;
	ktime_t last_req_received_time;
	uint32_t stream_type;
	void *context_priv;
	void *hw_mgr_priv;
	char ctx_id_string[128];
	uint32_t num_in_res;
	struct cam_pp_in_res_info *in_res;
	uint32_t num_out_res;
	struct cam_pp_out_res_info *out_res;
	cam_hw_event_cb_func ctxt_event_cb;
	struct cam_pp_hw_device_info *device_info;
	struct cam_req_mgr_timer *watch_dog;
	uint32_t watch_dog_reset_counter;
	uint64_t frame_timeout;
	void *bitmap;
	size_t bits;
	int32_t cdm_handle;
	uint32_t *bus_wr_hdl;
	uint32_t *bus_rd_hdl;
	struct cam_cdm_utils_ops *cdm_ops;
	struct cam_pp_ctx_clk_bw_info ctx_clk_bw_info;
	struct cam_pp_ctx_acquire_data acq_inputs;
	struct cam_patch_unique_buf_tbl *src_tbl;
	struct cam_patch_unique_buf_tbl *dst_tbl;
	struct cam_pp_hw_mgr_ctx_request **req_list;
};

/**
 * struct cam_pp_hw_device_info
 *
 * @num_devices:          Number of instances of this specific device type
 * @active_dev_ctx_count: Number of streams actively using this devices
 * @dcvs_dev_hdl:         Device handle for common DCVS util
 * @hw_dev_type:          Type of device
 * @caps:                 HW Capability of this device
 * @dev_intf:             Interface to device hardware layer
 * @cdm_reg_map:          CDM reg map to be used for this device
 * @dev_clk_bw_info:      Clock/BW info for the device
 */
struct cam_pp_hw_device_info {
	uint32_t num_devices;
	uint32_t active_ctx_dev_count;
	int32_t dcvs_dev_hdl;
	enum cam_pp_hw_type hw_dev_type;
	struct cam_pp_hw_capability caps;
	struct cam_pp_hw_intf_data **dev_intf;
	struct cam_soc_reg_map **cdm_reg_map;
	struct cam_pp_dev_clk_bw_info *dev_clk_bw_info;
};

/**
 * struct cam_pp_hw_mgr - PP HW manager data structure
 *
 * @device_cfg:           Device driver specific configuration related to this HW manager
 * @open_cnt:             Number of times the driver has been opened
 * @active_ctx_cnt:       Number of active streams currently
 * @dentry:               Debugfs entry
 * @hw_capability_mask:   HW cap mask
 * @device_info:          Device info for all devices handled by this HW mgr
 * @hw_mgr_mutex:         Mutex lock
 * @ctx_mutex:            Array of context mutexes
 * @hw_mgr_lock:          Spin lock for HW mgr
 * @pp_iommu_hdl:         PP device iommu handles
 * @pp_cdm_iommu_hdl:     PP cdm iommu handles
 * @ctx_data:             Array of ctx datas
 * @request_worker:       Request processing worker
 * @result_worker:        Result processing worker
 * @idle_monitor_worker:  IDLE monitoring
 * @irq_bh_worker:        BH worker
 * @request_work:         Work associated with request worker
 * @idle_monitor_work:    Work associated with idle_monitor_work worker
 * @irq_bh_work:          Work associated with irq_bh_work worker
 * @free_bh_payload_list: Free BH payload list
 */
struct cam_pp_hw_mgr {
	/* HW Manager caps */
	const struct cam_pp_subdev_cfg *device_cfg;

	/* Counters */
	int32_t open_cnt;
	uint32_t active_ctx_cnt;

	/* Debug related */
	struct dentry *dentry;

	/* Devices handled by this hw_mgr */
	uint32_t hw_capability_mask;
	struct cam_pp_hw_device_info device_info[CAM_PP_HW_TYPE_MAX];

	/* Locks */
	struct mutex hw_mgr_mutex;
	struct mutex *ctx_mutex;
	spinlock_t hw_mgr_lock;

	/* Memory handles */
	struct cam_iommu_handle pp_iommu_hdl;
	struct cam_iommu_handle pp_cdm_iommu_hdl;

	/* Stream info */
	struct cam_pp_hw_ctx_data **ctx_data;

	/* Workq info */
	void *request_worker;
	void *result_worker;
	void *idle_monitor_worker;
	void *irq_bh_worker;
	struct cam_pp_request_work_data *request_work;
	struct cam_pp_idle_monitor_work_data *idle_monitor_work;
	struct cam_pp_irq_bh_work_data *irq_bh_work;

	/* List to hold bh payloads */
	struct list_head free_bh_payload_list;
};

/**
 * struct cam_pp_hw_ctx_info
 *
 * @ctx_id:    Index of ctx data in active ctx list
 * @hw_mgr:    HW MGR of the context
 * @ctx_data:  Point to the exact ctx data
 * @need_lock: Indicate whether it's needed to acquire ctx mutex
 */
struct cam_pp_hw_ctx_info {
	uint32_t ctx_id;
	struct cam_pp_hw_mgr *hw_mgr;
	struct cam_pp_hw_ctx_data *ctx_data;
	bool need_lock;
};
#endif /* _CAM_PP_HW_MGR_H_ */
