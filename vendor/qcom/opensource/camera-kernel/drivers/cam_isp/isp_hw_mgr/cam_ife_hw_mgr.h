/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (c) 2017-2021, The Linux Foundation. All rights reserved.
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 */

#ifndef _CAM_IFE_HW_MGR_H_
#define _CAM_IFE_HW_MGR_H_

#include <linux/completion.h>
#include <linux/time.h>
#include "cam_isp_hw_mgr.h"
#include "cam_vfe_hw_intf.h"
#include "cam_ife_csid_hw_intf.h"
#include "cam_cdm_intf_api.h"
#include "cam_cpas_api.h"

/*
 * enum cam_ife_ctx_err_stream_type - Gives the stream type on fatal error. To mimic
 *                                    hw arrangements where fatal error on one sensor
 *                                    stream affects all other active sensor streams,
 *                                    this enum will be used to mark the streams as
 *                                    faulting or non-faulting, based on the origin
 *                                    stream of the fatal error in HW.
 * CAM_IFE_CTX_ERR_STREAM_FAULTING: IFE ctx/stream which is primarily faulting
 * CAM_IFE_CTX_ERR_STREAM_NON_FAULTING: IFE ctx/stream which is non-faulting
 */
enum cam_ife_ctx_err_stream_type {
	CAM_IFE_CTX_ERR_STREAM_NONE,
	CAM_IFE_CTX_ERR_STREAM_FAULTING,
	CAM_IFE_CTX_ERR_STREAM_NON_FAULTING,
};

/*
 * enum cam_ife_ctx_master_type - HW master type
 * CAM_IFE_CTX_TYPE_NONE: IFE ctx/stream directly connected to CSID
 * CAM_IFE_CTX_TYPE_CUSTOM: IFE ctx/stream connected to custom HW
 * CAM_IFE_CTX_TYPE_SFE: IFE ctx/stream connected to SFE
 */
enum cam_ife_ctx_master_type {
	CAM_IFE_CTX_TYPE_NONE,
	CAM_IFE_CTX_TYPE_CUSTOM,
	CAM_IFE_CTX_TYPE_SFE,
	CAM_IFE_CTX_TYPE_MAX,
};

/* IFE resource constants */
#define CAM_IFE_HW_IN_RES_MAX                 (CAM_ISP_IFE_IN_RES_MAX & 0xFF)
#define CAM_IFE_HW_RES_POOL_MAX               64
#define CAM_IFE_HW_STREAM_GRP_RES_POOL_MAX    32

/* IFE_HW_MGR ctx config */
#define CAM_IFE_CTX_CFG_FRAME_HEADER_TS   BIT(0)
#define CAM_IFE_CTX_CFG_SW_SYNC_ON        BIT(1)
#define CAM_IFE_CTX_CFG_DYNAMIC_SWITCH_ON BIT(2)

/* Maximum set for irq injection*/
#define MAX_INJECT_SET 10

/* IFE CSID non recovery errors */
#define CAM_ISP_NON_RECOVERABLE_CSID_ERRORS                  \
	(CAM_ISP_HW_ERROR_CSID_LANE_FIFO_OVERFLOW        |   \
	 CAM_ISP_HW_ERROR_CSID_PKT_HDR_CORRUPTED         |   \
	 CAM_ISP_HW_ERROR_CSID_MISSING_PKT_HDR_DATA      |   \
	 CAM_ISP_HW_ERROR_CSID_FATAL                     |   \
	 CAM_ISP_HW_ERROR_CSID_UNBOUNDED_FRAME           |   \
	 CAM_ISP_HW_ERROR_CSID_MISSING_EOT               |   \
	 CAM_ISP_HW_ERROR_CSID_ILLEGAL_DT_SWITCH         |   \
	 CAM_ISP_HW_ERROR_CSID_ILLEGAL_PROGRAMMING       |   \
	 CAM_ISP_HW_ERROR_CSID_CPHY_EPD_HDR_ALIGNMENT    |   \
	 CAM_ISP_HW_ERROR_CSID_LANE_WORD_COUNT_MISMATCH  |   \
	 CAM_ISP_HW_ERROR_CSID_FLL_ILLEGAL_PROGRAMMING)

/* IFE CSID recovery errors */
#define CAM_ISP_RECOVERABLE_CSID_ERRORS              \
	(CAM_ISP_HW_ERROR_CSID_SENSOR_SWITCH_ERROR   |   \
	 CAM_ISP_HW_ERROR_CSID_SENSOR_FRAME_DROP     |   \
	 CAM_ISP_HW_ERROR_CSID_PKT_PAYLOAD_CORRUPTED)

/* Maximum DRV request depth */
#define MAX_DRV_REQUEST_DEPTH  8

/* Trigger single out of sync debugfs */
#define CAM_IFE_CTX_TRIGGER_SINGLE_OUT_OF_SYNC_CFG 1

#define CAM_IFE_HW_ERR_NAME_LEN 32

/* Num of entries for debug reg dump*/
#define CAM_IFE_REG_READ_EVT_MAX_NUM 20

/*enum for kernel reg dump events*/
enum  cam_ife_debug_reg_rd_wr_event {
	CAM_IFE_REG_RD_WR_EVENT_INVALID = -1,
	CAM_IFE_REG_RD_WR_EVENT_SOF = 0,
	CAM_IFE_REG_RD_WR_EVENT_RUP = 1,
	CAM_IFE_REG_RD_WR_EVENT_EPOCH = 2,
	CAM_IFE_REG_RD_WR_EVENT_EOF = 3,
	CAM_IFE_REG_RD_WR_EVENT_BUF_DONE = 4,
	CAM_IFE_REG_RD_WR_EVENT_STREAM_ON = 5,
	CAM_IFE_REG_RD_WR_EVENT_STREAM_OFF = 6,
	CAM_IFE_REG_RD_WR_EVENT_APPLY = 7,
	CAM_IFE_REG_RD_WR_EVENT_ERROR = 8,
};

