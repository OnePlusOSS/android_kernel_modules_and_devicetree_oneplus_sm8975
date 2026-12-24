// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (c) 2019-2021, The Linux Foundation. All rights reserved.
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 */


#include <linux/ratelimit.h>
#include <linux/slab.h>
#include <media/cam_isp.h>

#include "cam_io_util.h"
#include "cam_debug_util.h"
#include "cam_cdm_util.h"
#include "cam_hw_intf.h"
#include "cam_ife_hw_mgr.h"
#include "cam_vfe_hw_intf.h"
#include "cam_irq_controller.h"
#include "cam_vfe_bus_ver3.h"
#include "cam_vfe_core.h"
#include "cam_vfe_soc.h"
#include "cam_debug_util.h"
#include "cam_cpas_api.h"
#include "cam_trace.h"
#include "cam_smmu_api.h"
#include "cam_common_util.h"
#include "cam_compat.h"
#include "cam_vmrm_interface.h"
#include "cam_mem_mgr_api.h"
#include "cam_wr_bus_common_query_v1.h"
#include "cam_vfe_top_ver4.h"
#include "cam_common_wr_bus.h"

static const char drv_name[] = "vfe_bus";

#define CAM_VFE_BUS_VER3_DUMP_WM_PREFIX_WORDS    4
#define CAM_VFE_BUS_VER3_DUMP_WM_MC_DATA_WORDS  11
#define CAM_VFE_BUS_VER3_DUMP_WM_TAIL_WORDS     10

#define CAM_VFE_BUS_VER3_PAYLOAD_MAX             256

#define CAM_VFE_RDI_BUS_DEFAULT_WIDTH               0xFFFF
#define CAM_VFE_RDI_BUS_DEFAULT_STRIDE              0xFFFF

#define MAX_BUF_UPDATE_REG_NUM   \
	((sizeof(struct cam_vfe_bus_ver3_reg_offset_bus_client) +  \
	sizeof(struct cam_vfe_bus_ver3_reg_offset_hw_fence_client) + \
	sizeof(struct cam_vfe_bus_ver3_reg_offset_ubwc_client))/4)
#define MAX_REG_VAL_PAIR_SIZE    \
	(MAX_BUF_UPDATE_REG_NUM * 2 * CAM_PACKET_MAX_PLANES)

struct cam_vfe_bus_irq_violation_type {
	bool hwpd_violation;
};

struct cam_vfe_bus_ver3_comp_grp_acquire_args {
	enum cam_vfe_bus_ver3_comp_grp_type  comp_grp_id;
	uint64_t                             composite_mask;
};

struct cam_vfe_bus_ver3_ipcc_info {
	uint32_t    hw_client_ipcc_id;
	uint32_t    ipcc_protocol_id;
	uint32_t    len;
	uint32_t    ipcc_dest_client_id;
	dma_addr_t  ipcc_base_addr;
	bool        ipcc_en;
};

struct cam_vfe_bus_ver3_common_data {
	uint64_t                                    bus_wr_base;
	uint32_t                                    core_index;
	void __iomem                               *mem_base;
	struct cam_hw_intf                         *hw_intf;
	void                                       *bus_irq_controller;
	void                                       *vfe_irq_controller;
	void                                       *buf_done_controller;
	void                                       *mc_comp_buf_done_controller;
	void                                       *priv;
	struct cam_hw_soc_info                     *soc_info;
	struct cam_vfe_bus_ver3_reg_offset_common  *common_reg;
	struct cam_cdm_utils_ops                   *cdm_util_ops;
	uint32_t                                    io_buf_update[
		MAX_REG_VAL_PAIR_SIZE];

	struct cam_vfe_bus_irq_evt_payload          evt_payload[
		CAM_VFE_BUS_VER3_PAYLOAD_MAX];
	struct list_head                            free_payload_list;
	spinlock_t                                  spin_lock;
	struct mutex                                bus_mutex;
	uint32_t                                    secure_mode;
	uint32_t                                    num_sec_out;
	uint32_t                                    addr_no_sync;
	uint32_t                                    supported_irq;
	uint32_t                                    perf_cnt_cfg[CAM_VFE_PERF_CNT_MAX];
	bool                                        comp_config_needed;
	bool                                        is_lite;
	bool                                        hw_init;
	bool                                        cmn_bus_cfg_updated;
	bool                                        support_consumed_addr;
	bool                                        support_burst_limit;
	bool                                        disable_ubwc_comp;
	bool                                        init_irq_subscribed;
	bool                                        disable_mmu_prefetch;
	bool                                        perf_cnt_en;
	bool                                        support_buf_done_with_framehdr;
	bool                                        use_last_consumed_addr;
	bool                                        is_per_req_reg_dump_enabled;
	cam_hw_mgr_event_cb_func                    event_cb;
	int                        rup_irq_handle[CAM_VFE_BUS_VER3_SRC_GRP_MAX];
	uint32_t                                    pack_align_shift;
	uint32_t                                    max_bw_counter_limit;
	uint32_t                                    perf_cnt_frames;
	uint32_t                                    image_size_violation_shift;
	uint32_t                                    ccif_violation_shift;
	uint32_t                                    constraint_violation_shift;
	uint32_t                                    ipcc_addr_violation_shift;
	uint32_t                                    ipcc_data_violation_shift;
	uint32_t                                    ipcc_client_send_offset;
	uint32_t                                    ipcc_protocol_reg_block_size;
	uint32_t                                    ipcc_client_reg_block_size;
	uint32_t                                    ipcc_offset_shift;
	uint32_t                                    fence_offset_shift;
	uint32_t                                    fence_entry_size_shift;
	uint32_t                                    ipcc_dest_client_shift;
	uint32_t                                    ipcc_mode_config_shift;
};

struct cam_vfe_bus_ver3_wm_cfg_data {
	uint32_t             width;
	uint32_t             height;
	uint32_t             pack_fmt;
	uint32_t             format;
	uint32_t             stride;
	uint32_t             offset;
	uint32_t             h_init;
	uint32_t             en_cfg;
	uint32_t             bw_counter_limit;
	bool                 updated;
};

struct cam_vfe_bus_ver3_wm_ubwc_cfg_data {
	bool                 ubwc_updated;
	uint32_t             ubwc_meta_addr;
	uint32_t             ubwc_meta_cfg;
	uint32_t             ubwc_mode_cfg;
	uint32_t             ubwc_stats_ctrl;
	uint32_t             ubwc_ctrl_2;
	uint32_t             ubwc_lossy_threshold_0;
	uint32_t             ubwc_lossy_threshold_1;
	uint32_t             ubwc_lossy_threshold_2;
	uint32_t             ubwc_offset_lossy_variance;
	uint32_t             ubwc_bandwidth_limit;
};

struct cam_vfe_bus_ver3_wm_mc_data {
	struct cam_vfe_bus_ver3_wm_cfg_data      cfg;
	struct cam_vfe_bus_ver3_wm_ubwc_cfg_data ubwc_cfg_data;
	bool                                     init_cfg_done;
};

struct cam_vfe_bus_ver3_wm_resource_data {
	struct cam_vfe_bus_ver3_common_data            *common_data;
	struct cam_vfe_bus_ver3_reg_offset_bus_client  *hw_regs;
	struct cam_vfe_bus_ver3_wm_cfg_data             cfg;
	struct cam_vfe_bus_ver3_vfe_out_data           *out_rsrc_data;
	struct cam_vfe_bus_ver3_wm_mc_data             *mc_data;
	struct cam_vfe_bus_ver3_wm_ubwc_cfg_data        ubwc_cfg_data;
	enum cam_vfe_bus_wr_wm_mode                     wm_mode;
	struct cam_vfe_bus_ver3_ipcc_out_info           ipcc_out_info;
	uint32_t             burst_len;
	uint32_t             index;
	uint32_t             irq_subsample_period;
	uint32_t             irq_subsample_pattern;
	uint32_t             framedrop_period;
	uint32_t             framedrop_pattern;
	uint32_t             is_dual;
	uint32_t             acquired_width;
	uint32_t             acquired_height;
	uint32_t             default_line_based;
	uint32_t             client_base;
	bool                 init_cfg_done;
	bool                 hfr_cfg_done;
	bool                 use_wm_pack;
	bool                 update_wm_format;
	bool                 rcs_en;
	bool                 update_wm_stride;
	uint32_t             wm_ipcc_id;
	uint32_t             hwfence_cap_mask;
	uint32_t             hwfence_mode;
};

struct cam_vfe_bus_ver3_comp_grp_data {
	enum cam_vfe_bus_ver3_comp_grp_type          comp_grp_type;
	struct cam_vfe_bus_ver3_common_data         *common_data;

	uint64_t                                     composite_mask;
	uint32_t                                     comp_done_mask;
	uint32_t                                     mc_comp_done_mask;
	uint32_t                                     is_master;
	uint32_t                                     is_dual;
	uint32_t                                     dual_slave_core;
	uint32_t                                     intra_client_mask;
	uint32_t                                     addr_sync_mode;

	uint32_t                                     acquire_dev_cnt;
	uint32_t                                     irq_trigger_cnt;
	uint32_t                                     ubwc_static_ctrl;
};

struct cam_vfe_bus_ver3_vfe_out_data {
	uint64_t                              pid_mask;
	uint32_t                              out_type;
	uint32_t                              source_group;
	struct cam_vfe_bus_ver3_common_data  *common_data;
	struct cam_vfe_bus_ver3_priv         *bus_priv;
	struct cam_vfe_bus_ver3_ipcc_out_info ipcc_out_info[CAM_ISP_MULTI_CTXT_MAX];

	uint32_t                         num_wm;
	bool                             limiter_enabled;
	bool                             mc_based;
	bool                             cntxt_cfg_except;
	struct cam_isp_resource_node    *wm_res[PLANE_MAX];

	struct cam_isp_resource_node    *comp_grp;
	enum cam_isp_hw_sync_mode        dual_comp_sync_mode;
	uint32_t                         dual_hw_alternate_vfe_id;

	uint32_t                         is_master;
	uint32_t                         is_dual;

	uint32_t                         format;
	uint32_t                         max_width;
	uint32_t                         max_height;
	uint32_t                         secure_mode;
	void                            *priv;
	uint32_t                        *mid;
	uint32_t                         num_mid;
	uint32_t                         early_done_mask;
	uint32_t                         stored_irq_masks
		[CAM_VFE_BUS_VER3_MAX_STORED_MASKS][CAM_VFE_BUS_VER3_IRQ_MAX];
	uint32_t                         dst_hw_ctxt_id_mask;
	int                              mc_comp_irq_handle;
	int                              early_done_irq_handle;
	uint32_t                         hwfence_mode_offset;
	uint32_t                         hwfenceinfo_update;
	uint32_t                         hwfencemode_set;
	uint32_t                         ipcc_id;
	uint32_t                         ipcc_addr;
	uint32_t                         fence_addr;
	uint32_t                         ipcc_cfg_0;
	uint32_t                         fence_cfg_0;
	uint32_t                         ipcc_cfg_1;
	uint32_t                         fence_cfg_1;
	uint32_t                         hw_fence_base_offset;
	uint32_t                         hw_fence_ctx_offset;
	uint32_t                         hw_fence_client_offset;
};

struct cam_vfe_bus_ver3_priv {
	struct cam_vfe_bus_ver3_common_data    common_data;
	uint32_t                               num_client;
	uint32_t                               num_out;
	uint32_t                               num_comp_grp;
	uint32_t                               top_irq_shift;

	struct cam_isp_resource_node          *bus_client;
	struct cam_isp_resource_node          *comp_grp;
	struct cam_isp_resource_node          *vfe_out;
	uint32_t  vfe_out_map_outtype[CAM_VFE_BUS_VER3_VFE_OUT_MAX];
	int32_t                                srcgrp_fencemode_map[CAM_VFE_BUS_VER3_MAX_SRC_GRPS];
	uint32_t                               num_ipcc_clients;
	int                                    bus_irq_handle;
	int                                    rup_irq_handle;
	int                                    error_irq_handle;
	void                                  *worker_ctx;
	uint32_t                               max_out_res;
	uint32_t                               num_cons_err;
	struct cam_vfe_constraint_error_info  *constraint_error_list;
	struct cam_vfe_bus_ver3_hw_info       *bus_hw_info;
	struct cam_vfe_bus_ver3_ipcc_info      ipcc_info;
};

static int cam_vfe_bus_ver3_handle_mc_comp_done_top_half(uint32_t evt_id,
	struct cam_irq_th_payload *th_payload);

static void cam_vfe_bus_ver3_unsubscribe_init_irq(
	struct cam_vfe_bus_ver3_priv          *bus_priv);

static int cam_vfe_bus_ver3_subscribe_init_irq(
	struct cam_vfe_bus_ver3_priv          *bus_priv);

static int cam_vfe_bus_ver3_process_cmd(
	struct cam_isp_resource_node *priv,
	uint32_t cmd_type, void *cmd_args, uint32_t arg_size);

static int cam_vfe_bus_ver3_config_ubwc_regs(
	struct cam_vfe_bus_ver3_wm_resource_data *wm_data,
	struct cam_vfe_bus_ver3_wm_ubwc_cfg_data *ubwc_cfg_data);

static int cam_vfe_bus_ver3_set_rd_ctxt_sel(
	struct cam_vfe_bus_ver3_priv *bus_priv, uint32_t rd_ctxt,
	uint32_t restore_ctxt_sel_val);

static int cam_vfe_bus_ver3_get_rd_ctxt_sel(
	struct cam_vfe_bus_ver3_priv *bus_priv);

static inline bool cam_vfe_bus_ver3_needs_lsb_alignment(uint32_t format);

static int  cam_vfe_bus_ver3_add_reg_pair_util(
	struct cam_isp_hw_get_cmd_update  *update_cmd,
	struct cam_cdm_utils_ops          *cdm_util_ops,
	struct cam_vfe_bus_ver3_priv      *bus_priv,
	uint32_t                          *reg_val_pair,
	uint32_t                           num_reg_pair)
{
	uint32_t size;

	if (likely(num_reg_pair)) {
		size = cdm_util_ops->cdm_required_size_reg_random(
			num_reg_pair);

		/* cdm util returns dwords, need to convert to bytes */
		if ((size * 4) > update_cmd->cmd.size) {
			CAM_ERR(CAM_ISP,
				"VFE:%u Failed! Buf size:%d insufficient, expected size:%d",
				bus_priv->common_data.core_index,
				update_cmd->cmd.size, size);
			return -ENOMEM;
		}

		cdm_util_ops->cdm_write_regrandom(
			update_cmd->cmd.cmd_buf_addr, num_reg_pair,
			reg_val_pair);

		/* cdm util returns dwords, need to convert to bytes */
		update_cmd->cmd.used_bytes = size * 4;
	} else {
		update_cmd->cmd.used_bytes = 0;
	}

	return 0;
}

void cam_vfe_bus_ver3_debug_handler(
	void      *priv,  void  *data)
{
	struct cam_vfe_bus_ver3_reg_offset_bus_client *c_reg;
	struct cam_vfe_bus_ver3_hw_info               *ver3_hw_info;
	struct cam_vfe_bus_ver3_priv                  *bus_priv;
	struct cam_vfe_core_debug_data                *debug_data;
	struct cam_hw_soc_info                        *soc_info;
	struct cam_vfe_soc_private                    *soc_private = NULL;
	uint32_t                                       i = 0, tmp;

	bus_priv = (struct cam_vfe_bus_ver3_priv *)priv;
	debug_data = (struct cam_vfe_core_debug_data *)data;
	ver3_hw_info = bus_priv->bus_hw_info;
	soc_info = bus_priv->common_data.soc_info;
	soc_private = soc_info->soc_private;

	if (debug_data->overflow_status) {
		CAM_INFO(CAM_ISP, "VFE[%u] Bus overflow status: 0x%x",
			soc_info->index, debug_data->overflow_status);
		tmp = debug_data->overflow_status;
		while (tmp) {
			if (tmp & 0x1) {
				c_reg = &ver3_hw_info->bus_client_reg[i];
				CAM_ERR(CAM_ISP, "VFE[%u] Bus Overflow %s",
					soc_info->index, c_reg->name);
			}
			tmp = tmp >> 1;
			i++;
		}
	}

	if (debug_data->violation_status) {
		CAM_INFO(CAM_ISP, "VFE[%u] Bus violation status: 0x%x",
			soc_info->index, debug_data->violation_status);

		i = 0;
		tmp = debug_data->violation_status;
		while (tmp) {
			if (tmp & 0x1) {
				c_reg = &ver3_hw_info->bus_client_reg[i];
					CAM_ERR(CAM_ISP, "VFE[%u] Bus Overflow %s",
					soc_info->index, c_reg->name);
			}
			tmp = tmp >> 1;
			i++;
		}
	}
}

static const char *cam_vfe_bus_ver3_wm_mode_to_string(enum cam_vfe_bus_wr_wm_mode wm_mode)
{
	switch (wm_mode) {
	case CAM_VFE_WM_LINE_BASED_MODE:
		return "LINE_BASED";
	case CAM_VFE_WM_FRAME_BASED_MODE:
		return "FRAME_BASED";
	case CAM_VFE_WM_INDEX_BASED_MODE:
		return "INDEX_BASED";
	default:
		return "INVALID_WM_MODE";
	}
}

static int cam_vfe_bus_ver3_get_evt_payload(
	struct cam_vfe_bus_ver3_common_data  *common_data,
	struct cam_vfe_bus_irq_evt_payload  **evt_payload)
{
	int rc;

	spin_lock(&common_data->spin_lock);

	if (!common_data->hw_init) {
		*evt_payload = NULL;
		CAM_ERR_RATE_LIMIT(CAM_ISP, "VFE:%u Bus uninitialized",
			common_data->core_index);
		rc = -EPERM;
		goto done;
	}

	if (list_empty(&common_data->free_payload_list)) {
		*evt_payload = NULL;
		CAM_ERR_RATE_LIMIT(CAM_ISP, "VFE:%u No free BUS event payload",
				common_data->core_index);
		rc = -ENODEV;
		goto done;
	}

	*evt_payload = list_first_entry(&common_data->free_payload_list,
		struct cam_vfe_bus_irq_evt_payload, list);
	list_del_init(&(*evt_payload)->list);
	rc = 0;
done:
	spin_unlock(&common_data->spin_lock);
	return rc;
}

static int cam_vfe_bus_ver3_put_evt_payload(
	struct cam_vfe_bus_ver3_common_data     *common_data,
	struct cam_vfe_bus_irq_evt_payload     **evt_payload)
{
	unsigned long flags = 0;

	if (!common_data) {
		CAM_ERR(CAM_ISP, "Invalid param common_data NULL");
		return -EINVAL;
	}

	if (*evt_payload == NULL) {
		CAM_ERR(CAM_ISP, "VFE:%u No payload to put", common_data->core_index);
		return -EINVAL;
	}

	CAM_COMMON_SANITIZE_LIST_ENTRY((*evt_payload), struct cam_vfe_bus_irq_evt_payload);
	spin_lock_irqsave(&common_data->spin_lock, flags);
	if (common_data->hw_init)
		list_add_tail(&(*evt_payload)->list, &common_data->free_payload_list);

	spin_unlock_irqrestore(&common_data->spin_lock, flags);
	*evt_payload = NULL;

	CAM_DBG(CAM_ISP, "VFE:%u Done", common_data->core_index);
	return 0;
}

static bool cam_vfe_bus_ver3_can_be_secure(uint32_t out_type)
{
	switch (out_type) {
	case CAM_VFE_BUS_VER3_VFE_OUT_FULL:
	case CAM_VFE_BUS_VER3_VFE_OUT_DS2:
	case CAM_VFE_BUS_VER3_VFE_OUT_DS4:
	case CAM_VFE_BUS_VER3_VFE_OUT_DS16:
	case CAM_VFE_BUS_VER3_VFE_OUT_RAW_DUMP:
	case CAM_VFE_BUS_VER3_VFE_OUT_RDI0:
	case CAM_VFE_BUS_VER3_VFE_OUT_RDI1:
	case CAM_VFE_BUS_VER3_VFE_OUT_RDI2:
	case CAM_VFE_BUS_VER3_VFE_OUT_RDI3:
	case CAM_VFE_BUS_VER3_VFE_OUT_RDI4:
	case CAM_VFE_BUS_VER3_VFE_OUT_FULL_DISP:
	case CAM_VFE_BUS_VER3_VFE_OUT_DS4_DISP:
	case CAM_VFE_BUS_VER3_VFE_OUT_DS16_DISP:
	case CAM_VFE_BUS_VER3_VFE_OUT_2PD:
	case CAM_VFE_BUS_VER3_VFE_OUT_LCR:
	case CAM_VFE_BUS_VER3_VFE_OUT_PDAF:
	case CAM_VFE_BUS_VER3_VFE_OUT_SPARSE_PD:
	case CAM_VFE_BUS_VER3_VFE_OUT_PREPROCESS_2PD:
	case CAM_VFE_BUS_VER3_VFE_OUT_PDAF_PARSED:
	case CAM_VFE_BUS_VER3_VFE_OUT_PREPROCESS_RAW:
	case CAM_VFE_BUS_VER3_VFE_OUT_IR:
	case CAM_VFE_BUS_VER3_VFE_OUT_FD2:
	case CAM_VFE_BUS_VER3_VFE_OUT_IDEAL_RAW:
		return true;

	case CAM_VFE_BUS_VER3_VFE_OUT_FD:
		return cam_secure_get_vfe_fd_port_config();

	case CAM_VFE_BUS_VER3_VFE_OUT_STATS_HDR_BE:
	case CAM_VFE_BUS_VER3_VFE_OUT_STATS_HDR_BHIST:
	case CAM_VFE_BUS_VER3_VFE_OUT_STATS_TL_BG:
	case CAM_VFE_BUS_VER3_VFE_OUT_STATS_BF:
	case CAM_VFE_BUS_VER3_VFE_OUT_STATS_AWB_BG:
	case CAM_VFE_BUS_VER3_VFE_OUT_STATS_BHIST:
	case CAM_VFE_BUS_VER3_VFE_OUT_STATS_RS:
	case CAM_VFE_BUS_VER3_VFE_OUT_STATS_CS:
	case CAM_VFE_BUS_VER3_VFE_OUT_STATS_IHIST:
	case CAM_VFE_BUS_VER3_VFE_OUT_STATS_CAF:
	case CAM_VFE_BUS_VER3_VFE_OUT_STATS_BAYER_RS:
	case CAM_VFE_BUS_VER3_VFE_OUT_STATS_ALSC:
	case CAM_VFE_BUS_VER3_VFE_OUT_AWB_BFW:
	case CAM_VFE_BUS_VER3_VFE_OUT_STATS_AEC_BE:
	case CAM_VFE_BUS_VER3_VFE_OUT_LTM_STATS:
	case CAM_VFE_BUS_VER3_VFE_OUT_STATS_GTM_BHIST:
	case CAM_VFE_BUS_VER3_VFE_OUT_STATS_BG:
	case CAM_VFE_BUS_VER3_VFE_OUT_STATS_TMC_BHIST:
	case CAM_VFE_BUS_VER3_VFE_OUT_STATS_AF_BHIST:
	case CAM_VFE_BUS_VER3_VFE_OUT_STATS_AEC_BHIST:
	case CAM_VFE_BUS_VER3_VFE_OUT_PDAF_PREPROCESSED2:
	default:
		return false;
	}
}

static enum cam_vfe_bus_ver3_vfe_out_type
	cam_vfe_bus_ver3_get_out_res_id_and_index(
	struct cam_vfe_bus_ver3_priv  *bus_priv,
	uint32_t res_type, uint32_t  *index)
{
	uint32_t  vfe_out_type;

	switch (res_type) {
	case CAM_ISP_IFE_OUT_RES_FULL:
		vfe_out_type = CAM_VFE_BUS_VER3_VFE_OUT_FULL;
		break;
	case CAM_ISP_IFE_OUT_RES_DS4:
		vfe_out_type = CAM_VFE_BUS_VER3_VFE_OUT_DS4;
		break;
	case CAM_ISP_IFE_OUT_RES_DS16:
		vfe_out_type = CAM_VFE_BUS_VER3_VFE_OUT_DS16;
		break;
	case CAM_ISP_IFE_OUT_RES_FD:
		vfe_out_type = CAM_VFE_BUS_VER3_VFE_OUT_FD;
		break;
	case CAM_ISP_IFE_OUT_RES_RAW_DUMP:
		vfe_out_type = CAM_VFE_BUS_VER3_VFE_OUT_RAW_DUMP;
		break;
	case CAM_ISP_IFE_OUT_RES_2PD:
		vfe_out_type = CAM_VFE_BUS_VER3_VFE_OUT_2PD;
		break;
	case CAM_ISP_IFE_OUT_RES_RDI_0:
		vfe_out_type = CAM_VFE_BUS_VER3_VFE_OUT_RDI0;
		break;
	case CAM_ISP_IFE_OUT_RES_RDI_1:
		vfe_out_type = CAM_VFE_BUS_VER3_VFE_OUT_RDI1;
		break;
	case CAM_ISP_IFE_OUT_RES_RDI_2:
		vfe_out_type = CAM_VFE_BUS_VER3_VFE_OUT_RDI2;
		break;
	case CAM_ISP_IFE_OUT_RES_RDI_3:
		vfe_out_type = CAM_VFE_BUS_VER3_VFE_OUT_RDI3;
		break;
	case CAM_ISP_IFE_OUT_RES_STATS_HDR_BE:
		vfe_out_type = CAM_VFE_BUS_VER3_VFE_OUT_STATS_HDR_BE;
		break;
	case CAM_ISP_IFE_OUT_RES_STATS_HDR_BHIST:
		vfe_out_type = CAM_VFE_BUS_VER3_VFE_OUT_STATS_HDR_BHIST;
		break;
	case CAM_ISP_IFE_OUT_RES_STATS_TL_BG:
		vfe_out_type = CAM_VFE_BUS_VER3_VFE_OUT_STATS_TL_BG;
		break;
	case CAM_ISP_IFE_OUT_RES_STATS_BF:
		vfe_out_type = CAM_VFE_BUS_VER3_VFE_OUT_STATS_BF;
		break;
	case CAM_ISP_IFE_OUT_RES_STATS_AWB_BG:
		vfe_out_type = CAM_VFE_BUS_VER3_VFE_OUT_STATS_AWB_BG;
		break;
	case CAM_ISP_IFE_OUT_RES_STATS_BHIST:
		vfe_out_type = CAM_VFE_BUS_VER3_VFE_OUT_STATS_BHIST;
		break;
	case CAM_ISP_IFE_OUT_RES_STATS_RS:
		vfe_out_type = CAM_VFE_BUS_VER3_VFE_OUT_STATS_RS;
		break;
	case CAM_ISP_IFE_OUT_RES_STATS_CS:
		vfe_out_type = CAM_VFE_BUS_VER3_VFE_OUT_STATS_CS;
		break;
	case CAM_ISP_IFE_OUT_RES_STATS_IHIST:
		vfe_out_type = CAM_VFE_BUS_VER3_VFE_OUT_STATS_IHIST;
		break;
	case CAM_ISP_IFE_OUT_RES_FULL_DISP:
		vfe_out_type = CAM_VFE_BUS_VER3_VFE_OUT_FULL_DISP;
		break;
	case CAM_ISP_IFE_OUT_RES_DS4_DISP:
		vfe_out_type = CAM_VFE_BUS_VER3_VFE_OUT_DS4_DISP;
		break;
	case CAM_ISP_IFE_OUT_RES_DS16_DISP:
		vfe_out_type = CAM_VFE_BUS_VER3_VFE_OUT_DS16_DISP;
		break;
	case CAM_ISP_IFE_OUT_RES_LCR:
		vfe_out_type = CAM_VFE_BUS_VER3_VFE_OUT_LCR;
		break;
	case CAM_ISP_IFE_OUT_RES_AWB_BFW:
		vfe_out_type = CAM_VFE_BUS_VER3_VFE_OUT_AWB_BFW;
		break;
	case CAM_ISP_IFE_OUT_RES_SPARSE_PD:
		vfe_out_type = CAM_VFE_BUS_VER3_VFE_OUT_SPARSE_PD;
		break;
	case CAM_ISP_IFE_OUT_RES_PREPROCESS_2PD:
		vfe_out_type = CAM_VFE_BUS_VER3_VFE_OUT_PREPROCESS_2PD;
		break;
	case CAM_ISP_IFE_OUT_RES_STATS_AEC_BE:
		vfe_out_type = CAM_VFE_BUS_VER3_VFE_OUT_STATS_AEC_BE;
		break;
	case CAM_ISP_IFE_OUT_RES_LTM_STATS:
		vfe_out_type = CAM_VFE_BUS_VER3_VFE_OUT_LTM_STATS;
		break;
	case CAM_ISP_IFE_OUT_RES_STATS_GTM_BHIST:
		vfe_out_type = CAM_VFE_BUS_VER3_VFE_OUT_STATS_GTM_BHIST;
		break;
	case CAM_ISP_IFE_LITE_OUT_RES_STATS_BG:
		vfe_out_type = CAM_VFE_BUS_VER3_VFE_OUT_STATS_BG;
		break;
	case CAM_ISP_IFE_LITE_OUT_RES_PREPROCESS_RAW:
		vfe_out_type = CAM_VFE_BUS_VER3_VFE_OUT_PREPROCESS_RAW;
		break;
	case CAM_ISP_IFE_OUT_RES_STATS_CAF:
		vfe_out_type = CAM_VFE_BUS_VER3_VFE_OUT_STATS_CAF;
		break;
	case CAM_ISP_IFE_OUT_RES_STATS_BAYER_RS:
		vfe_out_type = CAM_VFE_BUS_VER3_VFE_OUT_STATS_BAYER_RS;
		break;
	case CAM_ISP_IFE_OUT_RES_PDAF_PARSED_DATA:
		vfe_out_type = CAM_VFE_BUS_VER3_VFE_OUT_PDAF_PARSED;
		break;
	case CAM_ISP_IFE_OUT_RES_STATS_ALSC:
		vfe_out_type = CAM_VFE_BUS_VER3_VFE_OUT_STATS_ALSC;
		break;
	case CAM_ISP_IFE_OUT_RES_DS2:
		vfe_out_type = CAM_VFE_BUS_VER3_VFE_OUT_DS2;
		break;
	case CAM_ISP_IFE_OUT_RES_IR:
		vfe_out_type = CAM_VFE_BUS_VER3_VFE_OUT_IR;
		break;
	case CAM_ISP_IFE_OUT_RES_RDI_4:
		vfe_out_type = CAM_VFE_BUS_VER3_VFE_OUT_RDI4;
		break;
	case CAM_ISP_IFE_OUT_RES_STATS_TMC_BHIST:
		vfe_out_type = CAM_VFE_BUS_VER3_VFE_OUT_STATS_TMC_BHIST;
		break;
	case CAM_ISP_IFE_OUT_RES_STATS_AF_BHIST:
		vfe_out_type = CAM_VFE_BUS_VER3_VFE_OUT_STATS_AF_BHIST;
		break;
	case CAM_ISP_IFE_OUT_RES_STATS_AEC_BHIST:
		vfe_out_type = CAM_VFE_BUS_VER3_VFE_OUT_STATS_AEC_BHIST;
		break;
	case CAM_ISP_IFE_OUT_RES_FD2:
		vfe_out_type = CAM_VFE_BUS_VER3_VFE_OUT_FD2;
		break;
	case CAM_ISP_IFE_OUT_PDAF_PREPROCESSED2:
		vfe_out_type = CAM_VFE_BUS_VER3_VFE_OUT_PDAF_PREPROCESSED2;
		break;
	case CAM_ISP_IFE_OUT_RES_IDEAL_RAW:
		vfe_out_type = CAM_VFE_BUS_VER3_VFE_OUT_IDEAL_RAW;
		break;
	case CAM_ISP_IFE_OUT_RES_PDAF:
		vfe_out_type = CAM_VFE_BUS_VER3_VFE_OUT_PDAF;
		break;
	default:
		CAM_WARN(CAM_ISP, "VFE:%u Invalid isp res id: %d , assigning max",
			bus_priv->common_data.core_index, res_type);
		vfe_out_type = CAM_VFE_BUS_VER3_VFE_OUT_MAX;
		*index = CAM_VFE_BUS_VER3_VFE_OUT_MAX;
		return vfe_out_type;
	}

	*index = bus_priv->vfe_out_map_outtype[vfe_out_type];

	return vfe_out_type;
}

static enum cam_vfe_bus_ver3_packer_format
	cam_vfe_bus_ver3_get_packer_fmt(uint32_t out_fmt, int wm_index)
{
	switch (out_fmt) {
	case CAM_FORMAT_MIPI_RAW_6:
	case CAM_FORMAT_MIPI_RAW_16:
	case CAM_FORMAT_PLAIN16_8:
	case CAM_FORMAT_PLAIN128:
	case CAM_FORMAT_PD8:
		return PACKER_FMT_VER3_PLAIN_128;
	case CAM_FORMAT_MIPI_RAW_8:
	case CAM_FORMAT_PLAIN8:
		return PACKER_FMT_VER3_PLAIN_8;
	case CAM_FORMAT_MIPI_RAW_10:
		return PACKER_FMT_VER3_MIPI10;
	case CAM_FORMAT_MIPI_RAW_12:
		return PACKER_FMT_VER3_MIPI12;
	case CAM_FORMAT_MIPI_RAW_14:
		return PACKER_FMT_VER3_MIPI14;
	case CAM_FORMAT_MIPI_RAW_20:
		return PACKER_FMT_VER3_MIPI20;
	case CAM_FORMAT_NV21:
		if ((wm_index == 1) || (wm_index == 3) || (wm_index == 5))
			return PACKER_FMT_VER3_PLAIN_8_LSB_MSB_10_ODD_EVEN;
		fallthrough;
	case CAM_FORMAT_NV12:
	case CAM_FORMAT_UBWC_NV12:
	case CAM_FORMAT_UBWC_NV12_4R:
	case CAM_FORMAT_Y_ONLY:
		return PACKER_FMT_VER3_PLAIN_8_LSB_MSB_10;
	case CAM_FORMAT_PLAIN16_10:
	case CAM_FORMAT_PLAIN16_10_LSB:
		return PACKER_FMT_VER3_PLAIN_16_10BPP;
	case CAM_FORMAT_PLAIN16_12:
	case CAM_FORMAT_GBR_LINEAR_PLAIN16_12:
		return PACKER_FMT_VER3_PLAIN_16_12BPP;
	case CAM_FORMAT_PLAIN16_14:
	case CAM_FORMAT_GBR_LINEAR_PLAIN16_14:
		return PACKER_FMT_VER3_PLAIN_16_14BPP;
	case CAM_FORMAT_PLAIN16_16:
	case CAM_FORMAT_GBR_LINEAR_PLAIN16_16:
	case CAM_FORMAT_GBR_UBWC_P016:
	case CAM_FORMAT_BAYER_UBWC_P016:
	case CAM_FORMAT_YUV422_PLAIN16:
		return PACKER_FMT_VER3_PLAIN_16_16BPP;
	case CAM_FORMAT_UBWC_G016_Y:
	case CAM_FORMAT_UBWC_G016_UV:
	case CAM_FORMAT_UBWC_BAYER16:
		return PACKER_FMT_VER3_PLAIN_16_16BPP;
	case CAM_FORMAT_PLAIN32:
	case CAM_FORMAT_ARGB:
		return PACKER_FMT_VER3_PLAIN_32;
	case CAM_FORMAT_PLAIN32_20:
		return PACKER_FMT_VER3_PLAIN32_20BPP;
	case CAM_FORMAT_PLAIN64:
	case CAM_FORMAT_ARGB_16:
	case CAM_FORMAT_PD10:
		return PACKER_FMT_VER3_PLAIN_64;
	case CAM_FORMAT_UBWC_TP10:
	case CAM_FORMAT_GBR_UBWC_TP10:
	case CAM_FORMAT_BAYER_UBWC_TP10:
	case CAM_FORMAT_TP10:
	case CAM_FORMAT_GBR_TP10:
	case CAM_FORMAT_UBWC_P210:
	case CAM_FORMAT_YUV444_P010:
		return PACKER_FMT_VER3_TP_10;
	default:
		return PACKER_FMT_VER3_MAX;
	}
	return PACKER_FMT_VER3_MAX;
}

static int cam_vfe_bus_ver3_update_wm_packer_fmt(
	struct cam_vfe_bus_ver3_priv         *bus_priv,
	struct cam_vfe_bus_ver3_wm_cfg_data  *cfg,
	struct cam_vfe_bus_ver3_vfe_out_data *vfe_out,
	int                                   plane_id)
{
	uint64_t supported_pack_formats;
	uint64_t supported_formats;
	struct cam_vfe_bus_ver3_reg_offset_bus_client *c_reg = NULL;
	struct cam_vfe_bus_ver3_wm_resource_data  *wm_data   = NULL;

	if (plane_id >= vfe_out->num_wm) {
		CAM_ERR(CAM_ISP, "VFE[%u] plane_id %u num_wm %u, out_type %u",
			vfe_out->common_data->core_index, plane_id, vfe_out->num_wm,
			vfe_out->out_type);
		return -EINVAL;
	}

	wm_data = vfe_out->wm_res[plane_id]->res_priv;
	c_reg = &bus_priv->bus_hw_info->bus_client_reg[wm_data->index];
	supported_formats = c_reg->supported_formats;
	supported_pack_formats = c_reg->supported_pack_formats;

	if ((supported_formats && supported_pack_formats) ||
		(!supported_formats && !supported_pack_formats)) {
		CAM_ERR(CAM_ISP,
			"VFE[%u] %s: Invalid config, supported_formats %u, supported_pack_formats %llu",
			vfe_out->common_data->core_index, vfe_out->wm_res[plane_id]->res_name,
			supported_formats, supported_pack_formats);
		return -EINVAL;
	} else if (supported_formats &&
		(!(supported_formats & BIT_ULL(cfg->format)))) {
		CAM_ERR(CAM_ISP, "VFE[%u] %s Invalid format %d out_type:%d supported_formats %llu",
			vfe_out->common_data->core_index, vfe_out->wm_res[plane_id]->res_name,
			cfg->format, vfe_out->out_type, supported_formats);
		return -EINVAL;
	}

	cfg->pack_fmt = cam_vfe_bus_ver3_get_packer_fmt(cfg->format, wm_data->index);
	if (cfg->pack_fmt == PACKER_FMT_VER3_MAX) {
		CAM_ERR(CAM_ISP,
			"VFE[%u] %s format %d out_type:%d supported_formats %llu pack_fmt %u",
			vfe_out->common_data->core_index, vfe_out->wm_res[plane_id]->res_name,
			cfg->format, vfe_out->out_type, supported_formats, cfg->pack_fmt);
			return -EINVAL;
	}

	switch (vfe_out->out_type) {
	case CAM_VFE_BUS_VER3_VFE_OUT_RDI0:
	case CAM_VFE_BUS_VER3_VFE_OUT_RDI1:
	case CAM_VFE_BUS_VER3_VFE_OUT_RDI2:
	case CAM_VFE_BUS_VER3_VFE_OUT_RDI3:
	case CAM_VFE_BUS_VER3_VFE_OUT_RDI4:
		if (!wm_data->use_wm_pack)
			cfg->pack_fmt = PACKER_FMT_VER3_PLAIN_128;
		break;
	default:
		break;
	}

	if (supported_pack_formats && (!(supported_pack_formats & BIT_ULL(cfg->pack_fmt)))) {
		CAM_ERR(CAM_ISP,
			"VFE:%u WM:%u %s format %d out_type:%d supported_pack_formats %llu, packer_fmt %u",
			vfe_out->common_data->core_index, wm_data->index,
			vfe_out->wm_res[plane_id]->res_name, cfg->format, vfe_out->out_type,
			supported_pack_formats, cfg->pack_fmt, cfg->pack_fmt);
		return -EINVAL;
	}

	/* LSB aligned */
	if (cam_vfe_bus_ver3_needs_lsb_alignment(cfg->format))
		cfg->pack_fmt |= (1 << bus_priv->common_data.pack_align_shift);

	CAM_DBG(CAM_ISP,
		"VFE:%u WM:%u %s format %d out_type:%d supported_pack_formats %llu pack_fmt %u",
		vfe_out->common_data->core_index, wm_data->index,
		vfe_out->wm_res[plane_id]->res_name, cfg->format, vfe_out->out_type,
		supported_pack_formats, cfg->pack_fmt);

	return 0;
}

static int cam_vfe_bus_ver3_handle_rup_top_half(uint32_t evt_id,
	struct cam_irq_th_payload *th_payload)
{
	int32_t                                     rc;
	int                                         i;
	struct cam_isp_resource_node               *vfe_out = NULL;
	struct cam_vfe_bus_ver3_vfe_out_data       *rsrc_data = NULL;
	struct cam_vfe_bus_irq_evt_payload         *evt_payload;
	uint32_t irq_status;

	vfe_out = th_payload->handler_priv;
	if (!vfe_out) {
		CAM_ERR_RATE_LIMIT(CAM_ISP, "No resource");
		return -ENODEV;
	}

	rsrc_data = vfe_out->res_priv;

	CAM_DBG(CAM_ISP, "VFE:%u Bus IRQ status_0: 0x%X",
		rsrc_data->common_data->core_index,
		th_payload->evt_status_arr[0]);

	rc  = cam_vfe_bus_ver3_get_evt_payload(rsrc_data->common_data,
		&evt_payload);

	if (rc) {
		CAM_INFO_RATE_LIMIT(CAM_ISP,
			"VFE:%u Bus IRQ status_0: 0x%X",
			rsrc_data->common_data->core_index,
			th_payload->evt_status_arr[0]);
		return rc;
	}

	evt_payload->core_index = rsrc_data->common_data->core_index;
	evt_payload->evt_id  = evt_id;
	for (i = 0; i < th_payload->num_registers; i++)
		evt_payload->irq_reg_val[i] = th_payload->evt_status_arr[i];

	irq_status =
		th_payload->evt_status_arr[CAM_IFE_IRQ_BUS_VER3_REG_STATUS0];

	trace_cam_log_event("RUP", "RUP_IRQ", irq_status, 0);

	th_payload->evt_payload_priv = evt_payload;

	return rc;
}

static void cam_vfe_bus_ver3_print_constraint_errors(
	struct cam_vfe_bus_ver3_priv *bus_priv,
	uint8_t *wm_name,
	uint32_t constraint_errors)
{
	uint32_t i;

	CAM_DBG(CAM_ISP, "VFE[%u] Constraint violation bitflags: 0x%X",
		bus_priv->common_data.core_index, constraint_errors);

	for (i = 0; i < bus_priv->num_cons_err; i++) {
		if (bus_priv->constraint_error_list[i].bitmask & constraint_errors) {
			CAM_ERR(CAM_ISP, "SW: Constraint Violation");
			CAM_ERR(CAM_ISP,
				"Write master name: %s, violated constraint description: %s",
				wm_name, bus_priv->constraint_error_list[i].error_description);
		}
	}
}

static void cam_vfe_bus_ver3_get_constraint_errors(
	struct cam_vfe_bus_ver3_priv *bus_priv)
{
	uint32_t i, j, constraint_errors;
	uint8_t *wm_name = NULL;
	struct cam_isp_resource_node              *out_rsrc_node = NULL;
	struct cam_vfe_bus_ver3_vfe_out_data      *out_rsrc_data = NULL;
	struct cam_vfe_bus_ver3_wm_resource_data  *wm_data   = NULL;

	for (i = 0; i < bus_priv->num_out; i++) {
		out_rsrc_node = &bus_priv->vfe_out[i];
		if (!out_rsrc_node || !out_rsrc_node->res_priv) {
			CAM_DBG(CAM_ISP,
				"VFE:%u out:%d out rsrc node or data is NULL",
				bus_priv->common_data.core_index, i);
			continue;
		}
		out_rsrc_data = out_rsrc_node->res_priv;
		for (j = 0; j < out_rsrc_data->num_wm; j++) {
			wm_data = out_rsrc_data->wm_res[j]->res_priv;
			wm_name = out_rsrc_data->wm_res[j]->res_name;
			if (wm_data) {
				constraint_errors = cam_io_r_mb(
					bus_priv->common_data.mem_base +
					wm_data->client_base +
					wm_data->hw_regs->debug_status_1);
				if (!constraint_errors)
					continue;

				cam_vfe_bus_ver3_print_constraint_errors(
					bus_priv, wm_name, constraint_errors);
			}
		}
	}
}

static enum cam_isp_hw_vfe_in_mux
	cam_vfe_bus_ver3_get_rup_comp_res_id(uint32_t  res_id)
{
	switch (res_id) {
	case CAM_ISP_IFE_OUT_RES_RDI_0:
		return CAM_ISP_HW_VFE_IN_RDI0;
	case CAM_ISP_IFE_OUT_RES_RDI_1:
		return CAM_ISP_HW_VFE_IN_RDI1;
	case CAM_ISP_IFE_OUT_RES_RDI_2:
		return CAM_ISP_HW_VFE_IN_RDI2;
	case CAM_ISP_IFE_OUT_RES_RDI_3:
		return CAM_ISP_HW_VFE_IN_RDI3;
	case CAM_ISP_IFE_OUT_RES_RDI_4:
		return CAM_ISP_HW_VFE_IN_RDI4;
	case CAM_ISP_IFE_OUT_RES_2PD:
		return CAM_ISP_HW_VFE_IN_PDLIB;
	case CAM_ISP_IFE_OUT_RES_LCR:
		return CAM_ISP_HW_VFE_IN_LCR;
	default:
		return CAM_ISP_HW_VFE_IN_CAMIF;
	}
}

static int cam_vfe_bus_ver3_handle_rup_bottom_half(void *handler_priv,
	void *evt_payload_priv)
{
	int                                   ret = CAM_VFE_IRQ_STATUS_ERR;
	struct cam_vfe_bus_irq_evt_payload   *payload;
	struct cam_isp_resource_node         *vfe_out = NULL;
	struct cam_vfe_bus_ver3_vfe_out_data *rsrc_data = NULL;
	struct cam_isp_hw_event_info          evt_info;
	uint32_t                              irq_status, i;

	if (!handler_priv || !evt_payload_priv) {
		CAM_ERR(CAM_ISP, "Invalid params");
		return ret;
	}

	payload = evt_payload_priv;
	vfe_out = handler_priv;
	rsrc_data = vfe_out->res_priv;

	if (!rsrc_data->common_data->event_cb) {
		CAM_ERR(CAM_ISP, "VFE:%u Callback to HW MGR not found", vfe_out->hw_intf->hw_idx);
		return ret;
	}

	irq_status = payload->irq_reg_val[CAM_IFE_IRQ_BUS_VER3_REG_STATUS0];

	evt_info.hw_type  = CAM_ISP_HW_TYPE_VFE;
	evt_info.hw_idx = rsrc_data->common_data->core_index;
	evt_info.res_type = CAM_ISP_RESOURCE_VFE_IN;

	for (i = 0; i < CAM_VFE_BUS_VER3_SRC_GRP_MAX; i++) {
		if (irq_status & BIT(i)) {
			evt_info.res_id = cam_vfe_bus_ver3_get_rup_comp_res_id(vfe_out->res_id);
			CAM_DBG(CAM_ISP, "VFE:%u Received RUP_grp:%d",
				evt_info.hw_idx, evt_info.res_id);

			rsrc_data->common_data->event_cb(
				rsrc_data->priv, CAM_ISP_HW_EVENT_REG_UPDATE,
				(void *)&evt_info);
			break;
		}
	}

	ret = CAM_VFE_IRQ_STATUS_SUCCESS;

	CAM_DBG(CAM_ISP,
		"VFE:%u Bus RUP IRQ status_0:0x%X rc:%d",
		evt_info.hw_idx, CAM_ISP_HW_EVENT_REG_UPDATE, irq_status, ret);

	cam_vfe_bus_ver3_put_evt_payload(rsrc_data->common_data, &payload);

	return ret;
}

/* lsb alignemnt needs to be set only if the format has padding bits */
static inline bool cam_vfe_bus_ver3_needs_lsb_alignment(uint32_t format)
{
	switch (format) {
	case CAM_FORMAT_PLAIN16_8:
	case CAM_FORMAT_PLAIN16_10:
	case CAM_FORMAT_PLAIN16_12:
	case CAM_FORMAT_PLAIN16_14:
	case CAM_FORMAT_PLAIN32_20:
	case CAM_FORMAT_PLAIN16_10_LSB:
		return true;
	}

	return false;
}

static inline void cam_vfe_bus_ver3_config_frame_based_rdi_wm(
	struct cam_vfe_bus_ver3_wm_resource_data  *rsrc_data)
{
	rsrc_data->cfg.width = CAM_VFE_RDI_BUS_DEFAULT_WIDTH;
	rsrc_data->cfg.height = 0;
	rsrc_data->cfg.stride = CAM_VFE_RDI_BUS_DEFAULT_STRIDE;
	rsrc_data->cfg.en_cfg =
		(rsrc_data->common_data->common_reg->wm_mode_val[CAM_VFE_WM_FRAME_BASED_MODE] <<
			rsrc_data->common_data->common_reg->wm_mode_shift) |
			(1 << rsrc_data->common_data->common_reg->wm_en_shift);
}

static int cam_vfe_bus_ver3_config_rdi_wm(
	struct cam_vfe_bus_ver3_wm_resource_data  *rsrc_data)
{
	struct cam_vfe_bus_ver3_reg_offset_common *common_reg = rsrc_data->common_data->common_reg;


	if (rsrc_data->wm_mode == CAM_VFE_WM_FRAME_BASED_MODE)
		cam_vfe_bus_ver3_config_frame_based_rdi_wm(rsrc_data);
	else if (rsrc_data->wm_mode == CAM_VFE_WM_LINE_BASED_MODE)
		rsrc_data->cfg.en_cfg = (common_reg->wm_mode_val[CAM_VFE_WM_LINE_BASED_MODE] <<
			common_reg->wm_mode_shift) | (1 << common_reg->wm_en_shift);
	else {
		CAM_WARN(CAM_ISP, "No index mode %d is supported for VFE: %u  WM: %u",
			rsrc_data->wm_mode,
			rsrc_data->common_data->core_index,
			rsrc_data->index);
		return 0;
	}

	switch (rsrc_data->cfg.format) {
	case CAM_FORMAT_MIPI_RAW_10:
		if (rsrc_data->use_wm_pack && rsrc_data->wm_mode == CAM_VFE_WM_LINE_BASED_MODE)
			rsrc_data->cfg.width = ALIGNUP((rsrc_data->cfg.width), 8);
		else if (rsrc_data->wm_mode == CAM_VFE_WM_LINE_BASED_MODE)
			rsrc_data->cfg.width = ALIGNUP((rsrc_data->cfg.width * 5) / 4, 16) / 16;

		break;
	case CAM_FORMAT_MIPI_RAW_6:
		if (rsrc_data->wm_mode == CAM_VFE_WM_LINE_BASED_MODE)
			rsrc_data->cfg.width = ALIGNUP((rsrc_data->cfg.width * 3) / 4, 16) / 16;

		break;
	case CAM_FORMAT_MIPI_RAW_8:
	case CAM_FORMAT_YUV422:
		if (rsrc_data->wm_mode == CAM_VFE_WM_LINE_BASED_MODE)
			rsrc_data->cfg.width = ALIGNUP(rsrc_data->cfg.width, 16) / 16;

		break;
	case CAM_FORMAT_MIPI_RAW_12:
		if (rsrc_data->use_wm_pack && rsrc_data->wm_mode == CAM_VFE_WM_LINE_BASED_MODE)
			rsrc_data->cfg.width = ALIGNUP((rsrc_data->cfg.width), 8);
		else if (rsrc_data->wm_mode == CAM_VFE_WM_LINE_BASED_MODE)
			rsrc_data->cfg.width = ALIGNUP((rsrc_data->cfg.width * 3) / 2, 16) / 16;

		break;
	case CAM_FORMAT_MIPI_RAW_14:
		if (rsrc_data->use_wm_pack && rsrc_data->wm_mode == CAM_VFE_WM_LINE_BASED_MODE)
			rsrc_data->cfg.width = ALIGNUP((rsrc_data->cfg.width), 8);
		else if (rsrc_data->wm_mode == CAM_VFE_WM_LINE_BASED_MODE)
			rsrc_data->cfg.width = ALIGNUP((rsrc_data->cfg.width * 7) / 4, 16) / 16;

		break;
	case CAM_FORMAT_MIPI_RAW_16:
		if (rsrc_data->wm_mode == CAM_VFE_WM_LINE_BASED_MODE)
			rsrc_data->cfg.width = ALIGNUP((rsrc_data->cfg.width * 2), 16) / 16;

		break;
	case CAM_FORMAT_MIPI_RAW_20:
		if (rsrc_data->use_wm_pack && rsrc_data->wm_mode == CAM_VFE_WM_LINE_BASED_MODE)
			rsrc_data->cfg.width = ALIGNUP((rsrc_data->cfg.width), 8);
		else if (rsrc_data->wm_mode == CAM_VFE_WM_LINE_BASED_MODE)
			rsrc_data->cfg.width = ALIGNUP((rsrc_data->cfg.width * 5) / 2, 16) / 16;

		break;
	case CAM_FORMAT_PLAIN128:
		if (rsrc_data->wm_mode == CAM_VFE_WM_LINE_BASED_MODE)
			rsrc_data->cfg.width = ALIGNUP((rsrc_data->cfg.width * 16), 16) / 16;

		break;
	case CAM_FORMAT_PLAIN32_20:
		if (rsrc_data->wm_mode == CAM_VFE_WM_LINE_BASED_MODE)
			rsrc_data->cfg.width = ALIGNUP((rsrc_data->cfg.width * 4), 16) / 16;

		break;
	case CAM_FORMAT_PLAIN8:
		rsrc_data->cfg.en_cfg = (common_reg->wm_mode_val[rsrc_data->wm_mode] <<
			common_reg->wm_mode_shift) | (1 << common_reg->wm_en_shift);
		rsrc_data->cfg.stride = rsrc_data->cfg.width;
		rsrc_data->cfg.width = ALIGNUP(rsrc_data->cfg.width, 16) / 16;
		break;
	case CAM_FORMAT_PLAIN16_10:
	case CAM_FORMAT_PLAIN16_12:
	case CAM_FORMAT_PLAIN16_14:
	case CAM_FORMAT_PLAIN16_16:
	case CAM_FORMAT_PLAIN16_10_LSB:
		if (rsrc_data->use_wm_pack && rsrc_data->wm_mode == CAM_VFE_WM_LINE_BASED_MODE)
			rsrc_data->cfg.width = ALIGNUP((rsrc_data->cfg.width), 8);
		else if (rsrc_data->wm_mode == CAM_VFE_WM_LINE_BASED_MODE)
			rsrc_data->cfg.width = ALIGNUP(rsrc_data->cfg.width * 2, 16) / 16;
		break;
	case CAM_FORMAT_PLAIN64:
		rsrc_data->cfg.width = ALIGNUP(rsrc_data->cfg.width * 8, 16) / 16;
		rsrc_data->cfg.en_cfg = (common_reg->wm_mode_val[CAM_VFE_WM_LINE_BASED_MODE] <<
			common_reg->wm_mode_shift) | (1 << common_reg->wm_en_shift);
		break;
	case CAM_FORMAT_YUV422_10:
		if (rsrc_data->wm_mode == CAM_VFE_WM_LINE_BASED_MODE) {
			rsrc_data->cfg.en_cfg =
				(common_reg->wm_mode_val[CAM_VFE_WM_LINE_BASED_MODE] <<
				common_reg->wm_mode_shift) | (1 << common_reg->wm_en_shift);
			rsrc_data->cfg.width = ALIGNUP((rsrc_data->cfg.width * 5) / 4, 16) / 16;
		}

		break;
	default:
		CAM_ERR(CAM_ISP, "VFE:%u Unsupported RDI format %d",
			rsrc_data->common_data->core_index, rsrc_data->cfg.format);
		return -EINVAL;
	}

	return 0;
}

static int cam_vfe_bus_ver3_config_ports_with_ubwc(
	struct cam_vfe_bus_ver3_wm_resource_data  *rsrc_data,
	enum cam_vfe_bus_ver3_vfe_out_type      vfe_out_res_id,
	enum cam_vfe_bus_plane_type                plane)
{
	struct cam_vfe_bus_ver3_reg_offset_common *common_reg = rsrc_data->common_data->common_reg;

	switch (rsrc_data->cfg.format) {
	case CAM_FORMAT_UBWC_NV12_4R:
	case CAM_FORMAT_UBWC_NV12:
	case CAM_FORMAT_UBWC_TP10:
	case CAM_FORMAT_UBWC_P016:
	case CAM_FORMAT_GBR_UBWC_TP10:
	case CAM_FORMAT_BAYER_UBWC_TP10:
	case CAM_FORMAT_PLAIN16_10:
	case CAM_FORMAT_PLAIN16_12:
	case CAM_FORMAT_PLAIN16_14:
	case CAM_FORMAT_PLAIN16_16:
	case CAM_FORMAT_MIPI_RAW_10:
	case CAM_FORMAT_MIPI_RAW_12:
	case CAM_FORMAT_MIPI_RAW_14:
	case CAM_FORMAT_PLAIN8:
	case CAM_FORMAT_NV21:
	case CAM_FORMAT_NV12:
	case CAM_FORMAT_Y_ONLY:
	case CAM_FORMAT_TP10:
	case CAM_FORMAT_GBR_TP10:
	case CAM_FORMAT_GBR_LINEAR_PLAIN16_12:
	case CAM_FORMAT_GBR_LINEAR_PLAIN16_14:
	case CAM_FORMAT_GBR_LINEAR_PLAIN16_16:
	case CAM_FORMAT_GBR_UBWC_P016:
	case CAM_FORMAT_BAYER_UBWC_P016:
	case CAM_FORMAT_YUV422_PLAIN16:
	case CAM_FORMAT_UBWC_P210:
	case CAM_FORMAT_YUV444_P010:
	case CAM_FORMAT_UBWC_G016_Y:
	case CAM_FORMAT_UBWC_G016_UV:
	case CAM_FORMAT_UBWC_BAYER16:
		switch (plane) {
		case PLANE_C:
			rsrc_data->cfg.height /= 2;
			break;
		case PLANE_Y:
			break;
		default:
			CAM_ERR(CAM_ISP, "Invalid plane %d", plane);
			return -EINVAL;
		}
		break;
	case CAM_FORMAT_PLAIN16_10_LSB:
		switch (plane) {
		case PLANE_C:
			rsrc_data->cfg.height /= 2;
			break;
		case PLANE_Y:
			break;
		default:
			CAM_ERR(CAM_ISP, "Invalid plane %d", plane);
			return -EINVAL;
		}
		break;
	case CAM_FORMAT_PD10:
		/**
		 * For PD10 format, on Lanai and older, width and height
		 * halved for all planes
		 */
		rsrc_data->cfg.width /= 2;
		rsrc_data->cfg.height /= 2;
		break;
	default:
		CAM_ERR(CAM_ISP, "Invalid format %d out_type:%d",
			rsrc_data->cfg.format, vfe_out_res_id);
		return -EINVAL;
	}

	rsrc_data->cfg.en_cfg = (common_reg->wm_mode_val[CAM_VFE_WM_LINE_BASED_MODE] <<
			common_reg->wm_mode_shift) | (1 << common_reg->wm_en_shift);
	CAM_DBG(CAM_ISP, "en_cfg: 0x%x", rsrc_data->cfg.en_cfg);

	return 0;
}

static int cam_vfe_bus_ver3_config_port(
	struct cam_vfe_bus_ver3_priv           *ver3_bus_priv,
	struct cam_vfe_bus_ver3_wm_resource_data  *rsrc_data,
	enum cam_vfe_bus_ver3_vfe_out_type      vfe_out_res_id,
	enum cam_vfe_bus_plane_type plane)
{
	int rc = 0;
	struct cam_vfe_bus_ver3_reg_offset_common *common_reg = rsrc_data->common_data->common_reg;

	if (rsrc_data->default_line_based)
		rsrc_data->wm_mode = CAM_VFE_WM_LINE_BASED_MODE;
	else
		rsrc_data->wm_mode = CAM_VFE_WM_FRAME_BASED_MODE;

	switch (vfe_out_res_id) {
	case CAM_VFE_BUS_VER3_VFE_OUT_RDI0:
	case CAM_VFE_BUS_VER3_VFE_OUT_RDI1:
	case CAM_VFE_BUS_VER3_VFE_OUT_RDI2:
	case CAM_VFE_BUS_VER3_VFE_OUT_RDI3:
	case CAM_VFE_BUS_VER3_VFE_OUT_RDI4:
		rc = cam_vfe_bus_ver3_config_rdi_wm(rsrc_data);
		if (rc)
			return rc;

		break;
	case CAM_VFE_BUS_VER3_VFE_OUT_FULL:
	case CAM_VFE_BUS_VER3_VFE_OUT_DS2:
	case CAM_VFE_BUS_VER3_VFE_OUT_DS4:
	case CAM_VFE_BUS_VER3_VFE_OUT_DS16:
	case CAM_VFE_BUS_VER3_VFE_OUT_FD:
	case CAM_VFE_BUS_VER3_VFE_OUT_FULL_DISP:
	case CAM_VFE_BUS_VER3_VFE_OUT_FD2:
	case CAM_VFE_BUS_VER3_VFE_OUT_IDEAL_RAW:
	case CAM_VFE_BUS_VER3_VFE_OUT_PDAF:
		rc = cam_vfe_bus_ver3_config_ports_with_ubwc(rsrc_data, vfe_out_res_id, plane);
		if (rc)
			return rc;

		break;
	case CAM_VFE_BUS_VER3_VFE_OUT_DS4_DISP:
	case CAM_VFE_BUS_VER3_VFE_OUT_DS16_DISP:
		rsrc_data->cfg.height = rsrc_data->cfg.height / 2;
		rsrc_data->cfg.width  = rsrc_data->cfg.width / 2;
		rsrc_data->cfg.en_cfg = (common_reg->wm_mode_val[CAM_VFE_WM_LINE_BASED_MODE] <<
			common_reg->wm_mode_shift) | (1 << common_reg->wm_en_shift);
		break;
	case CAM_VFE_BUS_VER3_VFE_OUT_STATS_HDR_BE:
	case CAM_VFE_BUS_VER3_VFE_OUT_STATS_HDR_BHIST:
	case CAM_VFE_BUS_VER3_VFE_OUT_STATS_TL_BG:
	case CAM_VFE_BUS_VER3_VFE_OUT_STATS_BF:
	case CAM_VFE_BUS_VER3_VFE_OUT_STATS_AWB_BG:
	case CAM_VFE_BUS_VER3_VFE_OUT_STATS_BHIST:
	case CAM_VFE_BUS_VER3_VFE_OUT_STATS_RS:
	case CAM_VFE_BUS_VER3_VFE_OUT_STATS_CS:
	case CAM_VFE_BUS_VER3_VFE_OUT_STATS_IHIST:
	case CAM_VFE_BUS_VER3_VFE_OUT_STATS_ALSC:
	case CAM_VFE_BUS_VER3_VFE_OUT_STATS_BG:
	case CAM_VFE_BUS_VER3_VFE_OUT_STATS_AF_BHIST:
	case CAM_VFE_BUS_VER3_VFE_OUT_STATS_TMC_BHIST:
	case CAM_VFE_BUS_VER3_VFE_OUT_STATS_AEC_BHIST:
	case CAM_VFE_BUS_VER3_VFE_OUT_STATS_AEC_BE:
	case CAM_VFE_BUS_VER3_VFE_OUT_STATS_BAYER_RS:
	case CAM_VFE_BUS_VER3_VFE_OUT_2PD:
	case CAM_VFE_BUS_VER3_VFE_OUT_STATS_GTM_BHIST:
	case CAM_VFE_BUS_VER3_VFE_OUT_PREPROCESS_RAW:
		rsrc_data->cfg.width = 0;
		rsrc_data->cfg.height = 0;
		rsrc_data->cfg.stride = 1;
		rsrc_data->cfg.en_cfg = (common_reg->wm_mode_val[CAM_VFE_WM_FRAME_BASED_MODE] <<
			common_reg->wm_mode_shift) | (1 << common_reg->wm_en_shift);
		break;
	case CAM_VFE_BUS_VER3_VFE_OUT_STATS_CAF:
		rsrc_data->cfg.en_cfg = (common_reg->wm_mode_val[CAM_VFE_WM_FRAME_BASED_MODE] <<
			common_reg->wm_mode_shift) | (1 << common_reg->wm_en_shift);
		break;
	case CAM_VFE_BUS_VER3_VFE_OUT_AWB_BFW:
		rsrc_data->cfg.width = 0;
		rsrc_data->cfg.height = 0;
		rsrc_data->cfg.en_cfg = (common_reg->wm_mode_val[CAM_VFE_WM_FRAME_BASED_MODE] <<
			common_reg->wm_mode_shift) | (1 << common_reg->wm_en_shift);
		break;
	case CAM_VFE_BUS_VER3_VFE_OUT_LCR:
	case CAM_VFE_BUS_VER3_VFE_OUT_PDAF_PARSED:
		rsrc_data->cfg.stride = ALIGNUP(rsrc_data->cfg.width * 2, 8);
		rsrc_data->cfg.en_cfg = (common_reg->wm_mode_val[CAM_VFE_WM_LINE_BASED_MODE] <<
			common_reg->wm_mode_shift) | (1 << common_reg->wm_en_shift);
		break;
	case CAM_VFE_BUS_VER3_VFE_OUT_RAW_DUMP:
		rsrc_data->cfg.stride = rsrc_data->cfg.width;
		rsrc_data->cfg.en_cfg = (common_reg->wm_mode_val[CAM_VFE_WM_LINE_BASED_MODE] <<
			common_reg->wm_mode_shift) | (1 << common_reg->wm_en_shift);
		break;
	case CAM_VFE_BUS_VER3_VFE_OUT_SPARSE_PD:
		rsrc_data->cfg.stride = ALIGNUP(rsrc_data->cfg.width * 2, 8);
		rsrc_data->cfg.en_cfg = (common_reg->wm_mode_val[CAM_VFE_WM_LINE_BASED_MODE] <<
			common_reg->wm_mode_shift) | (1 << common_reg->wm_en_shift);
		break;
	case CAM_VFE_BUS_VER3_VFE_OUT_PREPROCESS_2PD:
		rsrc_data->cfg.stride = ALIGNUP(rsrc_data->cfg.width * 2, 8);
		rsrc_data->cfg.en_cfg = (common_reg->wm_mode_val[CAM_VFE_WM_LINE_BASED_MODE] <<
			common_reg->wm_mode_shift) | (1 << common_reg->wm_en_shift);
		break;
	case CAM_VFE_BUS_VER3_VFE_OUT_LTM_STATS:
		rsrc_data->cfg.stride = ALIGNUP(rsrc_data->cfg.width * 4, 16);
		rsrc_data->cfg.en_cfg = (common_reg->wm_mode_val[CAM_VFE_WM_LINE_BASED_MODE] <<
			common_reg->wm_mode_shift) | (1 << common_reg->wm_en_shift);
		break;
	case CAM_VFE_BUS_VER3_VFE_OUT_IR:
		rsrc_data->cfg.stride = rsrc_data->cfg.width;
		rsrc_data->cfg.en_cfg = (common_reg->wm_mode_val[CAM_VFE_WM_LINE_BASED_MODE] <<
			common_reg->wm_mode_shift) | (1 << common_reg->wm_en_shift);
		break;
	case CAM_VFE_BUS_VER3_VFE_OUT_PDAF_PREPROCESSED2:
		rsrc_data->cfg.stride = ALIGNUP(rsrc_data->cfg.width * 2, 8);
		rsrc_data->cfg.en_cfg = (common_reg->wm_mode_val[CAM_VFE_WM_LINE_BASED_MODE] <<
			common_reg->wm_mode_shift) | (1 << common_reg->wm_en_shift);
		break;
	default:
		CAM_ERR(CAM_ISP, "Invalid out_type:%d requested", vfe_out_res_id);
		return -EINVAL;
	}

	return rc;
}

static int cam_vfe_bus_ver3_acquire_wm(
	struct cam_vfe_bus_ver3_priv           *ver3_bus_priv,
	struct cam_vfe_hw_vfe_out_acquire_args *out_acq_args,
	void                                   *worker_ctx,
	enum cam_vfe_bus_ver3_vfe_out_type      vfe_out_res_id,
	enum cam_vfe_bus_plane_type             plane,
	struct cam_isp_resource_node           *wm_res,
	enum cam_vfe_bus_ver3_comp_grp_type   *comp_grp_id,
	bool is_per_port_pre_acquired)
{
	int32_t wm_idx = 0, rc = 0;
	struct cam_vfe_bus_ver3_wm_resource_data  *rsrc_data = NULL;
	struct cam_vfe_bus_ver3_hw_info *bus_hw_info = NULL;

	if (wm_res->res_state != CAM_ISP_RESOURCE_STATE_AVAILABLE) {
		CAM_ERR(CAM_ISP, "VFE:%u WM:%d not available state:%d",
			wm_res->hw_intf->hw_idx, wm_idx, wm_res->res_state);
		return -EALREADY;
	}

	bus_hw_info = (struct cam_vfe_bus_ver3_hw_info *)ver3_bus_priv->bus_hw_info;
	rsrc_data = wm_res->res_priv;

	if (ver3_bus_priv->bus_hw_info->valid_wm_mask &&
		(!(BIT_ULL(rsrc_data->index) & ver3_bus_priv->bus_hw_info->valid_wm_mask))) {
		CAM_ERR(CAM_ISP, "WM index %u not supported, valid mask 0x%llx",
			rsrc_data->index, ver3_bus_priv->bus_hw_info->valid_wm_mask);
		return -EINVAL;
	}

	wm_idx = rsrc_data->index;
	rsrc_data->cfg.format = out_acq_args->out_port_info->format;
	rsrc_data->use_wm_pack = (out_acq_args->use_wm_pack ||
				out_acq_args->out_port_info->use_wm_pack);
	rsrc_data->cfg.width = out_acq_args->out_port_info->width;
	rsrc_data->cfg.height = out_acq_args->out_port_info->height;
	rsrc_data->acquired_width = out_acq_args->out_port_info->width;
	rsrc_data->acquired_height = out_acq_args->out_port_info->height;
	rsrc_data->is_dual = out_acq_args->is_dual;
	/* Set WM offset value to default */
	rsrc_data->cfg.offset  = 0;

	CAM_DBG(CAM_ISP,
		"VFE:%u WM:%d width %d height %d, use_wm_pack:%s",
		wm_res->hw_intf->hw_idx, rsrc_data->index,
		rsrc_data->cfg.width, rsrc_data->cfg.height,
		CAM_BOOL_TO_YESNO(rsrc_data->use_wm_pack));


	rc = cam_vfe_bus_ver3_config_port(ver3_bus_priv, rsrc_data, vfe_out_res_id, plane);
	if (rc) {
		CAM_ERR(CAM_ISP, "VFE:%u WM:%d %s Failed to configure port",
			rsrc_data->common_data->core_index, rsrc_data->index, wm_res->res_name);
		return rc;
	}

	if ((rsrc_data->cfg.en_cfg >> rsrc_data->common_data->common_reg->wm_mode_shift) !=
		rsrc_data->common_data->common_reg->wm_mode_val[rsrc_data->wm_mode]) {
		CAM_ERR(CAM_ISP,
			"VFE:%u WM:%d %s en_cfg: 0x%x does not have the required wm mode: %s value",
			rsrc_data->common_data->core_index, rsrc_data->index, wm_res->res_name,
			rsrc_data->cfg.en_cfg,
			cam_vfe_bus_ver3_wm_mode_to_string(rsrc_data->wm_mode));
		return -EINVAL;
	}

	*comp_grp_id = ver3_bus_priv->bus_hw_info->bus_client_reg[wm_idx].comp_group;

	if (out_acq_args->out_port_info->rcs_en) {
		rsrc_data->rcs_en = true;
		rsrc_data->cfg.en_cfg |=
			ver3_bus_priv->bus_hw_info->bus_client_reg[wm_idx].rcs_en_mask;
	}

	/* Acquire ownership */
	rc = cam_vmrm_soc_acquire_resources(CAM_HW_ID_IFE0 + rsrc_data->common_data->core_index);
	if (rc) {
		CAM_ERR(CAM_ISP, "VFE[%u] acquire ownership failed",
			rsrc_data->common_data->core_index);
		return rc;
	}

	wm_res->res_state = CAM_ISP_RESOURCE_STATE_RESERVED;
	if (is_per_port_pre_acquired)
		wm_res->is_per_port_pre_acquired = true;
	wm_res->worker_ctx = worker_ctx;

	CAM_DBG(CAM_ISP,
		"VFE:%u WM:%d %s processed width:%d height:%d stride:%d format:0x%X ubwc_cap:%s %s",
		rsrc_data->common_data->core_index, rsrc_data->index,
		wm_res->res_name, rsrc_data->cfg.width, rsrc_data->cfg.height,
		rsrc_data->cfg.stride, rsrc_data->cfg.format,
		CAM_BOOL_TO_YESNO(ver3_bus_priv->bus_hw_info->ubwc_clients_mask &
		BIT_ULL(rsrc_data->index)),
		cam_vfe_bus_ver3_wm_mode_to_string(rsrc_data->wm_mode));
	return 0;
}

static int cam_vfe_bus_ver3_release_wm(void   *bus_priv,
	struct cam_isp_resource_node     *wm_res)
{
	int rc = 0;
	struct cam_vfe_bus_ver3_wm_resource_data   *rsrc_data =
		wm_res->res_priv;

	rsrc_data->cfg.offset = 0;
	rsrc_data->cfg.width = 0;
	rsrc_data->cfg.height = 0;
	rsrc_data->cfg.stride = 0;
	rsrc_data->cfg.format = 0;
	rsrc_data->cfg.pack_fmt = 0;
	rsrc_data->burst_len = 0;
	rsrc_data->irq_subsample_period = 0;
	rsrc_data->irq_subsample_pattern = 0;
	rsrc_data->framedrop_period = 0;
	rsrc_data->framedrop_pattern = 0;
	rsrc_data->cfg.h_init = 0;
	rsrc_data->init_cfg_done = false;
	rsrc_data->hfr_cfg_done = false;
	rsrc_data->cfg.en_cfg = 0;
	rsrc_data->is_dual = 0;
	rsrc_data->rcs_en = false;
	memset(&rsrc_data->ubwc_cfg_data, 0, sizeof(struct cam_vfe_bus_ver3_wm_ubwc_cfg_data));

	if (rsrc_data->out_rsrc_data->mc_based || rsrc_data->out_rsrc_data->cntxt_cfg_except)
		memset(rsrc_data->mc_data, 0, sizeof(struct cam_vfe_bus_ver3_wm_mc_data) *
			CAM_ISP_MULTI_CTXT_MAX);

	wm_res->worker_ctx = NULL;
	wm_res->res_state = CAM_ISP_RESOURCE_STATE_AVAILABLE;

	rc = cam_vmrm_soc_release_resources(CAM_HW_ID_IFE0 + rsrc_data->common_data->core_index);
	if (rc) {
		CAM_ERR(CAM_ISP, "VFE[%u] vmrm soc release resources failed",
			rsrc_data->common_data->core_index);
		return rc;
	}

	CAM_DBG(CAM_ISP, "VFE:%u Release WM:%d %s",
		rsrc_data->common_data->core_index, rsrc_data->index,
		wm_res->res_name);

	return rc;
}

static int cam_vfe_bus_ver3_get_valid_hwfence_mode(uint32_t mode)
{
	int32_t valid_hwfence_mode = -1;

	if (mode == CAM_HW_FENCE_FRAME_BASED)
		valid_hwfence_mode = 0x2;

	else if (mode == CAM_HW_FENCE_SLICE_BASED)
		valid_hwfence_mode = 0x0;

	return valid_hwfence_mode;
}

static int cam_vfe_bus_ver3_config_hwfence_regs(
		struct cam_vfe_bus_ver3_wm_resource_data  *rsrc_data,
		dma_addr_t ipcc_computed_addr, uint32_t dest_hw_ipcc_id, uint32_t hw_cntxt_id)
{
	struct cam_vfe_bus_ver3_ipcc_out_info    *ipcc_out_info;
	struct cam_vfe_bus_ver3_common_data      *common_data;
	struct cam_vfe_bus_ver3_reg_offset_hw_fence_client *hw_fence_client;
	uint32_t fence_addr = 0, fence_offset = 0, fence_cfg1 = 0;
	uint32_t ipcc_addr = 0, ipcc_offset = 0, ipcc_cfg0 = 0;
	uint32_t offset_reg = 0;
	uint32_t valid_hwfence_mode;

	common_data = rsrc_data->common_data;
	hw_fence_client = (struct cam_vfe_bus_ver3_reg_offset_hw_fence_client *)
				(rsrc_data->hw_regs->hw_fence_regs);
	if (!hw_fence_client) {
		CAM_ERR(CAM_ISP, "VFE:%d WM:%d hw_fence_client is NULL",
			common_data->core_index, rsrc_data->index);
		return -EINVAL;
	}

	if (!rsrc_data->hwfence_mode) {

		if (rsrc_data->out_rsrc_data->num_wm > 1) {
			struct cam_vfe_bus_ver3_wm_resource_data *plane_y_data =
				rsrc_data->out_rsrc_data->wm_res[PLANE_Y]->res_priv;
			if (plane_y_data->hwfence_mode) {
				CAM_DBG(CAM_ISP,
					"VFE:%d WM:%d PLANE_C skipping fence reg clear, PLANE_Y hwfence_mode=%d",
					common_data->core_index, rsrc_data->index,
					plane_y_data->hwfence_mode);
				return 0;
			}
		}

		CAM_DBG(CAM_ISP, "HW fencing not enabled for this WM : %d",
			rsrc_data->index);
		offset_reg = rsrc_data->out_rsrc_data->hw_fence_base_offset +
			(rsrc_data->out_rsrc_data->ipcc_id *
			 rsrc_data->out_rsrc_data->hw_fence_client_offset) +
			(hw_cntxt_id * rsrc_data->out_rsrc_data->hw_fence_ctx_offset);
		cam_io_w(0x0, common_data->mem_base + common_data->bus_wr_base +
			hw_fence_client->ipcc_cfg_0 + offset_reg);
		cam_io_w(0x0, common_data->mem_base + common_data->bus_wr_base +
			hw_fence_client->fence_cfg_1 + offset_reg);
	} else {
		ipcc_out_info =
			&rsrc_data->out_rsrc_data->ipcc_out_info[hw_cntxt_id];

		if (!ipcc_out_info->queue_addr) {
			CAM_ERR(CAM_ISP,
				"VFE:%d WM:%d hw_cntxt_id:%d queue_addr is not configured",
				common_data->core_index, rsrc_data->index, hw_cntxt_id);
			return -EINVAL;
		}

		offset_reg = rsrc_data->out_rsrc_data->hw_fence_base_offset +
			(rsrc_data->out_rsrc_data->ipcc_id *
			 rsrc_data->out_rsrc_data->hw_fence_client_offset) +
			(hw_cntxt_id * rsrc_data->out_rsrc_data->hw_fence_ctx_offset);
		if (cam_smmu_is_expanded_memory()) {
			fence_addr =
				CAM_36BIT_INTF_GET_IOVA_BASE(ipcc_out_info->queue_addr);
			fence_offset =
				CAM_36BIT_INTF_GET_IOVA_OFFSET(ipcc_out_info->queue_addr);

			ipcc_addr =
				CAM_36BIT_INTF_GET_IOVA_BASE(ipcc_computed_addr);
			ipcc_offset =
				CAM_36BIT_INTF_GET_IOVA_OFFSET(ipcc_computed_addr);

			CAM_INFO(CAM_ISP,
					"VFE:%d WM:%d fence_addr: 0x%x offset: 0x%x ipcc addr: 0x%x offset: 0x%x",
					common_data->core_index, rsrc_data->index, fence_addr,
					fence_offset, ipcc_addr, ipcc_offset);
		} else {
			ipcc_addr = ipcc_computed_addr;
			fence_addr = ipcc_out_info->queue_addr;

			CAM_INFO(CAM_ISP, "VFE:%d WM:%d ipcc_addr  0x%X fence addr 0x%x",
					common_data->core_index, rsrc_data->index, ipcc_addr,
					fence_addr);
		}

		fence_offset = fence_offset << common_data->fence_offset_shift;

		/* Update offset */
		fence_cfg1 |= fence_offset;
		/* Choose size */
		fence_cfg1 |= 1 << common_data->fence_entry_size_shift;
		/* Set enable */
		fence_cfg1 |= 1;

		ipcc_cfg0 = ipcc_offset << common_data->ipcc_offset_shift;
		/* Mode config */
		valid_hwfence_mode =
			cam_vfe_bus_ver3_get_valid_hwfence_mode(rsrc_data->hwfence_mode);
		ipcc_cfg0 |= valid_hwfence_mode << common_data->ipcc_mode_config_shift;
		CAM_DBG(CAM_ISP, "valid_hwfence_mode %d ipcc_mode_config_shift %d",
			valid_hwfence_mode,
			common_data->ipcc_mode_config_shift);

		ipcc_cfg0 |= 1;
		cam_io_w(fence_cfg1, common_data->mem_base + common_data->bus_wr_base +
			hw_fence_client->fence_cfg_1 + offset_reg);
		cam_io_w(ipcc_cfg0, common_data->mem_base + common_data->bus_wr_base +
			hw_fence_client->ipcc_cfg_0 + offset_reg);

		CAM_INFO(CAM_ISP,
			"Debug VFE:%d WM:%d hw_cntxt_id %d fence_cfg_1 reg addr %x Fence_cfg1: 0x%x ipcc_cfg_0 reg addr %x IPCC_cfg0: 0x%x",
			common_data->core_index, rsrc_data->index, hw_cntxt_id,
			hw_fence_client->fence_cfg_1 + offset_reg, fence_cfg1,
			hw_fence_client->ipcc_cfg_0 + offset_reg, ipcc_cfg0);
	}

	return 0;
}

static int cam_vfe_bus_ver3_start_wm_util(
	struct cam_vfe_bus_ver3_wm_resource_data   *rsrc_data, int hw_ctxt_id)
{
	struct cam_vfe_bus_ver3_common_data *common_data = rsrc_data->common_data;
	void __iomem                               *reg_base;

	reg_base =  common_data->mem_base + rsrc_data->client_base;

	/* Validate for debugfs and mmu reg info for targets that don't list it */
	if (!(common_data->disable_mmu_prefetch) &&
		(rsrc_data->hw_regs->mmu_prefetch_cfg)) {
		cam_io_w_mb(1, reg_base + rsrc_data->hw_regs->mmu_prefetch_cfg);
		cam_io_w_mb(0xFFFFFFFF, reg_base + rsrc_data->hw_regs->mmu_prefetch_max_offset);
		CAM_DBG(CAM_ISP, "VFE: %u WM: %d MMU prefetch enabled",
			rsrc_data->common_data->core_index,
			rsrc_data->index);
	}

	if (rsrc_data->out_rsrc_data->mc_based || rsrc_data->out_rsrc_data->cntxt_cfg_except)
		cam_io_w_mb(rsrc_data->out_rsrc_data->dst_hw_ctxt_id_mask,
			reg_base + rsrc_data->hw_regs->ctxt_cfg);

	/* Enable WM */
	cam_io_w_mb(rsrc_data->cfg.en_cfg, reg_base + rsrc_data->hw_regs->cfg);

	return 0;
}

static int cam_vfe_bus_ver3_hwfence_mode_config(
		struct cam_vfe_bus_ver3_wm_resource_data   *rsrc_data,
		struct cam_vfe_bus_ver3_reg_offset_hw_fence_client *hw_fence_client)
{
	struct cam_vfe_bus_ver3_common_data        *common_data = rsrc_data->common_data;
	void __iomem                               *reg_base;
	uint32_t valid_hwfence_mode;
	uint32_t offset_reg = 0;
	int i;

	reg_base =  common_data->mem_base + rsrc_data->client_base;
	valid_hwfence_mode = cam_vfe_bus_ver3_get_valid_hwfence_mode(rsrc_data->hwfence_mode);
	if (valid_hwfence_mode > 0) {
		if (!hw_fence_client) {
			CAM_ERR(CAM_ISP, "hw_fence_client is NULL");
			return -EINVAL;
		}
		if (rsrc_data->out_rsrc_data->mc_based ||
				rsrc_data->out_rsrc_data->cntxt_cfg_except) {
			valid_hwfence_mode = valid_hwfence_mode <<
				common_data->ipcc_mode_config_shift;
			for (i = 0; i < CAM_ISP_MULTI_CTXT_MAX; i++) {
				offset_reg = rsrc_data->out_rsrc_data->hw_fence_base_offset +
					(rsrc_data->out_rsrc_data->ipcc_id *
					 rsrc_data->out_rsrc_data->hw_fence_client_offset) +
					(i * rsrc_data->out_rsrc_data->hw_fence_ctx_offset);
				cam_io_w_mb(valid_hwfence_mode, common_data->mem_base +
						common_data->bus_wr_base +
						hw_fence_client->ipcc_cfg_0 + offset_reg);
			}
		} else {
			offset_reg = rsrc_data->out_rsrc_data->hw_fence_base_offset +
				(rsrc_data->out_rsrc_data->ipcc_id *
				 rsrc_data->out_rsrc_data->hw_fence_client_offset) +
				(0 * rsrc_data->out_rsrc_data->hw_fence_ctx_offset);
			valid_hwfence_mode = valid_hwfence_mode <<
				common_data->ipcc_mode_config_shift;
			cam_io_w_mb(valid_hwfence_mode, common_data->mem_base +
					common_data->bus_wr_base +
					hw_fence_client->ipcc_cfg_0 + offset_reg);
		}

	}
	CAM_DBG(CAM_ISP, "hwfence_mode_offset 0x%x valid_hwfence_mode 0x%x",
			rsrc_data->out_rsrc_data->hwfence_mode_offset, valid_hwfence_mode);
	return 0;
}

static int cam_vfe_bus_ver3_start_wm(struct cam_isp_resource_node *wm_res)
{
	const uint32_t enable_debug_status_1 = 11 << 8;
	int i, j, rc = 0;
	struct cam_vfe_bus_ver3_priv               *bus_priv = NULL;
	uint32_t restore_ctxt_sel_val = 0;
	struct cam_vfe_bus_ver3_reg_offset_hw_fence_client *hw_fence_client;
	struct cam_vfe_bus_ver3_wm_resource_data   *rsrc_data = wm_res->res_priv;
	struct cam_vfe_bus_ver3_common_data        *common_data = rsrc_data->common_data;
	void __iomem                               *reg_base;
	uint32_t dest_hw_ipcc_id;
	dma_addr_t ipcc_computed_addr;

	reg_base =  common_data->mem_base + rsrc_data->client_base;

	if (common_data->support_burst_limit)
		cam_io_w(0xf, reg_base + rsrc_data->hw_regs->burst_limit);

	if (rsrc_data->out_rsrc_data->mc_based || rsrc_data->out_rsrc_data->cntxt_cfg_except) {
		restore_ctxt_sel_val = cam_io_r_mb(common_data->mem_base +
			common_data->bus_wr_base +
			common_data->common_reg->ctxt_sel);
		for (i = 0; i < CAM_ISP_MULTI_CTXT_MAX; i++) {
			if (!(rsrc_data->out_rsrc_data->dst_hw_ctxt_id_mask & BIT(i)))
				continue;

			/* Program reg context select before programming multibank registers*/
			cam_io_w_mb((i << common_data->common_reg->mc_write_sel_shift),
				common_data->mem_base + common_data->bus_wr_base +
				common_data->common_reg->ctxt_sel);
			rc = cam_vfe_bus_ver3_start_wm_util(rsrc_data, i);
			if (rc) {
				CAM_ERR(CAM_ISP,
					"VFE:%u Failed in configuring WM:%s hw_ctxt:%d for start",
					rsrc_data->common_data->core_index, wm_res->res_name, i);
				goto end;
			}
		}

		cam_io_w_mb(restore_ctxt_sel_val, common_data->mem_base +
			common_data->bus_wr_base + common_data->common_reg->ctxt_sel);
	} else {
		rc = cam_vfe_bus_ver3_start_wm_util(rsrc_data, -1);
		if (rc) {
			CAM_ERR(CAM_ISP, "VFE:%u Failed in configuring WM:%s for start",
				rsrc_data->common_data->core_index, wm_res->res_name);
			goto end;
		}
	}
	bus_priv = rsrc_data->out_rsrc_data->bus_priv;
	dest_hw_ipcc_id = bus_priv->ipcc_info.ipcc_dest_client_id;
	CAM_DBG(CAM_ISP, "hwfence_cap %d index %d", bus_priv->bus_hw_info->hwfence_cap,
		rsrc_data->index);
	if (bus_priv->bus_hw_info->hwfence_cap & (1 << rsrc_data->index)) {
		hw_fence_client = (struct cam_vfe_bus_ver3_reg_offset_hw_fence_client *)
			(rsrc_data->hw_regs->hw_fence_regs);

		/* program fencing mode */
		if (rsrc_data->hwfence_cap_mask && rsrc_data->hwfence_mode) {
			rc = cam_vfe_bus_ver3_hwfence_mode_config(rsrc_data, hw_fence_client);
			if (rc) {
				CAM_ERR(CAM_ISP, "HW FENCE mode config failed");
				return -EINVAL;
			}
		}

		if (!rsrc_data->hwfence_cap_mask) {
			CAM_ERR(CAM_ISP, "VFE:%u No HW Fence register to configure",
				bus_priv->common_data.core_index);
			return -EINVAL;
		}

		/*
		 * IPC_PROTOCOLp_CLIENTc_SEND, p=0..4, c=0..18 |
		 * (ipcc_base_addr + ipcc_client_send_offset) +
		 * (ipcc_protocol_reg_block_size *p) +
		 * (ipcc_client_reg_block_size *c)
		 */
		ipcc_computed_addr = (bus_priv->ipcc_info.ipcc_base_addr +
			bus_priv->common_data.ipcc_client_send_offset) +
			(bus_priv->common_data.ipcc_protocol_reg_block_size *
			bus_priv->ipcc_info.ipcc_protocol_id) +
			(bus_priv->common_data.ipcc_client_reg_block_size *
			bus_priv->ipcc_info.hw_client_ipcc_id);

		CAM_DBG(CAM_ISP,
			"computed addr: 0x%llx base: 0x%llx offset: 0x%x ipcc_id: 0x%x",
			ipcc_computed_addr, bus_priv->ipcc_info.ipcc_base_addr,
			(bus_priv->common_data.ipcc_client_send_offset) +
			(bus_priv->common_data.ipcc_protocol_reg_block_size *
			bus_priv->ipcc_info.ipcc_protocol_id) +
			(bus_priv->common_data.ipcc_client_reg_block_size *
			bus_priv->ipcc_info.hw_client_ipcc_id),
			bus_priv->ipcc_info.hw_client_ipcc_id);

		if (rsrc_data->out_rsrc_data->mc_based ||
			rsrc_data->out_rsrc_data->cntxt_cfg_except) {
			for (i = 0; i < CAM_ISP_MULTI_CTXT_MAX; i++) {
				rc = cam_vfe_bus_ver3_config_hwfence_regs(rsrc_data,
					ipcc_computed_addr, dest_hw_ipcc_id, i);
				if (rc) {
					CAM_ERR(CAM_ISP,
						"VFE : %u Failed to configure hw fence regs for WM : %u, hw_cntxt_id : %u",
						rsrc_data->common_data->core_index,
						wm_res->res_name, i);
					goto end;
				}
			}
		} else {
			rc = cam_vfe_bus_ver3_config_hwfence_regs(rsrc_data,
					ipcc_computed_addr, dest_hw_ipcc_id, 0);
			if (rc) {
				CAM_ERR(CAM_ISP,
					"VFE : %u Failed to configure hw fence regs for WM : %u",
					rsrc_data->common_data->core_index, wm_res->res_name);
				goto end;
			}
		}
	}

	/* Enable constraint error detection */
	cam_io_w_mb(enable_debug_status_1, reg_base + rsrc_data->hw_regs->debug_status_cfg);

	CAM_DBG(CAM_ISP,
		"Start VFE:%u WM:%d %s offset:0x%X en_cfg:0x%X width:%d height:%d",
		rsrc_data->common_data->core_index, rsrc_data->index,
		wm_res->res_name, rsrc_data->client_base + rsrc_data->hw_regs->cfg,
		rsrc_data->cfg.en_cfg, rsrc_data->cfg.width, rsrc_data->cfg.height);
	CAM_DBG(CAM_ISP, "VFE:%u WM:%d pk_fmt:%d stride:%d burst len:%d hw_ctxt_mask:0x%x",
		rsrc_data->common_data->core_index, rsrc_data->index, rsrc_data->cfg.pack_fmt,
		rsrc_data->cfg.stride, 0xF, rsrc_data->out_rsrc_data->dst_hw_ctxt_id_mask);

	wm_res->res_state = CAM_ISP_RESOURCE_STATE_STREAMING;
	common_data->perf_cnt_frames = 0;

	if (!common_data->perf_cnt_en) {
		for (j = 0; j < common_data->common_reg->num_perf_counters; j++) {
			if (!common_data->perf_cnt_cfg[j])
				continue;

			cam_io_w_mb(common_data->perf_cnt_cfg[j],
				common_data->mem_base + common_data->bus_wr_base +
				common_data->common_reg->perf_cnt_reg[j].perf_cnt_cfg);
			common_data->perf_cnt_en = true;
			CAM_INFO(CAM_ISP, "VFE:%u perf_cnt_%d:0x%x offset: 0x%x",
				rsrc_data->common_data->core_index,
				j, common_data->perf_cnt_cfg[j],
				common_data->bus_wr_base +
				common_data->common_reg->perf_cnt_reg[j].perf_cnt_cfg);
		}
	}

end:
	return rc;
}

static inline void cam_vfe_bus_ver3_stop_wm_util(
	struct cam_vfe_bus_ver3_wm_resource_data   *rsrc_data)
{
	/* Disable WM */
	cam_io_w_mb(0x0, rsrc_data->common_data->mem_base + rsrc_data->client_base +
		rsrc_data->hw_regs->cfg);
}

static int cam_vfe_bus_ver3_stop_wm(struct cam_isp_resource_node *wm_res)
{
	struct cam_vfe_bus_ver3_wm_resource_data   *rsrc_data = wm_res->res_priv;
	struct cam_vfe_bus_ver3_common_data        *common_data = rsrc_data->common_data;
	struct cam_vfe_bus_ver3_priv               *bus_priv = rsrc_data->out_rsrc_data->bus_priv;
	int i;

	if (rsrc_data->out_rsrc_data->mc_based || rsrc_data->out_rsrc_data->cntxt_cfg_except) {
		for (i = 0; i < CAM_ISP_MULTI_CTXT_MAX; i++) {
			if (!(rsrc_data->out_rsrc_data->dst_hw_ctxt_id_mask & BIT(i)))
				continue;

			cam_io_w_mb(i << rsrc_data->common_data->common_reg->mc_write_sel_shift,
				rsrc_data->common_data->mem_base +
				common_data->bus_wr_base +
				rsrc_data->common_data->common_reg->ctxt_sel);
			cam_vfe_bus_ver3_stop_wm_util(rsrc_data);
		}
	} else {
		cam_vfe_bus_ver3_stop_wm_util(rsrc_data);
	}

	CAM_DBG(CAM_ISP, "Stop VFE:%u WM:%d %s hw_ctxt_mask:0x%x",
		rsrc_data->common_data->core_index, rsrc_data->index,
		wm_res->res_name, rsrc_data->out_rsrc_data->dst_hw_ctxt_id_mask);

	if (bus_priv->bus_hw_info->hwfence_cap & (1 << rsrc_data->index))
		rsrc_data->hwfence_mode = 0;

	wm_res->res_state = CAM_ISP_RESOURCE_STATE_RESERVED;
	rsrc_data->init_cfg_done = false;
	rsrc_data->hfr_cfg_done = false;
	rsrc_data->ubwc_cfg_data.ubwc_updated = false;
	rsrc_data->update_wm_format = false;
	rsrc_data->update_wm_stride = false;

	if (rsrc_data->out_rsrc_data->mc_based || rsrc_data->out_rsrc_data->cntxt_cfg_except) {
		for (i = 0; i < CAM_ISP_MULTI_CTXT_MAX; i++) {
			rsrc_data->mc_data[i].init_cfg_done = false;
			rsrc_data->mc_data[i].ubwc_cfg_data.ubwc_updated = false;
			rsrc_data->mc_data[i].cfg.updated = false;
		}
	}

	common_data->perf_cnt_en = false;
	return 0;
}

static int cam_vfe_bus_ver3_handle_wm_done_top_half(uint32_t evt_id,
	struct cam_irq_th_payload *th_payload)
{
	return -EPERM;
}

static int cam_vfe_bus_ver3_handle_wm_done_bottom_half(void *wm_node,
	void *evt_payload_priv)
{
	return -EPERM;
}

static int cam_vfe_bus_ver3_init_wm_resource(uint32_t index,
	struct cam_vfe_bus_ver3_priv    *ver3_bus_priv,
	struct cam_vfe_bus_ver3_hw_info *ver3_hw_info,
	struct cam_isp_resource_node    *wm_res,
	struct cam_isp_resource_node    **comp_grp,
	uint8_t                         *wm_name,
	uint32_t                         line_based_config,
	struct cam_vfe_bus_ver3_vfe_out_data *out_rsrc_data)
{
	struct cam_vfe_bus_ver3_wm_resource_data *rsrc_data;

	rsrc_data = CAM_MEM_ZALLOC(sizeof(struct cam_vfe_bus_ver3_wm_resource_data),
		GFP_KERNEL);
	if (!rsrc_data) {
		CAM_DBG(CAM_ISP, "VFE:%u Failed to alloc for WM res priv",
			ver3_bus_priv->common_data.hw_intf->hw_idx);
		return -ENOMEM;
	}

	if (ver3_hw_info->valid_wm_mask && (!(BIT_ULL(index) & ver3_hw_info->valid_wm_mask))) {

		CAM_DBG(CAM_ISP, "VFE:%u WM %d  not supported, supported_mask 0x%x",
			ver3_bus_priv->common_data.hw_intf->hw_idx, index,
			ver3_hw_info->valid_wm_mask);
		rsrc_data->index = index;
		wm_res->res_priv = rsrc_data;
		return 0;
	}

	if (out_rsrc_data->mc_based || out_rsrc_data->cntxt_cfg_except) {
		rsrc_data->mc_data = CAM_MEM_ZALLOC_ARRAY(CAM_ISP_MULTI_CTXT_MAX,
			sizeof(struct cam_vfe_bus_ver3_wm_mc_data), GFP_KERNEL);
		if (!rsrc_data->mc_data) {
			CAM_ERR(CAM_ISP, "VFE:%u Failed to alloc for WM res mc data",
				ver3_bus_priv->common_data.hw_intf->hw_idx);
			return -ENOMEM;
		}
	}

	wm_res->res_priv = rsrc_data;

	rsrc_data->index = index;
	rsrc_data->default_line_based = line_based_config;
	rsrc_data->common_data = &ver3_bus_priv->common_data;
	rsrc_data->out_rsrc_data = out_rsrc_data;
	rsrc_data->hwfence_cap_mask = ver3_hw_info->bus_client_reg[index].hwfence_cap_mask;
	if (rsrc_data->hwfence_cap_mask) {
		rsrc_data->wm_ipcc_id = ver3_hw_info->bus_client_reg[index].ipcc_id;
		rsrc_data->ipcc_out_info.signal_id = -1;
		rsrc_data->hwfence_mode = 0;
	}

	*comp_grp = &ver3_bus_priv->comp_grp[(&ver3_hw_info->bus_client_reg[index])->comp_group];

	wm_res->res_state = CAM_ISP_RESOURCE_STATE_AVAILABLE;
	INIT_LIST_HEAD(&wm_res->list);

	wm_res->start = cam_vfe_bus_ver3_start_wm;
	wm_res->stop = cam_vfe_bus_ver3_stop_wm;
	wm_res->top_half_handler = cam_vfe_bus_ver3_handle_wm_done_top_half;
	wm_res->bottom_half_handler =
		cam_vfe_bus_ver3_handle_wm_done_bottom_half;
	wm_res->hw_intf = ver3_bus_priv->common_data.hw_intf;

	if (ver3_hw_info->support_dyn_offset) {
		rsrc_data->client_base = ver3_hw_info->bus_wr_base +
		    ver3_hw_info->client_base +
		    (rsrc_data->index * ver3_hw_info->client_reg_size);
		rsrc_data->hw_regs = &ver3_hw_info->client_offsets;
	} else {
		rsrc_data->hw_regs = &ver3_hw_info->bus_client_reg[index];
		rsrc_data->client_base = 0;
	}

	if (wm_name)
		scnprintf(wm_res->res_name, CAM_ISP_RES_NAME_LEN,
			"%s", wm_name);
	return 0;
}

static int cam_vfe_bus_ver3_deinit_wm_resource(
	struct cam_isp_resource_node    *wm_res)
{
	struct cam_vfe_bus_ver3_wm_resource_data *rsrc_data;

	wm_res->res_state = CAM_ISP_RESOURCE_STATE_UNAVAILABLE;
	INIT_LIST_HEAD(&wm_res->list);

	wm_res->start = NULL;
	wm_res->stop = NULL;
	wm_res->top_half_handler = NULL;
	wm_res->bottom_half_handler = NULL;
	wm_res->hw_intf = NULL;

	rsrc_data = wm_res->res_priv;
	wm_res->res_priv = NULL;
	if (!rsrc_data)
		return -ENOMEM;

	if (rsrc_data->out_rsrc_data->mc_based || rsrc_data->out_rsrc_data->cntxt_cfg_except) {
		CAM_MEM_FREE(rsrc_data->mc_data);
		rsrc_data->mc_data = NULL;
	}

	CAM_MEM_FREE(rsrc_data);

	return 0;
}

static int cam_vfe_bus_ver3_acquire_comp_grp(
	struct cam_vfe_bus_ver3_priv        *ver3_bus_priv,
	void                                *worker_ctx,
	uint32_t                             is_dual,
	uint32_t                             is_master,
	struct cam_isp_resource_node        *comp_grp,
	struct cam_vfe_bus_ver3_comp_grp_acquire_args *comp_acq_args,
	bool                                 is_per_port_pre_acquired)
{
	int rc = 0;
	struct cam_vfe_bus_ver3_comp_grp_data  *rsrc_data = comp_grp->res_priv;

	if (comp_grp->res_state == CAM_ISP_RESOURCE_STATE_AVAILABLE) {
		rsrc_data->intra_client_mask = 0x1;
		comp_grp->worker_ctx = worker_ctx;
		comp_grp->res_state = CAM_ISP_RESOURCE_STATE_RESERVED;

		rsrc_data->is_master = is_master;
		rsrc_data->is_dual = is_dual;

		if (is_master)
			rsrc_data->addr_sync_mode = 0;
		else
			rsrc_data->addr_sync_mode = 1;

	} else {
		rsrc_data = comp_grp->res_priv;
		/* Do not support runtime change in composite mask */
		if (comp_grp->res_state ==
			CAM_ISP_RESOURCE_STATE_STREAMING) {
			CAM_ERR(CAM_ISP, "VFE:%u Invalid State %d comp_grp:%u",
				rsrc_data->common_data->core_index, comp_grp->res_state,
				rsrc_data->comp_grp_type);
			return -EBUSY;
		}
	}

	CAM_DBG(CAM_ISP, "Acquire VFE:%u comp_grp:%u",
		rsrc_data->common_data->core_index, rsrc_data->comp_grp_type);

	if (is_per_port_pre_acquired)
		comp_grp->is_per_port_pre_acquired = true;
	rsrc_data->acquire_dev_cnt++;
	rsrc_data->composite_mask |= comp_acq_args->composite_mask;

	return rc;
}

static int cam_vfe_bus_ver3_release_comp_grp(
	struct cam_vfe_bus_ver3_priv         *ver3_bus_priv,
	struct cam_isp_resource_node         *in_comp_grp)
{
	struct cam_vfe_bus_ver3_comp_grp_data  *in_rsrc_data = NULL;

	if (!in_comp_grp) {
		CAM_ERR(CAM_ISP, "Invalid Params comp_grp %pK", in_comp_grp);
		return -EINVAL;
	}

	if (in_comp_grp->res_state == CAM_ISP_RESOURCE_STATE_AVAILABLE) {
		CAM_ERR(CAM_ISP, "VFE:%u Already released comp_grp",
			ver3_bus_priv->common_data.core_index);
		return 0;
	}

	if (in_comp_grp->res_state == CAM_ISP_RESOURCE_STATE_STREAMING) {
		CAM_ERR(CAM_ISP, "VFE:%u Invalid State %d",
			ver3_bus_priv->common_data.core_index, in_comp_grp->res_state);
		return -EBUSY;
	}

	in_rsrc_data = in_comp_grp->res_priv;
	CAM_DBG(CAM_ISP, "Release VFE:%u comp_grp:%u",
		ver3_bus_priv->common_data.core_index,
		in_rsrc_data->comp_grp_type);

	in_rsrc_data->acquire_dev_cnt--;
	if (in_rsrc_data->acquire_dev_cnt == 0) {

		in_rsrc_data->dual_slave_core = CAM_VFE_BUS_VER3_VFE_CORE_MAX;
		in_rsrc_data->addr_sync_mode = 0;
		in_rsrc_data->composite_mask = 0;

		in_comp_grp->worker_ctx = NULL;
		in_comp_grp->res_state = CAM_ISP_RESOURCE_STATE_AVAILABLE;

	}

	return 0;
}

static int cam_vfe_bus_ver3_start_comp_grp(
	struct cam_vfe_bus_ver3_vfe_out_data *vfe_out_data,
	uint32_t *bus_irq_reg_mask)
{
	int rc = 0;
	uint32_t val;
	struct cam_isp_resource_node *comp_grp = vfe_out_data->comp_grp;
	struct cam_vfe_bus_ver3_comp_grp_data *comp_grp_rsrc_data =
		vfe_out_data->comp_grp->res_priv;
	struct cam_vfe_bus_ver3_common_data *common_data = comp_grp_rsrc_data->common_data;

	CAM_DBG(CAM_ISP,
		"Start VFE:%u comp_grp:%d streaming state:%d comp_mask:0x%lX",
		comp_grp_rsrc_data->common_data->core_index,
		comp_grp_rsrc_data->comp_grp_type, comp_grp->res_state,
		comp_grp_rsrc_data->composite_mask);

	if (comp_grp->res_state == CAM_ISP_RESOURCE_STATE_STREAMING)
		return 0;

	if (!common_data->comp_config_needed)
		goto skip_comp_cfg;

	if (comp_grp_rsrc_data->is_dual) {
		if (comp_grp_rsrc_data->is_master) {
			val = cam_io_r_mb(common_data->mem_base +
				common_data->bus_wr_base +
				common_data->common_reg->comp_cfg_0);

			val |= (0x1 << (comp_grp_rsrc_data->comp_grp_type + 14));

			cam_io_w_mb(val, common_data->mem_base +
				common_data->bus_wr_base +
				common_data->common_reg->comp_cfg_0);

			val = cam_io_r_mb(common_data->mem_base +
				common_data->bus_wr_base +
				common_data->common_reg->comp_cfg_1);

			val |= (0x1 << comp_grp_rsrc_data->comp_grp_type);

			cam_io_w_mb(val, common_data->mem_base +
				common_data->bus_wr_base +
				common_data->common_reg->comp_cfg_1);
		} else {
			val = cam_io_r_mb(common_data->mem_base +
				common_data->bus_wr_base +
				common_data->common_reg->comp_cfg_0);

			val |= (0x1 << comp_grp_rsrc_data->comp_grp_type);
			val |= (0x1 << (comp_grp_rsrc_data->comp_grp_type + 14));

			cam_io_w_mb(val, common_data->mem_base +
				common_data->bus_wr_base +
				common_data->common_reg->comp_cfg_0);

			val = cam_io_r_mb(common_data->mem_base +
				common_data->bus_wr_base +
				common_data->common_reg->comp_cfg_1);

			val |= (0x1 << comp_grp_rsrc_data->comp_grp_type);

			cam_io_w_mb(val, common_data->mem_base +
				common_data->bus_wr_base +
				common_data->common_reg->comp_cfg_1);
		}
	}

skip_comp_cfg:

	if (comp_grp_rsrc_data->ubwc_static_ctrl) {
		val = cam_io_r_mb(common_data->mem_base + common_data->bus_wr_base +
			common_data->common_reg->ubwc_static_ctrl);
		val |= comp_grp_rsrc_data->ubwc_static_ctrl;
		cam_io_w_mb(val, common_data->mem_base + common_data->bus_wr_base +
			common_data->common_reg->ubwc_static_ctrl);
	}

	if (comp_grp_rsrc_data->mc_comp_done_mask)
		bus_irq_reg_mask[CAM_VFE_BUS_VER3_IRQ_REG0] =
			comp_grp_rsrc_data->mc_comp_done_mask;
	else
		bus_irq_reg_mask[CAM_VFE_BUS_VER3_IRQ_REG0] =
			comp_grp_rsrc_data->comp_done_mask;

	CAM_DBG(CAM_ISP,
		"Start Done VFE:%u comp_grp:%d mc_based:%s bus_irq_mask_0: 0x%x comp_done_mask:0x%x mc_comp_done_mask:0x%x",
		comp_grp_rsrc_data->common_data->core_index, comp_grp_rsrc_data->comp_grp_type,
		CAM_BOOL_TO_YESNO(vfe_out_data->mc_based),
		bus_irq_reg_mask[CAM_VFE_BUS_VER3_IRQ_REG0], comp_grp_rsrc_data->comp_done_mask,
		comp_grp_rsrc_data->mc_comp_done_mask);

	comp_grp->res_state = CAM_ISP_RESOURCE_STATE_STREAMING;

	return rc;
}

static int cam_vfe_bus_ver3_stop_comp_grp(
	struct cam_isp_resource_node          *comp_grp)
{
	comp_grp->res_state = CAM_ISP_RESOURCE_STATE_RESERVED;

	return 0;
}

static int cam_vfe_bus_ver3_handle_comp_done_top_half(uint32_t evt_id,
	struct cam_irq_th_payload *th_payload)
{
	return -EPERM;
}

static int cam_vfe_bus_ver3_handle_comp_done_bottom_half(
	void                *handler_priv,
	struct cam_vfe_bus_irq_evt_payload    *evt_payload,
	uint32_t            *comp_grp_id)
{
	int rc = CAM_VFE_IRQ_STATUS_ERR;
	struct cam_vfe_bus_ver3_vfe_out_data  *vfe_out  = handler_priv;
	struct cam_isp_resource_node          *comp_grp = vfe_out->comp_grp;
	struct cam_vfe_bus_ver3_comp_grp_data *comp_grp_rsrc_data = comp_grp->res_priv;
	uint32_t                              *cam_ife_irq_regs;
	uint32_t                               status_0;

	if (!evt_payload)
		return rc;

	if (comp_grp_rsrc_data->is_dual && (!comp_grp_rsrc_data->is_master)) {
		CAM_ERR(CAM_ISP, "VFE:%u Invalid comp_grp:%u is_master:%u",
			comp_grp_rsrc_data->common_data->core_index,
			comp_grp_rsrc_data->comp_grp_type,
			comp_grp_rsrc_data->is_master);
		return rc;
	}

	cam_ife_irq_regs = evt_payload->irq_reg_val;
	status_0 = cam_ife_irq_regs[CAM_IFE_IRQ_BUS_VER3_REG_STATUS0];

	if ((status_0 & comp_grp_rsrc_data->comp_done_mask) ||
		(evt_payload->is_hw_ctxt_comp_done &&
		(status_0 & comp_grp_rsrc_data->mc_comp_done_mask)) || evt_payload->is_early_done) {
		evt_payload->evt_id = CAM_ISP_HW_EVENT_DONE;
		rc = CAM_VFE_IRQ_STATUS_SUCCESS;
	}

	CAM_DBG(CAM_ISP,
		"VFE:%u comp_grp:%d is_hw_ctxt_comp_irq:%s comp_done_mask:0x%x mc_comp_done_mask:0x%x Bus IRQ status_0:0x%x rc:%d",
		comp_grp_rsrc_data->common_data->core_index, comp_grp_rsrc_data->comp_grp_type,
		CAM_BOOL_TO_YESNO(evt_payload->is_hw_ctxt_comp_done),
		comp_grp_rsrc_data->comp_done_mask, comp_grp_rsrc_data->mc_comp_done_mask,
		status_0, rc);

	*comp_grp_id = comp_grp_rsrc_data->comp_grp_type;

	return rc;
}

static int cam_vfe_bus_ver3_init_comp_grp(uint32_t index,
	struct cam_hw_soc_info          *soc_info,
	struct cam_vfe_bus_ver3_priv    *ver3_bus_priv,
	struct cam_vfe_bus_ver3_hw_info *ver3_hw_info,
	struct cam_isp_resource_node    *comp_grp)
{
	struct cam_vfe_bus_ver3_comp_grp_data *rsrc_data = NULL;
	struct cam_vfe_soc_private *vfe_soc_private = soc_info->soc_private;
	int ddr_type = 0;

	rsrc_data = CAM_MEM_ZALLOC(sizeof(struct cam_vfe_bus_ver3_comp_grp_data),
		GFP_KERNEL);
	if (!rsrc_data)
		return -ENOMEM;

	comp_grp->res_priv = rsrc_data;

	comp_grp->res_state = CAM_ISP_RESOURCE_STATE_AVAILABLE;

	rsrc_data->comp_grp_type   = index;
	rsrc_data->common_data     = &ver3_bus_priv->common_data;
	rsrc_data->dual_slave_core = CAM_VFE_BUS_VER3_VFE_CORE_MAX;
	rsrc_data->comp_done_mask = ver3_hw_info->comp_done_mask[index];
	rsrc_data->mc_comp_done_mask = ver3_hw_info->mc_comp_done_mask[index];

	if (rsrc_data->comp_grp_type != CAM_VFE_BUS_VER3_COMP_GRP_0 &&
		rsrc_data->comp_grp_type != CAM_VFE_BUS_VER3_COMP_GRP_1)
		rsrc_data->ubwc_static_ctrl = 0;
	else {
		ddr_type = cam_get_ddr_type();
		if ((ddr_type == DDR_TYPE_LPDDR5) ||
			(ddr_type == DDR_TYPE_LPDDR5X))
			rsrc_data->ubwc_static_ctrl =
				vfe_soc_private->ubwc_static_ctrl[1];
		else
			rsrc_data->ubwc_static_ctrl =
				vfe_soc_private->ubwc_static_ctrl[0];
	}


	comp_grp->top_half_handler = cam_vfe_bus_ver3_handle_comp_done_top_half;
	comp_grp->hw_intf = ver3_bus_priv->common_data.hw_intf;

	return 0;
}

static int cam_vfe_bus_ver3_deinit_comp_grp(
	struct cam_isp_resource_node    *comp_grp)
{
	struct cam_vfe_bus_ver3_comp_grp_data *rsrc_data =
		comp_grp->res_priv;

	comp_grp->start = NULL;
	comp_grp->stop = NULL;
	comp_grp->top_half_handler = NULL;
	comp_grp->bottom_half_handler = NULL;
	comp_grp->hw_intf = NULL;

	comp_grp->res_state = CAM_ISP_RESOURCE_STATE_UNAVAILABLE;

	comp_grp->res_priv = NULL;

	if (!rsrc_data) {
		CAM_ERR(CAM_ISP, "comp_grp_priv is NULL");
		return -ENODEV;
	}
	CAM_MEM_FREE(rsrc_data);

	return 0;
}

static int cam_vfe_bus_ver3_get_secure_mode(void *priv, void *cmd_args,
	uint32_t arg_size)
{
	struct cam_isp_hw_get_cmd_update      *secure_mode = cmd_args;
	struct cam_vfe_bus_ver3_vfe_out_data  *rsrc_data;
	uint32_t                              *mode;

	rsrc_data = (struct cam_vfe_bus_ver3_vfe_out_data *)
		secure_mode->res->res_priv;
	mode = (uint32_t *)secure_mode->data;
	*mode = (rsrc_data->secure_mode == CAM_SECURE_MODE_SECURE) ?
		true : false;

	return 0;
}

static int cam_vfe_bus_ver3_update_wm_mc_cfg(
	struct cam_vfe_bus_ver3_vfe_out_data   *out_rsrc_data, uint32_t hw_ctxt_id_mask)
{
	int i;
	struct cam_isp_resource_node           *wm_res = NULL;
	struct cam_vfe_bus_ver3_wm_resource_data  *rsrc_data = NULL;
	int hw_ctxt_id = ffs(hw_ctxt_id_mask) - 1;

	if ((hw_ctxt_id < CAM_ISP_MULTI_CTXT_0) || (hw_ctxt_id >= CAM_ISP_MULTI_CTXT_MAX)) {
		CAM_ERR(CAM_ISP, "Invalid hw context mask: 0x%x", hw_ctxt_id_mask);
		return -EINVAL;
	}

	/*
	 * Update context based config data as well to align with non multi-context
	 * wm config, so that config for each hw context id can be updated independently
	 * post acquire
	 */
	for (i = 0; i < out_rsrc_data->num_wm; i++) {
		wm_res = out_rsrc_data->wm_res[i];
		rsrc_data = (struct cam_vfe_bus_ver3_wm_resource_data  *) wm_res->res_priv;

		memcpy(&rsrc_data->mc_data[hw_ctxt_id].cfg, &rsrc_data->cfg,
			sizeof(struct cam_vfe_bus_ver3_wm_cfg_data));
	}

	return 0;
}

static int cam_vfe_bus_ver3_acquire_vfe_out(void *bus_priv, void *acquire_args,
	uint32_t args_size)
{
	int                                     rc = -ENODEV;
	int                                     i = 0;
	enum cam_vfe_bus_ver3_vfe_out_type      vfe_out_res_id;
	struct cam_vfe_bus_ver3_priv           *ver3_bus_priv = bus_priv;
	struct cam_vfe_acquire_args            *acq_args = acquire_args;
	struct cam_vfe_hw_vfe_out_acquire_args *out_acquire_args;
	struct cam_isp_resource_node           *rsrc_node = NULL;
	struct cam_vfe_bus_ver3_vfe_out_data   *rsrc_data = NULL;
	uint32_t                                secure_caps = 0, mode;
	struct cam_vfe_bus_ver3_comp_grp_acquire_args comp_acq_args = {0};
	uint32_t                                outmap_index =
		CAM_VFE_BUS_VER3_VFE_OUT_MAX;
	struct cam_vfe_bus_ver3_comp_grp_data  *comp_grp_rsrc_data = NULL;
	uint32_t                                out_port_res_type;
	bool                                    is_per_port_pre_acquired = false;

	if (!bus_priv || !acquire_args) {
		CAM_ERR(CAM_ISP, "Invalid Param");
		return -EINVAL;
	}

	out_acquire_args = &acq_args->vfe_out;

	if (acq_args->per_port_acquire) {
		out_port_res_type = out_acquire_args->vfe_res_out_id;
		is_per_port_pre_acquired = true;
	} else {
		out_port_res_type = out_acquire_args->out_port_info->acquired_res_type;
	}

	CAM_DBG(CAM_ISP, "VFE:%u Acquire out_type:0x%x %d use_hw_ctxt:%s hw_ctx_id:0x%x",
		ver3_bus_priv->common_data.core_index,
		out_port_res_type, out_acquire_args->vfe_res_out_id,
		CAM_BOOL_TO_YESNO(out_acquire_args->use_hw_ctxt),
		out_acquire_args->out_port_info->hw_context_id);

	vfe_out_res_id = cam_vfe_bus_ver3_get_out_res_id_and_index(
				ver3_bus_priv,
				out_port_res_type,
				&outmap_index);

	if ((vfe_out_res_id == CAM_VFE_BUS_VER3_VFE_OUT_MAX) ||
		(outmap_index >= ver3_bus_priv->num_out)) {
		CAM_WARN(CAM_ISP,
			"VFE:%u target does not support req res id :0x%x outtype:%d index:%d",
			ver3_bus_priv->common_data.core_index,
			out_acquire_args->out_port_info->acquired_res_type,
			vfe_out_res_id, outmap_index);
		return -ENODEV;
	}

	rsrc_node = &ver3_bus_priv->vfe_out[outmap_index];
	rsrc_data = rsrc_node->res_priv;
	comp_grp_rsrc_data = rsrc_data->comp_grp->res_priv;
	if (rsrc_node->res_state != CAM_ISP_RESOURCE_STATE_AVAILABLE) {
		if ((rsrc_data->mc_based || rsrc_data->cntxt_cfg_except) &&
			out_acquire_args->use_hw_ctxt &&
			!(rsrc_data->dst_hw_ctxt_id_mask &
			out_acquire_args->out_port_info->hw_context_id)) {
			rsrc_data->dst_hw_ctxt_id_mask |=
				out_acquire_args->out_port_info->hw_context_id;
			out_acquire_args->rsrc_node = rsrc_node;
			rc = cam_vfe_bus_ver3_update_wm_mc_cfg(rsrc_data,
				out_acquire_args->out_port_info->hw_context_id);
			if (rc)
				CAM_ERR(CAM_ISP,
					"VFE:%u out_type:0x%X Failed to update mc config data for hw context:0x%x",
					ver3_bus_priv->common_data.core_index, vfe_out_res_id,
					out_acquire_args->out_port_info->hw_context_id);

			goto end;
		} else {
			CAM_ERR(CAM_ISP,
				"VFE:%u out_type:0x%X mc_cap:%s cntxt_except:%s resource not available state:%d dst_hw_ctxt_id_mask:0x%x req_ctxt_id:0x%x",
				ver3_bus_priv->common_data.core_index,
				vfe_out_res_id, CAM_BOOL_TO_YESNO(rsrc_data->mc_based),
				CAM_BOOL_TO_YESNO(rsrc_data->cntxt_cfg_except),
				rsrc_node->res_state, rsrc_data->dst_hw_ctxt_id_mask,
				out_acquire_args->out_port_info->hw_context_id);
			rc = -EBUSY;
			goto end;
		}
	}

	rsrc_data->common_data->event_cb = acq_args->event_cb;
	rsrc_data->common_data->priv = acq_args->priv;
	rsrc_data->common_data->disable_ubwc_comp =
		out_acquire_args->disable_ubwc_comp;
	rsrc_data->priv = acq_args->priv;
	rsrc_data->bus_priv = ver3_bus_priv;
	rsrc_data->limiter_enabled = false;
	comp_acq_args.composite_mask = (1ULL << vfe_out_res_id);

	if (out_acquire_args->use_hw_ctxt)
		rsrc_data->dst_hw_ctxt_id_mask |= out_acquire_args->out_port_info->hw_context_id;


	/* for some hw versions, buf done is not received from vfe but
	 * from IP external to VFE. In such case, we get the controller
	 * from hw manager and assign it here
	 */
	if (!(ver3_bus_priv->common_data.supported_irq & CAM_VFE_HW_IRQ_CAP_BUF_DONE)) {
		rsrc_data->common_data->buf_done_controller = acq_args->buf_done_controller;

		if (comp_grp_rsrc_data->mc_comp_done_mask)
			rsrc_data->common_data->mc_comp_buf_done_controller =
				acq_args->mc_comp_buf_done_controller;
	}

	secure_caps = cam_vfe_bus_ver3_can_be_secure(
		rsrc_data->out_type);
	mode = out_acquire_args->out_port_info->secure_mode;
	mutex_lock(&rsrc_data->common_data->bus_mutex);
	if (secure_caps) {
		if (!rsrc_data->common_data->num_sec_out) {
			rsrc_data->secure_mode = mode;
			rsrc_data->common_data->secure_mode = mode;
		} else {
			if (mode == rsrc_data->common_data->secure_mode) {
				rsrc_data->secure_mode =
					rsrc_data->common_data->secure_mode;
			} else {
				rc = -EINVAL;
				CAM_ERR_RATE_LIMIT(CAM_ISP,
					"VFE:%u Mismatch: Acquire mode[%d], drvr mode[%d]",
					ver3_bus_priv->common_data.core_index,
					rsrc_data->common_data->secure_mode,
					mode);
				mutex_unlock(
					&rsrc_data->common_data->bus_mutex);
				return rc;
			}
		}
		rsrc_data->common_data->num_sec_out++;
	}
	mutex_unlock(&rsrc_data->common_data->bus_mutex);

	ver3_bus_priv->worker_ctx = acq_args->worker_ctx;
	rsrc_node->is_rdi_primary_res = false;
	rsrc_node->res_id = out_acquire_args->out_port_info->acquired_res_type;
	rsrc_node->worker_ctx = acq_args->worker_ctx;
	rsrc_node->cdm_ops = out_acquire_args->cdm_ops;
	rsrc_data->common_data->cdm_util_ops = out_acquire_args->cdm_ops;
	rsrc_data->format = out_acquire_args->out_port_info->format;

	if (((rsrc_data->out_type == CAM_VFE_BUS_VER3_VFE_OUT_FD) ||
		(rsrc_data->out_type == CAM_VFE_BUS_VER3_VFE_OUT_FD2)) &&
		(rsrc_data->format == CAM_FORMAT_Y_ONLY))
		rsrc_data->num_wm = 1;

	if (rsrc_data->out_type == CAM_VFE_BUS_VER3_VFE_OUT_DS2) {
		switch (rsrc_data->format) {
		case CAM_FORMAT_MIPI_RAW_10:
		case CAM_FORMAT_PLAIN16_10:
		case CAM_FORMAT_PLAIN16_12:
		case CAM_FORMAT_PLAIN16_14:
		case CAM_FORMAT_PLAIN16_16:
		case CAM_FORMAT_BAYER_UBWC_TP10:
		case CAM_FORMAT_PLAIN16_10_LSB:
			rsrc_data->num_wm = 1;
			break;
		default:
			break;
		}
	}

	if (rsrc_data->num_wm > PLANE_MAX) {
		CAM_ERR(CAM_ISP, "num_wm (%u) exceeds wm_res size (%u)",
			rsrc_data->num_wm, PLANE_MAX);
		rc = -EINVAL;
		goto release_wm;
	}

	/* Acquire WM and retrieve COMP GRP ID */
	for (i = 0; i < rsrc_data->num_wm; i++) {
		rc = cam_vfe_bus_ver3_acquire_wm(ver3_bus_priv,
			out_acquire_args,
			acq_args->worker_ctx,
			vfe_out_res_id,
			i,
			rsrc_data->wm_res[i],
			&comp_acq_args.comp_grp_id,
			is_per_port_pre_acquired);
		if (rc) {
			CAM_ERR(CAM_ISP,
				"Failed to acquire WM VFE:%u out_type:%d rc:%d",
				rsrc_data->common_data->core_index,
				vfe_out_res_id, rc);
			goto release_wm;
		}
	}


	/* Acquire composite group using COMP GRP ID */
	rc = cam_vfe_bus_ver3_acquire_comp_grp(ver3_bus_priv,
		acq_args->worker_ctx,
		out_acquire_args->is_dual,
		out_acquire_args->is_master,
		rsrc_data->comp_grp,
		&comp_acq_args,
		is_per_port_pre_acquired);
	if (rc) {
		CAM_ERR(CAM_ISP,
			"Failed to acquire comp_grp VFE:%u out_typp:%d rc:%d",
			rsrc_data->common_data->core_index,
			vfe_out_res_id, rc);
		goto release_wm;
	}

	if ((rsrc_data->mc_based || rsrc_data->cntxt_cfg_except) && out_acquire_args->use_hw_ctxt) {
		rc = cam_vfe_bus_ver3_update_wm_mc_cfg(rsrc_data,
			out_acquire_args->out_port_info->hw_context_id);
		if (rc) {
			CAM_ERR(CAM_ISP,
				"VFE:%u out_type:0x%X Failed to update mc config data for hw context:0x%x",
				ver3_bus_priv->common_data.core_index, vfe_out_res_id,
				out_acquire_args->out_port_info->hw_context_id);
			goto release_wm;
		}
	}

	rsrc_data->is_dual = out_acquire_args->is_dual;
	rsrc_data->is_master = out_acquire_args->is_master;

	rsrc_node->res_state = CAM_ISP_RESOURCE_STATE_RESERVED;
	rsrc_node->is_per_port_pre_acquired = is_per_port_pre_acquired;
	out_acquire_args->rsrc_node = rsrc_node;
	out_acquire_args->comp_grp_id = comp_acq_args.comp_grp_id;

	CAM_DBG(CAM_ISP, "VFE:%u Acquire successful", rsrc_data->common_data->core_index);
	return rc;

release_wm:
	for (i--; i >= 0; i--)
		cam_vfe_bus_ver3_release_wm(ver3_bus_priv, rsrc_data->wm_res[i]);

end:
	return rc;
}

static int cam_vfe_bus_ver3_release_vfe_out(void *bus_priv, void *release_args,
	uint32_t args_size)
{
	uint32_t i;
	struct cam_isp_resource_node          *vfe_out = NULL;
	struct cam_vfe_bus_ver3_vfe_out_data  *rsrc_data = NULL;
	uint32_t                               secure_caps = 0;

	if (!bus_priv || !release_args) {
		CAM_ERR(CAM_ISP, "Invalid input bus_priv %pK release_args %pK",
			bus_priv, release_args);
		return -EINVAL;
	}

	vfe_out = release_args;
	rsrc_data = vfe_out->res_priv;

	if (vfe_out->res_state != CAM_ISP_RESOURCE_STATE_RESERVED) {
		CAM_ERR(CAM_ISP,
			"Invalid resource state:%d VFE:%u out_type:0x%X",
			vfe_out->res_state, rsrc_data->common_data->core_index,
			vfe_out->res_id);
	}

	for (i = 0; i < rsrc_data->num_wm; i++)
		cam_vfe_bus_ver3_release_wm(bus_priv, rsrc_data->wm_res[i]);

	if (((rsrc_data->out_type == CAM_VFE_BUS_VER3_VFE_OUT_FD) ||
		(rsrc_data->out_type == CAM_VFE_BUS_VER3_VFE_OUT_FD2)) &&
		(rsrc_data->format == CAM_FORMAT_Y_ONLY))
		rsrc_data->num_wm = 2;

	if (rsrc_data->out_type == CAM_VFE_BUS_VER3_VFE_OUT_DS2) {
		switch (rsrc_data->format) {
		case CAM_FORMAT_MIPI_RAW_10:
		case CAM_FORMAT_PLAIN16_10:
		case CAM_FORMAT_PLAIN16_12:
		case CAM_FORMAT_PLAIN16_14:
		case CAM_FORMAT_PLAIN16_16:
		case CAM_FORMAT_BAYER_UBWC_TP10:
		case CAM_FORMAT_PLAIN16_10_LSB:
			rsrc_data->num_wm = 2;
			break;
		default:
			break;
		}
	}

	if (rsrc_data->comp_grp)
		cam_vfe_bus_ver3_release_comp_grp(bus_priv,
			rsrc_data->comp_grp);


	vfe_out->worker_ctx = NULL;
	vfe_out->cdm_ops = NULL;
	rsrc_data->dst_hw_ctxt_id_mask = 0;

	memset(rsrc_data->stored_irq_masks, 0,
		sizeof(rsrc_data->stored_irq_masks));

	secure_caps = cam_vfe_bus_ver3_can_be_secure(rsrc_data->out_type);
	mutex_lock(&rsrc_data->common_data->bus_mutex);
	if (secure_caps) {
		if (rsrc_data->secure_mode ==
			rsrc_data->common_data->secure_mode) {
			rsrc_data->common_data->num_sec_out--;
			rsrc_data->secure_mode =
				CAM_SECURE_MODE_NON_SECURE;
		} else {
			/*
			 * The validity of the mode is properly
			 * checked while acquiring the output port.
			 * not expected to reach here, unless there is
			 * some corruption.
			 */
			CAM_ERR(CAM_ISP, "VFE:%u driver[%d],resource[%d] mismatch",
				rsrc_data->common_data->core_index,
				rsrc_data->common_data->secure_mode,
				rsrc_data->secure_mode);
		}

		if (!rsrc_data->common_data->num_sec_out)
			rsrc_data->common_data->secure_mode =
				CAM_SECURE_MODE_NON_SECURE;
	}
	mutex_unlock(&rsrc_data->common_data->bus_mutex);

	if (vfe_out->res_state == CAM_ISP_RESOURCE_STATE_RESERVED)
		vfe_out->res_state = CAM_ISP_RESOURCE_STATE_AVAILABLE;

	((struct cam_vfe_bus_ver3_priv *)bus_priv)->common_data.cmn_bus_cfg_updated = false;

	return 0;
}

static int cam_vfe_bus_ver3_start_vfe_out(
	struct cam_isp_resource_node          *vfe_out)
{
	int rc = 0, i;
	struct cam_vfe_bus_ver3_vfe_out_data  *rsrc_data = NULL;
	struct cam_vfe_bus_ver3_common_data   *common_data = NULL;
	uint32_t source_group = 0;
	uint32_t bus_irq_reg_mask[CAM_VFE_BUS_VER3_IRQ_MAX] = {0};
	uint32_t rup_irq_reg_mask[CAM_VFE_BUS_VER3_IRQ_MAX] = {0};
	uint32_t early_done_irq_mask[CAM_VFE_BUS_VER3_IRQ_MAX] = {0};
	struct cam_vfe_bus_ver3_comp_grp_data *comp_grp_rsrc_data = NULL;

	if (!vfe_out) {
		CAM_ERR(CAM_ISP, "Invalid input");
		return -EINVAL;
	}

	rsrc_data = vfe_out->res_priv;
	comp_grp_rsrc_data = rsrc_data->comp_grp->res_priv;
	common_data = rsrc_data->common_data;
	source_group = rsrc_data->source_group;

	CAM_DBG(CAM_ISP, "Start VFE:%u out_type:0x%X",
		rsrc_data->common_data->core_index, rsrc_data->out_type);

	if (vfe_out->res_state != CAM_ISP_RESOURCE_STATE_RESERVED) {
		CAM_ERR(CAM_ISP,
			"Invalid resource state:%d VFE:%u out_type:0x%X",
			vfe_out->res_state, rsrc_data->common_data->core_index,
			rsrc_data->out_type);
		return -EACCES;
	}

	if (vfe_out->is_per_port_start)
		memset(rsrc_data->stored_irq_masks, 0,
			sizeof(rsrc_data->stored_irq_masks));

	/* subscribe when first out rsrc is streamed on */
	if (!rsrc_data->common_data->init_irq_subscribed) {
		rc = cam_vfe_bus_ver3_subscribe_init_irq(rsrc_data->bus_priv);
		if (rc)
			return rc;
	}

	for (i = 0; i < rsrc_data->num_wm; i++) {
		rc = cam_vfe_bus_ver3_start_wm(rsrc_data->wm_res[i]);
		if (rc)
			return rc;
	}

	rc = cam_vfe_bus_ver3_start_comp_grp(rsrc_data, bus_irq_reg_mask);

	if (rsrc_data->is_dual && !rsrc_data->is_master)
		goto end;

	if (vfe_out->is_per_port_start) {
		memcpy(rsrc_data->stored_irq_masks[CAM_VFE_BUS_VER3_BUF_DONE_MASK],
			bus_irq_reg_mask, sizeof(bus_irq_reg_mask));
		CAM_DBG(CAM_ISP, "Skipping irq subscribe for resources that are not updated");
		goto end;
	}

	if (comp_grp_rsrc_data->mc_comp_done_mask) {
		if (!common_data->mc_comp_buf_done_controller) {
			CAM_ERR(CAM_ISP, "MC comp buf done ctrler is NULL");
			return -EPERM;
		}

		rsrc_data->mc_comp_irq_handle = cam_irq_controller_subscribe_irq(
			common_data->mc_comp_buf_done_controller,
			CAM_IRQ_PRIORITY_1,
			bus_irq_reg_mask,
			vfe_out,
			cam_vfe_bus_ver3_handle_mc_comp_done_top_half,
			vfe_out->bottom_half_handler,
			vfe_out->worker_ctx,
			vfe_out->bottom_half_handler_name,
			CAM_IRQ_EVT_GROUP_0);

		if (rsrc_data->mc_comp_irq_handle < 1) {
			CAM_ERR(CAM_ISP, "Subscribe  MC comp IRQ failed for VFE out_res %d, VFE:%u",
				vfe_out->res_id, rsrc_data->common_data->core_index);
			rsrc_data->mc_comp_irq_handle = 0;
			return -EFAULT;
		}
	} else {
		vfe_out->irq_handle = cam_irq_controller_subscribe_irq(
			common_data->buf_done_controller,
			CAM_IRQ_PRIORITY_1,
			bus_irq_reg_mask,
			vfe_out,
			vfe_out->top_half_handler,
			vfe_out->bottom_half_handler,
			vfe_out->worker_ctx,
			vfe_out->bottom_half_handler_name,
			CAM_IRQ_EVT_GROUP_0);
		if (vfe_out->irq_handle < 1) {
			CAM_ERR(CAM_ISP, "Subscribe IRQ failed for VFE out_res %d, VFE:%u",
				vfe_out->res_id, rsrc_data->common_data->core_index);
			vfe_out->irq_handle = 0;
			return -EFAULT;
		}
	}

	if (rsrc_data->early_done_mask) {
		early_done_irq_mask[CAM_VFE_BUS_VER3_IRQ_REG1] =
			rsrc_data->early_done_mask;

		CAM_DBG(CAM_ISP,
			"VFE:%u out_type:0x%X %s bus_irq_mask_0:0x%X for Early done",
			rsrc_data->common_data->core_index, rsrc_data->out_type,
			rsrc_data->wm_res[PLANE_Y]->res_name,
			early_done_irq_mask[CAM_VFE_BUS_VER3_IRQ_REG1]);

		rsrc_data->early_done_irq_handle = cam_irq_controller_subscribe_irq(
			rsrc_data->bus_priv->common_data.bus_irq_controller,
			CAM_IRQ_PRIORITY_1,
			early_done_irq_mask,
			vfe_out,
			vfe_out->top_half_handler,
			vfe_out->bottom_half_handler,
			rsrc_data->bus_priv->worker_ctx,
			vfe_out->bottom_half_handler_name,
			CAM_IRQ_EVT_GROUP_0);

		if (rsrc_data->early_done_irq_handle < 1) {
			CAM_ERR(CAM_ISP, "VFE:%u Failed to subscribe Early done IRQ",
				rsrc_data->bus_priv->common_data.core_index);
			rsrc_data->early_done_irq_handle = 0;
			return -EFAULT;
		}
	}


	if ((common_data->is_lite || source_group > CAM_VFE_BUS_VER3_SRC_GRP_0)
		&& !vfe_out->is_rdi_primary_res)
		goto end;

	if ((common_data->supported_irq & CAM_VFE_HW_IRQ_CAP_RUP) &&
		(!common_data->rup_irq_handle[source_group])) {
		rup_irq_reg_mask[CAM_VFE_BUS_VER3_IRQ_REG0] |=
			0x1 << source_group;

		CAM_DBG(CAM_ISP,
			"VFE:%u out_type:0x%X bus_irq_mask_0:0x%X for RUP",
			rsrc_data->common_data->core_index, rsrc_data->out_type,
			rup_irq_reg_mask[CAM_VFE_BUS_VER3_IRQ_REG0]);

		common_data->rup_irq_handle[source_group] =
			cam_irq_controller_subscribe_irq(
				common_data->bus_irq_controller,
				CAM_IRQ_PRIORITY_0,
				rup_irq_reg_mask,
				vfe_out,
				cam_vfe_bus_ver3_handle_rup_top_half,
				cam_vfe_bus_ver3_handle_rup_bottom_half,
				vfe_out->worker_ctx,
				"cam_vfe_bus_ver3_handle_rup_bottom_half",
				CAM_IRQ_EVT_GROUP_1);

		if (common_data->rup_irq_handle[source_group] < 1) {
			CAM_ERR(CAM_ISP, "VFE:%u Failed to subscribe RUP IRQ",
				rsrc_data->common_data->core_index);
			common_data->rup_irq_handle[source_group] = 0;
			return -EFAULT;
		}
	}

end:
	vfe_out->res_state = CAM_ISP_RESOURCE_STATE_STREAMING;
	return rc;
}

static int cam_vfe_bus_ver3_stop_vfe_out(
	struct cam_isp_resource_node          *vfe_out)
{
	int rc = 0, i;
	struct cam_vfe_bus_ver3_vfe_out_data  *rsrc_data = NULL;
	struct cam_vfe_bus_ver3_common_data   *common_data = NULL;
	struct cam_vfe_bus_ver3_priv          *bus_priv = NULL;

	if (!vfe_out) {
		CAM_ERR(CAM_ISP, "Invalid input");
		return -EINVAL;
	}

	rsrc_data = vfe_out->res_priv;
	bus_priv = rsrc_data->bus_priv;
	common_data = rsrc_data->common_data;

	common_data->use_last_consumed_addr = false;

	for (i = 0; i < CAM_VFE_BUS_VER3_MAX_SRC_GRPS; i++)
		bus_priv->srcgrp_fencemode_map[i] = -1;

	if (vfe_out->res_state == CAM_ISP_RESOURCE_STATE_AVAILABLE ||
		vfe_out->res_state == CAM_ISP_RESOURCE_STATE_RESERVED) {
		CAM_DBG(CAM_ISP, "Stop VFE:%u out_type:0x%X state:%d",
			rsrc_data->common_data->core_index, rsrc_data->out_type,
			vfe_out->res_state);
		return rc;
	}

	rc = cam_vfe_bus_ver3_stop_comp_grp(rsrc_data->comp_grp);

	for (i = 0; i < rsrc_data->num_wm; i++)
		rc = cam_vfe_bus_ver3_stop_wm(rsrc_data->wm_res[i]);

	if (common_data->rup_irq_handle[rsrc_data->source_group]) {
		rc = cam_irq_controller_unsubscribe_irq(
			common_data->bus_irq_controller,
			common_data->rup_irq_handle[rsrc_data->source_group]);
		common_data->rup_irq_handle[rsrc_data->source_group] = 0;
	}

	if (vfe_out->irq_handle) {
		rc = cam_irq_controller_unsubscribe_irq(common_data->buf_done_controller,
			vfe_out->irq_handle);
		vfe_out->irq_handle = 0;
	}

	if (rsrc_data->mc_comp_irq_handle) {
		rc = cam_irq_controller_unsubscribe_irq(common_data->mc_comp_buf_done_controller,
			rsrc_data->mc_comp_irq_handle);
		rsrc_data->mc_comp_irq_handle = 0;
	}

	if (rsrc_data->early_done_irq_handle) {
		rc = cam_irq_controller_unsubscribe_irq(common_data->bus_irq_controller,
			rsrc_data->early_done_irq_handle);
		rsrc_data->early_done_irq_handle = 0;
	}

	if (rsrc_data->common_data->init_irq_subscribed)
		cam_vfe_bus_ver3_unsubscribe_init_irq(rsrc_data->bus_priv);

	vfe_out->res_state = CAM_ISP_RESOURCE_STATE_RESERVED;
	return rc;
}

static int cam_vfe_bus_ver3_out_done_top_half_util(uint32_t evt_id,
	struct cam_irq_th_payload *th_payload,
	struct cam_vfe_bus_irq_evt_payload         *evt_payload,
	struct cam_vfe_bus_ver3_vfe_out_data       *out_rsrc_data)
{
	uint32_t                                    status_0, status_1;
	int                                         i;
	struct cam_vfe_bus_ver3_wm_resource_data   *wm_rsrc_data = NULL;
	struct cam_vfe_bus_ver3_common_data        *common_data;
	struct cam_vfe_bus_ver3_comp_grp_data      *comp_rsrc_data =
		out_rsrc_data->comp_grp->res_priv;


	cam_isp_hw_get_timestamp(&evt_payload->ts);

	evt_payload->core_index = out_rsrc_data->common_data->core_index;
	evt_payload->evt_id = evt_id;
	wm_rsrc_data = out_rsrc_data->wm_res[PLANE_Y]->res_priv;
	common_data = wm_rsrc_data->common_data;

	if (th_payload->num_registers <= CAM_IFE_BUS_IRQ_REGISTERS_MAX) {
		for (i = 0; i < th_payload->num_registers; i++) {
			evt_payload->irq_reg_val[i] = th_payload->evt_status_arr[i];
			CAM_DBG(CAM_ISP, "VFE:%u Bus IRQ status_%d: 0x%X",
				out_rsrc_data->common_data->core_index,
				i, th_payload->evt_status_arr[i]);
		}
	} else {
		CAM_ERR(CAM_ISP, "Index out of bounds for num of registers %d, max allowed is %d",
			th_payload->num_registers, CAM_IFE_BUS_IRQ_REGISTERS_MAX);
		return -EINVAL;
	}

	th_payload->evt_payload_priv = evt_payload;

	status_0 = th_payload->evt_status_arr[CAM_IFE_IRQ_BUS_VER3_REG_STATUS0];

	if (evt_payload->is_hw_ctxt_comp_done && (!comp_rsrc_data->mc_comp_done_mask)) {
		CAM_ERR(CAM_ISP, "Invalid configuration for hw ctxt comp buf done");
		return -EPERM;
	}

	if ((status_0 & comp_rsrc_data->comp_done_mask)  || (evt_payload->is_hw_ctxt_comp_done &&
		(status_0 & comp_rsrc_data->mc_comp_done_mask))) {
		if (!out_rsrc_data->common_data->support_buf_done_with_framehdr ||
			out_rsrc_data->common_data->use_last_consumed_addr) {
			evt_payload->last_consumed_addr = cam_io_r_mb(common_data->mem_base +
				wm_rsrc_data->client_base + wm_rsrc_data->hw_regs->addr_status_0);
			}

		trace_cam_log_event("bufdone", "bufdone_IRQ",
			status_0, comp_rsrc_data->comp_grp_type);
	}

	if (th_payload->num_registers >= 2) {
		status_1 = th_payload->evt_status_arr[CAM_IFE_IRQ_BUS_VER3_REG_STATUS1];
		if (status_1 & out_rsrc_data->early_done_mask) {
			evt_payload->is_early_done = true;
			trace_cam_log_event("earlydone", "earlydone_IRQ",
				status_1, out_rsrc_data->wm_res[PLANE_Y]->res_id);
		}
	}

	if (status_0 & 0x1)
		trace_cam_log_event("UnexpectedRUP", "RUP_IRQ", status_0, 40);

	return 0;
}

static int cam_vfe_bus_ver3_handle_vfe_out_done_top_half(uint32_t evt_id,
	struct cam_irq_th_payload *th_payload)
{
	int32_t                                     rc;
	int                                         i;
	struct cam_isp_resource_node               *vfe_out = NULL;
	struct cam_vfe_bus_ver3_vfe_out_data       *out_rsrc_data = NULL;
	struct cam_vfe_bus_irq_evt_payload         *evt_payload;

	vfe_out = th_payload->handler_priv;
	if (!vfe_out) {
		CAM_ERR_RATE_LIMIT(CAM_ISP, "No resource");
		return -ENODEV;
	}

	out_rsrc_data = vfe_out->res_priv;

	rc  = cam_vfe_bus_ver3_get_evt_payload(out_rsrc_data->common_data, &evt_payload);
	if (rc) {
		for (i = 0; i < th_payload->num_registers; i++)
			CAM_INFO_RATE_LIMIT(CAM_ISP, "VFE:%u Bus IRQ status_%d: 0x%X",
				out_rsrc_data->common_data->core_index, i,
				th_payload->evt_status_arr[i]);
		return rc;
	}

	evt_payload->is_hw_ctxt_comp_done = false;
	rc = cam_vfe_bus_ver3_out_done_top_half_util(evt_id, th_payload, evt_payload,
		out_rsrc_data);
	if (rc) {
		CAM_ERR(CAM_ISP, "Failed to process out done top half rc:%d", rc);
		return rc;
	}


	CAM_DBG(CAM_ISP, "VFE:%u Exit", out_rsrc_data->common_data->core_index);
	return rc;
}

static int cam_vfe_bus_ver3_handle_mc_comp_done_top_half(uint32_t evt_id,
	struct cam_irq_th_payload *th_payload)
{
	int32_t                                     rc;
	int                                         i;
	struct cam_isp_resource_node               *vfe_out = NULL;
	struct cam_vfe_bus_ver3_vfe_out_data       *out_rsrc_data = NULL;
	struct cam_vfe_bus_irq_evt_payload         *evt_payload;

	vfe_out = th_payload->handler_priv;
	if (!vfe_out) {
		CAM_ERR_RATE_LIMIT(CAM_ISP, "No resource");
		return -ENODEV;
	}

	out_rsrc_data = vfe_out->res_priv;

	CAM_DBG(CAM_ISP, "VFE:%u MC comp done res: %s", out_rsrc_data->common_data->core_index,
		out_rsrc_data->wm_res[PLANE_Y]->res_name);
	rc  = cam_vfe_bus_ver3_get_evt_payload(out_rsrc_data->common_data, &evt_payload);
	if (rc) {
		for (i = 0; i < th_payload->num_registers; i++)
			CAM_INFO_RATE_LIMIT(CAM_ISP, "VFE:%u Bus IRQ status_%d: 0x%X",
				out_rsrc_data->common_data->core_index, i,
				th_payload->evt_status_arr[i]);
		return rc;
	}

	evt_payload->is_hw_ctxt_comp_done = true;
	rc = cam_vfe_bus_ver3_out_done_top_half_util(evt_id, th_payload, evt_payload,
		out_rsrc_data);
	if (rc) {
		CAM_ERR(CAM_ISP, "Failed to process out done top half rc:%d", rc);
		return rc;
	}

	return rc;
}

static int cam_vfe_bus_ver3_handle_vfe_out_done_bottom_half(void                *handler_priv,
	void                *evt_payload_priv)
{
	int                                    rc = -EINVAL;
	struct cam_isp_resource_node          *vfe_out = handler_priv;
	struct cam_vfe_bus_ver3_vfe_out_data  *rsrc_data = vfe_out->res_priv;
	struct cam_vfe_bus_irq_evt_payload    *evt_payload = evt_payload_priv;
	struct cam_isp_hw_event_info           evt_info = {0};
	struct cam_isp_hw_bufdone_event_info   bufdone_evt_info = {0};
	void                                  *ctx = NULL;
	uint32_t                               evt_id = 0;
	uint32_t                               comp_grp_id = 0;

	rc = cam_vfe_bus_ver3_handle_comp_done_bottom_half(rsrc_data, evt_payload, &comp_grp_id);
	CAM_DBG(CAM_ISP,
		"VFE:%u out_type:0x%x mc_based:%s cntxt_cfg_except:%s is_early_done:%s comp_grp_id:%d rc:%d",
		rsrc_data->common_data->core_index, rsrc_data->out_type,
		CAM_BOOL_TO_YESNO(rsrc_data->mc_based),
		CAM_BOOL_TO_YESNO(rsrc_data->cntxt_cfg_except),
		CAM_BOOL_TO_YESNO(evt_payload->is_early_done), comp_grp_id, rc);

	ctx = rsrc_data->priv;

	switch (rc) {
	case CAM_VFE_IRQ_STATUS_SUCCESS:
		evt_id = evt_payload->evt_id;
		evt_info.res_type = vfe_out->res_type;
		evt_info.hw_idx   = vfe_out->hw_intf->hw_idx;
		evt_info.hw_type  = CAM_ISP_HW_TYPE_VFE;
		evt_info.res_id = vfe_out->res_id;
		bufdone_evt_info.res_id = vfe_out->res_id;
		bufdone_evt_info.comp_grp_id = comp_grp_id;
		bufdone_evt_info.last_consumed_addr = evt_payload->last_consumed_addr;
		bufdone_evt_info.is_hw_ctxt_comp = evt_payload->is_hw_ctxt_comp_done;
		bufdone_evt_info.is_early_done = evt_payload->is_early_done;
		evt_info.event_data = (void *)&bufdone_evt_info;

		if (rsrc_data->common_data->event_cb)
			rsrc_data->common_data->event_cb(ctx, evt_id, (void *)&evt_info);

		break;
	default:
		break;
	}

	cam_vfe_bus_ver3_put_evt_payload(rsrc_data->common_data, &evt_payload);

	return rc;
}

static void cam_vfe_bus_ver3_populate_vfe_out(uint32_t index,
	struct cam_vfe_bus_ver3_priv      *bus_priv)
{
	struct cam_isp_resource_node *vfe_out = NULL;

	vfe_out = &bus_priv->vfe_out[index];
	vfe_out->res_type = CAM_ISP_RESOURCE_VFE_OUT;
	vfe_out->res_state = CAM_ISP_RESOURCE_STATE_AVAILABLE;
	INIT_LIST_HEAD(&vfe_out->list);
	vfe_out->start = cam_vfe_bus_ver3_start_vfe_out;
	vfe_out->stop = cam_vfe_bus_ver3_stop_vfe_out;
	vfe_out->top_half_handler =
		cam_vfe_bus_ver3_handle_vfe_out_done_top_half;
	vfe_out->bottom_half_handler =
		cam_vfe_bus_ver3_handle_vfe_out_done_bottom_half;
	vfe_out->bottom_half_handler_name =
		"cam_vfe_bus_ver3_handle_vfe_out_done_bottom_half";
	vfe_out->process_cmd = cam_vfe_bus_ver3_process_cmd;
	vfe_out->hw_intf = bus_priv->common_data.hw_intf;
	vfe_out->irq_handle = 0;
}

static int cam_vfe_bus_ver3_init_vfe_out_res_dyn(struct cam_vfe_bus_ver3_priv *bus_priv,
	struct cam_vfe_bus_ver3_hw_info *hw_info)
{
	uint64_t i = 0, j = 0;
	uint64_t valid_wm_mask = hw_info->valid_wm_mask;
	struct cam_vfe_bus_ver3_reg_offset_bus_client *c_reg;
	struct cam_isp_resource_node         *vfe_out = NULL;
	struct cam_vfe_bus_ver3_vfe_out_data *out_rsrc_data = NULL;
	struct cam_isp_resource_node    *wm_res = NULL;
	int rc  = 0;

	while (valid_wm_mask)  {
		if (!(valid_wm_mask & 0x1)) {
			i++;
			valid_wm_mask >>= 1;
			continue;
		}

		c_reg = &hw_info->bus_client_reg[i];

		if (bus_priv->vfe_out_map_outtype[c_reg->out_type] ==
				CAM_VFE_BUS_VER3_VFE_OUT_MAX) {

			bus_priv->vfe_out_map_outtype[c_reg->out_type] = i;

			vfe_out = &bus_priv->vfe_out[i];
			out_rsrc_data = CAM_MEM_ZALLOC(sizeof(struct cam_vfe_bus_ver3_vfe_out_data),
					GFP_KERNEL);
			if (!out_rsrc_data) {
				rc = -ENOMEM;
				goto free_mem;
			}

			vfe_out->res_priv = out_rsrc_data;
			out_rsrc_data->out_type = c_reg->out_type;
			out_rsrc_data->common_data  = &bus_priv->common_data;
			out_rsrc_data->mc_based = c_reg->mc_based;
			out_rsrc_data->cntxt_cfg_except = c_reg->cntxt_cfg_except;
			out_rsrc_data->num_mid = c_reg->num_mid;
			out_rsrc_data->mid = c_reg->mid;
			out_rsrc_data->secure_mode  = CAM_SECURE_MODE_NON_SECURE;
			out_rsrc_data->mc_comp_irq_handle = 0;
			out_rsrc_data->early_done_mask = c_reg->early_done_mask;
			out_rsrc_data->source_group = c_reg->source_group;
			if (bus_priv->bus_hw_info->hwfence_cap & (1 << i)) {
				out_rsrc_data->hwfenceinfo_update = 0;
				out_rsrc_data->ipcc_id = c_reg->ipcc_id;
				for (j = 0; j < CAM_ISP_MULTI_CTXT_MAX; j++)
					out_rsrc_data->ipcc_out_info[j].signal_id = -1;
				out_rsrc_data->hw_fence_client_offset =
					hw_info->hw_fence_client_offset;
				out_rsrc_data->hw_fence_ctx_offset = hw_info->hw_fence_ctx_offset;
				out_rsrc_data->hw_fence_base_offset =
					hw_info->hw_fence_base_offset;
			}
		} else {
			vfe_out =
				&bus_priv->vfe_out[bus_priv->vfe_out_map_outtype[c_reg->out_type]];
			out_rsrc_data = vfe_out->res_priv;
		}

		wm_res = CAM_MEM_ZALLOC(sizeof(struct cam_isp_resource_node), GFP_KERNEL);
		if (!wm_res) {
			CAM_ERR(CAM_ISP, "VFE:%u init wm[%d] mem allocation failed",
				bus_priv->common_data.core_index, i);
			rc = -ENOMEM;
			goto free_mem;
		}
		out_rsrc_data->wm_res[out_rsrc_data->num_wm] = wm_res;

		out_rsrc_data->num_wm++;
		rc = cam_vfe_bus_ver3_init_wm_resource(
			i, bus_priv, hw_info, wm_res,
			&out_rsrc_data->comp_grp, c_reg->name,
			c_reg->line_based, out_rsrc_data);

		if (rc) {
			CAM_ERR(CAM_ISP, "VFE:%u init wm[%d] failed",
				bus_priv->common_data.core_index, i);
			goto free_mem;
		}
		cam_vfe_bus_ver3_populate_vfe_out(i, bus_priv);
		i++;
		valid_wm_mask >>= 1;
	}

	bus_priv->num_out =  i;
	CAM_DBG(CAM_ISP, "valid out ports 0x%x num_out %u", hw_info->valid_wm_mask,
		bus_priv->num_out);

	return 0;

free_mem:
	for (i = 0; i < bus_priv->num_out; i++) {
		vfe_out = &bus_priv->vfe_out[i];
		out_rsrc_data = vfe_out->res_priv;

		if (!out_rsrc_data)
			continue;
		for (j = 0; j < out_rsrc_data->num_wm; j++) {
			CAM_MEM_FREE(out_rsrc_data->wm_res[j]);
			out_rsrc_data->wm_res[j] = NULL;
		}

		CAM_MEM_FREE(out_rsrc_data);
		vfe_out->res_priv = NULL;
	}
	return rc;
}


static int cam_vfe_bus_ver3_init_vfe_out_static(uint32_t  index,
	struct cam_vfe_bus_ver3_priv                  *ver3_bus_priv,
	struct cam_vfe_bus_ver3_hw_info               *ver3_hw_info)
{
	struct cam_isp_resource_node         *vfe_out = NULL;
	struct cam_vfe_bus_ver3_vfe_out_data *rsrc_data = NULL;
	int rc = 0, i = 0;
	int32_t vfe_out_type;

	if (!ver3_hw_info->vfe_out_hw_info) {
		CAM_ERR(CAM_ISP, "VFE out hw info not defined");
		return -EINVAL;
	}

	vfe_out_type = ver3_hw_info->vfe_out_hw_info[index].vfe_out_type;
	if (vfe_out_type < 0 ||
		vfe_out_type >= CAM_VFE_BUS_VER3_VFE_OUT_MAX) {
		CAM_ERR(CAM_ISP, "Init VFE Out failed, Invalid type=%d",
			vfe_out_type);
		return -EINVAL;
	}

	ver3_bus_priv->vfe_out_map_outtype[vfe_out_type] = index;
	vfe_out = &ver3_bus_priv->vfe_out[index];
	if (vfe_out->res_state != CAM_ISP_RESOURCE_STATE_UNAVAILABLE ||
		vfe_out->res_priv) {
		CAM_ERR(CAM_ISP, "vfe_out_type %d has already been initialized",
			vfe_out_type);
		return -EFAULT;
	}

	rsrc_data = CAM_MEM_ZALLOC(sizeof(struct cam_vfe_bus_ver3_vfe_out_data),
		GFP_KERNEL);
	if (!rsrc_data) {
		rc = -ENOMEM;
		return rc;
	}

	vfe_out->res_priv = rsrc_data;

	rsrc_data->source_group =
		ver3_hw_info->vfe_out_hw_info[index].source_group;
	rsrc_data->out_type     =
		ver3_hw_info->vfe_out_hw_info[index].vfe_out_type;
	rsrc_data->common_data  = &ver3_bus_priv->common_data;
	rsrc_data->max_width    =
		ver3_hw_info->vfe_out_hw_info[index].max_width;
	rsrc_data->max_height   =
		ver3_hw_info->vfe_out_hw_info[index].max_height;
	rsrc_data->secure_mode  = CAM_SECURE_MODE_NON_SECURE;
	rsrc_data->num_wm       = ver3_hw_info->vfe_out_hw_info[index].num_wm;
	rsrc_data->mc_based = ver3_hw_info->vfe_out_hw_info[index].mc_based;
	rsrc_data->early_done_mask = ver3_hw_info->vfe_out_hw_info[index].early_done_mask;
	rsrc_data->cntxt_cfg_except = ver3_hw_info->vfe_out_hw_info[index].cntxt_cfg_except;
	rsrc_data->pid_mask = ver3_hw_info->vfe_out_hw_info[index].pid_mask;

	for (i = 0; i < rsrc_data->num_wm; i++) {
		rsrc_data->wm_res[i] = CAM_MEM_ZALLOC(sizeof(struct cam_isp_resource_node),
					GFP_KERNEL);
		if (!rsrc_data->wm_res[i]) {
			CAM_ERR(CAM_ISP, "Failed to alloc for wm_res");
			rc = -ENOMEM;
			goto free_mem;
		}
		rc = cam_vfe_bus_ver3_init_wm_resource(
			ver3_hw_info->vfe_out_hw_info[index].wm_idx[i],
			ver3_bus_priv, ver3_hw_info,
			rsrc_data->wm_res[i],
			&rsrc_data->comp_grp,
			ver3_hw_info->vfe_out_hw_info[index].name[i],
			ver3_hw_info->vfe_out_hw_info[index].line_based,
			rsrc_data);
		if (rc < 0) {
			CAM_ERR(CAM_ISP, "VFE:%u init WM:%d failed rc:%d",
				ver3_bus_priv->common_data.core_index, i, rc);
			goto free_mem;
		}
	}

	rsrc_data->mc_comp_irq_handle = 0;
	rsrc_data->num_mid = ver3_hw_info->vfe_out_hw_info->num_mid;
	rsrc_data->mid = ver3_hw_info->vfe_out_hw_info[index].mid;
	cam_vfe_bus_ver3_populate_vfe_out(index, ver3_bus_priv);

	return 0;

free_mem:
	for (i = i - 1; i >= 0; i--) {
		CAM_MEM_FREE(rsrc_data->wm_res[i]);
		rsrc_data->wm_res[i] =  NULL;
	}
	return rc;
}

static int cam_vfe_bus_ver3_init_vfe_out_resource(
	struct cam_vfe_bus_ver3_priv                  *bus_priv,
	struct cam_vfe_bus_ver3_hw_info               *hw_info)
{
	int rc = 0;
	int i = 0;

	if (hw_info->support_dyn_offset) {
		rc = cam_vfe_bus_ver3_init_vfe_out_res_dyn(bus_priv, hw_info);
		if (rc)
			CAM_ERR(CAM_ISP, "VFE:%u Failed to update outport info",
				bus_priv->common_data.core_index);
	} else {
		for (i = 0; i < bus_priv->num_out; i++) {
			rc = cam_vfe_bus_ver3_init_vfe_out_static(i, bus_priv,
					hw_info);
			if (rc) {
				CAM_ERR(CAM_ISP,
					"VFE:%u init out_type:0x%X failed rc:%d",
					bus_priv->common_data.core_index, i, rc);
				break;
			}
		}
	}

	return rc;
}

static int cam_vfe_bus_ver3_deinit_vfe_out_resource(
	struct cam_isp_resource_node    *vfe_out)
{
	struct cam_vfe_bus_ver3_vfe_out_data *rsrc_data = vfe_out->res_priv;
	int rc = 0, i = 0;

	if (vfe_out->res_state == CAM_ISP_RESOURCE_STATE_UNAVAILABLE) {
		/*
		 * This is not error. It can happen if the resource is
		 * never supported in the HW.
		 */
		return 0;
	}

	vfe_out->start = NULL;
	vfe_out->stop = NULL;
	vfe_out->top_half_handler = NULL;
	vfe_out->bottom_half_handler = NULL;
	vfe_out->bottom_half_handler_name = NULL;
	vfe_out->hw_intf = NULL;
	vfe_out->irq_handle = 0;

	vfe_out->res_state = CAM_ISP_RESOURCE_STATE_UNAVAILABLE;
	INIT_LIST_HEAD(&vfe_out->list);
	vfe_out->res_priv = NULL;

	if (!rsrc_data)
		return -ENOMEM;

	for (i = 0; i < rsrc_data->num_wm; i++) {
		rc = cam_vfe_bus_ver3_deinit_wm_resource(rsrc_data->wm_res[i]);
		CAM_MEM_FREE(rsrc_data->wm_res[i]);
		rsrc_data->wm_res[i] = NULL;

		if (rc < 0)
			CAM_ERR(CAM_ISP,
				"VFE:%u deinit WM:%d failed rc:%d",
				rsrc_data->common_data->core_index, i, rc);
	}

	rsrc_data->comp_grp = NULL;
	rsrc_data->mc_comp_irq_handle = 0;
	CAM_MEM_FREE(rsrc_data);

	return 0;
}

static void cam_vfe_bus_ver3_print_wm_info_util(
	struct cam_vfe_bus_ver3_wm_resource_data  *wm_data,
	struct cam_vfe_bus_ver3_common_data  *common_data,
	uint8_t *wm_name,
	uint32_t ctxt)
{
	uint32_t addr_status0, addr_status1, addr_status2, addr_status3, addr_status4 = 0, limiter;

	void __iomem                        *reg_base;
	struct cam_vfe_bus_ver3_wm_cfg_data *cfg;

	reg_base =  common_data->mem_base + wm_data->client_base;

	addr_status0 = cam_io_r_mb(reg_base + wm_data->hw_regs->addr_status_0);
	addr_status1 = cam_io_r_mb(reg_base + wm_data->hw_regs->addr_status_1);
	addr_status2 = cam_io_r_mb(reg_base + wm_data->hw_regs->addr_status_2);
	addr_status3 = cam_io_r_mb(reg_base + wm_data->hw_regs->addr_status_3);
	limiter = cam_io_r_mb(reg_base + wm_data->hw_regs->bw_limiter_addr);

	if (wm_data->out_rsrc_data->mc_based)
		cfg = &wm_data->mc_data[ctxt].cfg;
	else
		cfg = &wm_data->cfg;

	CAM_INFO(CAM_ISP,
		"VFE:%u WM:%d context:%u wm_name:%s width:%u height:%u stride:%u x_init:%u en_cfg:%u acquired width:%u height:%u",
		wm_data->common_data->core_index, wm_data->index, ctxt, wm_name,
		cfg->width,
		cfg->height,
		cfg->stride,
		cfg->h_init,
		cfg->en_cfg,
		wm_data->acquired_width,
		wm_data->acquired_height);
	CAM_INFO(CAM_ISP,
		"VFE:%u WM:%u context:%u last consumed address:0x%x last frame addr:0x%x fifo cnt:0x%x current client address:0x%x limiter: 0x%x",
		common_data->hw_intf->hw_idx, wm_data->index, ctxt,
		addr_status0, addr_status1, addr_status2, addr_status3, limiter);
	if (common_data->common_reg->capabilities & CAM_VFE_COMMON_CAP_LAST_FRMHDR_LOCALID) {
		addr_status4 = cam_io_r_mb(reg_base + wm_data->hw_regs->addr_status_4);
		CAM_INFO(CAM_ISP, "VFE:%u WM:%u last frmheader local id:0x%x",
			common_data->hw_intf->hw_idx, wm_data->index, addr_status4);
	}
}

static void cam_vfe_bus_ver3_print_wm_info(
	struct cam_vfe_bus_ver3_wm_resource_data  *wm_data,
	struct cam_vfe_bus_ver3_priv *bus_priv,
	uint8_t *wm_name)
{
	struct cam_vfe_bus_ver3_common_data *common_data = NULL;
	uint32_t rd_ctxt = 0;
	uint32_t restore_ctxt_sel_val = 0;
	int      i = 0;

	common_data = &bus_priv->common_data;
	/*
	 * For non-multi-context based WMs, print WM info directly.
	 */
	if (!wm_data->out_rsrc_data->mc_based) {
		cam_vfe_bus_ver3_print_wm_info_util(wm_data, common_data,
			wm_name, rd_ctxt);
		return;
	}

	/* Save current context selection value for restoration later */
	restore_ctxt_sel_val = cam_vfe_bus_ver3_get_rd_ctxt_sel(bus_priv);

	rd_ctxt = restore_ctxt_sel_val >> common_data->common_reg->mc_read_sel_shift;
	/*
	 * We dump all contexts if per-request reg dump is NOT enabled,
	 * as it might interfere with per-request reg dump. Otherwise, we
	 * only log whatever context is currently active, without changing
	 * hardware context selection.
	 */
	if ((common_data->common_reg->capabilities & CAM_VFE_COMMON_CAP_SPLIT_CTXT_RD_WR_SEL) &&
		(!(common_data->is_per_req_reg_dump_enabled))) {
		cam_vfe_bus_ver3_print_wm_info_util(wm_data, common_data,
			wm_name, rd_ctxt);
		return;
	}

	/* Print WM info for each context */
	for (i = 0; i < CAM_ISP_MULTI_CTXT_MAX; i++) {
		cam_vfe_bus_ver3_set_rd_ctxt_sel(bus_priv, i, restore_ctxt_sel_val);
		cam_vfe_bus_ver3_print_wm_info_util(wm_data, common_data,
			wm_name, i);
	}

	/* Restore original state of context selection for hardware */
	cam_vfe_bus_ver3_set_rd_ctxt_sel(bus_priv, rd_ctxt, restore_ctxt_sel_val);
}

static int cam_vfe_bus_ver3_print_dimensions(
	uint32_t                                   res_id,
	struct cam_vfe_bus_ver3_priv              *bus_priv)
{
	struct cam_isp_resource_node              *rsrc_node = NULL;
	struct cam_vfe_bus_ver3_vfe_out_data      *rsrc_data = NULL;
	struct cam_vfe_bus_ver3_wm_resource_data  *wm_data   = NULL;
	struct cam_vfe_bus_ver3_common_data  *common_data = NULL;
	int                                        i;
	uint8_t                                *wm_name = NULL;
	enum cam_vfe_bus_ver3_vfe_out_type  vfe_out_res_id =
		CAM_VFE_BUS_VER3_VFE_OUT_MAX;
	uint32_t  outmap_index = CAM_VFE_BUS_VER3_VFE_OUT_MAX;

	if (!bus_priv) {
		CAM_ERR(CAM_ISP, "Invalid bus private data, res_id: %d",
			res_id);
		return -EINVAL;
	}

	vfe_out_res_id = cam_vfe_bus_ver3_get_out_res_id_and_index(bus_priv,
				res_id, &outmap_index);

	if ((vfe_out_res_id == CAM_VFE_BUS_VER3_VFE_OUT_MAX) ||
		(outmap_index >= bus_priv->num_out)) {
		CAM_WARN_RATE_LIMIT(CAM_ISP,
			"target does not support req res id :0x%x outtype:%d index:%d",
			res_id,
			vfe_out_res_id, outmap_index);
		return -EINVAL;
	}

	rsrc_node = &bus_priv->vfe_out[outmap_index];
	rsrc_data = rsrc_node->res_priv;
	if (!rsrc_data) {
		CAM_ERR(CAM_ISP, "VFE out data is null, res_id: %d",
			vfe_out_res_id);
		return -EINVAL;
	}

	for (i = 0; i < rsrc_data->num_wm; i++) {
		wm_data = rsrc_data->wm_res[i]->res_priv;
		wm_name = rsrc_data->wm_res[i]->res_name;
		common_data = rsrc_data->common_data;
		cam_vfe_bus_ver3_print_wm_info(wm_data, bus_priv, wm_name);
	}
	return 0;
}

static int cam_vfe_bus_ver3_mini_dump(
	struct cam_vfe_bus_ver3_priv *bus_priv,
	void *cmd_args)
{
	struct cam_isp_resource_node              *rsrc_node = NULL;
	struct cam_vfe_bus_ver3_vfe_out_data      *rsrc_data = NULL;
	struct cam_vfe_bus_ver3_wm_resource_data  *wm        = NULL;
	struct cam_vfe_bus_ver3_mini_dump_data    *md;
	struct cam_vfe_bus_ver3_wm_mini_dump      *md_wm;
	struct cam_hw_mini_dump_args              *md_args;
	struct cam_hw_info                        *hw_info = NULL;
	uint32_t                                   bytes_written = 0;
	uint32_t                                   i, j, k = 0;

	if (!bus_priv || !cmd_args) {
		CAM_ERR(CAM_ISP, "Invalid bus private data");
		return -EINVAL;
	}

	hw_info = (struct cam_hw_info *)bus_priv->common_data.hw_intf->hw_priv;
	md_args = (struct cam_hw_mini_dump_args *)cmd_args;

	if (sizeof(*md) > md_args->len) {
		md_args->bytes_written = 0;
		return 0;
	}

	md = (struct cam_vfe_bus_ver3_mini_dump_data *)md_args->start_addr;
	md->clk_rate = cam_soc_util_get_applied_src_clk(&hw_info->soc_info, true);
	md->hw_idx = bus_priv->common_data.hw_intf->hw_idx;
	md->hw_state = hw_info->hw_state;
	bytes_written += sizeof(*md);
	md->wm = (struct cam_vfe_bus_ver3_wm_mini_dump *)
			((uint8_t *)md_args->start_addr + bytes_written);

	for (i = 0; i < bus_priv->num_out; i++) {
		rsrc_node = &bus_priv->vfe_out[i];
		rsrc_data = rsrc_node->res_priv;
		if (!rsrc_data)
			continue;

		for (j = 0; j < rsrc_data->num_wm; j++) {
			if (bytes_written + sizeof(*md_wm) > md_args->len)
				goto end;

			md_wm = &md->wm[k];
			wm = rsrc_data->wm_res[j]->res_priv;
			md_wm->width  = wm->cfg.width;
			md_wm->index  = wm->index;
			md_wm->height = wm->cfg.height;
			md_wm->stride = wm->cfg.stride;
			md_wm->en_cfg = wm->cfg.en_cfg;
			md_wm->h_init = wm->cfg.h_init;
			md_wm->format = wm->cfg.format;
			md_wm->acquired_width = wm->acquired_width;
			md_wm->acquired_height = wm->acquired_height;
			md_wm->state = rsrc_node->res_state;
			scnprintf(md_wm->name, CAM_ISP_RES_NAME_LEN,
				"%s", rsrc_data->wm_res[j]->res_name);
			k++;
			bytes_written += sizeof(*md_wm);
		}
	}
end:
	md->num_client = k;
	md_args->bytes_written = bytes_written;
	return 0;
}

static void *cam_vfe_bus_ver3_user_dump_info(
	void *dump_struct,
	uint8_t *addr_ptr)
{
	int                                       i = 0;
	bool                                      mc_based;
	uint32_t                                 *addr;
	struct cam_vfe_bus_ver3_wm_resource_data *wm = NULL;
	/* register list */
	uint32_t                                  frame_incr;
	uint32_t                                  image_cfg0;
	uint32_t                                  image_cfg2;
	uint32_t                                  packer_cfg;
	uint32_t                                  addr_status0;
	uint32_t                                  addr_status1;
	uint32_t                                  addr_status2;
	uint32_t                                  addr_status3;
	uint32_t                                  addr_status4 = 0;
	void __iomem                             *reg_base;

	wm = (struct cam_vfe_bus_ver3_wm_resource_data *)dump_struct;
	mc_based = wm->out_rsrc_data->mc_based;
	reg_base = wm->common_data->mem_base + wm->client_base;

	frame_incr = cam_io_r_mb(reg_base + wm->hw_regs->frame_incr);
	image_cfg0 = cam_io_r_mb(reg_base + wm->hw_regs->image_cfg_0);
	image_cfg2 = cam_io_r_mb(reg_base + wm->hw_regs->image_cfg_2);
	packer_cfg = cam_io_r_mb(reg_base + wm->hw_regs->packer_cfg);
	addr_status0 = cam_io_r_mb(reg_base + wm->hw_regs->addr_status_0);
	addr_status1 = cam_io_r_mb(reg_base + wm->hw_regs->addr_status_1);
	addr_status2 = cam_io_r_mb(reg_base + wm->hw_regs->addr_status_2);
	addr_status3 = cam_io_r_mb(reg_base + wm->hw_regs->addr_status_3);
	if (wm->common_data->common_reg->capabilities & CAM_VFE_COMMON_CAP_LAST_FRMHDR_LOCALID)
		addr_status4 = cam_io_r_mb(reg_base + wm->hw_regs->addr_status_4);

	addr = (uint32_t *)addr_ptr;

	*addr++ = wm->common_data->hw_intf->hw_idx;
	*addr++ = wm->index;

	*addr++ = mc_based;
	if (mc_based) {
		/* Deal with multi-context data */
		*addr++ = CAM_ISP_MULTI_CTXT_MAX;
		for (i = 0; i < CAM_ISP_MULTI_CTXT_MAX; ++i) {
			if (!(wm->out_rsrc_data->dst_hw_ctxt_id_mask & BIT(i))) {
				*addr++ = false;
				continue;
			}
			*addr++ = true;
			*addr++ = wm->mc_data[i].cfg.width;
			*addr++ = wm->mc_data[i].cfg.height;
			*addr++ = wm->mc_data[i].cfg.format;
			*addr++ = wm->mc_data[i].cfg.stride;
			*addr++ = wm->mc_data[i].cfg.offset;
			*addr++ = wm->mc_data[i].cfg.updated;
			*addr++ = wm->mc_data[i].ubwc_cfg_data.ubwc_meta_addr;
			*addr++ = wm->mc_data[i].ubwc_cfg_data.ubwc_meta_cfg;
			*addr++ = wm->mc_data[i].ubwc_cfg_data.ubwc_offset_lossy_variance;
			*addr++ = wm->mc_data[i].ubwc_cfg_data.ubwc_bandwidth_limit;
		}
	} else {
		*addr++ = wm->cfg.width;
		*addr++ = wm->cfg.height;
		*addr++ = wm->cfg.format;
		*addr++ = wm->cfg.stride;
		*addr++ = wm->cfg.offset;
		*addr++ = wm->cfg.updated;
		*addr++ = wm->ubwc_cfg_data.ubwc_meta_addr;
		*addr++ = wm->ubwc_cfg_data.ubwc_meta_cfg;
		*addr++ = wm->ubwc_cfg_data.ubwc_offset_lossy_variance;
		*addr++ = wm->ubwc_cfg_data.ubwc_bandwidth_limit;
	}

	/* Read back latest WM config info */
	/* width */
	*addr++ = image_cfg0 & 0xFFFF;
	/* height */
	*addr++ = image_cfg0 >> 16;
	/* stride */
	*addr++ = image_cfg2;
	/* format */
	*addr++ = packer_cfg & 0x1F;
	/* offset */
	*addr++ = frame_incr;

	*addr++ = addr_status0;
	*addr++ = addr_status1;
	*addr++ = addr_status2;
	*addr++ = addr_status3;
	*addr++ = addr_status4;

	return addr;
}

static int cam_vfe_bus_ver3_user_dump(
	struct cam_vfe_bus_ver3_priv *bus_priv,
	void *cmd_args)
{
	struct cam_isp_resource_node              *rsrc_node = NULL;
	struct cam_vfe_bus_ver3_vfe_out_data      *rsrc_data = NULL;
	struct cam_vfe_bus_ver3_wm_resource_data  *wm = NULL;
	struct cam_hw_info                        *hw_info = NULL;
	struct cam_isp_hw_dump_args               *dump_args;
	size_t                                     min_len;
	size_t                                     remain_len;
	uint32_t                                   total_wm = 0;
	uint32_t                                   i, j = 0;
	int                                        rc = 0;


	if (!bus_priv || !cmd_args) {
		CAM_ERR(CAM_ISP, "Bus private data NULL");
		return -EINVAL;
	}

	hw_info = (struct cam_hw_info *)bus_priv->common_data.hw_intf->hw_priv;
	dump_args = (struct cam_isp_hw_dump_args *)cmd_args;

	if (hw_info->hw_state == CAM_HW_STATE_POWER_DOWN) {
		CAM_WARN(CAM_ISP,
			"VFE:%u BUS VER3: BUS powered down", bus_priv->common_data.core_index);
		return -EINVAL;
	}

	if (dump_args->buf_len <= dump_args->offset) {
		CAM_WARN(CAM_ISP,
			"VFE:%u BUS VER3: Dump buffer overshoot len %zu offset %zu",
			bus_priv->common_data.core_index,
			dump_args->buf_len, dump_args->offset);
		return -ENOSPC;
	}

	min_len = (sizeof(struct cam_common_hw_dump_header) + sizeof(uint64_t));
	remain_len = dump_args->buf_len - dump_args->offset;
	if (remain_len < min_len) {
		CAM_WARN(CAM_ISP,
			"VFE:%u BUS VER3: Dump buffer exhaust remain %zu min %zu",
			bus_priv->common_data.core_index,
			remain_len, min_len);
		return -ENOSPC;
	}

	rc = cam_common_user_dump_helper(dump_args, cam_common_user_dump_clock,
		hw_info, sizeof(uint64_t), "CLK_RATE_PRINT:");

	if (rc) {
		CAM_ERR(CAM_ISP, "VFE:%u BUS VER3: Clock dump failed, rc: %d",
			bus_priv->common_data.core_index, rc);
		return rc;
	}

	/* Aggregate worst-case bytes for all WM dumps across active out resources. */
	for (i = 0; i < bus_priv->num_out; i++) {
		rsrc_node = &bus_priv->vfe_out[i];
		if (rsrc_node->res_state < CAM_ISP_RESOURCE_STATE_RESERVED)
			continue;
		rsrc_data = rsrc_node->res_priv;
		if (!rsrc_data)
			continue;
		total_wm += rsrc_data->num_wm;
	}
	min_len = (size_t)total_wm * (sizeof(struct cam_common_hw_dump_header) +
			(CAM_VFE_BUS_VER3_DUMP_WM_PREFIX_WORDS +
			CAM_ISP_MULTI_CTXT_MAX * CAM_VFE_BUS_VER3_DUMP_WM_MC_DATA_WORDS +
			CAM_VFE_BUS_VER3_DUMP_WM_TAIL_WORDS) * sizeof(uint32_t));

	remain_len = dump_args->buf_len - dump_args->offset;
	if (remain_len < min_len) {
		CAM_WARN(CAM_ISP,
			"VFE:%u BUS VER3: Dump buffer exhaust remain %zu min %zu (wm)",
			bus_priv->common_data.core_index, remain_len, min_len);
		return -ENOSPC;
	}

	for (i = 0; i < bus_priv->num_out; i++) {
		rsrc_node = &bus_priv->vfe_out[i];
		if (rsrc_node->res_state < CAM_ISP_RESOURCE_STATE_RESERVED) {
			CAM_DBG(CAM_ISP,
				"VFE:%u BUS VER3: path inactive res ID: %d, continuing",
				bus_priv->common_data.core_index, rsrc_node->res_id);
			continue;
		}

		rsrc_data = rsrc_node->res_priv;
		if (!rsrc_data)
			continue;
		for (j = 0; j < rsrc_data->num_wm; j++) {

			wm = rsrc_data->wm_res[j]->res_priv;
			if (!wm)
				continue;

			rc = cam_common_user_dump_helper(dump_args, cam_vfe_bus_ver3_user_dump_info,
				wm, sizeof(uint32_t), "VFE_BUS_CLIENT.%s.%d:",
				rsrc_data->wm_res[j]->res_name,
				rsrc_data->common_data->core_index);

			if (rc) {
				CAM_ERR(CAM_ISP, "VFE:%u BUS VER3: Info dump failed, rc: %d",
					bus_priv->common_data.core_index, rc);
				return rc;
			}
		}
	}
	return 0;
}

static int cam_vfe_bus_ver3_handle_bus_irq(uint32_t    evt_id,
	struct cam_irq_th_payload                 *th_payload)
{
	struct cam_vfe_bus_ver3_priv          *bus_priv;
	int rc = 0;

	bus_priv = th_payload->handler_priv;
	CAM_DBG(CAM_ISP, "Enter VFE:%u", bus_priv->common_data.core_index);
	rc = cam_irq_controller_handle_irq(evt_id,
		bus_priv->common_data.bus_irq_controller, CAM_IRQ_EVT_GROUP_0);
	return (rc == IRQ_HANDLED) ? 0 : -EINVAL;
}

static int cam_vfe_bus_ver3_handle_rup_irq(uint32_t     evt_id,
	struct cam_irq_th_payload                 *th_payload)
{
	struct cam_vfe_bus_ver3_priv          *bus_priv;
	int rc = 0;

	bus_priv = th_payload->handler_priv;
	CAM_DBG(CAM_ISP, "Enter, VFE:%u", bus_priv->common_data.core_index);
	rc = cam_irq_controller_handle_irq(evt_id,
		bus_priv->common_data.bus_irq_controller, CAM_IRQ_EVT_GROUP_1);
	return (rc == IRQ_HANDLED) ? 0 : -EINVAL;
}

static int cam_vfe_bus_ver3_handle_err_irq_top_half(uint32_t evt_id,
	struct cam_irq_th_payload *th_payload)
{
	int i = 0, rc = 0;
	struct cam_vfe_bus_ver3_priv *bus_priv =
		th_payload->handler_priv;
	struct cam_vfe_bus_irq_evt_payload *evt_payload;

	CAM_ERR(CAM_ISP, "VFE:%u BUS Err IRQ",
		bus_priv->common_data.core_index);
	for (i = 0; i < th_payload->num_registers; i++) {
		CAM_ERR(CAM_ISP, "VFE:%u BUS IRQ status_%d: 0x%X",
		bus_priv->common_data.core_index, i,
			th_payload->evt_status_arr[i]);
	}
	cam_irq_controller_disable_irq(bus_priv->common_data.bus_irq_controller,
		bus_priv->error_irq_handle);

	rc  = cam_vfe_bus_ver3_get_evt_payload(&bus_priv->common_data,
		&evt_payload);
	if (rc)
		return rc;

	for (i = 0; i < th_payload->num_registers; i++)
		evt_payload->irq_reg_val[i] = th_payload->evt_status_arr[i];

	evt_payload->core_index = bus_priv->common_data.core_index;

	evt_payload->ccif_violation_status = cam_io_r_mb(
		bus_priv->common_data.mem_base + bus_priv->common_data.bus_wr_base +
		bus_priv->common_data.common_reg->ccif_violation_status);

	evt_payload->image_size_violation_status = cam_io_r_mb(
		bus_priv->common_data.mem_base + bus_priv->common_data.bus_wr_base +
		bus_priv->common_data.common_reg->image_size_violation_status);

	cam_isp_hw_get_timestamp(&evt_payload->ts);
	th_payload->evt_payload_priv = evt_payload;

	return rc;
}

static void cam_vfe_bus_ver3_handle_output_resource_violation(
	struct cam_vfe_bus_ver3_priv *bus_priv, uint32_t vfe_out_type,
	char *error_type, uint32_t status, uint64_t *out_port,
	struct cam_vfe_bus_irq_violation_type *violation_type)
{
	struct cam_isp_resource_node *rsrc_node = NULL;
	struct cam_vfe_bus_ver3_vfe_out_data *rsrc_data = NULL;
	struct cam_vfe_bus_ver3_wm_resource_data *wm_data = NULL;
	uint8_t *wm_name = NULL;

	rsrc_node = &bus_priv->vfe_out[vfe_out_type];
	rsrc_data = rsrc_node->res_priv;
	if (!rsrc_data) {
		CAM_ERR(CAM_ISP, "VFE:%u out data is null, res_id: %u",
			bus_priv->common_data.core_index, vfe_out_type);
		return;
	}

	for (int j = 0; j < rsrc_data->num_wm; j++) {
		wm_data = rsrc_data->wm_res[j]->res_priv;
		wm_name = rsrc_data->wm_res[j]->res_name;

		if (status & BIT_ULL(wm_data->index)) {
			cam_vfe_bus_ver3_print_wm_info(wm_data,
				bus_priv, wm_name);
			*out_port |= BIT_ULL(rsrc_node->res_id & 0xFF);

			/* check what type of violation it is*/
			switch (rsrc_data->out_type) {
			case CAM_VFE_BUS_VER3_VFE_OUT_PREPROCESS_2PD:
			case CAM_VFE_BUS_VER3_VFE_OUT_PDAF_PARSED:
				if (!strcmp(error_type, "Image Size"))
					violation_type->hwpd_violation = true;
				break;
			default:
				break;
			}
		}
	}

}

static void cam_vfe_check_violations_out_dyn(
	char *error_type,
	uint32_t status,
	struct cam_vfe_bus_ver3_priv *bus_priv,
	uint64_t *out_port,
	struct cam_vfe_bus_irq_violation_type *violation_type)
{
	int index = 0;
	int bus_client_index = 0;
	uint32_t violation_status = status;

	if (!bus_priv) {
		CAM_ERR(CAM_ISP, "Invalid bus private data");
		return;
	}

	if (violation_status & ~bus_priv->bus_hw_info->valid_wm_mask) {
		CAM_ERR(CAM_ISP, "Invalid violation_status 0x%x or valid_wm_mask 0x%x",
				violation_status, bus_priv->bus_hw_info->valid_wm_mask);
	}

	while (violation_status) {
		bus_client_index = ffs(violation_status);
		if (bus_client_index > CAM_VFE_BUS_VER3_MAX_CLIENTS) {
			CAM_ERR(CAM_ISP, "Invalid bus client index %d", bus_client_index);
			return;
		}

		index = bus_priv->bus_hw_info->bus_client_reg[bus_client_index - 1].out_type;
		if (index >= CAM_VFE_BUS_VER3_VFE_OUT_MAX) {
			CAM_ERR(CAM_ISP, "Invalid VFE out index %d", index);
			return;
		}

		cam_vfe_bus_ver3_handle_output_resource_violation(bus_priv,
			bus_priv->vfe_out_map_outtype[index], error_type, status,
			out_port, violation_type);

		violation_status &= ~(1ULL << (bus_client_index - 1));
	}
}

static void cam_vfe_check_violations(
	char *error_type,
	uint32_t status,
	struct cam_vfe_bus_ver3_priv *bus_priv,
	uint64_t *out_port,
	struct cam_vfe_bus_irq_violation_type *violation_type)
{
	if (!bus_priv) {
		CAM_ERR(CAM_ISP, "Invalid bus private data");
		return;
	}

	for (uint32_t i = 0; i < bus_priv->num_out; i++) {
		cam_vfe_bus_ver3_handle_output_resource_violation(bus_priv, i,
			error_type, status, out_port, violation_type);
	}
}

static int cam_vfe_bus_ver3_handle_err_irq_bottom_half(
	void *handler_priv, void *evt_payload_priv)
{
	struct cam_vfe_bus_irq_evt_payload *evt_payload = evt_payload_priv;
	struct cam_vfe_bus_ver3_priv *bus_priv = handler_priv;
	struct cam_vfe_bus_ver3_common_data *common_data;
	struct cam_isp_hw_event_info evt_info = {0};
	struct cam_isp_hw_error_event_info err_evt_info = {0};
	struct cam_vfe_bus_irq_violation_type violation_type = {0};
	uint32_t status = 0, image_size_violation = 0, ccif_violation = 0, constraint_violation = 0;
	uint32_t ipcc_addr_violation = 0, ipcc_data_violation = 0;
	uint64_t out_port_mask = 0;
	int idx = -1;

	if (!handler_priv || !evt_payload_priv)
		return -EINVAL;

	common_data = &bus_priv->common_data;

	status = evt_payload->irq_reg_val[CAM_IFE_IRQ_BUS_VER3_REG_STATUS0];
	image_size_violation = (status >> common_data->image_size_violation_shift) & 0x1;
	ccif_violation = (status >> common_data->ccif_violation_shift) & 0x1;
	constraint_violation = (status >> common_data->constraint_violation_shift) & 0x1;
	ipcc_addr_violation = (status >> common_data->ipcc_addr_violation_shift) & 0x1;
	ipcc_data_violation = (status >> common_data->ipcc_data_violation_shift) & 0x1;

	CAM_ERR(CAM_ISP,
		"VFE[%u] BUS error image size violation: %s, CCIF violation: %s, constraint violation: %s, IPCC address violation: %s, IPCC data violation: %s",
		bus_priv->common_data.core_index,
		CAM_BOOL_TO_YESNO(image_size_violation),
		CAM_BOOL_TO_YESNO(ccif_violation),
		CAM_BOOL_TO_YESNO(constraint_violation),
		CAM_BOOL_TO_YESNO(ipcc_addr_violation),
		CAM_BOOL_TO_YESNO(ipcc_data_violation));

	if (image_size_violation || constraint_violation) {
		status = evt_payload->image_size_violation_status;
		if (!status) {
			CAM_ERR(CAM_ISP,
				"VFE[%u] CONSTRAINT_VIOLATION occurred at [%llu: %09llu]",
				bus_priv->common_data.core_index,
				evt_payload->ts.mono_time.tv_sec,
				evt_payload->ts.mono_time.tv_nsec);
			cam_vfe_bus_ver3_get_constraint_errors(bus_priv);
		} else {
			CAM_ERR(CAM_ISP,
				"VFE[%u] IMAGE_SIZE_VIOLATION occurred at [%llu: %09llu]",
				bus_priv->common_data.core_index,
				evt_payload->ts.mono_time.tv_sec,
				evt_payload->ts.mono_time.tv_nsec);
			CAM_ERR(CAM_ISP,
				"Sensor: Programmed image size is different as actual image size from input");
			CAM_ERR(CAM_ISP, "Debug: Check SW programming/sensor config");
			CAM_ERR(CAM_ISP, "Violation status: 0x%x", status);
			if (bus_priv->bus_hw_info->support_dyn_offset)
				cam_vfe_check_violations_out_dyn("Image Size", status, bus_priv,
						&out_port_mask, &violation_type);
			else
				cam_vfe_check_violations("Image Size", status, bus_priv,
						&out_port_mask, &violation_type);
		}
	}

	if (ccif_violation) {
		status = evt_payload->ccif_violation_status;
		CAM_ERR(CAM_ISP, "VFE[%u] CCIF protocol violation occurred at [%llu: %09llu]",
			bus_priv->common_data.core_index,
			evt_payload->ts.mono_time.tv_sec,
			evt_payload->ts.mono_time.tv_nsec);
		CAM_ERR(CAM_ISP, "Violation status: 0x%x", status);
		if (bus_priv->bus_hw_info->support_dyn_offset)
			cam_vfe_check_violations_out_dyn("CCIF", status, bus_priv,
				&out_port_mask, &violation_type);
		else
			cam_vfe_check_violations("CCIF", status, bus_priv,
				&out_port_mask, &violation_type);
	}

	if (image_size_violation && violation_type.hwpd_violation) {
		err_evt_info.err_mask |= CAM_VFE_IRQ_ERR_MASK_HWPD_VIOLATION;
		CAM_DBG(CAM_ISP, "HWPD image size violation");
	}

	cam_vfe_bus_ver3_put_evt_payload(common_data, &evt_payload);

	evt_info.hw_idx = common_data->core_index;
	evt_info.res_type = CAM_ISP_RESOURCE_VFE_OUT;
	evt_info.reg_idx = CAM_IFE_IRQ_BUS_VER3_REG_STATUS0;
	evt_info.trigger_no_fault_stream_err = true;
	evt_info.hw_type = CAM_ISP_HW_TYPE_VFE;
	err_evt_info.err_type = CAM_VFE_IRQ_STATUS_VIOLATION;
	evt_info.event_data = (void *)&err_evt_info;

	if (!common_data->event_cb)
		return 0;

	if (!out_port_mask) {
		/* No valid res_id found */
		evt_info.res_id = CAM_VFE_BUS_VER3_VFE_OUT_MAX;
		common_data->event_cb(common_data->priv, CAM_ISP_HW_EVENT_ERROR,
			(void *)&evt_info);
		return 0;
	}

	while (out_port_mask) {
		idx++;
		if (!(out_port_mask & 0x1)) {
			out_port_mask >>= 1;
			continue;
		}

		evt_info.res_id = CAM_ISP_IFE_OUT_RES_BASE + idx;
		common_data->event_cb(common_data->priv, CAM_ISP_HW_EVENT_ERROR,
			(void *)&evt_info);
		out_port_mask >>= 1;
	}

	return 0;
}

static void cam_vfe_bus_ver3_unsubscribe_init_irq(
	struct cam_vfe_bus_ver3_priv          *bus_priv)
{
	int rc = 0;

	if (bus_priv->error_irq_handle) {
		rc = cam_irq_controller_unsubscribe_irq(
			bus_priv->common_data.bus_irq_controller,
			bus_priv->error_irq_handle);
		if (rc)
			CAM_WARN(CAM_ISP, "VFE:%u failed to unsubscribe error irqs",
				bus_priv->common_data.core_index);

		bus_priv->error_irq_handle = 0;
	}

	if (bus_priv->bus_irq_handle) {
		rc = cam_irq_controller_unsubscribe_irq(
			bus_priv->common_data.vfe_irq_controller,
			bus_priv->bus_irq_handle);
		if (rc)
			CAM_WARN(CAM_ISP, "VFE:%u failed to unsubscribe top irq",
				bus_priv->common_data.core_index);

		bus_priv->bus_irq_handle = 0;
		cam_irq_controller_unregister_dependent(bus_priv->common_data.vfe_irq_controller,
		bus_priv->common_data.bus_irq_controller);
	}

	if (bus_priv->rup_irq_handle) {
		rc = cam_irq_controller_unsubscribe_irq(
			bus_priv->common_data.vfe_irq_controller,
			bus_priv->rup_irq_handle);
		if (rc)
			CAM_WARN(CAM_ISP, "VFE:%u failed to unsubscribe rup done irq",
				bus_priv->common_data.core_index);

		bus_priv->rup_irq_handle = 0;
	}

	bus_priv->common_data.init_irq_subscribed = false;
	CAM_DBG(CAM_ISP, "BUS init irq unsubscribed, VFE:%u", bus_priv->common_data.core_index);
}

static int cam_vfe_bus_ver3_subscribe_init_irq(
	struct cam_vfe_bus_ver3_priv          *bus_priv)
{
	struct cam_vfe_bus_ver3_hw_info *bus_hw_info = bus_priv->bus_hw_info;
	uint32_t top_irq_reg_mask[CAM_IFE_IRQ_REGISTERS_MAX] = {0};

	/* Subscribe top IRQ */
	top_irq_reg_mask[0] = (1 << bus_priv->top_irq_shift);

	bus_priv->bus_irq_handle = cam_irq_controller_subscribe_irq(
		bus_priv->common_data.vfe_irq_controller,
		CAM_IRQ_PRIORITY_4,
		top_irq_reg_mask,
		bus_priv,
		cam_vfe_bus_ver3_handle_bus_irq,
		NULL,
		NULL,
		NULL,
		CAM_IRQ_EVT_GROUP_0);

	if (bus_priv->bus_irq_handle < 1) {
		CAM_ERR(CAM_ISP, "VFE:%u Failed to subscribe BUS (buf_done) IRQ",
			bus_priv->common_data.core_index);
		bus_priv->bus_irq_handle = 0;
		return -EFAULT;
	}

	cam_irq_controller_register_dependent(
		bus_priv->common_data.vfe_irq_controller,
		bus_priv->common_data.bus_irq_controller,
		top_irq_reg_mask);

	if (bus_priv->worker_ctx != NULL) {
		bus_priv->error_irq_handle = cam_irq_controller_subscribe_irq(
			bus_priv->common_data.bus_irq_controller,
			CAM_IRQ_PRIORITY_0,
			bus_hw_info->bus_err_irq_mask,
			bus_priv,
			cam_vfe_bus_ver3_handle_err_irq_top_half,
			cam_vfe_bus_ver3_handle_err_irq_bottom_half,
			bus_priv->worker_ctx,
			"cam_vfe_bus_ver3_handle_err_irq_bottom_half",
			CAM_IRQ_EVT_GROUP_0);

		if (bus_priv->error_irq_handle < 1) {
			CAM_ERR(CAM_ISP, "VFE:%u Failed to subscribe BUS Error IRQ",
				bus_priv->common_data.core_index);
			bus_priv->error_irq_handle = 0;
			return -EFAULT;
		}
	}

	if (bus_priv->common_data.supported_irq & CAM_VFE_HW_IRQ_CAP_RUP) {
		bus_priv->rup_irq_handle = cam_irq_controller_subscribe_irq(
			bus_priv->common_data.vfe_irq_controller,
			CAM_IRQ_PRIORITY_2,
			top_irq_reg_mask,
			bus_priv,
			cam_vfe_bus_ver3_handle_rup_irq,
			NULL,
			NULL,
			NULL,
			CAM_IRQ_EVT_GROUP_0);

		if (bus_priv->rup_irq_handle < 1) {
			CAM_ERR(CAM_ISP, "VFE:%u Failed to subscribe BUS (rup) IRQ",
				bus_priv->common_data.core_index);
			bus_priv->rup_irq_handle = 0;
			return -EFAULT;
		}
	}

	bus_priv->common_data.init_irq_subscribed = true;
	CAM_DBG(CAM_ISP, "VFE:%u BUS irq subscribed", bus_priv->common_data.core_index);
	return 0;
}

static void cam_vfe_bus_ver3_update_ubwc_meta_addr(
	uint32_t *reg_val_pair,
	uint32_t  *j,
	struct cam_vfe_bus_ver3_wm_resource_data *wm_data,
	dma_addr_t  image_buf)
{
	struct cam_vfe_bus_ver3_reg_offset_ubwc_client *ubwc_regs;
	uint32_t temp = cam_smmu_is_expanded_memory() ?
		CAM_36BIT_INTF_GET_IOVA_BASE(image_buf) : image_buf;

	if (cam_smmu_is_expanded_memory() &&
		CAM_36BIT_INTF_GET_IOVA_OFFSET(image_buf)) {
		CAM_ERR(CAM_ISP, "Error, address not aligned! offset:0x%x",
			CAM_36BIT_INTF_GET_IOVA_OFFSET(image_buf));
	}

	if (!reg_val_pair || !j) {
		CAM_ERR(CAM_ISP, "Invalid args");
		goto end;
	}

	ubwc_regs = (struct cam_vfe_bus_ver3_reg_offset_ubwc_client *)wm_data->hw_regs->ubwc_regs;
	CAM_ISP_ADD_REG_VAL_PAIR(reg_val_pair,
		MAX_REG_VAL_PAIR_SIZE, *j,
		wm_data->client_base + ubwc_regs->meta_addr, temp);

end:
	return;
}

static int cam_vfe_bus_ver3_update_ubwc_regs(
	struct cam_vfe_bus_ver3_wm_resource_data *wm_data,
	struct cam_vfe_bus_ver3_wm_ubwc_cfg_data *ubwc_cfg_data,
	uint32_t *reg_val_pair, uint32_t *j)
{
	struct cam_vfe_bus_ver3_reg_offset_ubwc_client *ubwc_regs;
	int rc = 0;

	if (!wm_data || !ubwc_cfg_data || !reg_val_pair || !j) {
		CAM_ERR(CAM_ISP, "Invalid args");
		rc = -EINVAL;
		goto end;
	}

	ubwc_regs = (struct cam_vfe_bus_ver3_reg_offset_ubwc_client *)wm_data->hw_regs->ubwc_regs;

	CAM_ISP_ADD_REG_VAL_PAIR(reg_val_pair,
		MAX_REG_VAL_PAIR_SIZE, *j,
		wm_data->client_base + ubwc_regs->meta_cfg, ubwc_cfg_data->ubwc_meta_cfg);
	CAM_DBG(CAM_ISP, "VFE:%u WM:%d meta stride 0x%X",
		wm_data->common_data->core_index, wm_data->index, reg_val_pair[*j-1]);

	if (wm_data->common_data->disable_ubwc_comp) {
		ubwc_cfg_data->ubwc_mode_cfg &= ~ubwc_regs->ubwc_comp_en_bit;
		CAM_DBG(CAM_ISP,
			"Force disable UBWC compression on VFE:%u WM:%d",
			wm_data->common_data->core_index, wm_data->index);
	}

	CAM_ISP_ADD_REG_VAL_PAIR(reg_val_pair,
		MAX_REG_VAL_PAIR_SIZE, *j,
		wm_data->client_base + ubwc_regs->mode_cfg, ubwc_cfg_data->ubwc_mode_cfg);
	CAM_DBG(CAM_ISP, "VFE:%u WM:%d ubwc_mode_cfg 0x%X",
		 wm_data->common_data->core_index, wm_data->index, reg_val_pair[*j-1]);

	CAM_ISP_ADD_REG_VAL_PAIR(reg_val_pair,
		MAX_REG_VAL_PAIR_SIZE, *j,
		wm_data->client_base + ubwc_regs->ctrl_2, ubwc_cfg_data->ubwc_ctrl_2);
	CAM_DBG(CAM_ISP, "VFE:%u WM:%d ubwc_ctrl_2 0x%X",
		wm_data->common_data->core_index, wm_data->index, reg_val_pair[*j-1]);

	CAM_ISP_ADD_REG_VAL_PAIR(reg_val_pair,
		MAX_REG_VAL_PAIR_SIZE, *j,
		wm_data->client_base + ubwc_regs->lossy_thresh0,
		ubwc_cfg_data->ubwc_lossy_threshold_0);
	CAM_DBG(CAM_ISP, "VFE:%u WM:%d lossy_thresh0 0x%X",
		wm_data->common_data->core_index, wm_data->index, reg_val_pair[*j-1]);

	CAM_ISP_ADD_REG_VAL_PAIR(reg_val_pair,
		MAX_REG_VAL_PAIR_SIZE, *j,
		wm_data->client_base + ubwc_regs->lossy_thresh1,
		ubwc_cfg_data->ubwc_lossy_threshold_1);
	CAM_DBG(CAM_ISP, "VFE:%u WM:%d lossy_thresh1 0x%X",
		wm_data->common_data->core_index, wm_data->index, reg_val_pair[*j-1]);

	CAM_ISP_ADD_REG_VAL_PAIR(reg_val_pair,
		MAX_REG_VAL_PAIR_SIZE, *j,
		wm_data->client_base + ubwc_regs->off_lossy_var,
		ubwc_cfg_data->ubwc_offset_lossy_variance);
	CAM_DBG(CAM_ISP, "VFE:%u WM:%d off_lossy_var 0x%X",
		wm_data->common_data->core_index, wm_data->index, reg_val_pair[*j-1]);

	/*
	 * If limit value >= 0xFFFF, limit configured by
	 * generic limiter blob
	 */
	if (ubwc_cfg_data->ubwc_bandwidth_limit < 0xFFFF) {
		CAM_ISP_ADD_REG_VAL_PAIR(reg_val_pair,
			MAX_REG_VAL_PAIR_SIZE, *j,
			wm_data->client_base + ubwc_regs->bw_limit,
			ubwc_cfg_data->ubwc_bandwidth_limit);
		CAM_DBG(CAM_ISP, "VFE:%u WM:%d ubwc bw limit 0x%X",
			wm_data->common_data->core_index, wm_data->index,
			ubwc_cfg_data->ubwc_bandwidth_limit);
	}

end:
	return rc;
}

static int cam_vfe_bus_ver3_config_ubwc_regs(
	struct cam_vfe_bus_ver3_wm_resource_data *wm_data,
	struct cam_vfe_bus_ver3_wm_ubwc_cfg_data *ubwc_cfg_data)
{
	struct cam_vfe_bus_ver3_reg_offset_ubwc_client *ubwc_regs = NULL;
	void __iomem                               *reg_base;


	if (!wm_data || !ubwc_cfg_data) {
		CAM_ERR(CAM_ISP, "Invalid args");
		return -EINVAL;
	}

	ubwc_regs = (struct cam_vfe_bus_ver3_reg_offset_ubwc_client *)wm_data->hw_regs->ubwc_regs;
	reg_base = wm_data->common_data->mem_base + wm_data->client_base;

	cam_io_w_mb(ubwc_cfg_data->ubwc_meta_cfg, reg_base + ubwc_regs->meta_cfg);
	CAM_DBG(CAM_ISP, "VFE:%u WM:%d meta stride:0x%x",
		wm_data->common_data->core_index, wm_data->index,
		ubwc_cfg_data->ubwc_meta_cfg);

	if (wm_data->common_data->disable_ubwc_comp) {
		ubwc_cfg_data->ubwc_mode_cfg &= ~ubwc_regs->ubwc_comp_en_bit;
		CAM_DBG(CAM_ISP,
			"Force disable UBWC compression on VFE:%u WM:%d",
			wm_data->common_data->core_index, wm_data->index);
	}

	cam_io_w_mb(ubwc_cfg_data->ubwc_mode_cfg, reg_base + ubwc_regs->mode_cfg);
	CAM_DBG(CAM_ISP, "VFE:%u WM:%d ubwc_mode_cfg:0x%x",
		wm_data->common_data->core_index, wm_data->index,
		ubwc_cfg_data->ubwc_mode_cfg);

	cam_io_w_mb(ubwc_cfg_data->ubwc_ctrl_2, reg_base + ubwc_regs->ctrl_2);
	CAM_DBG(CAM_ISP, "VFE:%u WM:%d ubwc_ctrl_2:0x%x",
		wm_data->common_data->core_index, wm_data->index,
		ubwc_cfg_data->ubwc_ctrl_2);

	cam_io_w_mb(ubwc_cfg_data->ubwc_lossy_threshold_0, reg_base + ubwc_regs->lossy_thresh0);
	CAM_DBG(CAM_ISP, "VFE:%u WM:%d lossy_thresh0: 0x%x",
		wm_data->common_data->core_index, wm_data->index,
		ubwc_cfg_data->ubwc_lossy_threshold_0);

	cam_io_w_mb(ubwc_cfg_data->ubwc_lossy_threshold_1, reg_base + ubwc_regs->lossy_thresh1);
	CAM_DBG(CAM_ISP, "VFE:%u WM:%d lossy_thresh0:0x%x",
		wm_data->common_data->core_index, wm_data->index,
		ubwc_cfg_data->ubwc_lossy_threshold_1);

	cam_io_w_mb(ubwc_cfg_data->ubwc_offset_lossy_variance, reg_base + ubwc_regs->off_lossy_var);
	CAM_DBG(CAM_ISP, "VFE:%u WM:%d off_lossy_var:0x%x",
		wm_data->common_data->core_index, wm_data->index,
		ubwc_cfg_data->ubwc_offset_lossy_variance);

	/*
	 * If limit value >= 0xFFFF, limit configured by
	 * generic limiter blob
	 */
	if (ubwc_cfg_data->ubwc_bandwidth_limit < 0xFFFF) {
		cam_io_w_mb(ubwc_cfg_data->ubwc_bandwidth_limit, reg_base + ubwc_regs->bw_limit);
		CAM_DBG(CAM_ISP, "VFE:%u WM:%d ubwc bw limit:0x%x",
			wm_data->common_data->core_index, wm_data->index,
			ubwc_cfg_data->ubwc_bandwidth_limit);
	}

	return 0;
}

static int cam_vfe_bus_ver3_config_wm(void *priv, void *cmd_args,
	uint32_t arg_size)
{
	struct cam_isp_hw_get_cmd_update *update_buf;
	struct cam_vfe_bus_ver3_priv *bus_priv;
	struct cam_vfe_bus_ver3_vfe_out_data *vfe_out_data = NULL;
	struct cam_vfe_bus_ver3_wm_resource_data *wm_data = NULL;
	struct cam_vfe_bus_ver3_reg_offset_ubwc_client *ubwc_regs;
	uint32_t i, val, iova_addr, iova_offset, stride;
	dma_addr_t iova;
	void __iomem                               *reg_base;

	update_buf = (struct cam_isp_hw_get_cmd_update *) cmd_args;
	bus_priv = (struct cam_vfe_bus_ver3_priv  *) priv;

	vfe_out_data = (struct cam_vfe_bus_ver3_vfe_out_data *)
		update_buf->res->res_priv;
	if (!vfe_out_data) {
		CAM_ERR(CAM_ISP, "Invalid data");
		return -EINVAL;
	}

	if (!vfe_out_data->limiter_enabled)
		CAM_WARN(CAM_ISP,
			"Configuring scratch for VFE:%u out_type: %u, with no BW limiter enabled",
			bus_priv->common_data.core_index, vfe_out_data->out_type);

	for (i = 0; i < vfe_out_data->num_wm; i++) {
		wm_data = vfe_out_data->wm_res[i]->res_priv;
		ubwc_regs = (struct cam_vfe_bus_ver3_reg_offset_ubwc_client *)
			(wm_data->hw_regs->ubwc_regs);

		reg_base = wm_data->common_data->mem_base + wm_data->client_base;
		stride =  update_buf->wm_update->stride;
		val = stride;
		val = ALIGNUP(val, 16);
		if (val != stride &&
			val != wm_data->cfg.stride)
			CAM_WARN(CAM_SFE, "VFE:%u Warning stride %u expected %u",
				bus_priv->common_data.core_index, stride, val);

		if (wm_data->cfg.stride != val || !wm_data->init_cfg_done) {
			cam_io_w_mb(stride, reg_base + wm_data->hw_regs->image_cfg_2);
			wm_data->cfg.stride = val;
			CAM_DBG(CAM_ISP, "VFE:%u WM:%d image stride 0x%x",
				bus_priv->common_data.core_index, wm_data->index, stride);
		}

		/* WM Image address */
		iova = update_buf->wm_update->image_buf[i];
		if (cam_smmu_is_expanded_memory()) {
			iova_addr = CAM_36BIT_INTF_GET_IOVA_BASE(iova);
			iova_offset = CAM_36BIT_INTF_GET_IOVA_OFFSET(iova);

			cam_io_w_mb(iova_addr, reg_base + wm_data->hw_regs->image_addr);
			cam_io_w_mb(iova_offset, reg_base + wm_data->hw_regs->addr_cfg);

			CAM_DBG(CAM_ISP, "VFE:%u WM:%d image address 0x%x 0x%x",
				bus_priv->common_data.core_index, wm_data->index,
				iova_addr, iova_offset);
		} else {
			iova_addr = iova;
			cam_io_w_mb(iova_addr, reg_base + wm_data->hw_regs->image_addr);
			CAM_DBG(CAM_ISP, "VFE:%u WM:%d image address 0x%X",
				bus_priv->common_data.core_index, wm_data->index, iova_addr);
		}

		if (wm_data->hw_regs->ubwc_regs && (bus_priv->bus_hw_info->ubwc_clients_mask &
			BIT_ULL(wm_data->index))) {
			if (wm_data->ubwc_cfg_data.ubwc_updated) {
				wm_data->ubwc_cfg_data.ubwc_updated = false;
				cam_vfe_bus_ver3_config_ubwc_regs(wm_data, &wm_data->ubwc_cfg_data);
			}

			cam_io_w_mb(iova_addr, reg_base + ubwc_regs->meta_addr);
			CAM_DBG(CAM_ISP, "VFE:%u WM:%d meta address 0x%x",
				bus_priv->common_data.core_index, wm_data->index, iova_addr);
		}

		/* enable the WM */
		cam_io_w_mb(wm_data->cfg.en_cfg, reg_base + wm_data->hw_regs->cfg);
		CAM_DBG(CAM_ISP, "VFE:%u WM:%d en_cfg 0x%x",
			bus_priv->common_data.core_index, wm_data->index, wm_data->cfg.en_cfg);
	}

	return 0;
}

static void cam_vfe_bus_ver3_calculate_address(dma_addr_t iova, uint32_t *iova_addr,
	uint32_t *iova_offset)
{
	bool is_expanded = cam_smmu_is_expanded_memory();

	if (is_expanded) {
		*iova_addr = CAM_36BIT_INTF_GET_IOVA_BASE(iova);
		*iova_offset = CAM_36BIT_INTF_GET_IOVA_OFFSET(iova);
	} else {
		*iova_addr = (uint32_t)iova;
		*iova_offset = 0;
	}
}

static int cam_vfe_bus_ver3_setup_frame_header_address(
	struct cam_isp_hw_get_cmd_update         *update_buf,
	struct cam_vfe_bus_ver3_wm_resource_data *wm_data,
	uint32_t                                 *reg_val_pair,
	uint32_t                                 *j,
	struct cam_vfe_bus_ver3_priv             *bus_priv,
	uint32_t                                  local_id,
	uint32_t                                 *en_cfg)
{
	dma_addr_t iova = update_buf->wm_update->frame_header;
	uint32_t iova_addr, iova_offset;

	cam_vfe_bus_ver3_calculate_address(iova, &iova_addr, &iova_offset);

	/* Frame header has strict alignment requirements */
	if (iova_offset) {
		CAM_ERR(CAM_ISP, "VFE:%u Error, address not aligned! offset:0x%x",
			bus_priv->common_data.core_index, iova_offset);
		return -EINVAL;
	}

	/* Enable frame header in config */
	*en_cfg |= (1 << wm_data->common_data->common_reg->frmheader_en_shift);

	CAM_ISP_ADD_REG_VAL_PAIR(reg_val_pair, MAX_REG_VAL_PAIR_SIZE, *j,
		wm_data->client_base + wm_data->hw_regs->frame_header_addr,
		iova_addr);
	CAM_ISP_ADD_REG_VAL_PAIR(reg_val_pair, MAX_REG_VAL_PAIR_SIZE, *j,
		wm_data->client_base + wm_data->hw_regs->frame_header_cfg,
		local_id);
	CAM_DBG(CAM_ISP, "VFE:%u WM: %d en_cfg 0x%x frame_header %pK local_id %u",
		bus_priv->common_data.core_index, wm_data->index, *en_cfg,
		update_buf->wm_update->frame_header, local_id);

	return 0;
}

static int cam_vfe_bus_ver3_setup_wm_address(
	struct cam_isp_hw_get_cmd_update         *update_buf,
	uint32_t                                  buf_idx,
	uint32_t                                  image_buf_offset,
	uint32_t                                 *frame_inc,
	struct cam_vfe_bus_ver3_wm_resource_data *wm_data,
	uint32_t                                 *reg_val_pair,
	uint32_t                                 *reg_val_idx,
	struct cam_vfe_bus_ver3_priv             *bus_priv)
{
	dma_addr_t iova = update_buf->wm_update->image_buf[buf_idx] + image_buf_offset;
	uint32_t iova_addr, iova_offset;

	cam_vfe_bus_ver3_calculate_address(iova, &iova_addr, &iova_offset);

	if (cam_smmu_is_expanded_memory()) {
		/* Align frame increment for expanded memory mode */
		*frame_inc = CAM_36BIT_INTF_GET_IOVA_BASE(*frame_inc);

		CAM_ISP_ADD_REG_VAL_PAIR(reg_val_pair, MAX_REG_VAL_PAIR_SIZE, *reg_val_idx,
			wm_data->client_base + wm_data->hw_regs->image_addr, iova_addr);
		CAM_ISP_ADD_REG_VAL_PAIR(reg_val_pair, MAX_REG_VAL_PAIR_SIZE, *reg_val_idx,
			wm_data->client_base + wm_data->hw_regs->addr_cfg, iova_offset);

		CAM_DBG(CAM_ISP, "VFE:%u WM:%d image address:0x%X image offset: 0x%X",
			bus_priv->common_data.core_index, wm_data->index,
			reg_val_pair[*reg_val_idx-3], reg_val_pair[*reg_val_idx-1]);
	} else {
		CAM_ISP_ADD_REG_VAL_PAIR(reg_val_pair, MAX_REG_VAL_PAIR_SIZE, *reg_val_idx,
			wm_data->client_base + wm_data->hw_regs->image_addr, iova_addr);

		CAM_DBG(CAM_ISP, "VFE:%u WM:%d image address 0x%X",
			bus_priv->common_data.core_index, wm_data->index,
			reg_val_pair[*reg_val_idx-1]);
	}

	/* Store the image buffer offset */
	update_buf->wm_update->image_buf_offset[buf_idx] = image_buf_offset;

	return 0;
}

static int cam_vfe_bus_ver3_update_wm_initial_config(
	struct cam_vfe_bus_ver3_priv             *bus_priv,
	struct cam_vfe_bus_ver3_vfe_out_data     *vfe_out_data,
	struct cam_isp_hw_get_cmd_update         *update_buf,
	uint32_t plane_id,
	uint32_t *reg_val_pair,
	uint32_t *reg_val_idx)
{
	struct cam_vfe_bus_ver3_wm_resource_data *wm_data = NULL;
	struct cam_vfe_bus_ver3_wm_cfg_data      *cfg = NULL;
	struct cam_buf_io_cfg *io_cfg = NULL;
	int hw_cntxt_id = -1;
	uint32_t stride;
	uint32_t val;
	int rc = 0;

	/* Derive wm_data from vfe_out_data */
	wm_data = vfe_out_data->wm_res[plane_id]->res_priv;
	if (!wm_data) {
		CAM_ERR(CAM_ISP, "Invalid wm_data for index %u", plane_id);
		return -EINVAL;
	}

	/* Derive io_cfg and hw_cntxt_id from update_buf */
	if (!update_buf->use_scratch_cfg) {
		io_cfg = update_buf->wm_update->io_cfg;
		if (io_cfg)
			hw_cntxt_id = io_cfg->flag ? (ffs(io_cfg->flag) - 1) : -1;
	}

	/* Derive cfg from wm_data based on multi-context configuration */
	if ((vfe_out_data->mc_based || wm_data->out_rsrc_data->cntxt_cfg_except)
			&& (wm_data->mc_data[hw_cntxt_id].cfg.updated))
		cfg = &wm_data->mc_data[hw_cntxt_id].cfg;
	else
		cfg = &wm_data->cfg;

	/* Calculate stride based on scratch config or io_cfg */
	if (update_buf->use_scratch_cfg)
		stride = update_buf->wm_update->stride;
	else
		stride = io_cfg->planes[plane_id].plane_stride;

	val = (cfg->height << 16) | cfg->width;

	CAM_ISP_ADD_REG_VAL_PAIR(reg_val_pair, MAX_REG_VAL_PAIR_SIZE, *reg_val_idx,
		wm_data->client_base + wm_data->hw_regs->image_cfg_0, val);
	CAM_DBG(CAM_ISP, "VFE:%u WM:%d image height and width 0x%X",
		bus_priv->common_data.core_index, wm_data->index,
		reg_val_pair[*reg_val_idx-1]);

	val = stride;
	val = ALIGNUP(val, 16);
	if (val != stride)
		CAM_DBG(CAM_ISP, "VFE:%u Warning unaligned stride %u expected %u",
			bus_priv->common_data.core_index, stride, val);

	if (cfg->stride != val || !wm_data->init_cfg_done ||
		((wm_data->out_rsrc_data->mc_based ||
		  wm_data->out_rsrc_data->cntxt_cfg_except) &&
		 !wm_data->mc_data[hw_cntxt_id].init_cfg_done) ||
		  wm_data->update_wm_stride) {
		val = (cfg->stride ? cfg->stride : (cfg->stride = val));

		CAM_ISP_ADD_REG_VAL_PAIR(reg_val_pair, MAX_REG_VAL_PAIR_SIZE, *reg_val_idx,
			wm_data->client_base + wm_data->hw_regs->image_cfg_2, val);
		CAM_DBG(CAM_ISP, "VFE:%u WM:%d image stride 0x%X",
			bus_priv->common_data.core_index, wm_data->index,
			reg_val_pair[*reg_val_idx-1]);
	}

	/*
	 * For write master format update case, we check whether
	 * the updated format matches with the io config format,
	 * to help debug the wrong programming on a target who
	 * doesn't support 2 decode formats on CSID.
	 */
	if (wm_data->update_wm_format &&
		(!update_buf->use_scratch_cfg) && (io_cfg->format != cfg->format))
		CAM_WARN(CAM_ISP,
			"VFE:%u format mismatch, WM:%d %s cfg_fmt:%u io_cfg_fmt:%u",
			bus_priv->common_data.core_index, wm_data->index,
			vfe_out_data->wm_res[plane_id]->res_name, cfg->format,
			io_cfg->format);

	if (cam_vfe_bus_ver3_update_wm_packer_fmt(bus_priv, cfg, vfe_out_data, plane_id)) {
		CAM_ERR(CAM_ISP,
			"VFE[%u] update_pkt fmt failed WM:%u %s format %u pack_fmt 0x%x",
			bus_priv->common_data.core_index, wm_data->index,
			vfe_out_data->wm_res[plane_id]->res_name, cfg->format,
			cfg->pack_fmt);
		return -EINVAL;
	}

	val = cfg->pack_fmt;
	CAM_ISP_ADD_REG_VAL_PAIR(reg_val_pair, MAX_REG_VAL_PAIR_SIZE, *reg_val_idx,
			wm_data->client_base + wm_data->hw_regs->packer_cfg, val);
	CAM_DBG(CAM_ISP, "VFE:%u WM:%d image pack_fmt %d",
			bus_priv->common_data.core_index, wm_data->index,
			reg_val_pair[*reg_val_idx-1]);
	if (wm_data->hw_regs->ubwc_regs &&
		(bus_priv->bus_hw_info->ubwc_clients_mask &
		 BIT_ULL(wm_data->index))) {
		if ((wm_data->out_rsrc_data->mc_based ||
			wm_data->out_rsrc_data->cntxt_cfg_except) &&
			wm_data->mc_data[hw_cntxt_id].ubwc_cfg_data.ubwc_updated) {

			wm_data->mc_data[hw_cntxt_id].ubwc_cfg_data.ubwc_updated = false;
			cam_vfe_bus_ver3_update_ubwc_regs(wm_data,
				&wm_data->mc_data[hw_cntxt_id].ubwc_cfg_data,
				reg_val_pair, reg_val_idx);
		} else if (wm_data->ubwc_cfg_data.ubwc_updated) {
			wm_data->ubwc_cfg_data.ubwc_updated = false;
			cam_vfe_bus_ver3_update_ubwc_regs(wm_data,
				&wm_data->ubwc_cfg_data,
				reg_val_pair, reg_val_idx);
		}

	}
	if (wm_data->wm_mode == CAM_VFE_WM_LINE_BASED_MODE) {
		CAM_ISP_ADD_REG_VAL_PAIR(reg_val_pair, MAX_REG_VAL_PAIR_SIZE, *reg_val_idx,
			wm_data->client_base + wm_data->hw_regs->image_cfg_1,
			cfg->h_init);
		CAM_DBG(CAM_ISP, "VFE:%u WM:%d h_init 0x%X",
			bus_priv->common_data.core_index, wm_data->index,
			reg_val_pair[*reg_val_idx-1]);
	}

	return rc;
}

static int cam_vfe_bus_ver3_update_wm(void *priv, void *cmd_args, uint32_t arg_size)
{
	struct cam_isp_hw_get_cmd_update         *update_buf;
	struct cam_vfe_bus_ver3_priv             *bus_priv;
	struct cam_buf_io_cfg                    *io_cfg = NULL;
	struct cam_vfe_bus_ver3_vfe_out_data     *vfe_out_data = NULL;
	struct cam_vfe_bus_ver3_wm_resource_data *wm_data = NULL;
	struct cam_cdm_utils_ops                       *cdm_util_ops;
	struct cam_vfe_bus_ver3_wm_cfg_data      *cfg;
	uint32_t *reg_val_pair;
	uint32_t num_regval_pairs = 0;
	uint32_t i, j;
	int hw_cntxt_id = -1;
	uint32_t frame_inc = 0;
	bool ubwc_enabled = false;
	uint32_t image_buf_offset = 0, stride, slice_h;
	int rc = 0;
	struct cam_vfe_bus_ver3_ipcc_out_info    *ipcc_out_info;
	struct cam_vfe_bus_ver3_common_data      *common_data;
	struct cam_vfe_bus_ver3_reg_offset_hw_fence_client *hw_fence_client;
	uint32_t fence_addr = 0, fence_offset = 0, offset_reg = 0;
	uint32_t ipcc_addr = 0, ipcc_offset = 0, ipcc_cfg1 = 0, dest_hw_ipcc_id;
	dma_addr_t ipcc_computed_addr;

	update_buf = (struct cam_isp_hw_get_cmd_update *) cmd_args;
	bus_priv = (struct cam_vfe_bus_ver3_priv  *) priv;

	dest_hw_ipcc_id = bus_priv->ipcc_info.ipcc_dest_client_id;
	vfe_out_data = (struct cam_vfe_bus_ver3_vfe_out_data *)
		update_buf->res->res_priv;
	if (!vfe_out_data || !vfe_out_data->common_data->cdm_util_ops) {
		CAM_ERR(CAM_ISP, "Invalid data");
		return -EINVAL;
	}

	cdm_util_ops = vfe_out_data->common_data->cdm_util_ops;
	if (update_buf->wm_update->num_buf > vfe_out_data->num_wm) {
		CAM_ERR(CAM_ISP,
			"VFE:%u Failed! Invalid number buffers:%d required:%d",
			bus_priv->common_data.core_index, update_buf->wm_update->num_buf,
			vfe_out_data->num_wm);
		return -EINVAL;
	}

	reg_val_pair = &vfe_out_data->common_data->io_buf_update[0];
	if (update_buf->use_scratch_cfg) {
		CAM_DBG(CAM_ISP, "VFE:%u Using scratch for IFE out_type: %u",
			bus_priv->common_data.core_index, vfe_out_data->out_type);

		if (!vfe_out_data->limiter_enabled)
			CAM_WARN(CAM_ISP,
				"Configuring scratch for VFE:%u out_type: %u, with no BW limiter enabled",
				bus_priv->common_data.core_index, vfe_out_data->out_type);
	} else {
		io_cfg = update_buf->wm_update->io_cfg;
		if (!io_cfg) {
			CAM_ERR(CAM_ISP, "Invalid io cfg for wm update");
			return -EINVAL;
		}

		hw_cntxt_id = io_cfg->flag ? (ffs(io_cfg->flag) - 1) : -1;
	}

	if ((vfe_out_data->mc_based || vfe_out_data->cntxt_cfg_except) &&
		((hw_cntxt_id < CAM_ISP_MULTI_CTXT_0) ||
		(hw_cntxt_id >= CAM_ISP_MULTI_CTXT_MAX))) {
		CAM_ERR(CAM_ISP, "Invalid hw context id : %d for wm update", hw_cntxt_id);
		return -EINVAL;
	}

	for (i = 0, j = 0; i < update_buf->wm_update->num_buf; i++) {
		if (j >= (MAX_REG_VAL_PAIR_SIZE - MAX_BUF_UPDATE_REG_NUM * 2)) {
			CAM_ERR(CAM_ISP,
				"VFE:%u reg_val_pair %d exceeds the array limit %zu",
				bus_priv->common_data.core_index, j, MAX_REG_VAL_PAIR_SIZE);
			return -ENOMEM;
		}

		wm_data = vfe_out_data->wm_res[i]->res_priv;

		/* update hw fence registers */
		if ((wm_data->hwfence_mode) &&
			(wm_data->out_rsrc_data->ipcc_out_info[hw_cntxt_id].updated)) {

			common_data = wm_data->common_data;
			hw_fence_client = (struct cam_vfe_bus_ver3_reg_offset_hw_fence_client *)
				(wm_data->hw_regs->hw_fence_regs);
			offset_reg = wm_data->out_rsrc_data->hw_fence_base_offset +
				(wm_data->out_rsrc_data->ipcc_id *
				 wm_data->out_rsrc_data->hw_fence_client_offset) +
				(hw_cntxt_id * wm_data->out_rsrc_data->hw_fence_ctx_offset);
			CAM_ISP_ADD_REG_VAL_PAIR(reg_val_pair, MAX_REG_VAL_PAIR_SIZE, j,
				bus_priv->common_data.bus_wr_base +
				hw_fence_client->fence_cfg_0 + offset_reg,
				wm_data->out_rsrc_data->ipcc_out_info[hw_cntxt_id].wr_ptr);

			CAM_DBG(CAM_ISP, "WM: %u, Fence_cfg0: %u fence_Addr 0x%x hw_cntxt_id %d",
				wm_data->index,
				wm_data->out_rsrc_data->ipcc_out_info[hw_cntxt_id].wr_ptr,
				(hw_fence_client->fence_cfg_0 + offset_reg), hw_cntxt_id);

			ipcc_computed_addr = (bus_priv->ipcc_info.ipcc_base_addr +
				bus_priv->common_data.ipcc_client_send_offset) +
				(bus_priv->common_data.ipcc_protocol_reg_block_size *
				bus_priv->ipcc_info.ipcc_protocol_id) +
				(bus_priv->common_data.ipcc_client_reg_block_size *
				bus_priv->ipcc_info.hw_client_ipcc_id);

			CAM_DBG(CAM_ISP,
				"computed addr: 0x%llx base: 0x%llx offset: 0x%x ipcc_id: 0x%x",
				ipcc_computed_addr, bus_priv->ipcc_info.ipcc_base_addr,
				(bus_priv->common_data.ipcc_client_send_offset) +
				(bus_priv->common_data.ipcc_protocol_reg_block_size *
				bus_priv->ipcc_info.ipcc_protocol_id) +
				(bus_priv->common_data.ipcc_client_reg_block_size *
				bus_priv->ipcc_info.hw_client_ipcc_id),
				bus_priv->ipcc_info.hw_client_ipcc_id);


			ipcc_out_info =
				&wm_data->out_rsrc_data->ipcc_out_info[hw_cntxt_id];

			if (cam_smmu_is_expanded_memory()) {
				fence_addr =
					CAM_36BIT_INTF_GET_IOVA_BASE(ipcc_out_info->queue_addr);
				fence_offset =
					CAM_36BIT_INTF_GET_IOVA_OFFSET(ipcc_out_info->queue_addr);

				ipcc_addr =
					CAM_36BIT_INTF_GET_IOVA_BASE(ipcc_computed_addr);
				ipcc_offset =
					CAM_36BIT_INTF_GET_IOVA_OFFSET(ipcc_computed_addr);

				CAM_DBG(CAM_ISP,
					"WM:%d fence_addr: 0x%x offset: 0x%x ipcc addr: 0x%x offset: 0x%x",
					wm_data->index, fence_addr, fence_offset,
					ipcc_addr, ipcc_offset);
			} else {
				ipcc_addr = ipcc_computed_addr;
				fence_addr = ipcc_out_info->queue_addr;

				CAM_DBG(CAM_ISP, "WM:%d ipcc_addr  0x%X fence addr 0x%x",
					wm_data->index, ipcc_addr, fence_addr);
			}

			dest_hw_ipcc_id = dest_hw_ipcc_id <<
				bus_priv->common_data.ipcc_dest_client_shift;
			ipcc_cfg1 = dest_hw_ipcc_id | ipcc_out_info->signal_id;

			CAM_ISP_ADD_REG_VAL_PAIR(reg_val_pair, MAX_REG_VAL_PAIR_SIZE, j,
					bus_priv->common_data.bus_wr_base +
					hw_fence_client->fence_addr + offset_reg,
					fence_addr);

			CAM_ISP_ADD_REG_VAL_PAIR(reg_val_pair, MAX_REG_VAL_PAIR_SIZE, j,
					bus_priv->common_data.bus_wr_base +
					hw_fence_client->ipcc_addr + offset_reg, ipcc_addr);

			CAM_ISP_ADD_REG_VAL_PAIR(reg_val_pair, MAX_REG_VAL_PAIR_SIZE, j,
					bus_priv->common_data.bus_wr_base +
					hw_fence_client->ipcc_cfg_1 + offset_reg,
					ipcc_cfg1);

			CAM_DBG(CAM_ISP,
				"WM:%d hw_cntxt_id %d ipcc_addr reg addr %x ipcc_addr  0x%X fence_addr reg addr %x fence addr 0x%x, ipcc_cfg_1 reg addr %x ipcc_cfg1: %u",
				hw_cntxt_id, wm_data->index,
				(hw_fence_client->ipcc_addr + offset_reg), ipcc_addr,
				(hw_fence_client->fence_addr + offset_reg), fence_addr,
				(hw_fence_client->ipcc_cfg_1 + offset_reg), ipcc_cfg1);

			wm_data->out_rsrc_data->ipcc_out_info[hw_cntxt_id].updated = false;
		}

		if ((vfe_out_data->mc_based  || wm_data->out_rsrc_data->cntxt_cfg_except)
			&& (wm_data->mc_data[hw_cntxt_id].cfg.updated))
			cfg = &wm_data->mc_data[hw_cntxt_id].cfg;
		else
			cfg = &wm_data->cfg;

		if (wm_data->hw_regs->ubwc_regs && (bus_priv->bus_hw_info->ubwc_clients_mask &
			BIT_ULL(wm_data->index))) {
			if (((wm_data->out_rsrc_data->mc_based ||
				wm_data->out_rsrc_data->cntxt_cfg_except) &&
				wm_data->mc_data[hw_cntxt_id].ubwc_cfg_data.ubwc_mode_cfg) ||
				wm_data->ubwc_cfg_data.ubwc_mode_cfg)
				ubwc_enabled = true;
		}

		/* Disable frame header in case it was previously enabled */
		if ((cfg->en_cfg) & (1 << wm_data->common_data->common_reg->frmheader_en_shift))
			cfg->en_cfg &= ~(1 << wm_data->common_data->common_reg->frmheader_en_shift);

		/* For initial configuration program all bus registers */
		if (update_buf->use_scratch_cfg) {
			stride = update_buf->wm_update->stride;
			slice_h = update_buf->wm_update->slice_height;
		} else {
			stride = io_cfg->planes[i].plane_stride;
			slice_h = io_cfg->planes[i].slice_height;
		}

		/* For initial configuration program all bus registers */
		if (!bus_priv->common_data.cmn_bus_cfg_updated) {
			rc = cam_vfe_bus_ver3_update_wm_initial_config(bus_priv,
					vfe_out_data, update_buf, i, reg_val_pair, &j);
			if (rc)
				goto error;
		}

		if (wm_data->hw_regs->ubwc_regs && (bus_priv->bus_hw_info->ubwc_clients_mask &
			BIT_ULL(wm_data->index))) {
			/* UBWC meta address */
			if (ubwc_enabled) {
				cam_vfe_bus_ver3_update_ubwc_meta_addr(
					reg_val_pair, &j,
					wm_data,
					update_buf->wm_update->image_buf[i]);
				CAM_DBG(CAM_ISP, "VFE:%u WM:%d ubwc meta addr 0x%llx",
					bus_priv->common_data.core_index, wm_data->index,
					update_buf->wm_update->image_buf[i]);
			}
		}

		frame_inc = stride * slice_h;
		if (ubwc_enabled) {
			frame_inc = ALIGNUP(stride * slice_h, 4096);

			if (!update_buf->use_scratch_cfg) {
				frame_inc += io_cfg->planes[i].meta_size;
				CAM_DBG(CAM_ISP,
					"VFE:%u WM:%d frm %d: ht: %d stride %d meta: %d",
					bus_priv->common_data.core_index, wm_data->index,
					frame_inc, io_cfg->planes[i].slice_height,
					io_cfg->planes[i].plane_stride,
					io_cfg->planes[i].meta_size);
			}
		}


		if (ubwc_enabled && (!update_buf->use_scratch_cfg))
			image_buf_offset = io_cfg->planes[i].meta_size;
		else if ((wm_data->wm_mode == CAM_VFE_WM_FRAME_BASED_MODE) ||
			(wm_data->wm_mode == CAM_VFE_WM_INDEX_BASED_MODE))
			image_buf_offset = wm_data->cfg.offset;
		else
			image_buf_offset = 0;

		/* Setup WM addressing configuration */
		rc = cam_vfe_bus_ver3_setup_wm_address(update_buf, i, image_buf_offset,
			&frame_inc, wm_data, reg_val_pair, &j, bus_priv);
		if (rc)
			goto error;

		CAM_ISP_ADD_REG_VAL_PAIR(reg_val_pair, MAX_REG_VAL_PAIR_SIZE, j,
			wm_data->client_base + wm_data->hw_regs->frame_incr, frame_inc);
		CAM_DBG(CAM_ISP, "VFE:%u WM:%d frame_inc: %d expanded_mem: %s",
			bus_priv->common_data.core_index, wm_data->index, reg_val_pair[j-1],
			CAM_BOOL_TO_YESNO(cam_smmu_is_expanded_memory));

		if (wm_data->out_rsrc_data->cntxt_cfg_except) {
			if (io_cfg) {
				CAM_ISP_ADD_REG_VAL_PAIR(reg_val_pair,
					MAX_REG_VAL_PAIR_SIZE, j,
					wm_data->client_base + wm_data->hw_regs->ctxt_cfg,
					io_cfg->flag);
				CAM_DBG(CAM_ISP, "VFE:%u WM:%d %s ctxt cfg 0x%X",
					bus_priv->common_data.core_index, wm_data->index,
					vfe_out_data->wm_res[i]->res_name, reg_val_pair[j-1]);
			} else {
				CAM_ERR(CAM_ISP, "io_cfg is NULL");
				rc = -EINVAL;
				goto error;
			}
		}

		/* Disable frame header in case it was previously enabled */
		if ((cfg->en_cfg) & (1 << wm_data->common_data->common_reg->frmheader_en_shift))
			cfg->en_cfg &= ~(1 << wm_data->common_data->common_reg->frmheader_en_shift);

		if (update_buf->wm_update->frame_header &&
			!update_buf->wm_update->fh_enabled &&
			wm_data->hw_regs->frame_header_addr) {

			rc = cam_vfe_bus_ver3_setup_frame_header_address(update_buf, wm_data,
				reg_val_pair, &j, bus_priv, update_buf->wm_update->local_id,
				&cfg->en_cfg);
			if (rc)
				goto error;

			update_buf->wm_update->fh_enabled = true;
		}

		/* enable the WM */
		CAM_ISP_ADD_REG_VAL_PAIR(reg_val_pair, MAX_REG_VAL_PAIR_SIZE, j,
			wm_data->client_base + wm_data->hw_regs->cfg, cfg->en_cfg);
		CAM_DBG(CAM_ISP, "VFE:%u WM:%d %s out_res_id:0x%x en_cfg 0x%X",
			bus_priv->common_data.core_index, wm_data->index,
			vfe_out_data->wm_res[i]->res_name, update_buf->res->res_id,
			reg_val_pair[j-1]);

		/* set initial configuration done */
		if (!wm_data->init_cfg_done)
			wm_data->init_cfg_done = true;

		if ((wm_data->out_rsrc_data->mc_based ||
			wm_data->out_rsrc_data->cntxt_cfg_except) &&
			!wm_data->mc_data[hw_cntxt_id].init_cfg_done)
			wm_data->mc_data[hw_cntxt_id].init_cfg_done = true;
	}

	num_regval_pairs = j / 2;
	rc = cam_vfe_bus_ver3_add_reg_pair_util(update_buf,
		cdm_util_ops, bus_priv,
		reg_val_pair, num_regval_pairs);

	if (rc) {
		CAM_ERR(CAM_ISP, "VFE[%u], Adding cmd buffer failed for out_type %d",
			bus_priv->common_data.core_index, vfe_out_data->out_type);
	}

	return rc;

error:
	CAM_ERR(CAM_ISP,
		"VFE:%u WM update failed for out_type:%u num_buf:%u rc:%d",
		bus_priv->common_data.core_index, vfe_out_data->out_type,
		update_buf->wm_update->num_buf, rc);
	return rc;
}

static int cam_vfe_bus_ver3_update_hwfence_info(void *priv, void *cmd_args,
		uint32_t arg_size)
{
	struct cam_vfe_bus_ver3_priv             *bus_priv = NULL;
	struct cam_sync_hwfence_info             *hwfence_info = NULL;
	struct cam_vfe_bus_ver3_vfe_out_data     *rsrc_data = NULL;
	struct cam_vfe_bus_ver3_wm_resource_data *wm_data;
	int32_t num_hwfences, hw_ctxid = 0, signal_id, i, j, k;
	uint32_t flag;

	bus_priv = (struct cam_vfe_bus_ver3_priv *) priv;
	hwfence_info = (struct cam_sync_hwfence_info *) cmd_args;

	num_hwfences = hwfence_info->num_hwfences;
	for (i = 0; i < num_hwfences; i++) {
		signal_id = hwfence_info->wr_pntr_arr[i].signal_id;
		flag = 0;
		for (j = 0; j < bus_priv->num_out; j++) {
			hw_ctxid = 0;
			rsrc_data = (struct cam_vfe_bus_ver3_vfe_out_data   *)
				bus_priv->vfe_out[j].res_priv;
			if (!rsrc_data || !rsrc_data->hwfencemode_set)
				continue;

			if (rsrc_data->mc_based || rsrc_data->cntxt_cfg_except) {
				for (k = 0; k < CAM_ISP_MULTI_CTXT_MAX; k++) {
					if (rsrc_data->ipcc_out_info[k].signal_id == signal_id) {
						hw_ctxid = k;
						break;
					}
				}
			}
			for (k = 0; k < rsrc_data->num_wm; k++) {
				wm_data = rsrc_data->wm_res[k]->res_priv;
				if (!wm_data->hwfence_mode)
					continue;

				if (wm_data->out_rsrc_data->ipcc_out_info[hw_ctxid].signal_id !=
					signal_id)
					continue;
				wm_data->out_rsrc_data->ipcc_out_info[hw_ctxid].wr_ptr =
					hwfence_info->wr_pntr_arr[i].wr_pntr;
				wm_data->out_rsrc_data->ipcc_out_info[hw_ctxid].updated = true;
				flag = 1;
				break;
			}
			if (flag == 1)
				break;
		}
		CAM_DBG(CAM_ISP, "Wr_ptr updated for signal_id: %u", signal_id);
	}

	return 0;
}

static int cam_vfe_bus_ver3_hwfence_mode_cfg(void *priv, void *cmd_args,
		uint32_t arg_size)
{
	struct cam_vfe_bus_ver3_priv              *bus_priv = NULL;
	struct cam_isp_resource_node              *rsrc_node = NULL;
	struct cam_vfe_bus_ver3_vfe_out_data      *rsrc_data = NULL;
	struct cam_vfe_bus_hwfence_mode_cfg_args  *mode_cfg = NULL;
	struct cam_vfe_bus_ver3_wm_resource_data *wm_data = NULL;
	enum cam_vfe_bus_ver3_vfe_out_type  vfe_out_res_id = CAM_VFE_BUS_VER3_VFE_OUT_MAX;
	uint32_t  outmap_index = CAM_VFE_BUS_VER3_VFE_OUT_MAX;
	int32_t  *srcgrp_fencemode_map, i;

	bus_priv = (struct cam_vfe_bus_ver3_priv  *) priv;
	mode_cfg = (struct cam_vfe_bus_hwfence_mode_cfg_args *)	cmd_args;

	vfe_out_res_id = cam_vfe_bus_ver3_get_out_res_id_and_index(bus_priv,
			mode_cfg->res_type, &outmap_index);
	rsrc_node = &bus_priv->vfe_out[outmap_index];
	rsrc_data = rsrc_node->res_priv;
	if (!rsrc_data) {
		CAM_ERR(CAM_ISP, "VFE out data is null, res_id: %d",
				vfe_out_res_id);
		return -EINVAL;
	}

	if (rsrc_data->source_group != mode_cfg->src_grp) {
		CAM_ERR(CAM_ISP,
			"Source group mismatch, res_id: %d, expected src grp: %u, src_grp received: %u",
			vfe_out_res_id, rsrc_data->source_group, mode_cfg->src_grp);
		return -EINVAL;
	}

	srcgrp_fencemode_map = bus_priv->srcgrp_fencemode_map;

	if (!(bus_priv->bus_hw_info->hwfence_cap & (1 << outmap_index))) {
		CAM_ERR(CAM_ISP, "HW fencing not supported for res_id : %d", vfe_out_res_id);
		return -EINVAL;
	}
	CAM_DBG(CAM_ISP, "fencing_mode %d", mode_cfg->fencing_mode);
	for (i = 0; i < rsrc_data->num_wm; i++) {
		wm_data = rsrc_data->wm_res[i]->res_priv;
		if (!(bus_priv->bus_hw_info->hwfence_cap & (1 << wm_data->index))) {
			CAM_ERR(CAM_ISP, "HW fencing not supported for res_id : %d",
				vfe_out_res_id);
			return -EINVAL;
		}
		if (wm_data->hwfence_cap_mask & mode_cfg->fencing_mode) {
			if ((srcgrp_fencemode_map[mode_cfg->src_grp] == -1) ||
					(srcgrp_fencemode_map[mode_cfg->src_grp] ==
					 mode_cfg->fencing_mode)) {

				wm_data->hwfence_mode = mode_cfg->fencing_mode;
				srcgrp_fencemode_map[mode_cfg->src_grp] =
					mode_cfg->fencing_mode;
				rsrc_data->hwfencemode_set = 1;
			} else {
				CAM_ERR(CAM_ISP,
						"Failed to assign different fencing mode for res under same source group, res_id : %u, src_grp: %u, fencing mode expected: %u, fencing mode received: %u",
						mode_cfg->res_type, mode_cfg->src_grp,
						srcgrp_fencemode_map[mode_cfg->src_grp],
						mode_cfg->fencing_mode);

				return -EINVAL;
			}
		}
	}

	if (!rsrc_data->hwfencemode_set) {
		CAM_ERR(CAM_ISP,
				"Fencing mode: %d not supported for res_id: %d",
				mode_cfg->fencing_mode, mode_cfg->res_type);
		return -EINVAL;
	}

	return 0;
}

static int cam_vfe_bus_ver3_get_res_type_for_vfe_out_type(
	struct cam_isp_resource_node *wm_res, uint32_t *ipcc_id)
{
	struct cam_vfe_bus_ver3_wm_resource_data *wm_rsrc_data;
	struct cam_vfe_bus_ver3_vfe_out_data *vfe_out_data;

	wm_rsrc_data = wm_res->res_priv;
	vfe_out_data = wm_rsrc_data->out_rsrc_data;
	*ipcc_id = wm_rsrc_data->wm_ipcc_id;

	switch (vfe_out_data->out_type) {
	case CAM_VFE_BUS_VER3_VFE_OUT_RDI0:
		return CAM_ISP_IFE_OUT_RES_RDI_0;
	case CAM_VFE_BUS_VER3_VFE_OUT_RDI1:
		return CAM_ISP_IFE_OUT_RES_RDI_1;
	case CAM_VFE_BUS_VER3_VFE_OUT_RDI2:
		return CAM_ISP_IFE_OUT_RES_RDI_2;
	case CAM_VFE_BUS_VER3_VFE_OUT_RDI3:
		return CAM_ISP_IFE_OUT_RES_RDI_3;
	case CAM_VFE_BUS_VER3_VFE_OUT_RDI4:
		return CAM_ISP_IFE_OUT_RES_RDI_4;
	case CAM_VFE_BUS_VER3_VFE_OUT_FULL:
		return CAM_ISP_IFE_OUT_RES_FULL;
	case CAM_VFE_BUS_VER3_VFE_OUT_FD:
		return CAM_ISP_IFE_OUT_RES_FD;
	case CAM_VFE_BUS_VER3_VFE_OUT_RAW_DUMP:
		return CAM_ISP_IFE_OUT_RES_RAW_DUMP;
	case CAM_VFE_BUS_VER3_VFE_OUT_2PD:
		return CAM_ISP_IFE_OUT_RES_2PD;
	case CAM_VFE_BUS_VER3_VFE_OUT_PREPROCESS_RAW:
		return CAM_ISP_IFE_LITE_OUT_RES_PREPROCESS_RAW;
	case CAM_VFE_BUS_VER3_VFE_OUT_FD2:
		return CAM_ISP_IFE_OUT_RES_FD2;
	default:
		return -EINVAL;
	}
}

static int cam_vfe_bus_ver3_get_hwfence_device_info(void *priv, void *cmd_args,
	uint32_t arg_size)
{
	int i, j, hw_ctx_id;
	struct cam_hw_fence_device_info *hw_fence_device_info;
	struct cam_vfe_bus_ver3_priv    *bus_priv;
	struct cam_hw_fence_session_info *hw_fence_client_info;
	struct cam_vfe_bus_ver3_vfe_out_data   *vfe_out_data = NULL;
	struct cam_vfe_bus_ver3_ipcc_out_info *ipcc_out_info = NULL;
	struct cam_vfe_bus_ver3_wm_resource_data *wm_data;
	uint32_t hw_idx;
	uint32_t resource_idx;
	int32_t res_type, multi_ctx, max_ctx;

	hw_fence_device_info = (struct cam_hw_fence_device_info *) cmd_args;
	bus_priv = (struct cam_vfe_bus_ver3_priv  *) priv;

	hw_idx = hw_fence_device_info->num_valid_hws;
	resource_idx = 0;

	if (hw_idx >= CAM_NUM_HW_MAX) {
		CAM_ERR(CAM_ISP,
			"hw_idx %u exceeds max supported HWs %d",
			hw_idx, CAM_NUM_HW_MAX);
		return -EINVAL;
	}

	for (i = 0; i < bus_priv->num_out; i++) {
		hw_ctx_id = 0;
		vfe_out_data = (struct cam_vfe_bus_ver3_vfe_out_data   *)
			bus_priv->vfe_out[i].res_priv;
		if (!vfe_out_data)
			continue;

		for (j = 0; j < vfe_out_data->num_wm; j++) {
			wm_data = vfe_out_data->wm_res[j]->res_priv;
			if (!wm_data ||
				!(bus_priv->bus_hw_info->hwfence_cap & (1 << wm_data->index)))
				continue;

			CAM_DBG(CAM_ISP, "Debug mc_based %d cntxt_cfg_except %d",
				vfe_out_data->mc_based, vfe_out_data->cntxt_cfg_except);

			multi_ctx = (vfe_out_data->mc_based || vfe_out_data->cntxt_cfg_except);
			max_ctx   = multi_ctx ? CAM_ISP_MULTI_CTXT_MAX : 1;

			for (hw_ctx_id = 0; hw_ctx_id < max_ctx; hw_ctx_id++) {
				ipcc_out_info = &vfe_out_data->ipcc_out_info[hw_ctx_id];

				if (!ipcc_out_info->session_cookie)
					continue;

				if (resource_idx >= CAM_NUM_ID_MAX) {
					CAM_ERR(CAM_ISP,
						"resource_idx %u exceeds max resources per HW %d for hw_idx %u",
						resource_idx, CAM_NUM_ID_MAX, hw_idx);
					return -EINVAL;
				}

				hw_fence_client_info =
					&hw_fence_device_info->fence_info[hw_idx][resource_idx++];

				res_type = cam_vfe_bus_ver3_get_res_type_for_vfe_out_type(
					vfe_out_data->wm_res[j],
					&hw_fence_client_info->client_ipcc_id);

				if (res_type < 0) {
					CAM_ERR(CAM_ISP,
						"failed to get res type for invalid vfe_out_type: %d",
						vfe_out_data->out_type);
					return -EINVAL;
				}

				hw_fence_client_info->session_cookie =
					ipcc_out_info->session_cookie;
				hw_fence_client_info->hw_context      = hw_ctx_id;
				hw_fence_client_info->supported_modes = wm_data->hwfence_cap_mask;
				hw_fence_client_info->resource_type   = res_type;
				hw_fence_client_info->source_group    = vfe_out_data->source_group;
				hw_fence_client_info->plane           = j;

				CAM_INFO(CAM_ISP,
					"Sending data as query caps: supported_modes: %u, res: %u, plane: %u, source_group: %u, ipcc_id: %u, hw_context: %u, session_cookie: %llu",
					hw_fence_client_info->supported_modes,
					hw_fence_client_info->resource_type,
					hw_fence_client_info->plane,
					hw_fence_client_info->source_group,
					hw_fence_client_info->client_ipcc_id,
					hw_fence_client_info->hw_context,
					hw_fence_client_info->session_cookie);
			}
		}
	}

	hw_fence_device_info->num_resources_per_hw[hw_idx] = resource_idx;
	return 0;
}

static int cam_vfe_bus_ver3_update_hfr(void *priv, void *cmd_args,
	uint32_t arg_size)
{
	struct cam_isp_hw_get_cmd_update         *update_hfr;
	struct cam_vfe_bus_ver3_priv             *bus_priv;
	struct cam_vfe_bus_ver3_vfe_out_data     *vfe_out_data = NULL;
	struct cam_vfe_bus_ver3_wm_resource_data *wm_data = NULL;
	struct cam_isp_port_hfr_config           *hfr_cfg = NULL;
	struct cam_cdm_utils_ops                 *cdm_util_ops;
	uint32_t *reg_val_pair;
	uint32_t num_regval_pairs = 0;
	uint32_t  i, j, size = 0;

	update_hfr =  (struct cam_isp_hw_get_cmd_update *) cmd_args;
	bus_priv = (struct cam_vfe_bus_ver3_priv  *) priv;

	vfe_out_data = (struct cam_vfe_bus_ver3_vfe_out_data *)
		update_hfr->res->res_priv;

	if (!vfe_out_data || !vfe_out_data->common_data->cdm_util_ops) {
		CAM_ERR(CAM_ISP, "Invalid data");
		return -EINVAL;
	}

	cdm_util_ops = vfe_out_data->common_data->cdm_util_ops;
	reg_val_pair = &vfe_out_data->common_data->io_buf_update[0];
	hfr_cfg = (struct cam_isp_port_hfr_config *)update_hfr->data;

	for (i = 0, j = 0; i < vfe_out_data->num_wm; i++) {
		if (j >= (MAX_REG_VAL_PAIR_SIZE - MAX_BUF_UPDATE_REG_NUM * 2)) {
			CAM_ERR(CAM_ISP,
				"VFE:%u reg_val_pair %d exceeds the array limit %zu",
				bus_priv->common_data.core_index, j, MAX_REG_VAL_PAIR_SIZE);
			return -ENOMEM;
		}

		wm_data = vfe_out_data->wm_res[i]->res_priv;

		/* Frame drop config is only applicable to full IFE */
		if (!bus_priv->common_data.is_lite) {
			if ((wm_data->framedrop_pattern !=
				hfr_cfg->framedrop_pattern) ||
				!wm_data->hfr_cfg_done) {
				CAM_ISP_ADD_REG_VAL_PAIR(reg_val_pair,
					MAX_REG_VAL_PAIR_SIZE, j,
					wm_data->client_base + wm_data->hw_regs->framedrop_pattern,
					hfr_cfg->framedrop_pattern);
				wm_data->framedrop_pattern = hfr_cfg->framedrop_pattern;
				CAM_DBG(CAM_ISP, "VFE:%u WM:%d framedrop pattern 0x%X",
					bus_priv->common_data.core_index, wm_data->index,
					wm_data->framedrop_pattern);
			}

			if (wm_data->framedrop_period != hfr_cfg->framedrop_period ||
				!wm_data->hfr_cfg_done) {
				CAM_ISP_ADD_REG_VAL_PAIR(reg_val_pair,
					MAX_REG_VAL_PAIR_SIZE, j,
					wm_data->client_base + wm_data->hw_regs->framedrop_period,
					hfr_cfg->framedrop_period);
				wm_data->framedrop_period = hfr_cfg->framedrop_period;
				CAM_DBG(CAM_ISP, "VFE:%u WM:%d framedrop period 0x%X",
					bus_priv->common_data.core_index, wm_data->index,
					wm_data->framedrop_period);
			}
		}

		if (wm_data->irq_subsample_period != hfr_cfg->subsample_period
			|| !wm_data->hfr_cfg_done) {
			CAM_ISP_ADD_REG_VAL_PAIR(reg_val_pair,
				MAX_REG_VAL_PAIR_SIZE, j,
				wm_data->client_base + wm_data->hw_regs->irq_subsample_period,
				hfr_cfg->subsample_period);
			wm_data->irq_subsample_period =
				hfr_cfg->subsample_period;
			CAM_DBG(CAM_ISP, "VFE:%u WM:%d irq subsample period 0x%X",
				bus_priv->common_data.core_index, wm_data->index,
				wm_data->irq_subsample_period);
		}

		if (wm_data->irq_subsample_pattern != hfr_cfg->subsample_pattern
			|| !wm_data->hfr_cfg_done) {
			CAM_ISP_ADD_REG_VAL_PAIR(reg_val_pair,
				MAX_REG_VAL_PAIR_SIZE, j,
				wm_data->client_base + wm_data->hw_regs->irq_subsample_pattern,
				hfr_cfg->subsample_pattern);
			wm_data->irq_subsample_pattern =
				hfr_cfg->subsample_pattern;
			CAM_DBG(CAM_ISP, "VFE:%u WM:%d irq subsample pattern 0x%X",
				bus_priv->common_data.core_index, wm_data->index,
				wm_data->irq_subsample_pattern);
		}

		/* set initial configuration done */
		if (!wm_data->hfr_cfg_done)
			wm_data->hfr_cfg_done = true;
	}

	num_regval_pairs = j / 2;

	if (num_regval_pairs) {
		size = cdm_util_ops->cdm_required_size_reg_random(
			num_regval_pairs);

		/* cdm util returns dwords, need to convert to bytes */
		if ((size * 4) > update_hfr->cmd.size) {
			CAM_ERR(CAM_ISP,
				"VFE:%u Failed! Buf size:%d insufficient, expected size:%d",
				bus_priv->common_data.core_index, update_hfr->cmd.size, size);
			return -ENOMEM;
		}

		cdm_util_ops->cdm_write_regrandom(
			update_hfr->cmd.cmd_buf_addr,
			num_regval_pairs, reg_val_pair);

		/* cdm util returns dwords, need to convert to bytes */
		update_hfr->cmd.used_bytes = size * 4;
	} else {
		update_hfr->cmd.used_bytes = 0;
		CAM_DBG(CAM_ISP,
			"VFE:%u No reg val pairs. num_wms: %u",
			 bus_priv->common_data.core_index, vfe_out_data->num_wm);
	}

	return 0;
}

static void cam_vfe_bus_ver3_update_wm_ubwc_data(
	struct cam_vfe_bus_ver3_wm_resource_data *wm_data,
	struct cam_vfe_bus_ver3_wm_ubwc_cfg_data *ubwc_cfg_data,
	struct cam_vfe_generic_ubwc_plane_config *ubwc_generic_plane_cfg,
	bool init_cfg_done)
{
	if ((!wm_data->is_dual) && ((wm_data->cfg.h_init !=
		ubwc_generic_plane_cfg->h_init) ||
		!init_cfg_done)) {
		wm_data->cfg.h_init = ubwc_generic_plane_cfg->h_init;
		ubwc_cfg_data->ubwc_updated = true;
	}

	if (ubwc_cfg_data->ubwc_meta_cfg !=
		ubwc_generic_plane_cfg->meta_stride ||
		!init_cfg_done) {
		ubwc_cfg_data->ubwc_meta_cfg =
			ubwc_generic_plane_cfg->meta_stride;
		ubwc_cfg_data->ubwc_updated = true;
	}

	if (ubwc_cfg_data->ubwc_mode_cfg !=
		ubwc_generic_plane_cfg->mode_config_0 ||
		!init_cfg_done) {
		ubwc_cfg_data->ubwc_mode_cfg =
			ubwc_generic_plane_cfg->mode_config_0;
		ubwc_cfg_data->ubwc_updated = true;
	}

	if (ubwc_cfg_data->ubwc_ctrl_2 !=
		ubwc_generic_plane_cfg->ctrl_2 ||
		!init_cfg_done) {
		ubwc_cfg_data->ubwc_ctrl_2 =
			ubwc_generic_plane_cfg->ctrl_2;
		ubwc_cfg_data->ubwc_updated = true;
	}

	if (ubwc_cfg_data->ubwc_lossy_threshold_0 !=
		ubwc_generic_plane_cfg->lossy_threshold_0 ||
		!init_cfg_done) {
		ubwc_cfg_data->ubwc_lossy_threshold_0 =
			ubwc_generic_plane_cfg->lossy_threshold_0;
		ubwc_cfg_data->ubwc_updated = true;
	}

	if (ubwc_cfg_data->ubwc_lossy_threshold_1 !=
		ubwc_generic_plane_cfg->lossy_threshold_1 ||
		!init_cfg_done) {
		ubwc_cfg_data->ubwc_lossy_threshold_1 =
			ubwc_generic_plane_cfg->lossy_threshold_1;
		ubwc_cfg_data->ubwc_updated = true;
	}

	if (ubwc_cfg_data->ubwc_offset_lossy_variance !=
		ubwc_generic_plane_cfg->lossy_var_offset ||
		!init_cfg_done) {
		ubwc_cfg_data->ubwc_offset_lossy_variance =
			ubwc_generic_plane_cfg->lossy_var_offset;
		ubwc_cfg_data->ubwc_updated = true;
	}

	if (ubwc_cfg_data->ubwc_bandwidth_limit !=
		ubwc_generic_plane_cfg->bandwidth_limit ||
		!init_cfg_done) {
		ubwc_cfg_data->ubwc_bandwidth_limit =
			ubwc_generic_plane_cfg->bandwidth_limit;
		ubwc_cfg_data->ubwc_updated = true;
	}
}

static int cam_vfe_bus_ver3_update_ubwc_config_v2(void *priv, void *cmd_args)
{
	struct cam_vfe_bus_ver3_priv             *bus_priv;
	struct cam_isp_hw_get_cmd_update         *update_ubwc;
	struct cam_vfe_bus_ver3_vfe_out_data     *vfe_out_data = NULL;
	struct cam_vfe_bus_ver3_wm_resource_data *wm_data = NULL;
	struct cam_vfe_generic_ubwc_config       *ubwc_generic_cfg = NULL;
	struct cam_vfe_generic_ubwc_plane_config *ubwc_generic_plane_cfg = NULL;
	uint32_t                                  i;
	int                                       rc = 0;

	if (!priv || !cmd_args) {
		CAM_ERR(CAM_ISP, "Invalid args");
		rc = -EINVAL;
		goto end;
	}

	bus_priv = (struct cam_vfe_bus_ver3_priv  *) priv;
	update_ubwc =  (struct cam_isp_hw_get_cmd_update *) cmd_args;
	vfe_out_data = (struct cam_vfe_bus_ver3_vfe_out_data *) update_ubwc->res->res_priv;

	if (!vfe_out_data || !vfe_out_data->common_data->cdm_util_ops) {
		CAM_ERR(CAM_ISP, "Invalid data");
		rc = -EINVAL;
		goto end;
	}

	ubwc_generic_cfg = (struct cam_vfe_generic_ubwc_config *) update_ubwc->data;

	for (i = 0; i < vfe_out_data->num_wm; i++) {
		wm_data = vfe_out_data->wm_res[i]->res_priv;
		ubwc_generic_plane_cfg = &ubwc_generic_cfg->ubwc_plane_cfg[i];

		if (!wm_data->hw_regs->ubwc_regs || !(bus_priv->bus_hw_info->ubwc_clients_mask &
			BIT_ULL(wm_data->index))) {
			CAM_ERR(CAM_ISP, "VFE:%u UBWC config not supported for client: %s",
				vfe_out_data->common_data->core_index,
				vfe_out_data->wm_res[i]->res_name);
			rc = -EINVAL;
			goto end;
		}

		cam_vfe_bus_ver3_update_wm_ubwc_data(wm_data, &wm_data->ubwc_cfg_data,
			ubwc_generic_plane_cfg, wm_data->init_cfg_done);
	}

end:
	return rc;
}

static int cam_vfe_bus_ver3_update_ubwc_config_v3(void *priv, void *cmd_args)
{
	struct cam_vfe_bus_ver3_priv             *bus_priv;
	struct cam_isp_hw_get_cmd_update         *update_ubwc;
	struct cam_vfe_bus_ver3_vfe_out_data     *vfe_out_data = NULL;
	struct cam_vfe_bus_ver3_wm_resource_data *wm_data = NULL;
	struct cam_vfe_generic_ubwc_config       *ubwc_generic_cfg = NULL;
	struct cam_vfe_generic_ubwc_plane_config *ubwc_generic_plane_cfg = NULL;
	uint32_t                                  i, j;
	int                                       rc = 0;

	if (!priv || !cmd_args) {
		CAM_ERR(CAM_ISP, "Invalid args");
		rc = -EINVAL;
		goto end;
	}

	bus_priv = (struct cam_vfe_bus_ver3_priv  *) priv;
	update_ubwc =  (struct cam_isp_hw_get_cmd_update *) cmd_args;
	vfe_out_data = (struct cam_vfe_bus_ver3_vfe_out_data *) update_ubwc->res->res_priv;

	if (!vfe_out_data || !vfe_out_data->common_data->cdm_util_ops) {
		CAM_ERR(CAM_ISP, "Invalid data");
		rc = -EINVAL;
		goto end;
	}

	ubwc_generic_cfg = (struct cam_vfe_generic_ubwc_config *)
		update_ubwc->data;

	for (i = 0; i < vfe_out_data->num_wm; i++) {

		wm_data = vfe_out_data->wm_res[i]->res_priv;
		ubwc_generic_plane_cfg = &ubwc_generic_cfg->ubwc_plane_cfg[i];

		if (!wm_data->hw_regs->ubwc_regs) {
			CAM_ERR(CAM_ISP,
				"VFE:%u No UBWC register to configure.",
				vfe_out_data->common_data->core_index);
			rc = -EINVAL;
			goto end;
		}

		if (!wm_data->hw_regs->ubwc_regs || !(bus_priv->bus_hw_info->ubwc_clients_mask &
			BIT_ULL(wm_data->index))) {
			CAM_ERR(CAM_ISP, "VFE:%u UBWC config not supported for client: %s",
				vfe_out_data->common_data->core_index,
				vfe_out_data->wm_res[i]->res_name);
			rc = -EINVAL;
			goto end;
		}

		if ((vfe_out_data->mc_based || vfe_out_data->cntxt_cfg_except) &&
			wm_data->mc_data) {
			for (j = 0; j < CAM_ISP_MULTI_CTXT_MAX; j++) {
				if (!(ubwc_generic_plane_cfg->hw_ctx_id_mask & BIT(j)))
					continue;

				cam_vfe_bus_ver3_update_wm_ubwc_data(wm_data,
					&wm_data->mc_data[j].ubwc_cfg_data, ubwc_generic_plane_cfg,
					wm_data->mc_data[j].init_cfg_done);
			}
		} else {
			cam_vfe_bus_ver3_update_wm_ubwc_data(wm_data, &wm_data->ubwc_cfg_data,
				ubwc_generic_plane_cfg, wm_data->init_cfg_done);
		}
	}

end:
	return rc;
}

static int cam_vfe_bus_ver3_update_stripe_cfg(void *priv, void *cmd_args,
	uint32_t arg_size)
{
	struct cam_vfe_bus_ver3_priv                *bus_priv;
	struct cam_isp_hw_dual_isp_update_args      *stripe_args;
	struct cam_vfe_bus_ver3_vfe_out_data        *vfe_out_data = NULL;
	struct cam_vfe_bus_ver3_wm_resource_data    *wm_data = NULL;
	struct cam_isp_dual_stripe_config           *stripe_config;
	uint32_t outport_id, ports_plane_idx, i;

	bus_priv = (struct cam_vfe_bus_ver3_priv  *) priv;
	stripe_args = (struct cam_isp_hw_dual_isp_update_args *)cmd_args;

	vfe_out_data = (struct cam_vfe_bus_ver3_vfe_out_data *)
		stripe_args->res->res_priv;

	if (!vfe_out_data) {
		CAM_ERR(CAM_ISP, "Failed! Invalid data");
		return -EINVAL;
	}

	outport_id = stripe_args->res->res_id & 0xFF;
	if (stripe_args->res->res_id < CAM_ISP_IFE_OUT_RES_BASE ||
		stripe_args->res->res_id >= bus_priv->max_out_res)
		return 0;

	ports_plane_idx = (stripe_args->split_id *
	(stripe_args->dual_cfg->num_ports * CAM_PACKET_MAX_PLANES)) +
	(outport_id * CAM_PACKET_MAX_PLANES);
	for (i = 0; i < vfe_out_data->num_wm; i++) {
		wm_data = vfe_out_data->wm_res[i]->res_priv;
		stripe_config = (struct cam_isp_dual_stripe_config  *)
			&stripe_args->dual_cfg->stripes_flex[ports_plane_idx + i];
		wm_data->cfg.width = stripe_config->width;

		/*
		 * UMD sends buffer offset address as offset for clients
		 * programmed to operate in frame/index based mode and h_init
		 * value as offset for clients programmed to operate in line
		 * based mode.
		 */

		if ((wm_data->wm_mode == CAM_VFE_WM_FRAME_BASED_MODE) ||
			(wm_data->wm_mode == CAM_VFE_WM_INDEX_BASED_MODE))
			wm_data->cfg.offset = stripe_config->offset;
		else
			wm_data->cfg.h_init = stripe_config->offset;

		CAM_DBG(CAM_ISP,
			"VFE:%u out_type:0x%X WM:%d width:%d offset:0x%X h_init:%d",
			vfe_out_data->common_data->core_index, stripe_args->res->res_id,
			wm_data->index, wm_data->cfg.width, wm_data->cfg.offset,
			wm_data->cfg.h_init);
	}

	return 0;
}

static int cam_vfe_bus_ver3_update_wm_config_v2(
	void                                       *cmd_args)
{
	int                                          i;
	struct cam_isp_hw_get_cmd_update            *wm_config_update;
	struct cam_vfe_bus_ver3_vfe_out_data        *vfe_out_data = NULL;
	struct cam_vfe_bus_ver3_wm_resource_data    *wm_data = NULL;
	struct cam_isp_vfe_wm_config_v2             *wm_config = NULL;
	struct cam_vfe_bus_ver3_wm_cfg_data         *cfg;
	struct cam_vfe_bus_ver3_reg_offset_common   *common_reg = NULL;
	struct cam_vfe_bus_ver3_priv                *bus_priv = NULL;
	int32_t                                      hw_ctxt_id = 0;
	unsigned long                                context_id_mask = 0;
	bool                                         update_wm_mode;

	if (!cmd_args) {
		CAM_ERR(CAM_ISP, "Invalid args");
		return -EINVAL;
	}

	wm_config_update = cmd_args;
	vfe_out_data = wm_config_update->res->res_priv;
	wm_config = (struct cam_isp_vfe_wm_config_v2  *)
		wm_config_update->data;

	if (!vfe_out_data || !vfe_out_data->common_data->cdm_util_ops || !wm_config) {
		CAM_ERR(CAM_ISP, "Invalid data");
		return -EINVAL;
	}

	bus_priv = vfe_out_data->bus_priv;

	for (i = 0; i < vfe_out_data->num_wm; i++) {
		context_id_mask = wm_config->context_id_mask;
		cfg = NULL;
		update_wm_mode = false;
		wm_data = vfe_out_data->wm_res[i]->res_priv;
		common_reg = wm_data->common_data->common_reg;
		if (vfe_out_data->mc_based) {
			while (context_id_mask) {
				hw_ctxt_id = ffs(wm_config->context_id_mask) - 1;
				if (hw_ctxt_id < 0 || hw_ctxt_id >= CAM_ISP_MULTI_CTXT_MAX) {
					CAM_ERR(CAM_ISP, "VFE[%u] Invalid context id received %d",
						vfe_out_data->common_data->core_index,
						hw_ctxt_id);
					return -EINVAL;
				}

				clear_bit(hw_ctxt_id, &context_id_mask);
				cfg = &wm_data->mc_data[hw_ctxt_id].cfg;
				cfg->updated = true;
			}
		} else {
			cfg = &wm_data->cfg;
		}

		if (wm_config->wm_mode >= CAM_VFE_WM_MODE_MAX) {
			CAM_ERR(CAM_ISP, "VFE:%u Invalid wm_mode: 0x%X WM:%d",
				vfe_out_data->common_data->core_index, wm_config->wm_mode,
				wm_data->index);
			return -EINVAL;
		}

		if (!cfg) {
			CAM_ERR(CAM_ISP, "VFE:%u WM:%d config data is NULL",
				vfe_out_data->common_data->core_index, wm_data->index);
			return -EINVAL;
		}

		cfg->width  = wm_config->width;
		if (wm_config->wm_mode != wm_data->wm_mode) {
			wm_data->wm_mode = wm_config->wm_mode;
			update_wm_mode = true;
		}

		if (wm_config->enable)
			cfg->en_cfg = ((wm_config->wm_mode << common_reg->wm_mode_shift) |
				(wm_config->virtual_frame_en << common_reg->virtual_frm_en_shift) |
				(1 << common_reg->wm_en_shift));
		else
			cfg->en_cfg = ((wm_config->wm_mode << common_reg->wm_mode_shift) |
				(wm_config->virtual_frame_en << common_reg->virtual_frm_en_shift));

		if (wm_data->rcs_en)
			cfg->en_cfg |=
				bus_priv->bus_hw_info->bus_client_reg[wm_data->index].rcs_en_mask;

		if (i == PLANE_C)
			cfg->height = wm_config->height / 2;
		else
			cfg->height = wm_config->height;

		wm_data->update_wm_stride = false;
		if (cfg->stride != wm_config->stride) {
			wm_data->update_wm_stride = true;
			cfg->stride = wm_config->stride;
		}

		/*
		 * For RAW10/RAW12/RAW14 sensor mode seamless switch case,
		 * the format may be changed on RDIs, so we update RDIs WM data.
		 */
		wm_data->update_wm_format = false;
		if (wm_config->packer_format && (cfg->format != wm_config->packer_format)) {
			cfg->format = wm_config->packer_format;
			wm_data->update_wm_format = true;
		}

		if ((vfe_out_data->out_type >= CAM_VFE_BUS_VER3_VFE_OUT_RDI0) &&
			(vfe_out_data->out_type <= CAM_VFE_BUS_VER3_VFE_OUT_RDI4))
			cam_vfe_bus_ver3_config_rdi_wm(wm_data);

		CAM_DBG(CAM_ISP,
			"VFE:%u WM:%d %s update_mode:%s update_fmt:%s en_cfg:0x%X height:%d width:%d stride:%d pack_fmt:%d ctxt_mask %u",
			vfe_out_data->common_data->core_index, wm_data->index,
			vfe_out_data->wm_res[i]->res_name, CAM_BOOL_TO_YESNO(update_wm_mode),
			CAM_BOOL_TO_YESNO(wm_data->update_wm_format), cfg->en_cfg, cfg->height,
			cfg->width, cfg->stride, cfg->pack_fmt, wm_config->context_id_mask);
	}

	return 0;
}

static int cam_vfe_bus_ver3_update_wm_config(
	void                                        *cmd_args)
{
	int                                          i;
	struct cam_isp_hw_get_cmd_update            *wm_config_update;
	struct cam_vfe_bus_ver3_vfe_out_data        *vfe_out_data = NULL;
	struct cam_vfe_bus_ver3_wm_resource_data    *wm_data = NULL;
	struct cam_isp_vfe_wm_config                *wm_config = NULL;
	struct cam_vfe_bus_ver3_reg_offset_common   *common_reg = NULL;
	struct cam_vfe_bus_ver3_priv                *bus_priv = NULL;
	bool                                         update_wm_mode;

	if (!cmd_args) {
		CAM_ERR(CAM_ISP, "Invalid args");
		return -EINVAL;
	}

	wm_config_update = cmd_args;
	wm_config = (struct cam_isp_vfe_wm_config  *)
			wm_config_update->data;

	vfe_out_data = wm_config_update->res->res_priv;
	if (!vfe_out_data || !vfe_out_data->common_data->cdm_util_ops || !wm_config) {
		CAM_ERR(CAM_ISP, "Invalid data");
		return -EINVAL;
	}

	bus_priv = vfe_out_data->bus_priv;

	for (i = 0; i < vfe_out_data->num_wm; i++) {
		wm_data = vfe_out_data->wm_res[i]->res_priv;
		common_reg = wm_data->common_data->common_reg;
		update_wm_mode = false;

		if (wm_config->wm_mode >= CAM_VFE_WM_MODE_MAX) {
			CAM_ERR(CAM_ISP, "VFE:%u Invalid wm_mode: 0x%X WM:%d",
				vfe_out_data->common_data->core_index, wm_config->wm_mode,
				wm_data->index);
			return -EINVAL;
		}

		if (wm_config->wm_mode != wm_data->wm_mode) {
			wm_data->wm_mode = wm_config->wm_mode;
			update_wm_mode = true;
		}

		wm_data->cfg.en_cfg = ((wm_config->wm_mode << common_reg->wm_mode_shift) |
			(wm_config->virtual_frame_en << common_reg->virtual_frm_en_shift) |
			(1 << common_reg->wm_en_shift));
		wm_data->cfg.width  = wm_config->width;

		if (i == PLANE_C)
			wm_data->cfg.height = wm_config->height / 2;
		else
			wm_data->cfg.height = wm_config->height;

		/*
		 * For RAW10/RAW12/RAW14 sensor mode seamless switch case,
		 * the format may be changed on RDIs, so we update RDIs WM data.
		 */
		wm_data->update_wm_format = false;
		if ((wm_config->packer_format != CAM_FORMAT_BASE) &&
			(wm_data->cfg.format != wm_config->packer_format)) {
			wm_data->cfg.format = wm_config->packer_format;
			wm_data->update_wm_format = true;
			CAM_DBG(CAM_ISP,
				"VFE:%u WM:%d update format:%d pack_fmt:%d",
				vfe_out_data->common_data->core_index, wm_data->index,
				wm_config->packer_format, wm_data->cfg.pack_fmt);
		}

		if ((vfe_out_data->out_type >= CAM_VFE_BUS_VER3_VFE_OUT_RDI0) &&
			(vfe_out_data->out_type <= CAM_VFE_BUS_VER3_VFE_OUT_RDI4) &&
			(wm_data->update_wm_format || update_wm_mode))
			cam_vfe_bus_ver3_config_rdi_wm(wm_data);

		CAM_DBG(CAM_ISP,
			"VFE:%u WM:%d %s update_mode:%s update_fmt:%s en_cfg:0x%X height:%d width:%d stride:%d",
			vfe_out_data->common_data->core_index, wm_data->index,
			vfe_out_data->wm_res[i]->res_name, CAM_BOOL_TO_YESNO(update_wm_mode),
			CAM_BOOL_TO_YESNO(wm_data->update_wm_format), wm_data->cfg.en_cfg,
			wm_data->cfg.height, wm_data->cfg.width, wm_data->cfg.stride);
	}

	return 0;
}

static int cam_vfe_bus_ver3_common_update_hfr(
	struct cam_vfe_bus_ver3_priv         *bus_priv,
	struct cam_common_buf_cfg            *buf_cfg,
	struct cam_vfe_bus_ver3_vfe_out_data *vfe_out_data,
	uint32_t                              ctxt_id,
	uint32_t                             *reg_val_idx,
	uint32_t			     *reg_val_pair)

{
	struct cam_vfe_bus_ver3_wm_resource_data *wm_data = NULL;
	struct cam_common_wr_hfr_cfg              hfr_cfg = {0};
	int                                       i = 0;
	uintptr_t                                 src_addr = 0;
	int                                       rc = 0;
	size_t                                    buf_size = 0;

	if (buf_cfg->handle_type == 1) {
		if (copy_from_user(&hfr_cfg, u64_to_user_ptr(buf_cfg->mem_handle),
			sizeof(hfr_cfg))) {
			CAM_ERR(CAM_ISP, "Invalid User ptr");
			return -EINVAL;
		}

	} else if (buf_cfg->handle_type == 2) {
		rc = cam_mem_get_cpu_buf(buf_cfg->mem_handle,
			&src_addr, &buf_size);
		if (rc || !src_addr || !buf_size) {
			CAM_INFO(CAM_ISP, "Invalid params for mem_handle %d", buf_cfg->mem_handle);
			return -EINVAL;
		}

		/* Check if buffer is large enough for the config structure */
		if (buf_cfg->offset + sizeof(hfr_cfg) > buf_size) {
			CAM_ERR(CAM_ISP, "Buffer too small: size=%zu offset=%zu needed=%zu",
				buf_size, buf_cfg->offset, sizeof(hfr_cfg));
			cam_mem_put_cpu_buf(buf_cfg->mem_handle);
			return -EINVAL;
		}
		src_addr += buf_cfg->offset;
		memcpy(&hfr_cfg, (struct cam_common_wr_hfr_cfg *)src_addr, sizeof(hfr_cfg));

		cam_mem_put_cpu_buf(buf_cfg->mem_handle);
	}

	for (i = 0; i < vfe_out_data->num_wm; i++) {

		wm_data = vfe_out_data->wm_res[i]->res_priv;

		wm_data->irq_subsample_period = hfr_cfg.irq_subsample_period;
		CAM_ISP_ADD_REG_VAL_PAIR(reg_val_pair,
			MAX_REG_VAL_PAIR_SIZE, *reg_val_idx,
			wm_data->client_base + wm_data->hw_regs->irq_subsample_period,
			hfr_cfg.irq_subsample_period);

		wm_data->irq_subsample_pattern = hfr_cfg.irq_subsample_pattern;
		CAM_ISP_ADD_REG_VAL_PAIR(reg_val_pair,
			MAX_REG_VAL_PAIR_SIZE, *reg_val_idx,
			wm_data->client_base + wm_data->hw_regs->irq_subsample_pattern,
			hfr_cfg.irq_subsample_pattern);

		wm_data->framedrop_period = hfr_cfg.frm_drop_period;
		CAM_ISP_ADD_REG_VAL_PAIR(reg_val_pair,
			MAX_REG_VAL_PAIR_SIZE, *reg_val_idx,
			wm_data->client_base + wm_data->hw_regs->framedrop_period,
			wm_data->framedrop_period);

		wm_data->framedrop_pattern = hfr_cfg.frm_drop_pattern;
		CAM_ISP_ADD_REG_VAL_PAIR(reg_val_pair,
			MAX_REG_VAL_PAIR_SIZE, *reg_val_idx,
			wm_data->client_base + wm_data->hw_regs->framedrop_pattern,
			wm_data->framedrop_pattern);
	}

	return rc;
}

static int cam_vfe_bus_ver3_common_update_wm_cfg(
	struct cam_vfe_bus_ver3_priv             *bus_priv,
	struct cam_vfe_bus_ver3_wm_cfg_data      *wm_cfg,
	struct cam_common_wr_planar_stream_cfg   *stream_cfg,
	struct cam_vfe_bus_ver3_vfe_out_data     *vfe_out_data,
	uint32_t                                  plane_id,
	uint32_t                                 *reg_val_idx,
	uint32_t				 *reg_val_pair)
{
	struct cam_vfe_bus_ver3_reg_offset_common *common_reg;
	bool                                       bw_limit_en = false;
	bool                                       virtual_frame_en = false;
	uint32_t                                   val = 0;
	struct cam_vfe_bus_ver3_wm_resource_data  *wm_data;
	int rc = 0;

	common_reg = bus_priv->common_data.common_reg;

	wm_data = vfe_out_data->wm_res[plane_id]->res_priv;
	wm_cfg->width = stream_cfg->image_width;
	/*
	 * The stream config blob provides per-plane data; UMD should
	 * propagate the correct height for each plane (e.g. height / 2
	 * for the chroma plane) for Common Blob.
	 */
	wm_cfg->height = stream_cfg->image_height;

	wm_cfg->stride = stream_cfg->image_stride;
	wm_cfg->format = stream_cfg->format;
	wm_data->wm_mode = cam_common_bus_wr_get_mode(stream_cfg->mode, CAM_ISP);
	wm_cfg->h_init = stream_cfg->h_init;
	wm_cfg->bw_counter_limit = stream_cfg->bw_counter_limit;
	virtual_frame_en = stream_cfg->feature_en_mask & CAM_COMMON_WR_VIRTUAL_FRAME_EN;
	wm_data->rcs_en = stream_cfg->feature_en_mask & CAM_COMMON_WR_RCS_EN;
	bw_limit_en = stream_cfg->feature_en_mask & CAM_COMMON_WR_BW_LIMIT_EN;

	if ((vfe_out_data->out_type >= CAM_VFE_BUS_VER3_VFE_OUT_RDI0) &&
		(vfe_out_data->out_type <= CAM_VFE_BUS_VER3_VFE_OUT_RDI4)) {
		rc = cam_vfe_bus_ver3_config_rdi_wm(wm_data);
		if (rc < 0) {
			CAM_ERR(CAM_ISP, "Config RDI WM failed for out_type=%d, rc=%d",
				vfe_out_data->out_type, rc);
			return rc;
		}
	}

	/* packer_cfg */
	rc = cam_vfe_bus_ver3_update_wm_packer_fmt(bus_priv, wm_cfg, vfe_out_data, plane_id);
	if (rc < 0) {
		CAM_ERR(CAM_ISP, "Update WM Packer Format failed for out_type=%d, rc=%d",
			vfe_out_data->out_type, rc);
		return rc;
	}

	CAM_ISP_ADD_REG_VAL_PAIR(reg_val_pair, MAX_REG_VAL_PAIR_SIZE, *reg_val_idx,
		wm_data->client_base + wm_data->hw_regs->packer_cfg, wm_cfg->pack_fmt);

	/* stride */
	CAM_ISP_ADD_REG_VAL_PAIR(reg_val_pair, MAX_REG_VAL_PAIR_SIZE, *reg_val_idx,
		wm_data->client_base + wm_data->hw_regs->image_cfg_2, wm_cfg->stride);

	/* update h_init */
	if (wm_data->wm_mode == CAM_VFE_WM_LINE_BASED_MODE) {
		CAM_ISP_ADD_REG_VAL_PAIR(reg_val_pair, MAX_REG_VAL_PAIR_SIZE, *reg_val_idx,
			wm_data->client_base + wm_data->hw_regs->image_cfg_1, wm_cfg->h_init);
		CAM_DBG(CAM_ISP, "VFE:%u WM:%d h_init 0x%X",
			bus_priv->common_data.core_index, wm_data->index,
			reg_val_pair[*reg_val_idx - 1]);
	}

	/* update width and height */
	val = (wm_cfg->height << 16) | wm_cfg->width;
	CAM_ISP_ADD_REG_VAL_PAIR(reg_val_pair, MAX_REG_VAL_PAIR_SIZE, *reg_val_idx,
		wm_data->client_base + wm_data->hw_regs->image_cfg_0, val);

	/* enable WM, and mode */
	if (stream_cfg->wm_enable)
		wm_cfg->en_cfg = ((wm_data->wm_mode << common_reg->wm_mode_shift) |
			(virtual_frame_en << common_reg->virtual_frm_en_shift) |
			(1 << common_reg->wm_en_shift));
	else
		wm_cfg->en_cfg = 0;

	if (wm_data->rcs_en)
		wm_cfg->en_cfg |=
			bus_priv->bus_hw_info->bus_client_reg[wm_data->index].rcs_en_mask;

	/* update bw_limit if enabled */
	if (bw_limit_en) {
		val = (bw_limit_en | (wm_cfg->bw_counter_limit << 1));
		CAM_ISP_ADD_REG_VAL_PAIR(reg_val_pair,
			MAX_REG_VAL_PAIR_SIZE, *reg_val_idx,
			wm_data->client_base + wm_data->hw_regs->bw_limiter_addr, val);
		CAM_DBG(CAM_ISP, "VFE:%u WM:%d bw_limit 0x%X", wm_data->common_data->core_index,
			wm_data->index, reg_val_pair[*reg_val_idx-1]);
	}

	return rc;
}

static int cam_vfe_bus_ver3_common_wm_stream_cfg(
	struct cam_vfe_bus_ver3_priv         *bus_priv,
	struct cam_common_buf_cfg            *buf_cfg,
	struct cam_vfe_bus_ver3_vfe_out_data *vfe_out_data,
	uint32_t                              ctxt_id,
	uint32_t                             *reg_val_idx,
	uint32_t                             *reg_val_pair)

{
	struct cam_vfe_bus_ver3_wm_resource_data *wm_data = NULL;
	struct cam_common_wr_planar_stream_cfg   *stream_cfg = NULL;
	struct cam_vfe_bus_ver3_wm_cfg_data      *wm_cfg = NULL;
	struct cam_common_wr_stream_cfg           cfg = {0};
	int                                       i = 0;
	uintptr_t                                 src_addr = 0;
	int                                       rc = 0;
	size_t                                    buf_size = 0;

	if (buf_cfg->handle_type == 1) {
		if (copy_from_user(&cfg, u64_to_user_ptr(buf_cfg->mem_handle), sizeof(cfg))) {
			CAM_ERR(CAM_ISP, "Invalid User ptr");
			return -EINVAL;
		}

	} else if (buf_cfg->handle_type == 2) {
		rc = cam_mem_get_cpu_buf(buf_cfg->mem_handle,
			&src_addr, &buf_size);
		if (rc || !src_addr || !buf_size) {
			CAM_ERR(CAM_ISP, "Invalid params for mem_handle %d", buf_cfg->mem_handle);
			return -EINVAL;
		}

		/* Check if buffer is large enough for the config structure */
		if (buf_cfg->offset + sizeof(cfg) > buf_size) {
			CAM_ERR(CAM_ISP, "Buffer too small: size=%zu offset=%zu needed=%zu",
				buf_size, buf_cfg->offset, sizeof(cfg));
			cam_mem_put_cpu_buf(buf_cfg->mem_handle);
			return -EINVAL;
		}

		src_addr += buf_cfg->offset;
		memcpy(&cfg, (struct cam_common_wr_stream_cfg *)src_addr, sizeof(cfg));

		cam_mem_put_cpu_buf(buf_cfg->mem_handle);
	}

	if (!cfg.num_valid_planes || cfg.num_valid_planes > CAM_PACKET_MAX_PLANES ||
	    cfg.num_valid_planes > vfe_out_data->num_wm) {
		CAM_ERR(CAM_ISP, "Invalid num_valid_planes:%u (max:%u, num_wm:%u)",
			cfg.num_valid_planes, CAM_PACKET_MAX_PLANES, vfe_out_data->num_wm);
		return -EINVAL;
	}

	for (i = 0; i < cfg.num_valid_planes; i++) {
		stream_cfg = &cfg.stream_cfg[i];

		/* Check for NULL pointer before dereferencing */
		if (!vfe_out_data->wm_res[i]) {
			CAM_ERR(CAM_ISP, "NULL wm_res at index %d", i);
			return -EINVAL;
		}

		wm_data = vfe_out_data->wm_res[i]->res_priv;

		if (vfe_out_data->mc_based)
			wm_cfg = &wm_data->mc_data[ctxt_id].cfg;
		else
			wm_cfg = &wm_data->cfg;

		rc = cam_vfe_bus_ver3_common_update_wm_cfg(bus_priv, wm_cfg,
			stream_cfg, vfe_out_data, i, reg_val_idx, reg_val_pair);
		if (rc) {
			CAM_ERR(CAM_ISP, "Failed to update WM cfg for plane %d, rc=%d", i, rc);
			return rc;
		}
	}

	return rc;
}

static int cam_vfe_bus_ver3_common_update_ubwc_cfg(
	struct cam_vfe_bus_ver3_priv               *bus_priv,
	struct cam_vfe_bus_ver3_wm_ubwc_cfg_data   *wm_cfg,
	struct cam_common_wr_ubwc_planar_cfg     *stream_cfg,
	struct cam_vfe_bus_ver3_vfe_out_data       *vfe_out_data,
	uint32_t                                    plane_id,
	uint32_t                                   *reg_val_idx,
	uint32_t				   *reg_val_pair)
{
	struct cam_vfe_bus_ver3_wm_resource_data  *wm_data;
	struct cam_vfe_bus_ver3_reg_offset_ubwc_client *ubwc_regs;

	wm_data = vfe_out_data->wm_res[plane_id]->res_priv;
	ubwc_regs = wm_data->hw_regs->ubwc_regs;

	wm_cfg->ubwc_meta_cfg = stream_cfg->meta_stride;

	wm_cfg->ubwc_lossy_threshold_0 = (stream_cfg->min_delta_dark[0]) |
						(stream_cfg->min_delta_dark[1] << 8) |
						(stream_cfg->min_delta_dark[2] << 16);

	wm_cfg->ubwc_lossy_threshold_1 = (stream_cfg->bright_delta_dark[0]) |
						(stream_cfg->bright_delta_dark[1] << 8) |
						(stream_cfg->bright_delta_dark[2] << 16);

	wm_cfg->ubwc_lossy_threshold_2 = (stream_cfg->count_thresh_min) |
						(stream_cfg->lossy_init << 8) |
						(stream_cfg->thresh_pix_sum_depth << 16);

	wm_cfg->ubwc_ctrl_2 =
		(cam_common_bus_wr_get_ubwc_lossy_mode_val(
			stream_cfg->lossy_mode,
			bus_priv->bus_hw_info->lossy_mode_val,
			ARRAY_SIZE(bus_priv->bus_hw_info->lossy_mode_val),
			CAM_ISP) << 4) |
		cam_common_bus_wr_get_ubwc_ver_val(
			stream_cfg->ubwc_ver,
			cam_common_bus_wr_ubwc_ver,
			ARRAY_SIZE(cam_common_bus_wr_ubwc_ver),
			bus_priv->bus_hw_info->ubwc_ver_supported,
			CAM_ISP);

	wm_cfg->ubwc_offset_lossy_variance = stream_cfg->offset_table_var_option_id |
		(stream_cfg->offset_table_var_th_luma << 8) |
		(stream_cfg->offset_table_var_th_chroma << 16);

	wm_cfg->ubwc_mode_cfg =
		(cam_common_bus_wr_get_ubwc_cfa_format_val(
			stream_cfg->format_desc,
			bus_priv->bus_hw_info->ubwc_cfa_format_val,
			ARRAY_SIZE(bus_priv->bus_hw_info->ubwc_cfa_format_val),
			CAM_ISP) << 16) |
		(cam_common_bus_wr_get_ubwc_bpp_indicator_val(
			stream_cfg->bpp_indicator,
			bus_priv->bus_hw_info->bpp_indicator_val,
			ARRAY_SIZE(bus_priv->bus_hw_info->bpp_indicator_val),
			CAM_ISP) << 12) |
		(cam_common_bus_wr_get_ubwc_format_val(
			stream_cfg->ubwc_format,
			cam_common_bus_wr_ubwc_format,
			ARRAY_SIZE(cam_common_bus_wr_ubwc_format),
			bus_priv->bus_hw_info->ubwc_format_supported,
			CAM_ISP) << 4) |
		(stream_cfg->compress_en == CAM_IFACE_CTRL_ENABLE ?
			ubwc_regs->ubwc_comp_en_bit : 0) |
		(stream_cfg->ubwc_en == CAM_IFACE_CTRL_ENABLE ?
			ubwc_regs->ubwc_en_bit : 0);

	CAM_ISP_ADD_REG_VAL_PAIR(reg_val_pair,
		MAX_REG_VAL_PAIR_SIZE, *reg_val_idx,
		wm_data->client_base + ubwc_regs->lossy_thresh0,
		wm_cfg->ubwc_lossy_threshold_0);
	CAM_DBG(CAM_ISP, "VFE:%u WM:%d lossy_thresh0 0x%X", wm_data->common_data->core_index,
		wm_data->index, reg_val_pair[*reg_val_idx-1]);

	CAM_ISP_ADD_REG_VAL_PAIR(reg_val_pair,
		MAX_REG_VAL_PAIR_SIZE, *reg_val_idx,
		wm_data->client_base + ubwc_regs->lossy_thresh1,
		wm_cfg->ubwc_lossy_threshold_1);
	CAM_DBG(CAM_ISP, "VFE:%u WM:%d lossy_thresh1 0x%X", wm_data->common_data->core_index,
		wm_data->index, reg_val_pair[*reg_val_idx-1]);

	/* Write lossy_thresh2 only if supported by target */
	if (bus_priv->bus_hw_info->support_lossy_thresh2) {
		CAM_ISP_ADD_REG_VAL_PAIR(reg_val_pair,
			MAX_REG_VAL_PAIR_SIZE, *reg_val_idx,
			wm_data->client_base + ubwc_regs->lossy_thresh2,
			wm_cfg->ubwc_lossy_threshold_2);
		CAM_DBG(CAM_ISP, "VFE:%u WM:%d lossy_thresh2 0x%X",
			wm_data->common_data->core_index,
			wm_data->index, reg_val_pair[*reg_val_idx-1]);
	}

	CAM_ISP_ADD_REG_VAL_PAIR(reg_val_pair,
		MAX_REG_VAL_PAIR_SIZE, *reg_val_idx,
		wm_data->client_base + ubwc_regs->ctrl_2,
		wm_cfg->ubwc_ctrl_2);
	CAM_DBG(CAM_ISP, "VFE:%u WM:%d ubwc_ctrl_2 0x%X", wm_data->common_data->core_index,
		wm_data->index, reg_val_pair[*reg_val_idx-1]);

	CAM_ISP_ADD_REG_VAL_PAIR(reg_val_pair,
		MAX_REG_VAL_PAIR_SIZE, *reg_val_idx,
		wm_data->client_base + ubwc_regs->mode_cfg,
		wm_cfg->ubwc_mode_cfg);
	CAM_DBG(CAM_ISP, "VFE:%u WM:%d ubwc_mode_cfg 0x%X", wm_data->common_data->core_index,
		wm_data->index, reg_val_pair[*reg_val_idx-1]);

	CAM_ISP_ADD_REG_VAL_PAIR(reg_val_pair,
		MAX_REG_VAL_PAIR_SIZE, *reg_val_idx,
		wm_data->client_base + ubwc_regs->off_lossy_var,
		wm_cfg->ubwc_offset_lossy_variance);
	CAM_DBG(CAM_ISP, "VFE:%u WM:%d off_lossy_var 0x%X", wm_data->common_data->core_index,
		wm_data->index, reg_val_pair[*reg_val_idx-1]);

	CAM_ISP_ADD_REG_VAL_PAIR(reg_val_pair,
		MAX_REG_VAL_PAIR_SIZE, *reg_val_idx,
		wm_data->client_base + ubwc_regs->meta_cfg,
		wm_cfg->ubwc_meta_cfg);
	CAM_DBG(CAM_ISP, "VFE:%u WM:%d meta cfg 0x%X", wm_data->common_data->core_index,
		wm_data->index, reg_val_pair[*reg_val_idx-1]);

	return 0;
}

static int cam_vfe_bus_ver3_common_ubwc_stream_cfg(
	struct cam_vfe_bus_ver3_priv         *bus_priv,
	struct cam_common_buf_cfg            *buf_cfg,
	struct cam_vfe_bus_ver3_vfe_out_data *vfe_out_data,
	uint32_t                              ctxt_id,
	uint32_t                             *reg_val_idx,
	uint32_t                             *reg_val_pair)

{
	struct cam_vfe_bus_ver3_wm_resource_data  *wm_data = NULL;
	struct cam_common_wr_ubwc_planar_cfg      *ubwc_cfg;
	struct cam_vfe_bus_ver3_wm_ubwc_cfg_data  *wm_ubwc_cfg = NULL;
	struct cam_common_wr_ubwc_cfg              cfg = {0};
	int                                        i = 0;
	uintptr_t                                  src_addr = 0;
	int                                        rc = 0;
	size_t                                     buf_size = 0;

	if (buf_cfg->handle_type == 1) {
		if (copy_from_user(&cfg, u64_to_user_ptr(buf_cfg->mem_handle), sizeof(cfg))) {
			CAM_ERR(CAM_ISP, "Invalid User ptr");
			return -EINVAL;
		}

	} else if (buf_cfg->handle_type == 2) {
		rc = cam_mem_get_cpu_buf(buf_cfg->mem_handle,
			&src_addr, &buf_size);

		if (rc || !src_addr || !buf_size) {
			CAM_ERR(CAM_ISP, "Invalid params for mem_handle %d", buf_cfg->mem_handle);
			return -EINVAL;
		}

		/* Check if buffer is large enough for the config structure */
		if (buf_cfg->offset + sizeof(cfg) > buf_size) {
			CAM_ERR(CAM_ISP, "Buffer too small: size=%zu offset=%zu needed=%zu",
				buf_size, buf_cfg->offset, sizeof(cfg));
			cam_mem_put_cpu_buf(buf_cfg->mem_handle);
			return -EINVAL;
		}
		src_addr += buf_cfg->offset;
		memcpy(&cfg, (struct cam_common_wr_ubwc_cfg *)src_addr, sizeof(cfg));

		cam_mem_put_cpu_buf(buf_cfg->mem_handle);
	}

	if (!cfg.num_valid_planes || cfg.num_valid_planes > CAM_PACKET_MAX_PLANES ||
	    cfg.num_valid_planes > vfe_out_data->num_wm) {
		CAM_ERR(CAM_ISP, "Invalid num_valid_planes:%u (max:%u, num_wm:%u)",
			cfg.num_valid_planes, CAM_PACKET_MAX_PLANES, vfe_out_data->num_wm);
		return -EINVAL;
	}

	for (i = 0; i < cfg.num_valid_planes; i++) {
		ubwc_cfg = &cfg.ubwc_cfg[i];

		/* Check for NULL pointer before dereferencing */
		if (!vfe_out_data->wm_res[i]) {
			CAM_ERR(CAM_ISP, "NULL wm_res at index %d", i);
			return -EINVAL;
		}

		wm_data = vfe_out_data->wm_res[i]->res_priv;

		if (vfe_out_data->mc_based)
			wm_ubwc_cfg = &wm_data->mc_data[ctxt_id].ubwc_cfg_data;
		else
			wm_ubwc_cfg = &wm_data->ubwc_cfg_data;

		cam_vfe_bus_ver3_common_update_ubwc_cfg(bus_priv, wm_ubwc_cfg,
			ubwc_cfg, vfe_out_data, i, reg_val_idx, reg_val_pair);
	}

	return rc;
}

static int cam_vfe_bus_ver3_common_wr_cfg(
	struct cam_vfe_bus_ver3_priv *bus_priv,
	void *cmd_args, uint32_t arg_size)
{
	struct cam_isp_hw_get_cmd_update         *update_data;
	struct cam_vfe_bus_ver3_vfe_out_data     *vfe_out_data = NULL;
	struct cam_common_buf_cfg                *buf_cfg = NULL;
	struct cam_common_bus_wr_port_cfg        *port_cfg = NULL;
	uint32_t                                 *reg_val_pair = 0;
	uint32_t                                  num_it = 0;
	unsigned long                             ctxt_mask = 0;
	uint32_t                                  ctxt_id = 0;
	uint32_t                                  reg_val_idx = 0;
	int                                       i, j = 0, rc = 0;

	update_data = (struct cam_isp_hw_get_cmd_update *)cmd_args;

	vfe_out_data = (struct cam_vfe_bus_ver3_vfe_out_data *)update_data->res->res_priv;
	if (!vfe_out_data || !vfe_out_data->common_data->cdm_util_ops) {
		CAM_ERR(CAM_ISP, "Invalid data");
		return -EINVAL;
	}

	port_cfg = (struct cam_common_bus_wr_port_cfg *)update_data->data;
	if (!port_cfg) {
		CAM_ERR(CAM_ISP, "Invalid port cfg for out_type %d", vfe_out_data->out_type);
		return -EINVAL;
	}

	reg_val_pair = &bus_priv->common_data.io_buf_update[0];

	if (vfe_out_data->mc_based)
		num_it = hweight32(port_cfg->hw_ctxt_mask);
	else
		num_it = 1;

	ctxt_mask = port_cfg->hw_ctxt_mask;

	for (i = 0; i < num_it; i++) {

		if (vfe_out_data->mc_based) {
			ctxt_id = ffs(ctxt_mask) - 1;
			clear_bit(ctxt_id, &ctxt_mask);

			CAM_ISP_ADD_REG_VAL_PAIR(reg_val_pair,
				MAX_REG_VAL_PAIR_SIZE, reg_val_idx,
				bus_priv->common_data.bus_wr_base +
				bus_priv->common_data.common_reg->ctxt_sel,
				ctxt_id << bus_priv->common_data.common_reg->mc_write_sel_shift);
		}

		for (j = 0; j < port_cfg->num_valid_cfg; j++) {

			buf_cfg = &port_cfg->cfg[j];

			switch (buf_cfg->cfg_type) {
			case CAM_COMMON_STREAM_CFG_TYPE:
				rc = cam_vfe_bus_ver3_common_wm_stream_cfg(bus_priv, buf_cfg,
					vfe_out_data, ctxt_id, &reg_val_idx, reg_val_pair);
				break;

			case CAM_COMMON_UBWC_CFG_TYPE:
				rc = cam_vfe_bus_ver3_common_ubwc_stream_cfg(bus_priv, buf_cfg,
					vfe_out_data, ctxt_id, &reg_val_idx, reg_val_pair);
				break;

			case CAM_COMMON_HFR_CFG_TYPE:
				rc = cam_vfe_bus_ver3_common_update_hfr(bus_priv, buf_cfg,
					vfe_out_data, ctxt_id, &reg_val_idx, reg_val_pair);
				break;
			default:
				rc = -EINVAL;
				break;
			}

			if (rc < 0) {
				CAM_ERR(CAM_ISP, "Config type %u failed for ctxt %u: %d",
					buf_cfg->cfg_type, ctxt_id, rc);
				return rc;
			}
		}
	}

	rc = cam_vfe_bus_ver3_add_reg_pair_util(update_data,
		bus_priv->common_data.cdm_util_ops, bus_priv,
		reg_val_pair, reg_val_idx / 2);

	bus_priv->common_data.cmn_bus_cfg_updated = true;
	return rc;
}


static int cam_vfe_bus_update_bw_limiter(
	void *priv, void *cmd_args, uint32_t arg_size)
{
	struct cam_isp_hw_get_cmd_update         *wm_config_update;
	struct cam_vfe_bus_ver3_vfe_out_data     *vfe_out_data = NULL;
	struct cam_cdm_utils_ops                 *cdm_util_ops;
	struct cam_vfe_bus_ver3_wm_resource_data *wm_data = NULL;
	struct cam_isp_wm_bw_limiter_config      *wm_bw_limit_cfg = NULL;
	uint32_t                                  counter_limit = 0, reg_val = 0;
	uint32_t                                 *reg_val_pair, num_regval_pairs = 0;
	uint32_t                                  i, j, size = 0;
	bool                                      limiter_enabled = false;

	wm_config_update = (struct cam_isp_hw_get_cmd_update *) cmd_args;
	wm_bw_limit_cfg  = (struct cam_isp_wm_bw_limiter_config  *)
			wm_config_update->data;

	vfe_out_data = (struct cam_vfe_bus_ver3_vfe_out_data *)
		wm_config_update->res->res_priv;
	if (!vfe_out_data || !vfe_out_data->common_data->cdm_util_ops) {
		CAM_ERR(CAM_ISP, "Invalid data");
		return -EINVAL;
	}

	cdm_util_ops = vfe_out_data->common_data->cdm_util_ops;
	reg_val_pair = &vfe_out_data->common_data->io_buf_update[0];
	for (i = 0, j = 0; i < vfe_out_data->num_wm; i++) {
		if (j >= (MAX_REG_VAL_PAIR_SIZE - (MAX_BUF_UPDATE_REG_NUM * 2))) {
			CAM_ERR(CAM_ISP,
				"VFE:%u reg_val_pair %d exceeds the array limit %zu for WM idx %d",
				vfe_out_data->common_data->core_index, j,
				MAX_REG_VAL_PAIR_SIZE, i);
			return -ENOMEM;
		}

		/* Num WMs needs to match max planes */
		if (i >= CAM_PACKET_MAX_PLANES) {
			CAM_WARN(CAM_ISP,
				"VFE:%u Num of WMs: %d exceeded max planes",
				vfe_out_data->common_data->core_index, i);
			goto add_reg_pair;
		}

		wm_data = (struct cam_vfe_bus_ver3_wm_resource_data *)
			vfe_out_data->wm_res[i]->res_priv;
		if (!wm_data->hw_regs->bw_limiter_addr) {
			CAM_ERR(CAM_ISP,
				"VFE:%u WM: %d %s has no support for bw limiter",
				vfe_out_data->common_data->core_index, wm_data->index,
				vfe_out_data->wm_res[i]->res_name);
			return -EINVAL;
		}

		counter_limit = wm_bw_limit_cfg->counter_limit[i];

		/* Validate max counter limit */
		if (counter_limit >
			wm_data->common_data->max_bw_counter_limit) {
			CAM_WARN(CAM_ISP,
				"VFE:%u Invalid counter limit: 0x%x capping to max: 0x%x",
				vfe_out_data->common_data->core_index,
				wm_bw_limit_cfg->counter_limit[i],
				wm_data->common_data->max_bw_counter_limit);
			counter_limit =
				wm_data->common_data->max_bw_counter_limit;
		}

		if (wm_bw_limit_cfg->enable_limiter && counter_limit) {
			reg_val = 1;
			reg_val |= (counter_limit << 1);
			limiter_enabled = true;
		} else {
			reg_val = 0;
		}

		CAM_ISP_ADD_REG_VAL_PAIR(reg_val_pair,
			MAX_REG_VAL_PAIR_SIZE, j,
			wm_data->client_base + wm_data->hw_regs->bw_limiter_addr, reg_val);
		CAM_DBG(CAM_ISP, "VFE:%u WM: %d for %s bw_limter: 0x%x",
			vfe_out_data->common_data->core_index, wm_data->index,
			vfe_out_data->wm_res[i]->res_name,
			reg_val_pair[j-1]);
	}

add_reg_pair:

	num_regval_pairs = j / 2;

	if (num_regval_pairs) {
		size = cdm_util_ops->cdm_required_size_reg_random(
			num_regval_pairs);

		/* cdm util returns dwords, need to convert to bytes */
		if ((size * 4) > wm_config_update->cmd.size) {
			CAM_ERR(CAM_ISP,
				"VFE:%u Failed! Buf size:%d insufficient, expected size:%d",
				vfe_out_data->common_data->core_index,
				wm_config_update->cmd.size, size);
			return -ENOMEM;
		}

		cdm_util_ops->cdm_write_regrandom(
			wm_config_update->cmd.cmd_buf_addr, num_regval_pairs,
			reg_val_pair);

		/* cdm util returns dwords, need to convert to bytes */
		wm_config_update->cmd.used_bytes = size * 4;
	} else {
		CAM_DBG(CAM_ISP,
			"VFE:%u No reg val pairs. num_wms: %u",
			vfe_out_data->common_data->core_index, vfe_out_data->num_wm);
		wm_config_update->cmd.used_bytes = 0;
	}

	vfe_out_data->limiter_enabled = limiter_enabled;
	return 0;
}

static int cam_vfe_bus_ver3_set_rd_ctxt_sel(
	struct cam_vfe_bus_ver3_priv *bus_priv, uint32_t rd_ctxt, uint32_t restore_ctxt_sel_val)
{
	struct cam_vfe_bus_ver3_reg_offset_common *common_reg;
	uint32_t                                   reg_val = 0;
	uint32_t                                   reg_addr = 0;

	common_reg = bus_priv->common_data.common_reg;

	/* register for read and write context is not separate */
	if (!(common_reg->capabilities & CAM_VFE_COMMON_CAP_SPLIT_CTXT_RD_WR_SEL)) {
		reg_addr = bus_priv->common_data.bus_wr_base + common_reg->ctxt_sel;

		/* Update only the read context selection*/
		reg_val = restore_ctxt_sel_val &
			((1 << bus_priv->common_data.common_reg->mc_read_sel_shift) - 1);
		reg_val = (rd_ctxt << bus_priv->common_data.common_reg->mc_read_sel_shift) |
			reg_val;
	} else {
		reg_addr = bus_priv->common_data.bus_wr_base + common_reg->rd_ctxt_sel;
		reg_val = (rd_ctxt << common_reg->mc_read_sel_shift);
	}

	CAM_DBG(CAM_ISP,
		"AHB write for RD ctxt: %u, reg: 0x%x, val: 0x%x, VFE: %u",
		rd_ctxt, reg_addr, reg_val, bus_priv->common_data.hw_intf->hw_idx);

	return cam_io_w_mb(reg_val, bus_priv->common_data.mem_base + reg_addr);
}

static int cam_vfe_bus_ver3_get_rd_ctxt_sel(
	struct cam_vfe_bus_ver3_priv *bus_priv)
{

	struct cam_vfe_bus_ver3_reg_offset_common *common_reg;
	uint32_t reg_addr, reg_val;
	uint32_t rd_ctxt = 0;

	common_reg = bus_priv->common_data.common_reg;

	/* If hardware does not support separate RD/WR select*/
	if (!(common_reg->capabilities & CAM_VFE_COMMON_CAP_SPLIT_CTXT_RD_WR_SEL)) {
		reg_addr = bus_priv->common_data.bus_wr_base + common_reg->ctxt_sel;
		reg_val = cam_io_r_mb(bus_priv->common_data.mem_base + reg_addr);
	} else {
		reg_addr = bus_priv->common_data.bus_wr_base + common_reg->rd_ctxt_sel;
		reg_val = cam_io_r_mb(bus_priv->common_data.mem_base + reg_addr);
	}

	rd_ctxt = reg_val >> common_reg->mc_read_sel_shift;

	CAM_DBG(CAM_ISP,
		"Read SEL Register: reg=0x%x, val=0x%x, RD ctxt=%u, VFE=%u, mem_base=0x%pK",
		reg_addr, reg_val, rd_ctxt,
		bus_priv->common_data.hw_intf->hw_idx,
		bus_priv->common_data.mem_base);
	return reg_val;
}

static int cam_vfe_bus_ver3_mc_ctxt_sel(
	void *priv, void *cmd_args, uint32_t arg_size)

{
	struct cam_vfe_bus_ver3_priv              *bus_priv;
	struct cam_isp_hw_get_cmd_update          *mc_config;
	struct cam_cdm_utils_ops                  *cdm_util_ops = NULL;
	struct cam_vfe_bus_ver3_reg_offset_common *common_reg;
	uint32_t                                   reg_val[2], ctxt_id = 0;
	uint32_t                                   size = 0;

	if (!priv || !cmd_args) {
		CAM_ERR(CAM_ISP, "Invalid args priv %x cmd_args %x",
			priv, cmd_args);
		return -EINVAL;
	}

	bus_priv = (struct cam_vfe_bus_ver3_priv  *)priv;
	mc_config = (struct cam_isp_hw_get_cmd_update *)cmd_args;
	ctxt_id  = *((uint32_t *)mc_config->data);

	if (bus_priv->common_data.is_lite) {
		CAM_DBG(CAM_ISP, "Skipping ctxt sel for IFE LITE");
		return 0;
	}

	common_reg = bus_priv->common_data.common_reg;
	reg_val[0] = bus_priv->common_data.bus_wr_base + common_reg->ctxt_sel;
	reg_val[1] = (ctxt_id << common_reg->mc_write_sel_shift);

	CAM_DBG(CAM_ISP, "CTXT_SEL updated with ctxt_id: %u, val: 0x%x",
		ctxt_id, reg_val[1]);

	cdm_util_ops = bus_priv->common_data.cdm_util_ops;
	size = cdm_util_ops->cdm_required_size_reg_random(1);

	/* cdm util returns dwords, need to convert to bytes */
	if ((size * 4) > mc_config->cmd.size) {
		CAM_ERR(CAM_ISP,
			"Failed! Buf size:%d insufficient, expected size:%d",
			mc_config->cmd.size, size);
		return -ENOMEM;
	}

	cdm_util_ops->cdm_write_regrandom(
		mc_config->cmd.cmd_buf_addr, 1, reg_val);

	/* cdm util returns dwords, need to convert to bytes */
	mc_config->cmd.used_bytes = size * 4;

	return 0;
}

static int cam_vfe_bus_ver3_irq_inject(
	void *priv, void *cmd_args, uint32_t arg_size)
{
	int32_t                            reg_idx;
	struct cam_vfe_bus_ver3_priv      *bus_priv = NULL;
	struct cam_hw_soc_info            *soc_info = NULL;
	struct cam_vfe_bus_ver3_hw_info   *bus_hw_info = NULL;
	struct cam_isp_irq_inject_param   *inject_params = NULL;
	struct cam_irq_register_set       *inject_reg = NULL;

	if (!cmd_args) {
		CAM_ERR(CAM_ISP, "Invalid params");
		return -EINVAL;
	}

	bus_priv = (struct cam_vfe_bus_ver3_priv  *)priv;
	soc_info = bus_priv->common_data.soc_info;
	bus_hw_info = (struct cam_vfe_bus_ver3_hw_info *)bus_priv->bus_hw_info;
	inject_params = (struct cam_isp_irq_inject_param *)cmd_args;

	reg_idx = inject_params->reg_unit - (CAM_VFE_IRQ_BUS_VER3_REG * REG_SHIFT);
	if (reg_idx < CAM_IFE_IRQ_BUS_VER3_REG_STATUS0 ||
		reg_idx >= CAM_IFE_IRQ_BUS_VER3_REG_MAX) {
		CAM_WARN(CAM_ISP, "Invalid reg_unit %d", inject_params->reg_unit);
		return -EINVAL;
	}

	inject_reg = &bus_hw_info->common_reg.irq_reg_info.irq_reg_set[reg_idx];
	if (!inject_reg) {
		CAM_ERR(CAM_ISP, "Invalid inject_reg");
		return -EINVAL;
	}

	cam_io_w_mb(inject_params->irq_mask, bus_priv->common_data.mem_base +
		bus_priv->common_data.bus_wr_base + inject_reg->set_reg_offset);
	cam_io_w_mb(bus_hw_info->common_reg.irq_reg_info.global_set_bitmask,
		bus_priv->common_data.mem_base + bus_priv->common_data.bus_wr_base +
		bus_hw_info->common_reg.irq_reg_info.global_irq_cmd_offset);
	CAM_INFO(CAM_ISP, "Injected : irq_mask %#x set_reg_offset %#x",
		inject_params->irq_mask, inject_reg->set_reg_offset);

	return 0;
}

static int cam_vfe_bus_ver3_dump_irq_desc(
	void *priv, void *cmd_args, uint32_t arg_size)
{
	int                                   i, offset = 0;
	int                                   num_irq_desc = 0;
	int32_t                               reg_idx;
	struct cam_vfe_bus_ver3_priv         *bus_priv = NULL;
	struct cam_vfe_bus_ver3_hw_info      *bus_hw_info = NULL;
	struct cam_isp_irq_inject_param      *inject_params = NULL;
	struct cam_vfe_bus_ver3_err_irq_desc *err_irq_desc = NULL;

	if (!cmd_args) {
		CAM_ERR(CAM_ISP, "Invalid params");
		return -EINVAL;
	}

	bus_priv = (struct cam_vfe_bus_ver3_priv *)priv;
	bus_hw_info = (struct cam_vfe_bus_ver3_hw_info *)bus_priv->bus_hw_info;
	inject_params = (struct cam_isp_irq_inject_param *)cmd_args;

	reg_idx = inject_params->reg_unit - (CAM_VFE_IRQ_BUS_VER3_REG * REG_SHIFT);

	if (reg_idx < CAM_IFE_IRQ_BUS_VER3_REG_STATUS0 ||
		reg_idx >= bus_hw_info->num_bus_errors) {
		CAM_WARN(CAM_ISP, "Invalid reg_unit %d", inject_params->reg_unit);
		return -EINVAL;
	}

	err_irq_desc = (*bus_hw_info->bus_err_desc)[reg_idx];
	num_irq_desc = ARRAY_SIZE(((*bus_hw_info->bus_err_desc))[reg_idx]);

	offset += scnprintf(inject_params->line_buf + offset,
		LINE_BUFFER_LEN - offset,
		"Printing executable IRQ for hw_type: VFE reg_unit: %d\n",
		inject_params->reg_unit);

	for (i = 0; i < num_irq_desc; i++) {
		if (!err_irq_desc[i].bitmask)
			break;

		offset += scnprintf(inject_params->line_buf + offset,
			LINE_BUFFER_LEN - offset, "%#12x : %s - %s\n",
			err_irq_desc[i].bitmask,
			err_irq_desc[i].err_name,
			err_irq_desc[i].desc);
	}

	return 0;
}

static int cam_vfe_bus_ver3_update_res_wm(
	struct cam_vfe_bus_ver3_priv           *ver3_bus_priv,
	struct cam_vfe_hw_vfe_out_acquire_args *out_acq_args,
	void                                   *workq,
	enum cam_vfe_bus_ver3_vfe_out_type      vfe_out_res_id,
	enum cam_vfe_bus_plane_type             plane,
	struct cam_isp_resource_node           *wm_res,
	enum cam_vfe_bus_ver3_comp_grp_type   *comp_grp_id)
{
	int32_t wm_idx = 0, rc;
	struct cam_vfe_bus_ver3_wm_resource_data  *rsrc_data = NULL;
	char wm_mode[50];

	memset(wm_mode, '\0', sizeof(wm_mode));

	rsrc_data = wm_res->res_priv;
	wm_idx = rsrc_data->index;
	rsrc_data->cfg.format = out_acq_args->out_port_info->format;
	rsrc_data->use_wm_pack = out_acq_args->use_wm_pack;
	rsrc_data->cfg.pack_fmt = cam_vfe_bus_ver3_get_packer_fmt(rsrc_data->cfg.format,
		wm_idx);

	rsrc_data->cfg.width = out_acq_args->out_port_info->width;
	rsrc_data->cfg.height = out_acq_args->out_port_info->height;
	rsrc_data->acquired_width = out_acq_args->out_port_info->width;
	rsrc_data->acquired_height = out_acq_args->out_port_info->height;
	rsrc_data->is_dual = out_acq_args->is_dual;

	/* Set WM offset value to default */
	rsrc_data->cfg.offset  = 0;
	CAM_DBG(CAM_ISP, "WM:%d width %d height %d", rsrc_data->index,
		rsrc_data->cfg.width, rsrc_data->cfg.height);

	rc = cam_vfe_bus_ver3_config_port(ver3_bus_priv, rsrc_data, vfe_out_res_id, plane);
	if (rc)
		return rc;

	wm_res->worker_ctx = workq;
	wm_res->is_per_port_pre_acquired = false;

	CAM_DBG(CAM_ISP,
		"VFE:%d WM:%d %s processed width:%d height:%d stride:%d format:0x%X %s",
		rsrc_data->common_data->core_index, rsrc_data->index,
		wm_res->res_name, rsrc_data->cfg.width, rsrc_data->cfg.height,
		rsrc_data->cfg.stride, rsrc_data->cfg.format, wm_mode);
	return 0;
}

static int cam_vfe_bus_ver3_update_res_comp_grp(
	struct cam_vfe_bus_ver3_priv         *ver3_bus_priv,
	void                                *workq,
	uint32_t                             is_dual,
	uint32_t                             is_master,
	struct cam_isp_resource_node        *comp_grp,
	struct cam_vfe_bus_ver3_comp_grp_acquire_args *comp_acq_args)
{
	int rc = 0;
	struct cam_vfe_bus_ver3_comp_grp_data  *rsrc_data = comp_grp->res_priv;

	if (comp_grp->res_state == CAM_ISP_RESOURCE_STATE_AVAILABLE) {
		rsrc_data->intra_client_mask = 0x1;
		comp_grp->worker_ctx = workq;
		comp_grp->res_state = CAM_ISP_RESOURCE_STATE_RESERVED;
		if (comp_grp->is_per_port_pre_acquired != true) {
			CAM_ERR(CAM_ISP,
				"comp_grp:%u, state:%d, Comp group update resource failed",
				rsrc_data->comp_grp_type,
				comp_grp->res_state);
			return -EALREADY;
		}

		rsrc_data->is_master = is_master;
		rsrc_data->is_dual = is_dual;

		if (is_master)
			rsrc_data->addr_sync_mode = 0;
		else
			rsrc_data->addr_sync_mode = 1;

	} else {
		rsrc_data = comp_grp->res_priv;
		/* Do not support runtime change in composite mask */
		if ((comp_grp->res_state ==
			CAM_ISP_RESOURCE_STATE_STREAMING) &&
			!comp_grp->is_per_port_pre_acquired) {
			CAM_ERR(CAM_ISP, "Invalid State %d comp_grp:%u",
				comp_grp->res_state,
				rsrc_data->comp_grp_type);
			return -EBUSY;
		}
	}

	CAM_DBG(CAM_ISP, "Update res VFE:%d comp_grp:%u",
		rsrc_data->common_data->core_index, rsrc_data->comp_grp_type);

	rsrc_data->acquire_dev_cnt++;
	rsrc_data->composite_mask |= comp_acq_args->composite_mask;
	comp_grp->is_per_port_pre_acquired = false;

	return rc;
}

static int cam_vfe_bus_ver3_update_res_vfe_out(void *bus_priv, void *acquire_args,
	uint32_t args_size)
{
	int                                     rc = -ENODEV;
	int                                     i;
	enum cam_vfe_bus_ver3_vfe_out_type      vfe_out_res_id;
	uint32_t                                format;
	struct cam_vfe_bus_ver3_priv           *ver3_bus_priv = bus_priv;
	struct cam_vfe_acquire_args            *acq_args;
	struct cam_vfe_resource_update		   *res_update_args;
	struct cam_vfe_hw_vfe_out_acquire_args *out_acquire_args;
	struct cam_isp_resource_node           *rsrc_node = NULL;
	struct cam_vfe_bus_ver3_vfe_out_data   *rsrc_data = NULL;
	uint32_t                                secure_caps = 0, mode;
	struct cam_vfe_bus_ver3_comp_grp_acquire_args comp_acq_args = {0};
	uint32_t       outmap_index = CAM_VFE_BUS_VER3_VFE_OUT_MAX;

	if (!bus_priv || !acquire_args) {
		CAM_ERR(CAM_ISP, "Invalid Param");
		return -EINVAL;
	}

	res_update_args = (struct cam_vfe_resource_update *)acquire_args;
	acq_args = res_update_args->vfe_acquire;

	out_acquire_args = &acq_args->vfe_out;
	format = out_acquire_args->out_port_info->format;

	CAM_DBG(CAM_ISP, "VFE:%d Acquire out_type:0x%X",
		ver3_bus_priv->common_data.core_index,
		out_acquire_args->out_port_info->acquired_res_type);

	vfe_out_res_id = cam_vfe_bus_ver3_get_out_res_id_and_index(
				ver3_bus_priv,
				out_acquire_args->out_port_info->acquired_res_type,
				&outmap_index);
	if ((vfe_out_res_id == CAM_VFE_BUS_VER3_VFE_OUT_MAX) ||
		(outmap_index >= ver3_bus_priv->num_out)) {
		CAM_WARN(CAM_ISP,
			"target does not support req res id :0x%x outtype:%d index:%d num: %d",
			out_acquire_args->out_port_info->acquired_res_type,
			vfe_out_res_id, outmap_index, ver3_bus_priv->num_out);
		return -ENODEV;
	}

	rsrc_node = &ver3_bus_priv->vfe_out[outmap_index];

	rsrc_data = rsrc_node->res_priv;
	rsrc_data->common_data->event_cb = acq_args->event_cb;
	rsrc_data->common_data->priv = acq_args->priv;
	rsrc_data->common_data->disable_ubwc_comp =
		out_acquire_args->disable_ubwc_comp;
	rsrc_data->priv = acq_args->priv;
	rsrc_data->bus_priv = ver3_bus_priv;
	rsrc_data->limiter_enabled = false;

	comp_acq_args.composite_mask = (1ULL << vfe_out_res_id);

	/* for some hw versions, buf done is not received from vfe but
	 * from IP external to VFE. In such case, we get the controller
	 * from hw manager and assign it here
	 */
	if (!(ver3_bus_priv->common_data.supported_irq &
			CAM_VFE_HW_IRQ_CAP_BUF_DONE))
		rsrc_data->common_data->buf_done_controller =
			acq_args->buf_done_controller;

	secure_caps = cam_vfe_bus_ver3_can_be_secure(
		rsrc_data->out_type);
	mode = out_acquire_args->out_port_info->secure_mode;
	mutex_lock(&rsrc_data->common_data->bus_mutex);
	if (secure_caps) {
		if (!rsrc_data->common_data->num_sec_out) {
			rsrc_data->secure_mode = mode;
			rsrc_data->common_data->secure_mode = mode;
		} else {
			if (mode == rsrc_data->common_data->secure_mode) {
				rsrc_data->secure_mode =
					rsrc_data->common_data->secure_mode;
			} else {
				rc = -EINVAL;
				CAM_ERR_RATE_LIMIT(CAM_ISP,
					"Mismatch: Acquire mode[%d], drvr mode[%d]",
					rsrc_data->common_data->secure_mode,
					mode);
				mutex_unlock(
					&rsrc_data->common_data->bus_mutex);
				return -EINVAL;
			}
		}
		rsrc_data->common_data->num_sec_out++;
	}
	mutex_unlock(&rsrc_data->common_data->bus_mutex);

	ver3_bus_priv->worker_ctx = acq_args->worker_ctx;
	rsrc_node->is_rdi_primary_res = 0;
	rsrc_node->res_id = out_acquire_args->out_port_info->acquired_res_type;
	rsrc_node->worker_ctx = acq_args->worker_ctx;
	rsrc_node->cdm_ops = out_acquire_args->cdm_ops;
	rsrc_data->common_data->cdm_util_ops = out_acquire_args->cdm_ops;
	rsrc_data->common_data->event_cb = acq_args->event_cb;

	rsrc_node->worker_ctx = acq_args->worker_ctx;
	rsrc_data->format = out_acquire_args->out_port_info->format;

	if ((rsrc_data->out_type == CAM_VFE_BUS_VER3_VFE_OUT_FD) &&
		(rsrc_data->format == CAM_FORMAT_Y_ONLY))
		rsrc_data->num_wm = 1;

	/* Update WM params and retrieve COMP GRP ID */
	for (i = 0; i < rsrc_data->num_wm; i++) {
		rc = cam_vfe_bus_ver3_update_res_wm(ver3_bus_priv,
			out_acquire_args,
			acq_args->worker_ctx,
			vfe_out_res_id,
			i,
			rsrc_data->wm_res[i],
			&comp_acq_args.comp_grp_id);
		if (rc) {
			CAM_ERR(CAM_ISP,
				"Failed to update resource WM VFE:%d out_type:%d rc:%d",
				rsrc_data->common_data->core_index,
				vfe_out_res_id, rc);
			return -EINVAL;
		}
	}


	/* Update composite group data using COMP GRP ID */
	rc = cam_vfe_bus_ver3_update_res_comp_grp(ver3_bus_priv,
		acq_args->worker_ctx,
		out_acquire_args->is_dual,
		out_acquire_args->is_master,
		rsrc_data->comp_grp,
		&comp_acq_args);
	if (rc) {
		CAM_ERR(CAM_ISP,
			"Failed to update resource comp_grp VFE:%d out_typp:%d rc:%d",
			rsrc_data->common_data->core_index,
			vfe_out_res_id, rc);
		return -EINVAL;
	}

	rsrc_node->is_per_port_pre_acquired = false;
	rsrc_data->is_dual = out_acquire_args->is_dual;
	rsrc_data->is_master = out_acquire_args->is_master;

	out_acquire_args->rsrc_node = rsrc_node;

	CAM_DBG(CAM_ISP, "Update res successful");
	return rc;
}

static int cam_vfe_bus_ver3_enable_irq_vfe_out(void *bus_priv, void *res_irq_mask)
{
	int rc = 0;
	struct cam_vfe_bus_ver3_vfe_out_data  *rsrc_data = NULL;
	struct cam_vfe_bus_ver3_common_data   *common_data = NULL;
	uint32_t source_group = 0;
	struct cam_isp_resource_node          *vfe_out;
	struct cam_csid_res_irq_info          *irq_args;

	if (!res_irq_mask) {
		CAM_ERR(CAM_ISP, "Invalid input");
		return -EINVAL;
	}

	irq_args = (struct cam_csid_res_irq_info *)res_irq_mask;
	vfe_out = *irq_args->node_res;
	rsrc_data = vfe_out->res_priv;
	common_data = rsrc_data->common_data;
	source_group = rsrc_data->source_group;

	CAM_DBG(CAM_ISP, "Start VFE:%d out_type:0x%X",
		rsrc_data->common_data->core_index, rsrc_data->out_type);

	if (rsrc_data->is_dual && !rsrc_data->is_master)
		goto end;

	if (!vfe_out->irq_handle && !vfe_out->is_per_port_pre_acquired &&
			!vfe_out->is_per_port_start) {
		vfe_out->irq_handle = cam_irq_controller_subscribe_irq(
			common_data->buf_done_controller,
			CAM_IRQ_PRIORITY_1,
			rsrc_data->stored_irq_masks[CAM_VFE_BUS_VER3_BUF_DONE_MASK],
			vfe_out,
			vfe_out->top_half_handler,
			vfe_out->bottom_half_handler,
			vfe_out->worker_ctx,
			vfe_out->bottom_half_handler_name,
			CAM_IRQ_EVT_GROUP_0);
		if (vfe_out->irq_handle < 1) {
			CAM_ERR(CAM_ISP, "Subscribe IRQ failed for VFE out_res %d",
				vfe_out->res_id);
			vfe_out->irq_handle = 0;
			return -EFAULT;
		}

		if ((common_data->is_lite || source_group > CAM_VFE_BUS_VER3_SRC_GRP_0)
			&& !vfe_out->is_rdi_primary_res) {
			goto end;
		}

		if ((common_data->supported_irq & CAM_VFE_HW_IRQ_CAP_RUP) &&
			(!common_data->rup_irq_handle[source_group])) {
			rsrc_data->stored_irq_masks[CAM_VFE_BUS_VER3_RUP_MASK]
				[CAM_VFE_BUS_VER3_IRQ_REG0] |= 0x1 << source_group;

			CAM_DBG(CAM_ISP,
				"VFE:%d out_type:0x%X bus_irq_mask_0:0x%X for RUP",
				rsrc_data->common_data->core_index, rsrc_data->out_type,
				rsrc_data->stored_irq_masks[CAM_VFE_BUS_VER3_RUP_MASK]
					[CAM_VFE_BUS_VER3_IRQ_REG0]);

			common_data->rup_irq_handle[source_group] =
				cam_irq_controller_subscribe_irq(
					common_data->bus_irq_controller,
					CAM_IRQ_PRIORITY_0,
					rsrc_data->stored_irq_masks[CAM_VFE_BUS_VER3_RUP_MASK],
					vfe_out,
					cam_vfe_bus_ver3_handle_rup_top_half,
					cam_vfe_bus_ver3_handle_rup_bottom_half,
					vfe_out->worker_ctx,
					"cam_vfe_bus_ver3_handle_rup_bottom_half",
					CAM_IRQ_EVT_GROUP_1);

			if (common_data->rup_irq_handle[source_group] < 1) {
				CAM_ERR(CAM_ISP, "Failed to subscribe RUP IRQ");
				common_data->rup_irq_handle[source_group] = 0;
				return -EFAULT;
			}
		}

	} else if (vfe_out->irq_handle) {
		rc = cam_irq_controller_update_irq(
			common_data->buf_done_controller,
			vfe_out->irq_handle,
			irq_args->enable_irq,
			rsrc_data->stored_irq_masks[CAM_VFE_BUS_VER3_BUF_DONE_MASK]);

		if (rc) {
			CAM_ERR(CAM_ISP, "Update IRQ failed for VFE out_res %d",
				vfe_out->res_id);
			return -EFAULT;
		}

		if ((common_data->is_lite || source_group > CAM_VFE_BUS_VER3_SRC_GRP_0)
			&& !vfe_out->is_rdi_primary_res) {
			goto end;
		}

		if ((common_data->supported_irq & CAM_VFE_HW_IRQ_CAP_RUP)) {
			rsrc_data->stored_irq_masks[CAM_VFE_BUS_VER3_RUP_MASK]
				[CAM_VFE_BUS_VER3_IRQ_REG0] |= 0x1 << source_group;

			rc = cam_irq_controller_update_irq(
					common_data->bus_irq_controller,
					common_data->rup_irq_handle[source_group],
					irq_args->enable_irq,
					rsrc_data->stored_irq_masks[CAM_VFE_BUS_VER3_RUP_MASK]);
			if (rc) {
				CAM_ERR(CAM_ISP, "Update IRQ failed for VFE out_res %d",
					vfe_out->res_id);
				return -EFAULT;
			}
		}
	} else {
		CAM_ERR(CAM_ISP, "VFE out_res irq handle not found");
		return -EINVAL;
	}

	if ((common_data->is_lite || source_group > CAM_VFE_BUS_VER3_SRC_GRP_0)
		&& !vfe_out->is_rdi_primary_res)
		goto end;

end:
	return rc;
}

static int cam_vfe_bus_ver3_start_hw(void *hw_priv,
	void *start_hw_args, uint32_t arg_size)
{
	return cam_vfe_bus_ver3_start_vfe_out(hw_priv);
}

static int cam_vfe_bus_ver3_stop_hw(void *hw_priv,
	void *stop_hw_args, uint32_t arg_size)
{
	return cam_vfe_bus_ver3_stop_vfe_out(hw_priv);
}

static int cam_vfe_bus_ver3_init_hw(void *hw_priv,
	void *init_hw_args, uint32_t arg_size)
{
	struct cam_vfe_bus_ver3_priv    *bus_priv = hw_priv;
	struct cam_vfe_bus_ver3_hw_info *hw_info;
	unsigned long                    preinit_mask;
	unsigned int                     wm_idx;
	uint64_t                         client_base;
	uint32_t                         ctxt_cfg_off;

	if (!bus_priv) {
		CAM_ERR(CAM_ISP, "Invalid args");
		return -EINVAL;
	}

	if (bus_priv->common_data.hw_init)
		return 0;

	/* We take the controller only if the buf done is supported on vfe side
	 * for some hw, it is taken from IP extenal to VFE like CSID
	 */
	if ((bus_priv->common_data.supported_irq & CAM_VFE_HW_IRQ_CAP_BUF_DONE))
		bus_priv->common_data.buf_done_controller =
			bus_priv->common_data.bus_irq_controller;

	bus_priv->common_data.hw_init = true;

	/*
	 * Pre-initialize ctxt_cfg to context 0 for any WM that requires it
	 * even when the corresponding output port is not acquired. This is a
	 * HW requirement for single-context bus write clients (e.g. FD_Y,
	 * FD_C on Kanaapali) that must always have a valid context ID
	 * programmed. The mask is set per-target in the HW info header; on
	 * targets that do not need this the mask is zero and the loop is a
	 * no-op.
	 */
	hw_info = bus_priv->bus_hw_info;
	preinit_mask = (unsigned long)hw_info->ctxt_preinit_wm_mask;
	for_each_set_bit(wm_idx, &preinit_mask, BITS_PER_LONG) {
		if (hw_info->support_dyn_offset) {
			client_base = hw_info->bus_wr_base + hw_info->client_base +
				((uint64_t)wm_idx * hw_info->client_reg_size);
			ctxt_cfg_off = hw_info->client_offsets.ctxt_cfg;
		} else {
			client_base = 0;
			ctxt_cfg_off = hw_info->bus_client_reg[wm_idx].ctxt_cfg;
		}
		cam_io_w_mb(CAM_COMMON_MULTI_CTXT0_MASK,
			bus_priv->common_data.mem_base + client_base + ctxt_cfg_off);
		CAM_DBG(CAM_ISP, "VFE:%u WM:%u ctxt_cfg pre-init to ctxt0",
			bus_priv->common_data.core_index, wm_idx);
	}

	CAM_DBG(CAM_ISP, "VFE:%u bus-wr hw-version:0x%x",
		bus_priv->common_data.core_index,
		cam_io_r_mb(bus_priv->common_data.mem_base +
			bus_priv->common_data.bus_wr_base +
			bus_priv->common_data.common_reg->hw_version));

	return 0;
}

static int cam_vfe_bus_ver3_deinit_hw(void *hw_priv,
	void *deinit_hw_args, uint32_t arg_size)
{
	struct cam_vfe_bus_ver3_priv    *bus_priv = hw_priv;
	int                              rc = 0, i;
	unsigned long                    flags = 0;

	if (!bus_priv) {
		CAM_ERR(CAM_ISP, "Error: Invalid args");
		return -EINVAL;
	}

	if (!bus_priv->common_data.hw_init)
		return 0;

	spin_lock_irqsave(&bus_priv->common_data.spin_lock, flags);
	INIT_LIST_HEAD(&bus_priv->common_data.free_payload_list);
	for (i = 0; i < CAM_VFE_BUS_VER3_PAYLOAD_MAX; i++) {
		INIT_LIST_HEAD(&bus_priv->common_data.evt_payload[i].list);
		list_add_tail(&bus_priv->common_data.evt_payload[i].list,
			&bus_priv->common_data.free_payload_list);
	}
	bus_priv->common_data.hw_init = false;
	spin_unlock_irqrestore(&bus_priv->common_data.spin_lock, flags);

	return rc;
}

/**
 * cam_vfe_bus_ver3_dump_wm_mid_info - Dump Write Master (WM) information based on MID
 * @bus_priv: Pointer to the VFE bus private data structure
 * @get_res: Pointer to structure containing resource information for a MID
 *
 * This function searches for a Write Master (WM) that matches the given MID
 * and PID, and then prints detailed information about it.
 *
 * Return: 0 on success, EINVAL error code on failure
 */
static int cam_vfe_bus_ver3_dump_wm_mid_info(
	struct cam_vfe_bus_ver3_priv *bus_priv,
	struct cam_isp_hw_get_res_for_mid *get_res)
{
	struct cam_vfe_bus_ver3_vfe_out_data          *out_rsrc_data = NULL;
	struct cam_vfe_bus_ver3_wm_resource_data      *wm_data = NULL;
	struct cam_vfe_bus_ver3_reg_offset_bus_client *c_reg = NULL;
	uint32_t                                       meta_mid = 0;
	uint32_t                                       img_mid = 0;
	uint32_t                                       num_wm = 0;
	uint32_t                                       valid_wm_mask = 0;
	uint32_t                                       i = 0, j = 0;
	uint32_t                                       vfe_out_index = 0;

	/* Get the valid write master mask from hardware info */
	valid_wm_mask = bus_priv->bus_hw_info->valid_wm_mask;

	while (valid_wm_mask) {
		/* Skip if current bit is not set in the mask */
		if (!(valid_wm_mask & 0x1)) {
			i++;
			valid_wm_mask >>= 1;
			continue;
		}

		/* Get client register for current write master */
		c_reg = &bus_priv->bus_hw_info->bus_client_reg[i];
		/* Skip if PID doesn't match with the client's PID mask */
		if (c_reg->pid_mask && (!(BIT_ULL(get_res->pid) & c_reg->pid_mask))) {
			valid_wm_mask >>= 1;
			i++;
			continue;
		}

		/* Check all MIDs associated with this client to find a match */
		for (j = 0; j < c_reg->num_mid; j++) {
			/* Extract meta MID (upper 16 bits) and image MID (lower 16 bits) */
			meta_mid = c_reg->mid[j] >> 16;
			img_mid = c_reg->mid[j] & 0xffff;

			if (img_mid == get_res->mid || meta_mid == get_res->mid)
				break;
		}

		if (j != c_reg->num_mid)
			break;

		i++;
		valid_wm_mask >>= 1;
	}

	if (!valid_wm_mask) {
		CAM_ERR(CAM_ISP, "WM is not found for pid %d and, mid %d",
			get_res->pid, get_res->mid);
		return -EINVAL;
	}

	CAM_INFO(CAM_ISP,
		"Found WM %d with pid_mask 0x%x, and mid[%d] 0x%x with out_type %d",
		i, c_reg->pid_mask, j, c_reg->mid[j], c_reg->out_type);

	/* Get VFE output index from the output type map */
	vfe_out_index = bus_priv->vfe_out_map_outtype[c_reg->out_type];
	if (vfe_out_index >= CAM_VFE_BUS_VER3_VFE_OUT_MAX) {
		CAM_ERR(CAM_ISP,
			"vfe_out_index %d is out of bounds for client_reg %d out_type 0x%x",
			vfe_out_index, i, c_reg->out_type);
		return -EINVAL;
	}

	/* Get output resource data for the found VFE output index */
	out_rsrc_data =
		(struct cam_vfe_bus_ver3_vfe_out_data *)bus_priv->vfe_out[vfe_out_index].res_priv;
	if (out_rsrc_data == NULL) {
		CAM_ERR(CAM_ISP, "Out index 0x%x is wrongly populated for WM %i",
			vfe_out_index, i);
		return -EINVAL;
	}

	get_res->out_res_id = bus_priv->vfe_out[vfe_out_index].res_id;
	/* Iterate through all write masters in the output resource */
	for (num_wm = 0; num_wm < out_rsrc_data->num_wm; num_wm++) {
		wm_data = out_rsrc_data->wm_res[num_wm]->res_priv;

		if (wm_data == NULL) {
			CAM_ERR(CAM_ISP, "WM:%d data is NULL at %d", i, num_wm);
			continue;
		}

		if (wm_data->index == i)
			break;
	}

	if (num_wm == out_rsrc_data->num_wm) {
		CAM_ERR(CAM_ISP, "out_rsrc_data wrongly populated for WM: %d", i);
		return -EINVAL;
	}

	CAM_INFO(CAM_ISP,
		"MID:%d PID:%d pid_mask:0x%lx match for WM[%u: %s] ctxt:%d is_meta %s",
		get_res->mid, get_res->pid, c_reg->pid_mask, i, c_reg->name, j,
		meta_mid == get_res->mid ? "YES" : "NO");

	cam_vfe_bus_ver3_print_wm_info(wm_data, bus_priv, c_reg->name);

	return 0;
}

static int cam_vfe_bus_ver3_get_out_res_mid_info(struct cam_vfe_bus_ver3_priv *bus_priv,
	struct cam_isp_hw_get_res_for_mid       *get_res)
{
	struct cam_vfe_bus_ver3_vfe_out_data   *out_data = NULL;
	int i, j;

	for (i = 0; i < bus_priv->num_out; i++) {
		out_data = (struct cam_vfe_bus_ver3_vfe_out_data   *)
			bus_priv->vfe_out[i].res_priv;

		if (!out_data)
			continue;

		if (out_data->pid_mask && (!(out_data->pid_mask & BIT_ULL(get_res->pid))))
			continue;

		for (j = 0; j < out_data->num_mid; j++) {
			if (out_data->mid[j] == get_res->mid)
				goto end;
		}
	}

	if (i == bus_priv->num_out || !out_data) {
		CAM_ERR(CAM_ISP,
			"VFE:%u mid:%d does not match with any out resource",
			bus_priv->common_data.core_index, get_res->mid);
		get_res->out_res_id = 0;
		return -EINVAL;
	}

end:
	CAM_INFO(CAM_ISP, "VFE:%u match mid :%d  PID:%d pid_mask 0x%lx, out resource:0x%x found",
		bus_priv->common_data.core_index, get_res->mid, get_res->pid, out_data->pid_mask,
		bus_priv->vfe_out[i].res_id);
	get_res->out_res_id = bus_priv->vfe_out[i].res_id;
	return 0;
}

static int cam_vfe_bus_get_res_for_mid(
	struct cam_vfe_bus_ver3_priv *bus_priv,
	void *cmd_args, uint32_t arg_size)
{
	struct cam_isp_hw_get_cmd_update       *cmd_update = cmd_args;
	struct cam_isp_hw_get_res_for_mid       *get_res = NULL;
	int rc = 0;

	get_res = (struct cam_isp_hw_get_res_for_mid *)cmd_update->data;
	if (!get_res) {
		CAM_ERR(CAM_ISP,
			"invalid get resource for mid paramas");
		return -EINVAL;
	}

	if (bus_priv->bus_hw_info->support_dyn_offset) {
		rc = cam_vfe_bus_ver3_dump_wm_mid_info(bus_priv, get_res);
		get_res->dump_handled = true;
	} else {
		rc = cam_vfe_bus_ver3_get_out_res_mid_info(bus_priv, get_res);
		get_res->dump_handled = false;
	}

	if (rc) {
		CAM_ERR(CAM_ISP,
			"VFE:%u mid:%d does not match with any out resource",
			bus_priv->common_data.core_index, get_res->mid);
		get_res->out_res_id = 0;
	}

	return rc;
}

static int __cam_vfe_bus_ver3_process_cmd(void *priv,
	uint32_t cmd_type, void *cmd_args, uint32_t arg_size)
{
	return cam_vfe_bus_ver3_process_cmd(priv, cmd_type, cmd_args, arg_size);
}

static uint32_t cam_vfe_bus_ver3_get_last_consumed_addr(
	struct cam_vfe_bus_ver3_priv *bus_priv,
	uint32_t res_type)
{
	uint32_t                                  last_consumed_addr = 0;
	struct cam_isp_resource_node             *rsrc_node = NULL;
	struct cam_vfe_bus_ver3_vfe_out_data     *rsrc_data = NULL;
	struct cam_vfe_bus_ver3_wm_resource_data *wm_rsrc_data = NULL;
	enum cam_vfe_bus_ver3_vfe_out_type        res_id;
	uint32_t                                  outmap_index =
		CAM_VFE_BUS_VER3_VFE_OUT_MAX;

	res_id = cam_vfe_bus_ver3_get_out_res_id_and_index(bus_priv,
		res_type, &outmap_index);
	if ((res_id >= CAM_VFE_BUS_VER3_VFE_OUT_MAX) ||
		(outmap_index >= bus_priv->num_out)) {
		CAM_WARN(CAM_ISP,
			"target does not support req res id :0x%x outtype:%d index:%d",
			res_type, res_id, outmap_index);
		return 0;
	}

	rsrc_node = &bus_priv->vfe_out[outmap_index];
	rsrc_data = rsrc_node->res_priv;
	wm_rsrc_data = rsrc_data->wm_res[PLANE_Y]->res_priv;
	last_consumed_addr = cam_io_r_mb(
		wm_rsrc_data->common_data->mem_base + wm_rsrc_data->client_base +
		wm_rsrc_data->hw_regs->addr_status_0);

	CAM_DBG(CAM_ISP, "VFE:%u res_type:0x%x res_id:0x%x last_consumed_addr:0x%x",
		bus_priv->common_data.core_index, res_type, res_id, last_consumed_addr);

	return last_consumed_addr;
}

static int cam_vfe_bus_ver3_read_rst_perf_cntrs(struct cam_vfe_bus_ver3_priv *bus_priv)
{
	int i;
	bool print = false;
	uint32_t val, status;
	size_t len = 0;
	uint8_t log_buf[512];
	struct cam_vfe_bus_ver3_common_data *common_data = &bus_priv->common_data;

	if (!common_data->perf_cnt_en)
		return 0;

	CAM_DBG(CAM_ISP, "IFE%u Checking perf count status", common_data->core_index);
	common_data->perf_cnt_frames++;
	for (i = 0; i < common_data->common_reg->num_perf_counters; i++) {

		status = cam_io_r_mb(common_data->mem_base + common_data->bus_wr_base +
			common_data->common_reg->perf_cnt_status);
		if (!(status & BIT(i)))
			continue;

		val = cam_io_r_mb(common_data->mem_base + common_data->bus_wr_base +
			common_data->common_reg->perf_cnt_reg[i].perf_cnt_val);

		cam_io_w_mb(common_data->perf_cnt_cfg[i],
			common_data->mem_base + common_data->bus_wr_base +
			common_data->common_reg->perf_cnt_reg[i].perf_cnt_cfg);
		CAM_INFO_BUF(CAM_ISP, log_buf, 512, &len, "cnt%d: 0x%x ", i, val);
		print = true;
	}

	if (print)
		CAM_INFO(CAM_ISP,
			"IFE%u Frame: %u Perf counters %s",
			common_data->core_index, common_data->perf_cnt_frames, log_buf);

	return 0;
}

static int cam_vfe_bus_ver3_get_out_port_data(struct cam_vfe_bus_ver3_priv *bus_priv,
	struct cam_isp_hw_cap *vfe_bus_cap)
{
	int i;
	uint32_t out_index;
	static enum cam_vfe_bus_ver3_vfe_out_type vfe_out_type;
	struct cam_vfe_bus_ver3_vfe_out_data     *rsrc_data = NULL;
	uint32_t max_num_out_ports = (bus_priv->max_out_res - CAM_ISP_IFE_OUT_RES_BASE);

	for (i = 0; i < max_num_out_ports; i++) {
		vfe_out_type =  cam_vfe_bus_ver3_get_out_res_id_and_index(bus_priv,
			(CAM_ISP_IFE_OUT_RES_BASE + i), &out_index);
		if ((vfe_out_type >= CAM_VFE_BUS_VER3_VFE_OUT_MAX) ||
			(out_index >= bus_priv->num_out))
			continue;

		rsrc_data = bus_priv->vfe_out[out_index].res_priv;
		if (rsrc_data && (bus_priv->vfe_out[out_index].res_state ==
			CAM_ISP_RESOURCE_STATE_AVAILABLE)) {
			vfe_bus_cap->out_port_data.valid_mask |= BIT_ULL(i);
			vfe_bus_cap->out_port_data.mc_based_mask |=
				(rsrc_data->mc_based ? BIT_ULL(i) : 0);
			vfe_bus_cap->out_port_data.single_ctxt_except_mask |=
				(rsrc_data->cntxt_cfg_except ? BIT_ULL(i) : 0);
		}
	}

	return 0;
}

static int cam_vfe_bus_ver3_trigger_err_irq(struct cam_vfe_bus_ver3_priv *bus_priv)
{
	int rc = 0;

	CAM_DBG(CAM_ISP, "VFE:%u Err irq set irq_reg_idx: %d irq_mask 0x%x",
		bus_priv->common_data.hw_intf->hw_idx,
		bus_priv->common_data.common_reg->no_fault_irq_set_reg_idx,
		bus_priv->common_data.common_reg->no_fault_irq_set_mask);

	rc = cam_irq_controller_set_irq(bus_priv->common_data.bus_irq_controller,
		bus_priv->common_data.common_reg->no_fault_irq_set_reg_idx,
		bus_priv->common_data.common_reg->no_fault_irq_set_mask);
	if (rc) {
		CAM_ERR(CAM_ISP, "VFE:%u Failed to set irq for bus reg idx: %d",
			bus_priv->common_data.hw_intf->hw_idx,
			bus_priv->common_data.common_reg->no_fault_irq_set_reg_idx);
		return rc;
	}

	return rc;
}

static int cam_vfe_bus_ver3_get_free_hw_ctxt_id(
	struct cam_vfe_bus_ver3_vfe_out_data *out_rsrc, bool mc_based, bool cntxt_cfg_except,
	int *hw_ctx_id, bool *found)
{
	int k = 0;

	if (mc_based) {
		for (k = 0; k < CAM_ISP_MULTI_CTXT_MAX; k++) {
			if (out_rsrc->ipcc_out_info[k].signal_id == -1) {
				*hw_ctx_id = k;
				*found = true;
				CAM_DBG(CAM_ISP, "hw_ctx_id %d found %d", *hw_ctx_id, *found);
				return 0;
			}
		}
	}

	if (cntxt_cfg_except) {
		for (k = 0; k < CAM_ISP_MULTI_CTXT_MAX - 1; k++) {
			if (out_rsrc->ipcc_out_info[k].signal_id == -1) {
				*hw_ctx_id = k;
				*found = true;
				CAM_DBG(CAM_ISP, "hw_ctx_id %d found %d", *hw_ctx_id, *found);
				return 0;
			}
		}
	}

	return 0;
}

static int cam_vfe_bus_ver3_process_cmd(
	struct cam_isp_resource_node *priv,
	uint32_t cmd_type, void *cmd_args, uint32_t arg_size)
{
	int rc = -EINVAL;
	struct cam_vfe_bus_ver3_priv		 *bus_priv;
	uint32_t top_mask_0 = 0;
	struct cam_isp_hw_cap *vfe_bus_cap;
	struct cam_isp_hw_done_event_data *done;

	if (!priv || !cmd_args) {
		CAM_ERR_RATE_LIMIT(CAM_ISP, "Invalid input arguments");
		return -EINVAL;
	}

	switch (cmd_type) {
	case CAM_ISP_HW_CMD_GET_BUF_UPDATE:
		rc = cam_vfe_bus_ver3_update_wm(priv, cmd_args, arg_size);
		break;
	case CAM_ISP_HW_CMD_GET_HFR_UPDATE:
		rc = cam_vfe_bus_ver3_update_hfr(priv, cmd_args, arg_size);
		break;
	case CAM_ISP_HW_CMD_GET_WM_SECURE_MODE:
		rc = cam_vfe_bus_ver3_get_secure_mode(priv, cmd_args, arg_size);
		break;
	case CAM_ISP_HW_CMD_STRIPE_UPDATE:
		rc = cam_vfe_bus_ver3_update_stripe_cfg(priv,
			cmd_args, arg_size);
		break;
	case CAM_ISP_HW_CMD_STOP_BUS_ERR_IRQ:
		bus_priv = (struct cam_vfe_bus_ver3_priv  *) priv;
		if (bus_priv->error_irq_handle) {
			CAM_DBG(CAM_ISP, "VFE:%u Mask off bus error irq handler",
				priv->hw_intf->hw_idx);
			rc = cam_irq_controller_unsubscribe_irq(
				bus_priv->common_data.bus_irq_controller,
				bus_priv->error_irq_handle);
			bus_priv->error_irq_handle = 0;
		}
		break;
	case CAM_ISP_HW_CMD_DUMP_BUS_INFO: {
		struct cam_isp_hw_event_info  *event_info;

		event_info =
			(struct cam_isp_hw_event_info *)cmd_args;
		bus_priv = (struct cam_vfe_bus_ver3_priv  *) priv;

		rc = cam_vfe_bus_ver3_print_dimensions(
			event_info->res_id, bus_priv);
		break;
		}
	case CAM_ISP_HW_IFE_BUS_MINI_DUMP: {
		bus_priv = (struct cam_vfe_bus_ver3_priv  *) priv;

		rc = cam_vfe_bus_ver3_mini_dump(bus_priv, cmd_args);
		break;
		}
	case CAM_ISP_HW_USER_DUMP: {
		bus_priv = (struct cam_vfe_bus_ver3_priv  *) priv;

		rc = cam_vfe_bus_ver3_user_dump(bus_priv, cmd_args);
		break;
	}
	case CAM_ISP_HW_CMD_UBWC_UPDATE_V2:
		rc = cam_vfe_bus_ver3_update_ubwc_config_v2(priv, cmd_args);
		break;
	case CAM_ISP_HW_CMD_UBWC_UPDATE_V3:
		rc = cam_vfe_bus_ver3_update_ubwc_config_v3(priv, cmd_args);
		break;
	case CAM_ISP_HW_CMD_WM_CONFIG_UPDATE:
		rc = cam_vfe_bus_ver3_update_wm_config(cmd_args);
		break;
	case CAM_ISP_HW_CMD_WM_CONFIG_UPDATE_V2:
		rc = cam_vfe_bus_ver3_update_wm_config_v2(cmd_args);
		break;

	case CAM_ISP_HW_CMD_UNMASK_BUS_WR_IRQ:
		bus_priv = (struct cam_vfe_bus_ver3_priv *) priv;
		top_mask_0 = cam_io_r_mb(bus_priv->common_data.mem_base +
			bus_priv->common_data.bus_wr_base +
			bus_priv->common_data.common_reg->top_irq_mask_0);
		top_mask_0 |= (1 << bus_priv->top_irq_shift);
		cam_io_w_mb(top_mask_0, bus_priv->common_data.mem_base +
			bus_priv->common_data.bus_wr_base +
			bus_priv->common_data.common_reg->top_irq_mask_0);
		break;
	case CAM_ISP_HW_CMD_GET_RES_FOR_MID:
		bus_priv = (struct cam_vfe_bus_ver3_priv *) priv;
		rc = cam_vfe_bus_get_res_for_mid(bus_priv, cmd_args, arg_size);
		break;
	case CAM_ISP_HW_CMD_QUERY_CAP:
		bus_priv = (struct cam_vfe_bus_ver3_priv  *) priv;
		vfe_bus_cap = (struct cam_isp_hw_cap *) cmd_args;
		vfe_bus_cap->max_out_res_type = bus_priv->max_out_res;
		rc = cam_vfe_bus_ver3_get_out_port_data(bus_priv, vfe_bus_cap);

		vfe_bus_cap->support_consumed_addr =
			bus_priv->common_data.support_consumed_addr;
		vfe_bus_cap->skip_regdump_data.skip_regdump =
			bus_priv->bus_hw_info->skip_regdump;
		vfe_bus_cap->skip_regdump_data.skip_regdump_start_offset =
			bus_priv->bus_hw_info->skip_regdump_start_offset;
		vfe_bus_cap->skip_regdump_data.skip_regdump_stop_offset =
			bus_priv->bus_hw_info->skip_regdump_stop_offset;
		vfe_bus_cap->num_wr_perf_counters =
			bus_priv->bus_hw_info->common_reg.num_perf_counters;
		vfe_bus_cap->support_buf_done_with_framehdr =
			bus_priv->common_data.support_buf_done_with_framehdr;

		if (vfe_bus_cap->support_buf_done_with_framehdr)
			vfe_bus_cap->support_consumed_addr = false;
		vfe_bus_cap->ipcc_en = bus_priv->ipcc_info.ipcc_en;
		rc = 0;
		break;
	case CAM_ISP_HW_CMD_GET_LAST_CONSUMED_ADDR:
		bus_priv = (struct cam_vfe_bus_ver3_priv  *) priv;
		done = (struct cam_isp_hw_done_event_data *) cmd_args;
		done->last_consumed_addr = cam_vfe_bus_ver3_get_last_consumed_addr(
			bus_priv, done->resource_handle);
		if (done->last_consumed_addr)
			rc = 0;
		break;
	case CAM_ISP_HW_CMD_IFE_DEBUG_CFG: {
		int i;
		struct cam_vfe_generic_debug_config *debug_cfg;

		bus_priv = (struct cam_vfe_bus_ver3_priv  *) priv;
		debug_cfg = (struct cam_vfe_generic_debug_config *)cmd_args;
		bus_priv->common_data.disable_mmu_prefetch =
			debug_cfg->disable_ife_mmu_prefetch;
		bus_priv->common_data.use_last_consumed_addr =
			debug_cfg->use_last_consumed_addr;
		bus_priv->common_data.is_per_req_reg_dump_enabled =
			debug_cfg->is_per_req_reg_dump_enabled;

		for (i = 0; i < CAM_VFE_PERF_CNT_MAX; i++) {
			bus_priv->common_data.perf_cnt_cfg[i] =
				debug_cfg->vfe_bus_wr_perf_counter_val[i];
		}

		CAM_DBG(CAM_ISP, "IFE: %u bus WR prefetch %s",
			bus_priv->common_data.core_index,
			bus_priv->common_data.disable_mmu_prefetch ?
			"disabled" : "enabled");
		rc = 0;
	}
		break;
	case CAM_ISP_HW_CMD_BUF_UPDATE:
		rc = cam_vfe_bus_ver3_config_wm(priv, cmd_args, arg_size);
		break;
	case CAM_ISP_HW_CMD_WM_BW_LIMIT_CONFIG:
		rc = cam_vfe_bus_update_bw_limiter(priv, cmd_args, arg_size);
		break;
	case CAM_ISP_HW_CMD_MC_CTXT_SEL:
		rc = cam_vfe_bus_ver3_mc_ctxt_sel(priv, cmd_args, arg_size);
		break;
	case CAM_ISP_HW_CMD_IRQ_INJECTION:
		rc = cam_vfe_bus_ver3_irq_inject(priv, cmd_args, arg_size);
		break;
	case CAM_ISP_HW_CMD_DUMP_IRQ_DESCRIPTION:
		rc = cam_vfe_bus_ver3_dump_irq_desc(priv, cmd_args, arg_size);
		break;
	case CAM_ISP_HW_CMD_READ_RST_PERF_CNTRS: {
		bus_priv = (struct cam_vfe_bus_ver3_priv  *) priv;
		rc = cam_vfe_bus_ver3_read_rst_perf_cntrs(bus_priv);
	}
		break;
	case CAM_ISP_HW_CMD_TRIGGER_ERR_NO_FAULT_STREAM:
		bus_priv = (struct cam_vfe_bus_ver3_priv  *) priv;
		rc = cam_vfe_bus_ver3_trigger_err_irq(bus_priv);
		break;
	case CAM_COMMON_BUS_WR_CFG_BLOB:
		bus_priv = (struct cam_vfe_bus_ver3_priv  *) priv;
		rc = cam_vfe_bus_ver3_common_wr_cfg(bus_priv, cmd_args, arg_size);
		break;
	case CAM_ISP_HW_CMD_IPCC_CONFIG: {
		struct cam_vfe_bus_ipcc_config *ipcc_config;

		bus_priv = (struct cam_vfe_bus_ver3_priv  *) priv;
		ipcc_config = (struct cam_vfe_bus_ipcc_config *)cmd_args;
		bus_priv->ipcc_info.ipcc_base_addr = ipcc_config->ipcc_reg_iova;
		bus_priv->ipcc_info.len = ipcc_config->len;

		CAM_INFO(CAM_ISP,
			"IFE: %u IPCC base addr: 0x%x len: 0x%x", bus_priv->common_data.core_index,
			bus_priv->ipcc_info.ipcc_base_addr,
			bus_priv->ipcc_info.len);
		rc = 0;
	}
		break;
	case CAM_ISP_HW_CMD_HWFENCE_CONFIG: {
		struct cam_vfe_bus_ipcc_config           *ipcc_config;
		struct cam_vfe_bus_ver3_vfe_out_data     *rsrc_data = NULL;
		struct cam_vfe_bus_ver3_vfe_out_data     *out_rsrc = NULL;
		struct cam_vfe_bus_ver3_wm_resource_data *wm_data = NULL;
		int i, j, hw_ctxt_id;
		bool found = false, config_flag = false;

		bus_priv = (struct cam_vfe_bus_ver3_priv  *) priv;
		ipcc_config = (struct cam_vfe_bus_ipcc_config *)cmd_args;
		for (i = 0; i < bus_priv->num_out; i++) {
			hw_ctxt_id = 0;
			found = false;
			config_flag = false;
			rsrc_data = (struct cam_vfe_bus_ver3_vfe_out_data *)
				bus_priv->vfe_out[i].res_priv;
			if (!rsrc_data)
				continue;

			for (j = 0; j < rsrc_data->num_wm && !config_flag; j++) {
				wm_data = rsrc_data->wm_res[j]->res_priv;
				if (!wm_data || !(bus_priv->bus_hw_info->hwfence_cap &
					(1 << wm_data->index)))
					continue;
				out_rsrc = (struct cam_vfe_bus_ver3_vfe_out_data *)
					wm_data->out_rsrc_data;
				if (!found) {
					CAM_DBG(CAM_ISP, "j %d mc_based %d cntxt cfg %d index %d",
						j, rsrc_data->mc_based,
						rsrc_data->cntxt_cfg_except,
						wm_data->index);
					cam_vfe_bus_ver3_get_free_hw_ctxt_id(out_rsrc,
						rsrc_data->mc_based, rsrc_data->cntxt_cfg_except,
						&hw_ctxt_id, &found);
				}

				if (out_rsrc->ipcc_out_info[hw_ctxt_id].signal_id != -1) {
					CAM_INFO(CAM_ISP, "WM: %u already mapped to signal id",
						wm_data->index);
					continue;
				}
				out_rsrc->ipcc_out_info[hw_ctxt_id].signal_id =
					ipcc_config->ipcc_signal_id;
				out_rsrc->ipcc_out_info[hw_ctxt_id].queue_addr =
					ipcc_config->ipcc_reg_iova;
				out_rsrc->ipcc_out_info[hw_ctxt_id].hwfence_queue_size =
					ipcc_config->len;
				out_rsrc->ipcc_out_info[hw_ctxt_id].session_cookie =
					ipcc_config->session_cookie;
				rsrc_data->hwfenceinfo_update++;
				config_flag = true;
				CAM_DBG(CAM_ISP, "i %d j %d IFE %u WM %u hw_ctxt_id %d",
					i, j, bus_priv->common_data.core_index,
					wm_data->index, hw_ctxt_id);
				CAM_DBG(CAM_ISP, "ipcc_id %u signal_id %u q_addr 0x%x cookie %x",
					wm_data->wm_ipcc_id,
					out_rsrc->ipcc_out_info[hw_ctxt_id].signal_id,
					out_rsrc->ipcc_out_info[hw_ctxt_id].queue_addr,
					out_rsrc->ipcc_out_info[hw_ctxt_id].session_cookie);
				break;
			}
			if (config_flag == true)
				break;
		}
		rc = 0;
	}
		break;
	case CAM_ISP_HW_CMD_GET_NUM_IPCC_CLIENTS: {
		uint32_t *num_ipcc_clients;

		bus_priv = (struct cam_vfe_bus_ver3_priv  *) priv;
		num_ipcc_clients = (uint32_t *) cmd_args;

		*num_ipcc_clients = bus_priv->num_ipcc_clients;
	}
		break;
	case CAM_ISP_HW_CMD_SET_HWFENCE_MODE:
		rc = cam_vfe_bus_ver3_hwfence_mode_cfg(priv, cmd_args, arg_size);
		break;
	case CAM_ISP_HW_CMD_UPDATE_HWFENCE_INFO:
		rc = cam_vfe_bus_ver3_update_hwfence_info(priv, cmd_args, arg_size);
		break;
	case CAM_ISP_HW_CMD_GET_HWFENCE_DEVICE_INFO:
		rc = cam_vfe_bus_ver3_get_hwfence_device_info(priv, cmd_args, arg_size);
		break;
	case CAM_ISP_HW_CMD_UPDATE_VFE_OUT_RES_DATA:
		rc = cam_vfe_bus_ver3_update_res_vfe_out(priv, cmd_args, arg_size);
		break;
	case CAM_ISP_HW_CMD_UPDATE_VFE_OUT_RES_IRQ_MASK:
		rc = cam_vfe_bus_ver3_enable_irq_vfe_out(priv, cmd_args);
		break;
	case CAM_ISP_HW_CMD_GET_NUM_OUT_RES: {
		uint32_t *max_num_out_res;

		max_num_out_res = (uint32_t *) cmd_args;
		bus_priv = (struct cam_vfe_bus_ver3_priv  *) priv;
		*max_num_out_res = bus_priv->num_out;
		break;
	}
	default:
		CAM_ERR_RATE_LIMIT(CAM_ISP, "VFE:%u Invalid camif process command:%d",
			priv->hw_intf->hw_idx, cmd_type);
		break;
	}

	return rc;
}

static int cam_vfe_ver3_get_comp_id_util(struct cam_vfe_bus_ver3_hw_info *hw_info, uint32_t wm_id)
{
	struct cam_vfe_bus_ver3_reg_offset_bus_client *c_reg;
	uint32_t sub_grp_0 = 0;
	uint32_t sub_grp_1 = 0;
	uint32_t valid_comp_grp_id_mask = 0;
	int i = 0;
	struct cam_wr_bus_hw_query_info_v1 *query_info;

	query_info = (struct cam_wr_bus_hw_query_info_v1 *)hw_info->query_info;

	valid_comp_grp_id_mask = query_info->sub_grp_present;

	while (valid_comp_grp_id_mask) {

		if ((valid_comp_grp_id_mask & 0x1)) {
			sub_grp_0 = query_info->sub_grp_info[i].sub_grp_client_present_0;
			sub_grp_1 = query_info->sub_grp_info[i].sub_grp_client_present_1;
			c_reg = &hw_info->bus_client_reg[wm_id];

			if ((sub_grp_0 & BIT_ULL(wm_id))  ||
				(sub_grp_1 & BIT_ULL(wm_id))) {
				c_reg->comp_group = i;
				CAM_DBG(CAM_ISP, "Comp Grp %u wm_id %u", i, wm_id);
				return 0;
			}
		}

		valid_comp_grp_id_mask >>= 1;
		i++;
	}

	CAM_WARN(CAM_ISP, "Failed to get Comp Grp for wm_id %u, Valid_comp_grp %u",
		wm_id, valid_comp_grp_id_mask);
	return -EINVAL;
}

static int cam_vfe_ver3_populate_pid_info(struct cam_vfe_bus_ver3_hw_info *hw_info,
	uint8_t msf_port, uint32_t client_idx, uint8_t inst, uint32_t num_msf_ports)
{
	struct cam_cpas_msf_port_info   *msf_port_info = NULL;

	msf_port_info = (struct cam_cpas_msf_port_info *)hw_info->msf_info_array;
	CAM_DBG(CAM_ISP, "Client: %u, Core_instance: %u, msf_port: %u", client_idx, inst, msf_port);

	hw_info->bus_client_reg[client_idx].pid_mask |=
		BIT(msf_port_info[(inst * num_msf_ports) + msf_port].init_id);

	return 0;
}

static int cam_vfe_ver3_populate_mid_info(struct cam_vfe_bus_ver3_hw_info *hw_info,
	uint8_t msf_port, uint32_t client_idx, uint8_t inst,
	uint32_t num_msf_ports, bool is_mc_based)
{
	struct cam_wr_bus_hw_query_info_v1       *query_info = NULL;
	struct cam_cpas_msf_port_info            *msf_port_info = NULL;
	uint32_t                                 sid;
	uint32_t                                 sid_0;
	uint32_t                                 sid_1;
	uint32_t                                 mid_idx = 0;

	query_info = (struct cam_wr_bus_hw_query_info_v1 *)hw_info->query_info;
	msf_port_info = (struct cam_cpas_msf_port_info *)hw_info->msf_info_array;

	sid_0 = query_info->client[client_idx].client_sid_0_used;
	sid_1 = query_info->client[client_idx].client_sid_1_used;

	if (!(is_mc_based)) {
		hw_info->bus_client_reg[client_idx].mid[mid_idx] =
				(msf_port_info[inst * num_msf_ports + msf_port].mid_base) + sid_0;

		if (sid_0 != sid_1) {
			hw_info->bus_client_reg[client_idx].mid[mid_idx] |=
				(msf_port_info[(inst * num_msf_ports) + msf_port].mid_base +
				sid_1) << 16;
		}
	} else {
		for_each_set_bit(sid, (unsigned long *)&sid_0, sizeof(sid_0) * 8) {
			hw_info->bus_client_reg[client_idx].mid[mid_idx] =
				msf_port_info[inst * num_msf_ports + msf_port].mid_base + sid;
			mid_idx++;
		}

		if (sid_0 != sid_1) {
			mid_idx = 0;
			for_each_set_bit(sid, (unsigned long *)&sid_1, sizeof(sid_1) * 8) {
				hw_info->bus_client_reg[client_idx].mid[mid_idx] |=
					(msf_port_info[(inst * num_msf_ports) + msf_port].mid_base +
					sid) << 16;
				mid_idx++;
			}
		}
	}

	return 0;
}

/* API to get MSF port for a given client */
static int cam_vfe_ver3_get_msf_port_for_client(struct cam_vfe_bus_ver3_hw_info *hw_info,
	uint32_t client_num, uint8_t *msf_port, uint32_t num_msf_ports)
{
	struct cam_wr_bus_hw_query_info_v1 *query_info;
	uint64_t client_mask;
	int i;

	if ((client_num < 0) || (client_num > CAM_VFE_BUS_VER3_MAX_CLIENTS)) {
		CAM_ERR(CAM_ISP, "Invalid Client Number %d", client_num);
		return -EINVAL;
	}

	query_info = (struct cam_wr_bus_hw_query_info_v1 *)hw_info->query_info;

	for (i = 0; i < num_msf_ports; i++) {
		client_mask = (uint64_t)query_info->msf_info[i].msf_port_client_present_0 |
				((uint64_t)query_info->msf_info[i].msf_port_client_present_1 << 32);

		if (client_mask && (client_mask & BIT_ULL(client_num))) {
			*msf_port = i;
			return 0;
		}
	}

	CAM_ERR(CAM_ISP, "Client Number %d not found in any of the i%d msf_ports.",
		client_num, num_msf_ports);
	return -EINVAL;
}

static int cam_vfe_ver3_client_pid_mid_info(struct cam_hw_soc_info *soc_info,
	struct cam_vfe_bus_ver3_hw_info *hw_info, uint32_t client_idx,
	bool is_mc_based)
{
	struct cam_vfe_soc_private         *soc_private = NULL;
	struct cam_wr_bus_hw_query_info_v1 *query_info;
	uint32_t                           total_ife, total_ife_lite;
	uint32_t                           num_msf_ports;
	uint8_t                            msf_port;
	uint8_t                            inst = 0;
	int                                rc = 0;

	soc_private = soc_info->soc_private;
	if (!soc_private) {
		CAM_ERR(CAM_ISP, "Invalid soc_private");
		return -ENODEV;
	}

	query_info = (struct cam_wr_bus_hw_query_info_v1 *)hw_info->query_info;
	num_msf_ports = query_info->num_msf_ports;

	cam_vfe_get_num_ifes(&total_ife);
	cam_vfe_get_num_ife_lites(&total_ife_lite);

	if (soc_private->is_ife_lite) {
		inst = soc_info->index - total_ife;
		if (inst < 0 || inst > total_ife_lite) {
			CAM_ERR(CAM_ISP,
				"Invalid instance %d for IFE_LITE, total ife %d, total ife_lite %d",
				inst, total_ife, total_ife_lite);
			return -EINVAL;
		}
	} else {
		inst = soc_info->index;
		if (inst < 0 || inst > total_ife) {
			CAM_ERR(CAM_ISP,
				"Invalid instance %d for TFE, total ife %d, total ife_lite %d",
				inst, total_ife, total_ife_lite);
			return -EINVAL;
		}
	}

	rc = cam_vfe_ver3_get_msf_port_for_client(hw_info, client_idx, &msf_port, num_msf_ports);
	if (rc) {
		CAM_ERR(CAM_ISP, "msf_port not found for client %u", client_idx);
		return rc;
	}

	rc = cam_vfe_ver3_populate_pid_info(hw_info, msf_port, client_idx, inst, num_msf_ports);
	if (rc) {
		CAM_ERR(CAM_ISP, "pid population failed for client %u",
			client_idx);
		return rc;
	}

	rc = cam_vfe_ver3_populate_mid_info(hw_info, msf_port, client_idx, inst,
		num_msf_ports, is_mc_based);
	if (rc) {
		CAM_ERR(CAM_ISP, "mid population failed for client %u",
			client_idx);
		return rc;
	}

	return rc;
}

static int cam_vfe_ver3_populate_wm_info(struct cam_hw_soc_info *soc_info,
	struct cam_vfe_bus_ver3_hw_info *hw_info, uint64_t valid_wm_mask,
	uint32_t start_idx)
{
	struct cam_vfe_bus_ver3_reg_offset_bus_client *c_reg;
	uint32_t i = 0;
	struct cam_wr_bus_hw_query_info_v1 *query_info;
	uint32_t client_idx = 0;
	uint32_t max_valid_client_idx = 0;
	struct cam_bus_wr_client *client;
	int rc = 0;

	max_valid_client_idx = fls(valid_wm_mask) + start_idx;

	if (max_valid_client_idx > CAM_VFE_BUS_VER3_MAX_CLIENTS) {
		CAM_ERR(CAM_ISP,
			"Clients not supported, start_idx:%d, valid_wm_mask:%llx max_valid_client_idx:%u",
				start_idx, valid_wm_mask, max_valid_client_idx);
		return -EINVAL;
	}

	query_info = (struct cam_wr_bus_hw_query_info_v1 *)hw_info->query_info;

	while (valid_wm_mask) {

		if ((valid_wm_mask & 0x1)) {
			client_idx = start_idx + i;
			c_reg = &hw_info->bus_client_reg[client_idx];
			client = &query_info->client[client_idx];

			if (client->info.bits.ubwc_en)
				hw_info->ubwc_clients_mask |= BIT_ULL(client_idx);

			if (client->info.bits.early_done_irq_en)
				c_reg->early_done_mask |= BIT_ULL(client_idx);

			if (client->info.bits.client_cfg_num_context > 1)
				c_reg->mc_based = true;

			c_reg->supported_pack_formats = client->linear_format.dword;

			rc = cam_vfe_ver3_get_comp_id_util(hw_info, client_idx);

			if (rc) {
				CAM_ERR(CAM_ISP, "comp_grp population failed for client %u",
					client_idx);
				return rc;
			}

			rc = cam_vfe_ver3_client_pid_mid_info(soc_info, hw_info, client_idx,
				c_reg->mc_based);
			if (rc) {
				CAM_ERR(CAM_ISP, "pid mid population failed for client %u",
					client_idx);
				return rc;
			}
		}
		i++;
		valid_wm_mask >>= 1;
		CAM_DBG(CAM_ISP,
			"wm: %d, ubwc_clients_mask %d, early_done_mask 0x%lx, supported_pack_formats 0x%lx mc_based %d",
			client_idx, hw_info->ubwc_clients_mask, c_reg->early_done_mask,
			c_reg->supported_pack_formats, c_reg->mc_based);
	}

	return rc;
}

static int cam_vfe_ver3_update_hw_info_from_query(struct cam_hw_soc_info *soc_info,
	struct cam_vfe_bus_ver3_hw_info *hw_info)
{
	uint64_t client_present_0 = 0;
	uint64_t client_present_1 = 0;
	struct cam_wr_bus_hw_query_info_v1 *query_info;
	int rc = 0;

	query_info = (struct cam_wr_bus_hw_query_info_v1 *)hw_info->query_info;
	client_present_0 = query_info->client_present_0;
	client_present_1 = query_info->client_present_1;
	/*
	 * Read clients info for 0-31 WMs
	 */
	if (client_present_0) {
		rc = cam_vfe_ver3_populate_wm_info(soc_info, hw_info, client_present_0, 0);
		if (rc) {
			CAM_ERR(CAM_ISP, "Populate client_present_0:%llx failed", client_present_0);
			return rc;
		}
	}
	/*
	 * Read clients info for 32-63 WMs
	 */
	if (client_present_1) {
		rc = cam_vfe_ver3_populate_wm_info(soc_info, hw_info, client_present_1, 32);
		if (rc) {
			CAM_ERR(CAM_ISP, "Populate client_present_1:%llx failed", client_present_1);
			return rc;
		}
	}

	hw_info->num_comp_grp = fls(query_info->sub_grp_present);
	hw_info->valid_wm_mask = (client_present_0) | (client_present_1 << 32);
	CAM_DBG(CAM_ISP,
		"num_comp_grp 0x%x valid_wm_mask 0x%lx comp_grp_mask 0x%x",
		hw_info->num_comp_grp, hw_info->valid_wm_mask,
		query_info->sub_grp_present);
	return 0;
}

int cam_vfe_bus_ver3_query_msf_info(struct cam_hw_soc_info *soc_info,
	void *bus_hw_info)
{
	struct cam_vfe_bus_ver3_hw_info            *hw_info = NULL;
	struct cam_wr_bus_hw_query_info_v1         *query_ptr = NULL;
	struct cam_vfe_soc_private                 *soc_private = NULL;
	struct cam_cpas_msf_port_info              *msf_info_array = NULL;
	int                                        rc = 0;
	uint32_t                                   core_type, num_instances;
	uint32_t                                   niu_type, num_msf_ports;

	hw_info = (struct cam_vfe_bus_ver3_hw_info  *)bus_hw_info;
	query_ptr = (struct cam_wr_bus_hw_query_info_v1 *)hw_info->query_info;
	soc_private = soc_info->soc_private;

	if (soc_private->is_ife_lite)
		core_type = CORE_TYPE_IFE_LITE;
	else
		core_type = CORE_TYPE_TFE;

	rc = cam_cpas_query_num_instances(core_type, &num_instances);
	if (rc) {
		CAM_ERR(CAM_CPAS, "No number of instances found via query for Core type %d",
			core_type);
		return rc;
	}

	niu_type = WR;
	num_msf_ports = query_ptr->num_msf_ports;

	msf_info_array = CAM_MEM_ZALLOC(num_instances * num_msf_ports * sizeof(*msf_info_array),
		GFP_KERNEL);

	if (!msf_info_array) {
		CAM_ERR(CAM_ISP,
		"Memory allocation failed for core_type %u, num_inst %u, num_msf_ports %u, rc %d",
		core_type, num_instances, num_msf_ports, rc);
		return -ENOMEM;
	}

	rc = cam_cpas_query_all_port_info(core_type, niu_type, num_msf_ports,
				num_instances, msf_info_array);
	if (rc) {
		CAM_ERR(CAM_ISP,
		"Read LUT failed for core_type %u, num_inst %u, num_msf_ports %u, rc %d",
		core_type, num_instances, num_msf_ports, rc);
		goto free_mem;
	}

	hw_info->msf_info_array = msf_info_array;
	return 0;

free_mem:
	CAM_MEM_FREE(msf_info_array);
	return rc;
}

int cam_vfe_bus_ver3_read_hw_query(struct cam_hw_soc_info *soc_info,
	void *hw_info)
{
	struct cam_vfe_bus_ver3_query_dmi_reg_info *query_reg;
	void __iomem                               *base =  NULL;
	struct cam_vfe_hw_info                     *vfe_hw_info = hw_info;
	struct cam_vfe_bus_ver3_hw_info            *bus_hw_info = vfe_hw_info->bus_hw_info;
	struct cam_common_lut_info                  lut = {0};
	struct cam_vfe_top_ver4_hw_info            *top_hw_info = vfe_hw_info->top_hw_info;
	struct cam_wr_bus_hw_query_info_v1         *query_ptr;
	struct cam_vfe_soc_private                 *soc_private = NULL;
	int                                         core_type = CORE_TYPE_TFE;
	int                                         rc = 0;

	if (!top_hw_info) {
		CAM_ERR(CAM_ISP, "ERROR: top hardware info is NULL!");
		return -EINVAL;
	}

	bus_hw_info->bus_wr_base = top_hw_info->bus_wr_base;
	base = soc_info->reg_map[VFE_CORE_BASE_IDX].mem_base;
	query_ptr = CAM_MEM_ZALLOC(sizeof(struct cam_wr_bus_hw_query_info_v1), GFP_KERNEL);

	if (!query_ptr) {
		CAM_ERR(CAM_ISP, "Memory allocation failed");
		return -ENOMEM;
	}

	query_reg = bus_hw_info->query_reg;
	lut.type = query_reg->query_sel_val;
	lut.dmi_cfg = query_reg->dmi_cfg;
	lut.dmi_data = query_reg->dmi_data;
	lut.dmi_lut_cfg = query_reg->dmi_lut_cfg;
	rc = cam_common_wr_bus_read_hw_query(base + bus_hw_info->bus_wr_base, &lut, query_ptr);
	if (rc) {
		CAM_ERR(CAM_ISP, "Read LUT failed");
		goto free_mem;
	}

	soc_private  = soc_info->soc_private;

	if (soc_private->is_ife_lite)
		core_type = CORE_TYPE_IFE_LITE;

	cam_cpas_query_override_data(core_type, CAM_CORE_OVERRIDE_GRP_BUS_WR,
		(uint32_t *)query_ptr, sizeof(*query_ptr));

	bus_hw_info->query_info = query_ptr;

	return 0;

free_mem:
	CAM_MEM_FREE(query_ptr);

	return rc;
}

int cam_vfe_bus_ver3_init(
	struct cam_hw_soc_info               *soc_info,
	struct cam_hw_intf                   *hw_intf,
	void                                 *bus_hw_info,
	void                                 *vfe_irq_controller,
	struct cam_vfe_bus                  **vfe_bus)
{
	int i, rc = 0;
	struct cam_vfe_bus_ver3_priv    *bus_priv = NULL;
	struct cam_vfe_bus              *vfe_bus_local;
	struct cam_vfe_bus_ver3_hw_info *ver3_hw_info = bus_hw_info;
	struct cam_vfe_soc_private      *soc_private = NULL;

	CAM_DBG(CAM_ISP, "Enter");

	if (!soc_info || !hw_intf || !bus_hw_info || !vfe_irq_controller) {
		CAM_ERR(CAM_ISP,
			"Inval_prms soc_info:%pK hw_intf:%pK hw_info%pK",
			soc_info, hw_intf, bus_hw_info);
		CAM_ERR(CAM_ISP, "controller: %pK", vfe_irq_controller);
		rc = -EINVAL;
		goto end;
	}

	if (ver3_hw_info->query_info) {
		rc = cam_vfe_ver3_update_hw_info_from_query(soc_info, ver3_hw_info);
		if (rc) {
			CAM_ERR(CAM_ISP, "Populate hw entry from query failed");
			CAM_MEM_FREE(ver3_hw_info->query_info);
			ver3_hw_info->query_info = NULL;
			return rc;
		}
	}

	soc_private = soc_info->soc_private;
	if (!soc_private) {
		CAM_ERR(CAM_ISP, "Invalid soc_private");
		rc = -ENODEV;
		goto end;
	}

	vfe_bus_local = CAM_MEM_ZALLOC(sizeof(struct cam_vfe_bus), GFP_KERNEL);
	if (!vfe_bus_local) {
		CAM_DBG(CAM_ISP, "Failed to alloc for vfe_bus");
		rc = -ENOMEM;
		goto end;
	}

	bus_priv = CAM_MEM_ZALLOC(sizeof(struct cam_vfe_bus_ver3_priv),
		GFP_KERNEL);
	if (!bus_priv) {
		CAM_DBG(CAM_ISP, "Failed to alloc for vfe_bus_priv");
		rc = -ENOMEM;
		goto free_bus_local;
	}
	vfe_bus_local->bus_priv = bus_priv;

	bus_priv->num_client                     = ver3_hw_info->num_client;
	bus_priv->num_out                        = ver3_hw_info->num_out;
	bus_priv->num_comp_grp                   = ver3_hw_info->num_comp_grp;
	bus_priv->top_irq_shift                  = ver3_hw_info->top_irq_shift;
	bus_priv->max_out_res                    = ver3_hw_info->max_out_res;
	bus_priv->num_ipcc_clients               = ver3_hw_info->num_ipcc_clients;
	bus_priv->common_data.num_sec_out        = 0;
	bus_priv->common_data.secure_mode        = CAM_SECURE_MODE_NON_SECURE;
	bus_priv->common_data.core_index         = soc_info->index;
	bus_priv->common_data.mem_base           =
		CAM_SOC_GET_REG_MAP_START(soc_info, VFE_CORE_BASE_IDX);
	bus_priv->common_data.hw_intf            = hw_intf;
	bus_priv->common_data.vfe_irq_controller = vfe_irq_controller;
	bus_priv->common_data.common_reg         = &ver3_hw_info->common_reg;
	bus_priv->common_data.hw_init            = false;

	bus_priv->common_data.is_lite = soc_private->is_ife_lite;
	bus_priv->common_data.support_consumed_addr =
		ver3_hw_info->support_consumed_addr;
	bus_priv->common_data.support_buf_done_with_framehdr =
		ver3_hw_info->support_buf_done_with_framehdr;
	bus_priv->common_data.support_burst_limit =
		ver3_hw_info->support_burst_limit;
	bus_priv->common_data.disable_ubwc_comp = false;
	bus_priv->common_data.supported_irq      = ver3_hw_info->supported_irq;
	bus_priv->common_data.comp_config_needed =
		ver3_hw_info->comp_cfg_needed;
	bus_priv->common_data.init_irq_subscribed = false;
	bus_priv->common_data.disable_mmu_prefetch = false;
	bus_priv->common_data.pack_align_shift =
		ver3_hw_info->pack_align_shift;
	bus_priv->common_data.ipcc_addr_violation_shift = ver3_hw_info->ipcc_addr_violation_shift;
	bus_priv->common_data.ipcc_data_violation_shift = ver3_hw_info->ipcc_data_violation_shift;
	bus_priv->common_data.image_size_violation_shift =
		ver3_hw_info->image_size_violation_shift;
	bus_priv->common_data.ccif_violation_shift = ver3_hw_info->ccif_violation_shift;
	bus_priv->common_data.constraint_violation_shift =
		ver3_hw_info->constraint_violation_shift;
	bus_priv->common_data.max_bw_counter_limit =
		ver3_hw_info->max_bw_counter_limit;
	bus_priv->num_cons_err = ver3_hw_info->num_cons_err;
	bus_priv->constraint_error_list = ver3_hw_info->constraint_error_list;
	bus_priv->ipcc_info.ipcc_en = soc_private->ipcc_info.ipcc_en;
	bus_priv->ipcc_info.ipcc_protocol_id = soc_private->ipcc_info.ipcc_protocol_id;
	bus_priv->ipcc_info.ipcc_dest_client_id = soc_private->ipcc_info.ipcc_dest_client_id;
	bus_priv->ipcc_info.hw_client_ipcc_id = soc_private->ipcc_info.ipcc_client_id;
	bus_priv->common_data.ipcc_client_send_offset = ver3_hw_info->ipcc_client_send_offset;
	bus_priv->common_data.ipcc_protocol_reg_block_size =
		ver3_hw_info->ipcc_protocol_reg_block_size;
	bus_priv->common_data.ipcc_client_reg_block_size =
		ver3_hw_info->ipcc_client_reg_block_size;
	bus_priv->common_data.ipcc_offset_shift = ver3_hw_info->ipcc_offset_shift;
	bus_priv->common_data.fence_entry_size_shift = ver3_hw_info->fence_entry_size_shift;
	bus_priv->common_data.fence_offset_shift = ver3_hw_info->fence_offset_shift;
	bus_priv->common_data.ipcc_dest_client_shift = ver3_hw_info->ipcc_dest_client_shift;
	bus_priv->common_data.ipcc_mode_config_shift = ver3_hw_info->ipcc_mode_config_shift;

	for (i = 0; i < CAM_VFE_BUS_VER3_MAX_SRC_GRPS; i++)
		bus_priv->srcgrp_fencemode_map[i] = -1;

	bus_priv->common_data.soc_info = soc_info;
	bus_priv->common_data.bus_wr_base = ver3_hw_info->bus_wr_base;
	bus_priv->bus_hw_info = ver3_hw_info;

	bus_priv->vfe_out = CAM_MEM_ZALLOC((sizeof(struct cam_isp_resource_node) *
		CAM_VFE_BUS_VER3_VFE_OUT_MAX), GFP_KERNEL);

	if (!bus_priv->vfe_out) {
		CAM_ERR(CAM_ISP, "VFE:%u Failed to alloc for bus out res",
			bus_priv->common_data.core_index);
		rc = -ENOMEM;
		goto free_bus_priv;
	}

	for (i = 0; i < CAM_VFE_BUS_VER3_VFE_OUT_MAX; i++)
		bus_priv->vfe_out_map_outtype[i] = CAM_VFE_BUS_VER3_VFE_OUT_MAX;

	bus_priv->comp_grp = CAM_MEM_ZALLOC((sizeof(struct cam_isp_resource_node) *
		bus_priv->num_comp_grp), GFP_KERNEL);

	if (!bus_priv->comp_grp) {
		CAM_ERR(CAM_ISP, "VFE:%u Failed to alloc for bus comp groups",
			bus_priv->common_data.core_index);
		rc = -ENOMEM;
		goto free_vfe_out;
	}

	for (i = 0; i < CAM_VFE_BUS_VER3_SRC_GRP_MAX; i++)
		bus_priv->common_data.rup_irq_handle[i] = 0;


	mutex_init(&bus_priv->common_data.bus_mutex);

	rc = cam_irq_controller_init(drv_name, bus_priv->common_data.mem_base +
		bus_priv->common_data.bus_wr_base,
		&ver3_hw_info->common_reg.irq_reg_info,
		&bus_priv->common_data.bus_irq_controller);

	if (rc) {
		CAM_ERR(CAM_ISP, "VFE:%u Init bus_irq_controller failed",
			bus_priv->common_data.core_index);
		goto free_comp_grp;
	}

	for (i = 0; i < bus_priv->num_comp_grp; i++) {
		rc = cam_vfe_bus_ver3_init_comp_grp(i, soc_info,
			bus_priv, bus_hw_info,
			&bus_priv->comp_grp[i]);
		if (rc < 0) {
			CAM_ERR(CAM_ISP, "VFE:%u init comp_grp:%d failed rc:%d",
				bus_priv->common_data.core_index, i, rc);
			goto deinit_comp_grp;
		}
	}

	rc = cam_vfe_bus_ver3_init_vfe_out_resource(bus_priv, bus_hw_info);
	if (rc) {
		CAM_ERR(CAM_ISP, "VFE:%u Failed to update outport info",
			bus_priv->common_data.core_index);
		goto deinit_vfe_out;
	}

	spin_lock_init(&bus_priv->common_data.spin_lock);
	INIT_LIST_HEAD(&bus_priv->common_data.free_payload_list);
	for (i = 0; i < CAM_VFE_BUS_VER3_PAYLOAD_MAX; i++) {
		INIT_LIST_HEAD(&bus_priv->common_data.evt_payload[i].list);
		list_add_tail(&bus_priv->common_data.evt_payload[i].list,
			&bus_priv->common_data.free_payload_list);
	}

	vfe_bus_local->hw_ops.reserve      = cam_vfe_bus_ver3_acquire_vfe_out;
	vfe_bus_local->hw_ops.release      = cam_vfe_bus_ver3_release_vfe_out;
	vfe_bus_local->hw_ops.start        = cam_vfe_bus_ver3_start_hw;
	vfe_bus_local->hw_ops.stop         = cam_vfe_bus_ver3_stop_hw;
	vfe_bus_local->hw_ops.init         = cam_vfe_bus_ver3_init_hw;
	vfe_bus_local->hw_ops.deinit       = cam_vfe_bus_ver3_deinit_hw;
	vfe_bus_local->top_half_handler    = NULL;
	vfe_bus_local->bottom_half_handler = NULL;
	vfe_bus_local->hw_ops.process_cmd  = __cam_vfe_bus_ver3_process_cmd;

	*vfe_bus = vfe_bus_local;

	CAM_DBG(CAM_ISP, "Exit, VFE:%u", bus_priv->common_data.core_index);
	return rc;

deinit_vfe_out:
	for (--i; i >= 0; i--)
		cam_vfe_bus_ver3_deinit_vfe_out_resource(&bus_priv->vfe_out[i]);

deinit_comp_grp:
	if (i < 0)
		i = bus_priv->num_comp_grp;
	for (--i; i >= 0; i--)
		cam_vfe_bus_ver3_deinit_comp_grp(&bus_priv->comp_grp[i]);

free_comp_grp:
	CAM_MEM_FREE(bus_priv->comp_grp);

free_vfe_out:
	CAM_MEM_FREE(bus_priv->vfe_out);

free_bus_priv:
	CAM_MEM_FREE(vfe_bus_local->bus_priv);

free_bus_local:
	CAM_MEM_FREE(vfe_bus_local);

end:
	return rc;
}

int cam_vfe_bus_ver3_deinit(
	struct cam_vfe_bus                  **vfe_bus)
{
	int i, rc = 0;
	struct cam_vfe_bus_ver3_priv    *bus_priv = NULL;
	struct cam_vfe_bus              *vfe_bus_local;
	unsigned long                    flags;

	if (!vfe_bus || !*vfe_bus) {
		CAM_ERR(CAM_ISP, "Invalid input");
		return -EINVAL;
	}
	vfe_bus_local = *vfe_bus;

	bus_priv = vfe_bus_local->bus_priv;
	if (!bus_priv) {
		CAM_ERR(CAM_ISP, "bus_priv is NULL");
		rc = -ENODEV;
		goto free_bus_local;
	}

	spin_lock_irqsave(&bus_priv->common_data.spin_lock, flags);
	INIT_LIST_HEAD(&bus_priv->common_data.free_payload_list);
	for (i = 0; i < CAM_VFE_BUS_VER3_PAYLOAD_MAX; i++)
		INIT_LIST_HEAD(&bus_priv->common_data.evt_payload[i].list);
	bus_priv->common_data.hw_init = false;
	bus_priv->common_data.init_irq_subscribed = false;
	spin_unlock_irqrestore(&bus_priv->common_data.spin_lock, flags);

	for (i = 0; i < bus_priv->num_comp_grp; i++) {
		rc = cam_vfe_bus_ver3_deinit_comp_grp(&bus_priv->comp_grp[i]);
		if (rc < 0)
			CAM_ERR(CAM_ISP,
				"VFE:%u deinit comp_grp:%d failed rc:%d",
				bus_priv->common_data.core_index, i, rc);
	}

	for (i = 0; i < bus_priv->num_out; i++) {
		rc = cam_vfe_bus_ver3_deinit_vfe_out_resource(
			&bus_priv->vfe_out[i]);
		if (rc < 0)
			CAM_ERR(CAM_ISP,
				"VFE:%u deinit out_type:0x%X failed rc:%d",
				bus_priv->common_data.core_index, i, rc);
	}

	rc = cam_irq_controller_deinit(
		&bus_priv->common_data.bus_irq_controller);
	if (rc)
		CAM_ERR(CAM_ISP,
			"VFE:%u Deinit BUS IRQ Controller failed rc=%d",
			bus_priv->common_data.core_index, rc);

	CAM_MEM_FREE(bus_priv->comp_grp);
	CAM_MEM_FREE(bus_priv->vfe_out);
	if (bus_priv->bus_hw_info->query_info) {
		CAM_MEM_FREE(bus_priv->bus_hw_info->query_info);
		bus_priv->bus_hw_info->query_info =  NULL;
	}

	mutex_destroy(&bus_priv->common_data.bus_mutex);
	CAM_MEM_FREE(vfe_bus_local->bus_priv);

free_bus_local:
	CAM_MEM_FREE(vfe_bus_local);

	*vfe_bus = NULL;

	return rc;
}