/**
 * struct cam_ife_hw_debug_reg_dump - Placeholder for register dump
 * mask:  Debugfs based value.
 * index: Keep track of number of masks set.
 */

struct cam_isp_reg_read_evt_param {
	uint64_t mask[CAM_IFE_REG_READ_EVT_MAX_NUM];
	int      index;
};

/**
 * struct cam_ife_hw_mgr_debug - contain the debug information
 *
 * @dentry:                      Debugfs entry
 * @csid_debug:                  csid debug information
 * @rx_capture_debug:            rx capture debug info
 * @enable_recovery:             enable recovery
 * @camif_debug:                 camif debug info
 * @enable_csid_recovery:        enable csid recovery
 * @sfe_debug:                   sfe debug config
 * @sfe_sensor_diag_cfg:         sfe sensor diag config
 * @csid_test_bus:               csid test bus config
 * @sfe_cache_debug:             sfe cache debug info
 * @perf_cnt_res_id:             res_id for WM on which perf cnt is enabled
 * @ife_perf_counter_val:        ife perf counter values
 * @sfe_perf_counter_val:        sfe perf counter values
 * @csid_domain_id_value:        Value of domain id to set on CSID
 * @csid_out_of_sync_simul:      Controls out of sync simulation
 * @ife_bus_wr_perf_counter_val: ife bus wr perf counter values
 * @sfe_bus_wr_perf_counter_val: sfe bus wr perf counter values
 * @csid_perf_cnt_res_id:        res_id of csid res for which perf cnt is enabled
 * @csid_perf_counter_val0:      csid perf counter values for cfg0
 * @csid_perf_counter_val1:      csid perf counter values for cfg1
 * @force_acq_csid               Acquire specific csid
 * @enable_req_dump:             Enable request dump on HW errors
 * @per_req_reg_dump:            Enable per request reg dump
 * @disable_ubwc_comp:           Disable UBWC compression
 * @disable_ife_mmu_prefetch:    Disable MMU prefetch for IFE bus WR
 * @enable_ife_frame_irqs:       Enable Frame timing IRQs for IFE/MCTFE
 * @rx_capture_debug_set:        If rx capture debug is set by user
 * @disable_isp_drv:             Disable ISP DRV config
 * @enable_presil_reg_dump:      Enable per req regdump in presil
 * @enable_cdm_cmd_check:        Enable invalid command check in cmd_buf
 * @enable_csid_set_domain_id:   Enable CSID force set per path domain id
 * @per_req_wait_cdm:            Enable per req wait cdm
 * @enable_cdr_sweep_debug:      Enable sending some CSID reg values as part
 *                               of CSIPHY CDR tuning
 * @is_csid_perf_cnt_enabled:    Flag to indicate if csid perf counter debug is enabled
 * @use_last_consumed_addr:      Use last consumed addr scheme to verify buf dones
 * @ignore_skip_reg_dump:        Flag to ignore skip regdump data
 * @csid_sa_mode:                CSID sensor analyzer mode, CONTINUOUS/PROFILE/PROFILE_CONTINUOUS
 * @sa_profile_count:            The profile frame count for sensor analyzer PROFILE_CONTINUOUS mode
 * @csid_sa_line_offset_cnt:     Line offset count value for analyzer profile mode
 */
struct cam_ife_hw_mgr_debug {
	struct dentry  *dentry;
	uint64_t       csid_debug;
	uint32_t       rx_capture_debug;
	uint32_t       enable_recovery;
	uint64_t       camif_debug;
	uint32_t       enable_csid_recovery;
	uint32_t       sfe_debug;
	uint32_t       sfe_sensor_diag_cfg;
	uint32_t       csid_test_bus;
	uint32_t       sfe_cache_debug[CAM_SFE_HW_NUM_MAX];
	uint32_t       perf_cnt_res_id;
	uint32_t      *ife_perf_counter_val;
	uint32_t      *sfe_perf_counter_val;
	uint32_t       csid_domain_id_value;
	uint32_t       csid_out_of_sync_simul;
	uint32_t      *ife_bus_wr_perf_counter_val;
	uint32_t      *sfe_bus_wr_perf_counter_val;
	uint32_t       csid_perf_cnt_res_id;
	uint32_t      *csid_perf_counter_val0;
	uint32_t      *csid_perf_counter_val1;
	uint32_t       force_acq_csid;
	bool           enable_req_dump;
	bool           per_req_reg_dump;
	bool           disable_ubwc_comp;
	bool           disable_ife_mmu_prefetch;
	bool           enable_ife_frame_irqs;
	bool           rx_capture_debug_set;
	bool           disable_isp_drv;
	bool           enable_presil_reg_dump;
	bool           enable_cdm_cmd_check;
	bool           enable_csid_set_domain_id;
	bool           per_req_wait_cdm;
	bool           enable_cdr_sweep_debug;
	bool           enable_sfe_wr_perf_cntr;
	bool           is_csid_perf_cnt_enabled;
	bool           use_last_consumed_addr;
	bool           ignore_skip_reg_dump;
	uint32_t       csid_sa_mode;
	uint32_t       sa_profile_count;
	uint32_t       csid_sa_line_offset_cnt;
};

/**
 * struct cam_ife_hw_mgr_ctx_pf_info - pf buf info
 *
 * @out_port_id: Out port id
 * @mid: MID value
 */
struct cam_ife_hw_mgr_ctx_pf_info {
	uint32_t       out_port_id;
	uint32_t       mid;
};

/**
 * struct cam_ife_sfe_scratch_buf_info - Scratch buf info
 *
 * @width: Width in pixels
 * @height: Height in pixels
 * @stride: Stride in pixels
 * @slice_height: Height in lines
 * @io_addr: Buffer address
 * @res_id: Resource type
 * @offset: Buffer offset
 * @config_done: To indicate if RDIx received scratch cfg
 * @is_secure: secure scratch buffer
 */
struct cam_ife_sfe_scratch_buf_info {
	uint32_t   width;
	uint32_t   height;
	uint32_t   stride;
	uint32_t   slice_height;
	dma_addr_t io_addr;
	uint32_t   res_id;
	uint32_t   offset;
	bool       config_done;
	bool       is_secure;
};

/**
 * struct cam_sfe_scratch_buf_cfg - Scratch buf info
 *
 * @num_configs: Total Number of scratch buffers provided
 * @streamon_buf_mask: Mask to indicate which ports have received buffer
 *                     from userspace, apply scratch for other ports
 * @updated_num_exp: Current num of exposures
 * @buf_info: Info on each of the buffers
 * @skip_scratch_cfg_streamon: Determine if scratch cfg needs to be programmed at stream on
 *
 */
struct cam_sfe_scratch_buf_cfg {
	uint32_t                            num_config;
	uint32_t                            streamon_buf_mask;
	uint32_t                            updated_num_exp;
	struct cam_ife_sfe_scratch_buf_info buf_info[
		CAM_SFE_FE_RDI_NUM_MAX];
	bool                                skip_scratch_cfg_streamon;
};

/**
 * struct cam_ife_scratch_buf_cfg - Scratch buf info
 *
 * @num_config: Total Number of scratch buffers provided
 * @streamon_buf_mask: Mask to indicate which ports have received buffer
 *                     from userspace, apply scratch for other ports
 * @buf_info: Info on each of the buffers
 * @skip_scratch_cfg_streamon: Determine if scratch cfg needs to be programmed at stream on
 *
 */
struct cam_ife_scratch_buf_cfg {
	uint32_t                            num_config;
	uint32_t                            streamon_buf_mask;
	struct cam_ife_sfe_scratch_buf_info buf_info[
		CAM_IFE_SCRATCH_NUM_MAX];
	bool                                skip_scratch_cfg_streamon;
};


/**
 * struct cam_ife_hw_mgr_ctx_scratch_buf_info - Scratch buffer info
 *
 * @sfe_scratch_config:        Scratch buffer config if any for SFE ports
 * @ife_scratch_config:        Scratch buffer config if any for IFE ports
 * @num_fetches:               Indicate number of SFE fetches for this stream
 */
struct cam_ife_hw_mgr_ctx_scratch_buf_info {
	struct cam_sfe_scratch_buf_cfg *sfe_scratch_config;
	struct cam_ife_scratch_buf_cfg *ife_scratch_config;
	uint32_t                        num_fetches;
};

/**
 * struct cam_ife_hw_mgr_ctx_flags - IFE HW mgr ctx flags
 *
 * @ctx_in_use:            Flag to tell whether context is active
 * @init_done:             Indicate whether init hw is done
 * @is_fe_enabled:         Indicate whether fetch engine\read path is enabled
 * @is_dual:               Indicate whether context is in dual VFE mode
 * @is_offline:            Indicate whether context is for offline IFE
 * @dsp_enabled:           Indicate whether dsp is enabled in this context
 * @internal_cdm:          Indicate whether context uses internal CDM
 * @pf_mid_found:          In page fault, mid found for this ctx.
 * @need_csid_top_cfg:     Flag to indicate if CSID top cfg is needed.
 * @is_rdi_only_context:   Flag to specify the context has only rdi resource
 * @is_lite_context:       Flag to specify the context has only uses lite
 *                         resources
 * @is_sfe_shdr:           Indicate if stream is for SFE sHDR
 * @is_sfe_fs:             Indicate if stream is for inline SFE FS
 * @dump_on_flush:         Set if reg dump triggered on flush
 * @dump_on_error:         Set if reg dump triggered on error
 * @custom_aeb_mode:       Set if custom AEB stream
 * @rdi_lcr_en:            To indicate if RDI LCR is enabled
 * @sys_cache_usage:       Per context sys cache usage
 *                         The corresponding index will be set
 *                         for the cache type
 * @rdi_pd_context:        Flag to specify the context has
 *                         only rdi and PD resource without PIX port.
 * @dynamic_drv_supported: Indicate if the dynamic drv is supported
 * @skip_reg_dump_buf_put: Set if put_cpu_buf for reg dump buf is already called
 * @is_hw_ctx_acq:         If acquire for ife ctx is having hw ctx acquired
 * @per_port_en:           Indicates if per port feature is enabled or not
 * @hwfence_en:            Set if HW fence is enabled
 *
 */
struct cam_ife_hw_mgr_ctx_flags {
	bool   ctx_in_use;
	bool   init_done;
	bool   is_fe_enabled;
	bool   is_dual;
	bool   is_offline;
	bool   dsp_enabled;
	bool   internal_cdm;
	bool   pf_mid_found;
	bool   need_csid_top_cfg;
	bool   is_rdi_only_context;
	bool   is_lite_context;
	bool   is_sfe_shdr;
	bool   is_sfe_fs;
	bool   dump_on_flush;
	bool   dump_on_error;
	bool   is_aeb_mode;
	bool   rdi_lcr_en;
	bool   sys_cache_usage[CAM_LLCC_LARGE_4 + 1];
	bool   rdi_pd_context;
	bool   dynamic_drv_supported;
	bool   skip_reg_dump_buf_put;
	bool   is_hw_ctx_acq;
	bool   per_port_en;
	bool   hwfence_en;
};

/**
 * struct cam_ife_cdm_user_data - IFE HW user data with CDM
 *
 * @prepare:                   hw_update_data
 * @request_id:                Request id
 */
struct cam_ife_cdm_user_data {
	struct cam_isp_prepare_hw_update_data    *hw_update_data;
	uint64_t                                  request_id;
};

/**
 * struct cam_isp_context_comp_record:
 *
 * @brief:              Structure record the res id reserved on a comp group
 *
 * @num_res:            Number of valid resource IDs in this record
 * @res_id:             Resource IDs to report buf dones
 * @hw_ctxt_id:         Hw ctxt id corresponding to the res_id entry
 *
 */
struct cam_isp_context_comp_record {
	uint32_t num_res;
	uint32_t res_id[CAM_NUM_OUT_PER_COMP_IRQ_MAX];
	uint32_t hw_ctxt_id[CAM_NUM_OUT_PER_COMP_IRQ_MAX];
};

/**
 * struct cam_isp_comp_record_query:
 *
 * @brief:              Structure record the bus comp group pointer information
 *
 * @vfe_bus_comp_grp:   Vfe bus comp group pointer
 * @vfe_bus_comp_grp:   Sfe bus comp group pointer
 *
 */
struct cam_isp_comp_record_query {
	struct cam_isp_context_comp_record        *vfe_bus_comp_grp;
	struct cam_isp_context_comp_record        *sfe_bus_comp_grp;
};

/**
 * struct cam_cmd_buf_desc_addr_len
 *
 * brief:                       structure to store cpu addr and size of
 *                              reg dump descriptors
 * @cpu_addr:                   cpu addr of buffer
 * @size:                       size of the buffer
 */

struct cam_cmd_buf_desc_addr_len {
	uintptr_t cpu_addr;
	size_t    buf_size;
};

/**
 * struct cam_ife_virtual_rdi_mapping - mapping table between UMD and KMD RDI resources
 *
 * @rdi_path_count           : indicates how many rdi paths are acquired for this sensor
 * @virtual_rdi              : requested virtual RDI port by UMD
 * @acquired_rdi             : acquired RDI port by KMD
 */
struct cam_ife_virtual_rdi_mapping {
	uint32_t   rdi_path_count;
	uint32_t   virtual_rdi[CAM_ISP_STREAM_CFG_MAX];
	uint32_t   acquired_rdi[CAM_ISP_STREAM_CFG_MAX];
};

/**
 * struct cam_ife_hw_mgr_ctx - IFE HW manager Context object
 *
 * @list:                   used by the ctx list.
 * @common:                 common acquired context data
 * @res_list_csid:          CSID resource list
 * @res_list_ife_src:       IFE input resource list
 * @res_list_sfe_src        SFE input resource list
 * @res_list_ife_in_rd      IFE/SFE input resource list for read path
 * @free_res_list:          Free resources list for the branch node
 * @res_pool:               memory storage for the free resource list
 * @config_done_complete    indicator for configuration complete
 * @ts                      captured timestamp when the ctx is acquired
 * @cdm_done_tai_ts:        CDM callback done TAI timestamp
 * @cdm_done_boot_ts:       CDM callback done boot timestamp
 * @drv_info:                Array to include the per request drv info
 * @hw_mgr:                 IFE hw mgr which owns this context
 * @res_list_ife_out:       IFE output resoruces array
 * @res_list_sfe_out:       SFE output resources array
 * @vfe_out_map:            Map for VFE out ports
 * @sfe_out_map:            Map for SFE out ports
 * @cdm_ops                 cdm util operation pointer for building
 *                          cdm commands
 * @cdm_cmd                 cdm base and length request pointer
 * @buf_done_controller     Buf done controller.
 * @mc_comp_buf_done_controller: Buf done controller for hw context composite buf dones
 * @vfe_bus_comp_grp:       VFE composite group placeholder
 * @sfe_bus_comp_grp:       SFE composite group placeholder
 * @src_tbl:                Unique buf handle table for src buffers to accelerate patching process
 * @dst_tbl:                Unique buf handle table for dst buffers to accelerate patching process
 * @last_cdm_done_req:      Last cdm done request
 * @applied_req_id:         Last request id to be applied
 * @recovery_req_id:        The request id on which overflow recovery happens
 * @scratch_buf_info        Scratch buf [SFE/IFE] info pertaining to this stream
 * @irq_status0_mask:       irq_status0_mask for the context
 * @irq_status1_mask:       irq_status1_mask for the context
 * @base                    device base index array contain the all IFE HW
 *                          instance associated with this context.
 * @sof_cnt                 sof count value per core, used for dual VFE
 * @epoch_cnt               epoch count value per core, used for dual VFE
 * @eof_cnt                 eof count value per core, used for dual VFE
 * @reg_dump_buf_desc:      cmd buffer descriptors for reg dump
 * @acq_hw_ctxt_src_dst_map: Src to dst hw ctxt map for acquired pixel paths
 * @ctx_index:              acquired context id.
 * @left_hw_idx:            hw index for master core [left]
 * @right_hw_idx:           hw index for slave core [right]
 * @num_acq_vfe_out:        Number of acquired VFE out resources
 * @num_acq_sfe_out:        Number of acquired SFE out resources
 * @num_base                number of valid base data in the base array
 * @cdm_handle              cdm hw acquire handle
 * @cdm_hw_idx:             Physical CDM in use
 * @cdm_id                  cdm id of the acquired cdm
 * @err_handle_pending      flag to specify the error handling is pending for the
 *                          context
 * @cdm_done                flag to indicate cdm has finished writing shadow
 *                          registers
 * @num_reg_dump_buf:       Count of descriptors in reg_dump_buf_desc
 * @ctx_type                Type of IFE ctx [CUSTOM/SFE etc.]
 * @ctx_config              ife ctx config  [bit field]
 * @bw_config_version       BW Config version
 * @recovery_id:            Unique ID of the current valid scheduled recovery
 * @current_mup:            Current MUP val, scratch will then apply the same as previously
 *                          applied request
 * @curr_num_exp:           Current num of exposures
 * @try_recovery_cnt:       Retry count for overflow recovery
 * @drv_path_idle_en:       Path idle enable value for DRV
 * @major_version:          Major version for acquire
 * @pri_rdi_out_res:         Primary RDI res for RDI only cases
 * @current_leading_dt:      Current leading dt for this ctx
 * @err_stream_type:        Indicate if current context is non-faulting or faulting while handling
 *                          error. In certain hw arrangements, fatal error on one sensor stream can
 *                          affect other sensor streams and their corresponding cores. In such
 *                          cases, ife context should have a hint of which stream is
 *                          non-faulting.
 * @flags                   Flags pertainting to this ctx
 * @is_init_drv_cfg_received: Indicate if init drv config has received
 * @sa_data_available       Flag to indicate sensor analyzer data is available
 * @sa_read_in_progress     Flag to indicate sensor analyzer data reading in progress
 * @sa_read_complete        Indicator for sensor analyzer data read complete
 * @sensor_id:              Sensor id for context
 * @mapping_table:          mapping between virtual rdi and acquired rdi
 * @recovery_data:          Pointer to recovery data allocated per context
 */
struct cam_ife_hw_mgr_ctx {
	struct list_head                           list;
	struct cam_isp_hw_mgr_ctx                  common;
	struct cam_isp_hw_mgr_res                  res_list_ife_in;
	struct list_head                           res_list_ife_csid;
	struct list_head                           res_list_ife_src;
	struct list_head                           res_list_sfe_src;
	struct list_head                           res_list_ife_in_rd;
	struct list_head                           free_res_list;
	struct cam_isp_hw_mgr_res                  res_pool[CAM_IFE_HW_RES_POOL_MAX];
	struct cam_ife_cdm_user_data               cdm_userdata;
	struct completion                          config_done_complete;
	struct timespec64                          ts;
	struct timespec64                          cdm_done_tai_ts;
	struct timespec64                          cdm_done_boot_ts;
	struct cam_cmd_buf_desc_addr_len           reg_dump_cmd_buf_addr_len[
						CAM_REG_DUMP_MAX_BUF_ENTRIES];
	struct cam_isp_hw_per_req_info             per_req_info[MAX_DRV_REQUEST_DEPTH];
	struct cam_ife_hw_mgr                     *hw_mgr;
	struct cam_isp_hw_mgr_res                 *res_list_ife_out;
	struct cam_isp_hw_mgr_res                 *res_list_sfe_out;
	uint8_t                                   *vfe_out_map;
	uint8_t                                   *sfe_out_map;
	struct cam_cdm_utils_ops                  *cdm_ops;
	struct cam_cdm_bl_request                 *cdm_cmd;
	void                                      *buf_done_controller;
	void                                      *mc_comp_buf_done_controller;
	struct cam_isp_context_comp_record        *vfe_bus_comp_grp;
	struct cam_isp_context_comp_record        *sfe_bus_comp_grp;
	struct cam_patch_unique_buf_tbl           *src_tbl;
	struct cam_patch_unique_buf_tbl           *dst_tbl;
	uint64_t                                   last_cdm_done_req;
	uint64_t                                   applied_req_id;
	uint64_t                                   recovery_req_id;
	struct cam_ife_hw_mgr_ctx_scratch_buf_info scratch_buf_info;
	uint32_t                                   irq_status0_mask[CAM_IFE_HW_NUM_MAX];
	uint32_t                                   irq_status1_mask[CAM_IFE_HW_NUM_MAX];
	struct cam_isp_ctx_base_info               base[CAM_IFE_HW_NUM_MAX +
							CAM_SFE_HW_NUM_MAX];
	uint32_t                                   sof_cnt[CAM_IFE_HW_NUM_MAX];
	uint32_t                                   epoch_cnt[CAM_IFE_HW_NUM_MAX];
	uint32_t                                   eof_cnt[CAM_IFE_HW_NUM_MAX];
	struct cam_cmd_buf_desc                    reg_dump_buf_desc[
						CAM_REG_DUMP_MAX_BUF_ENTRIES];
	uint32_t                                   acq_hw_ctxt_src_dst_map[CAM_ISP_MULTI_CTXT_MAX];
	struct cam_ife_hw_mgr_ctx_pf_info          pf_info;
	uint32_t                                   ctx_index;
	uint32_t                                   left_hw_idx;
	uint32_t                                   right_hw_idx;
	uint32_t                                   num_acq_vfe_out;
	uint32_t                                   num_acq_sfe_out;
	uint32_t                                   num_base;
	uint32_t                                   cdm_handle;
	int32_t                                    cdm_hw_idx;
	enum cam_cdm_id                            cdm_id;
	atomic_t                                   err_handle_pending;
	atomic_t                                   cdm_done;
	uint32_t                                   hw_version;
	uint32_t                                   num_reg_dump_buf;
	enum cam_ife_ctx_master_type               ctx_type;
	uint32_t                                   ctx_config;
	uint32_t                                   bw_config_version;
	atomic_t                                   recovery_id;
	uint32_t                                   current_mup;
	uint32_t                                   curr_num_exp;
	uint32_t                                   try_recovery_cnt;
	uint32_t                                   drv_path_idle_en;
	uint32_t                                   major_version;
	uint32_t                                   pri_rdi_out_res;
	uint32_t                                   current_leading_dt;
	enum cam_ife_ctx_err_stream_type           err_stream_type;
	struct cam_ife_hw_mgr_ctx_flags            flags;
	uint8_t                                    wr_per_req_index;
	bool                                       is_init_drv_cfg_received;
	atomic_t                                   sa_data_available;
	atomic_t                                   sa_read_in_progress;
	struct completion                          sa_read_complete;
	struct cam_sync_hwfence_info              *hwfence_info;
	uint32_t                                   sensor_id;
	struct cam_ife_virtual_rdi_mapping         mapping_table;
	struct cam_ife_hw_event_recovery_data     *recovery_data;
};

/**
 * struct cam_isp_fcg_caps - IFE/SFE/MC_TFE FCG capabilities
 *
 * @max_ife_fcg_ch_ctx:      Maximum number of IFE FCG channels/TFE FCG contexts
 * @max_sfe_fcg_ch_ctx:      Maximum number of SFE FCG channels
 * @max_ife_fcg_predictions: Maximum number of IFE FCG predictions
 * @max_sfe_fcg_predictions: Maximum number of SFE FCG predictions
 * @ife_fcg_supported:       Indicate whether FCG is supported by IFE hw
 * @sfe_fcg_supported:       Indicate whether FCG is supported by SFE hw
 */
struct cam_isp_fcg_caps {
	uint32_t     max_ife_fcg_ch_ctx;
	uint32_t     max_sfe_fcg_ch_ctx;
	uint32_t     max_ife_fcg_predictions;
	uint32_t     max_sfe_fcg_predictions;
	bool         ife_fcg_supported;
	bool         sfe_fcg_supported;
};

/**
 * struct cam_isp_hw_caps - IFE/SFE hw capabilities
 *
 * @out_port_data                  :  Data specific to output ports for validating acquire
 * @fcg_caps                       :  FCG capabilities for IFE/SFE
 * @max_vfe_out_res_type           :  max ife out res type value from hw
 * @max_sfe_out_res_type           :  max sfe out res type value from hw
 * @num_ife_perf_counters          :  max ife perf counters supported
 * @num_sfe_perf_counters          :  max sfe perf counters supported
 * @num_ife_bus_wr_perf_counters   :  max ife bus wr perf counters supported
 * @num_sfe_bus_wr_perf_counters   :  max sfe bus wr perf counters supported
 * @num_csid_perf_counters         :  max csid perf counters supported
 * @max_dt_supported               :  max DT CSID can decode
 * @num_src_groups                 :  Number of source groups supported in HW
 * @skip_regdump_data              :  Register dump skip configuration
 * @support_consumed_addr          :  indicate whether hw supports last consumed address
 * @support_buf_done_with_framehdr :  if target supports this scheme
 * @no_fault_stream_err_en         :  Indicates if an error on a stream triggers error on
 *                                    non-faulting streams
 * @ipcc_en                        :  Flag to indicate ipcc is enabled
 * @sfe_lite_supported             :  Indicates if SFE lite is supported
 */
struct cam_isp_hw_caps {
	struct cam_isp_hw_out_port_data      out_port_data;
	struct cam_isp_fcg_caps              fcg_caps;
	uint32_t                             max_vfe_out_res_type;
	uint32_t                             max_sfe_out_res_type;
	uint32_t                             num_ife_perf_counters;
	uint32_t                             num_sfe_perf_counters;
	uint32_t                             num_ife_bus_wr_perf_counters;
	uint32_t                             num_sfe_bus_wr_perf_counters;
	uint32_t                             num_csid_perf_counters;
	uint32_t                             max_dt_supported;
	uint32_t                             num_src_groups;
	struct cam_isp_hw_regiter_dump_data  skip_regdump_data;
	bool                                 support_consumed_addr;
	bool                                 support_buf_done_with_framehdr;
	bool                                 no_fault_stream_err_en;
	bool                                 ipcc_en;
	bool                                 sfe_lite_supported;
};
/*
 * struct cam_isp_sys_cache_info:
 *
 * @Brief:                   ISP Bus sys cache info. Placeholder for all cache ids and their
 *                           types
 *
 * @type:                    Cache type
 * @scid:                    Cache slice ID
 * @llcc_staling_support     to check llcc sys cache stalling mode supported or not
 */
struct cam_isp_sys_cache_info {
	uint32_t                        type;
	int32_t                         scid;
	bool            llcc_staling_support;
};

/*
 * struct cam_isp_sfe_cache_info:
 *
 * @Brief:                   SFE cache info. Placeholder for:
 *                           1. Supported cache IDs which are populated during
 *                           probe based on large and small.
 *                           2. keeps track for the current cache id used for a
 *                           particular exposure type
 *                           3. keeps track of acvitated exposures.
 *                           Based on this data, we can toggle the SCIDs for a particular
 *                           hw whenever there is a hw halt. Also we don't change
 *                           the SCID in case of dynamic exposure switches.
 *
 * @supported_scid_idx:      Bit mask for IDs supported for each exposure type
 * @curr_idx:                Index of Cache ID in use for each exposure
 * @activated:               Maintains if the cache is activated for a particular exposure
 */
struct cam_isp_sfe_cache_info {
	int      supported_scid_idx;
	int      curr_idx[CAM_ISP_EXPOSURE_MAX];
	bool     activated[CAM_ISP_EXPOSURE_MAX];
};

/*
 * struct cam_isp_irq_inject_irq_desc: Structure to hold IRQ description
 *
 * @bitmask : Bitmask of the IRQ
 * @desc    : String to describe the IRQ bit
 */
struct cam_isp_irq_inject_irq_desc {
	uint32_t    bitmask;
	char       *desc;
};

/*
 * enum cam_isp_irq_inject_common_param_pos - Irq injection param
 *
 * HW_TYPE         : hw to inject IRQ
 * HW_IDX          : index of the selected hw
 * RES_ID          : register to set irq
 * IRQ_MASK        : IRQ to be triggered
 * INJECT_REQ      : req to trigger the IRQ
 * INJECT_PARAM_MAX: max allowed num of injected param
 */
enum cam_isp_irq_inject_common_param_pos {
	HW_TYPE,
	HW_IDX,
	REG_UNIT,
	IRQ_MASK,
	INJECT_REQ,
	INJECT_PARAM_MAX
};

/**
 * struct cam_ife_hw_mgr - IFE HW Manager
 *
 * @mgr_common:            common data for all HW managers
 * @csid_devices;          csid device instances array. This will be filled by
 *                         HW manager during the initialization.
 * @ife_devices:           IFE device instances array. This will be filled by
 *                         HW layer during initialization
 * @sfe_devices:           SFE device instance array
 * @ctx_mutex:             mutex for the hw context pool
 * @free_ctx_list:         free hw context list
 * @used_ctx_list:         used hw context list
 * @ctx_pool:              context storage
 * @csid_hw_caps           csid hw capability stored per core
 * @ife_dev_caps           ife device capability per core
 * @worker_ctx             worker ctx for IFE hw manager
 * @debug_cfg              debug configuration
 * @ctx_lock               context lock
 * @isp_caps               Capability of underlying SFE/IFE HW
 * @path_port_map          Mapping of outport to IFE mux
 * @num_caches_found       Number of caches supported
 * @sys_cache_info         Sys cache info
 * @sfe_cache_info         SFE Cache Info
 * @isp_device_type:       If device supports single-context(ife) or multi-
 *                         context(mc_tfe)
 * @max_ife_lite_out_res   Maximum IFE_LITE OUT Res
 * @irq_inject_param       Param for isp irq injection
 * @reg_read_evt_param     Param for reg read triggered by SW based on events
 * @hw_pid_support         hw pid support for this target
 * @csid_aup_rup_en        Reg update at CSID side
 * @csid_global_reset_en   CSID global reset enable
 * @csid_camif_irq_support CSID camif IRQ support
 * @cam_ddr_drv_support    DDR DRV support
 * @cam_clk_drv_support    CLK DRV support
 *
 */
struct cam_ife_hw_mgr {
	struct cam_isp_hw_mgr          mgr_common;
	struct cam_hw_intf            *csid_devices[CAM_IFE_CSID_HW_NUM_MAX];
	struct cam_isp_hw_intf_data   *ife_devices[CAM_IFE_HW_NUM_MAX];
	struct cam_isp_hw_intf_data   *sfe_devices[CAM_SFE_HW_NUM_MAX];
	struct cam_soc_reg_map        *cdm_reg_map[CAM_IFE_HW_NUM_MAX];

	struct mutex                      ctx_mutex;
	struct list_head                  free_ctx_list;
	struct list_head                  used_ctx_list;
	struct cam_ife_hw_mgr_ctx         ctx_pool[CAM_IFE_CTX_MAX];

	struct cam_ife_csid_hw_caps       csid_hw_caps[
						CAM_IFE_CSID_HW_NUM_MAX];
	struct cam_vfe_hw_get_hw_cap      ife_dev_caps[CAM_IFE_HW_NUM_MAX];
	void                             *worker_ctx;
	struct cam_ife_hw_mgr_debug       debug_cfg;
	spinlock_t                        ctx_lock;
	struct cam_isp_hw_caps            isp_caps;
	struct cam_isp_hw_path_port_map   path_port_map;
	atomic_t                          active_ctx_cnt;
	uint32_t                          num_caches_found;
	uint32_t                          isp_device_type;
	uint32_t                          max_ife_lite_out_res;
	struct cam_isp_sys_cache_info     sys_cache_info[CAM_LLCC_LARGE_4 + 1];
	struct cam_isp_sfe_cache_info     sfe_cache_info[CAM_SFE_HW_NUM_MAX];
	struct cam_isp_irq_inject_param   irq_inject_param[MAX_INJECT_SET];
	struct cam_isp_reg_read_evt_param reg_read_evt_param;
	bool                              hw_pid_support;
	bool                              csid_aup_rup_en;
	bool                              csid_global_reset_en;
	bool                              csid_camif_irq_support;
	bool                              cam_ddr_drv_support;
	bool                              cam_clk_drv_support;
};

/**
 * struct cam_ife_hw_mgr_sensor_stream_config  -  camera sensor stream configurations
 *
 * @priv                        : Context data
 * @sensor_id                   : camera sensor unique index
 * @num_valid_vc_dt_pxl         : valid vc and dt for pxl path
 * @num_valid_vc_dt_rdi         : valid vc and dt in array for rdi path
 * @pxl_vc                      : input virtual channel number for pxl path
 * @pxl_dt                      : input data type number for pxl path
 * @rdi_vc                      : input virtual channel number for pxl path
 * @rdi_dt                      : input data type number for pxl path
 * @decode_format               : input data format
 * @rdi_vc_dt_set               : Indicates count of rdi vc-dt associated to any hw res
 * @pxl_vc_dt_set               : Indicates if pxl vc-dt is associated to any hw res
 * @acquired                    : indicates whether acquire is done for this sensor id
 * @is_streamon                 : indicates whether streamon is done for this sensor id
 */
struct cam_ife_hw_mgr_sensor_stream_config {
	void                                      *priv;
	uint32_t                                   sensor_id;
	uint32_t                                   num_valid_vc_dt_pxl;
	uint32_t                                   num_valid_vc_dt_rdi;
	uint32_t                                   pxl_vc;
	uint32_t                                   pxl_dt;
	uint32_t                                   rdi_vc[CAM_ISP_VC_DT_CFG];
	uint32_t                                   rdi_dt[CAM_ISP_VC_DT_CFG];
	uint32_t                                   decode_format;
	uint32_t                                   rdi_vc_dt_set;
	bool                                       pxl_vc_dt_set;
	bool                                       acquired;
	bool                                       is_streamon;
};

/**
 * struct cam_ife_hw_mgr_stream_grp_config  -  camera sensor stream group configurations
 *
 * @stream_cfg                  : stream config data
 * @res_pool                    : memory storage for the free resource list
 * @res_list_ife_out            : IFE output resources array
 * @res_ife_src_list            : IFE input resource list
 * @res_ife_csid_list           : CSID resource list
 * @free_res_list               : Free resources list for the branch node
 * @lock                        : mutex lock
 * @res_type                    : input resource type
 * @lane_type                   : lane type: c-phy or d-phy.
 * @lane_num                    : active lane number
 * @lane_cfg                    : lane configurations: 4 bits per lane
 * @feature_mask                : feature flag
 * @acquire_cnt                 : count of number of acquire calls
 * @stream_cfg_cnt              : number of sensor configurations for pxl and rdi paths
 * @rdi_stream_cfg_cnt          : number of sensor configurations for only rdi path
 * @stream_on_cnt               : count of number of streamon calls for this ife device
 * @acquired_hw_idx             : Index of acquired HW
 */
struct cam_ife_hw_mgr_stream_grp_config {
	struct cam_ife_hw_mgr_sensor_stream_config    stream_cfg[CAM_ISP_STREAM_CFG_MAX];
	struct cam_isp_hw_mgr_res                     res_pool[CAM_IFE_HW_STREAM_GRP_RES_POOL_MAX];
	struct cam_isp_hw_mgr_res                    *res_list_ife_out;
	struct list_head                              res_ife_src_list;
	struct list_head                              res_ife_csid_list;
	struct list_head                              free_res_list;
	struct mutex                                  lock;
	uint32_t                                      res_type;
	uint32_t                                      lane_type;
	uint32_t                                      lane_num;
	uint32_t                                      lane_cfg;
	uint32_t                                      feature_mask;
	uint32_t                                      acquire_cnt;
	uint32_t                                      stream_cfg_cnt;
	uint32_t                                      rdi_stream_cfg_cnt;
	uint32_t                                      stream_on_cnt;
	uint32_t                                      acquired_hw_idx;
};

/**
 * struct cam_ife_hw_mgr_sensor_grp_cfg  -  sensor group configurations
 *
 * @num_grp_cfg                 : count of total active group configs
 * @grp_cfg                     : stream group data
 */
struct cam_ife_hw_mgr_sensor_grp_cfg {
	uint32_t                                  num_grp_cfg;
	struct cam_ife_hw_mgr_stream_grp_config  *grp_cfg;
};

/**
 * struct cam_ife_hw_event_recovery_data - Payload for the recovery procedure
 *
 * @error_type:               Error type that causes the recovery
 * @affected_core:            Array of the hardware cores that are affected
 * @affected_ctx:             Array of the hardware contexts that are affected
 * @no_of_context:            Actual number of the affected context
 * @id:                       Unique ID associated with this recovery data (per HW context)
 *
 */
struct cam_ife_hw_event_recovery_data {
	uint32_t                   error_type;
	uint32_t                   affected_core[CAM_ISP_HW_NUM_MAX];
	struct cam_ife_hw_mgr_ctx *affected_ctx[CAM_IFE_CTX_MAX];
	uint32_t                   no_of_context;
	uint32_t                   id[CAM_IFE_CTX_MAX];
};

/**
 * struct cam_ife_hw_mini_dump_ctx - Mini dump data
 *
 * @base:                   device base index array contain the all IFE HW
 * @pf_info:                Page Fault Info
 * @csid_md:                CSID mini dump data
 * @vfe_md:                 VFE mini dump data
 * @sfe_md:                 SFE mini dump data
 * @flags:                  Flags pertainting to this ctx
 * @ctx_priv:               Array of the hardware contexts that are affected
 * @last_cdm_done_req:      Last cdm done request
 * @applied_req_id:         Last request id to be applied
 * @cdm_handle:             cdm hw acquire handle
 * @ctx_index:              acquired context id.
 * @left_hw_idx:            hw index for master core [left]
 * @right_hw_idx:           hw index for slave core [right]
 * @num_base:               number of valid base data in the base array
 * @cdm_id:                 cdm id of the acquired cdm
 * @ctx_type:               Type of IFE ctx [CUSTOM/SFE etc.]
 * @err_handle_pending:     flag to specify the error handling is pending for the context
 * @cdm_done:               flag to indicate cdm has finished writing shadow
 *                          registers
 */
struct cam_ife_hw_mini_dump_ctx {
	struct cam_isp_ctx_base_info          base[CAM_IFE_HW_NUM_MAX +
				         	CAM_SFE_HW_NUM_MAX];
	struct cam_ife_hw_mgr_ctx_pf_info     pf_info;
	void                                 *csid_md[CAM_IFE_HW_NUM_MAX];
	void                                 *vfe_md[CAM_IFE_HW_NUM_MAX];
	void                                 *sfe_md[CAM_SFE_HW_NUM_MAX];
	struct cam_ife_hw_mgr_ctx_flags       flags;
	void                                 *ctx_priv;
	uint64_t                              last_cdm_done_req;
	uint64_t                              applied_req_id;
	uint32_t                              cdm_handle;
	uint8_t                               ctx_index;
	uint8_t                               left_hw_idx;
	uint8_t                               right_hw_idx;
	uint8_t                               num_base;
	enum cam_cdm_id                       cdm_id;
	enum cam_ife_ctx_master_type          ctx_type;
	bool                                  err_handle_pending;
	bool                                  cdm_done;
};

/**
 * struct cam_ife_hw_mini_dump_data - Mini dump data
 *
 * @num_ctx:                  Number of context dumped
 * @ctx:                      Array of context
 *
 */
struct cam_ife_hw_mini_dump_data {
	uint32_t                            num_ctx;
	struct cam_ife_hw_mini_dump_ctx    *ctx[CAM_IFE_CTX_MAX];
};

/**
 * struct cam_ife_csid_start_flag - Start flags for starting CSID dev
 *
 * @start_only:         start only, no init required
 * @is_drv_config_en:   If drv config is enabled
 * @aup_write:          Indicates if AUP needs to be programmed during starting CSID
 * @dyn_eof_enable:     Indicates if dynamic EOF feature is enabled
 * @early_apply_enable: Indicates if early apply is enabled under current usecase
 *
 */
struct cam_ife_csid_start_flag {
	bool     is_internal_start;
	bool     start_only;
	bool     aup_write;
	bool     dyn_eof_enable;
	bool     early_apply_enable;
};

/**
 * cam_ife_hw_mgr_init()
 *
 * @brief:              Initialize the IFE hardware manger. This is the
 *                      etnry functinon for the IFE HW manager.
 *
 * @hw_mgr_intf:        IFE hardware manager object returned
 * @iommu_hdl:          Iommu handle to be returned
 * @isp_device_type:    If device supports single-context(ife) or multi-
 *                      context(mc_tfe)
 *
 */
int cam_ife_hw_mgr_init(struct cam_hw_mgr_intf *hw_mgr_intf, int *iommu_hdl,
	uint32_t isp_device_type);
void cam_ife_hw_mgr_deinit(void);

#endif /* _CAM_IFE_HW_MGR_H_ */
