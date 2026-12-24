/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (c) 2020-2021, The Linux Foundation. All rights reserved.
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 */

#ifndef _CAM_SFE_CORE_H_
#define _CAM_SFE_CORE_H_

#include <linux/spinlock_types.h>
#include "cam_hw_intf.h"
#include "cam_sfe_hw_intf.h"
#include "cam_sfe_bus.h"
#include "cam_sfe_top.h"
#include "cam_common_rd_bus.h"

#define CAM_SFE_EVT_MAX                        256

struct cam_sfe_hw_info {
	struct cam_irq_controller_reg_info *irq_reg_info;
	void                               *top_hw_info;
	void                               *bus_rd_hw_info;
	void                               *bus_wr_hw_info;
	uint32_t                            top_version;
	uint32_t                            bus_wr_version;
	uint32_t                            bus_rd_version;
	uint32_t                            bus_rd_top_irq_shift;
	/*
	 * use_common_bus: probe-time selector for both RD and WR paths
	 *
	 * false (default) -> legacy cam_sfe_bus_rd / cam_sfe_bus_wr path
	 * true            -> common bus adapter path for both directions
	 */
	bool                                use_common_bus;
};

#define CAM_SFE_CMN_BUS_RD_CTX_MAX     6

/**
 * struct cam_sfe_cmn_bus_rd_ctx - per-ISP-context state for the common
 *   bus RD path.  One entry per distinct acq->priv that reserves on
 *   this SFE instance.
 *
 * @ctx_hdl:       bus context handle from cam_common_rd_bus_top_acquire()
 * @priv:          ISP context pointer (acq->priv) used as lookup key
 * @event_cb:      hw_mgr error callback for this context
 * @acquire_count: number of RD ports reserved under this context
 */
struct cam_sfe_cmn_bus_rd_ctx {
	uint32_t                        *ctx_hdl;
	void                            *priv;
	cam_hw_mgr_event_cb_func         event_cb;
	uint32_t                         acquire_count;
};

/**
 * struct cam_sfe_cmn_bus_rd_res_priv - per-resource private data for the
 *   common bus RD path (use_common_bus == true).
 *
 * @csl_res:   CSL port ID (e.g. CAM_ISP_SFE_IN_RD_0)
 * @ctx:       pointer to owning cam_sfe_cmn_bus_rd_ctx entry
 */
struct cam_sfe_cmn_bus_rd_res_priv {
	uint32_t                         csl_res;
	struct cam_sfe_cmn_bus_rd_ctx   *ctx;
};

/**
 * struct cam_sfe_hw_core_info - Per-SFE-instance runtime state
 *
 * @sfe_hw_info:                    Compile-time HW descriptor
 * @sfe_top:                        SFE top sub-block
 * @sfe_bus_wr:                     Legacy bus WR sub-block
 * @sfe_bus_rd:                     Legacy bus RD sub-block (use_common_bus == false)
 * @sfe_cmn_bus_rd_hdl:             Common bus handle from cam_common_rd_bus_init()
 * @sfe_cmn_bus_rd_ctx:             Per-ISP-context state array for common bus RD
 * @sfe_cmn_bus_rd_th:              Top-half handler cached at init time
 * @sfe_cmn_bus_rd_bh:              Bottom-half handler cached at init time
 * @sfe_irq_controller:             IRQ controller instance
 * @worker_ctx:                     Workqueue context for bottom-half scheduling
 * @hw_intf:                        HW interface stored at probe time
 * @sfe_cmn_bus_rd_num_active:      Total reserved RD ports across all contexts
 * @sfe_cmn_bus_rd_irq_hdl:         IRQ subscription handle
 * @sfe_cmn_bus_rd_streaming_count: Streaming RD resources; IRQ subscribed on
 *                                  0->1, unsubscribed on 1->0
 * @sfe_cmn_bus_rd_irq_subscribed:  Whether IRQ is currently subscribed
 */
struct cam_sfe_hw_core_info {
	struct cam_sfe_hw_info             *sfe_hw_info;
	struct cam_sfe_top                 *sfe_top;
	struct cam_sfe_bus                 *sfe_bus_wr;
	struct cam_sfe_bus                 *sfe_bus_rd;
	uint32_t                           *sfe_cmn_bus_rd_hdl;
	struct cam_sfe_cmn_bus_rd_ctx       sfe_cmn_bus_rd_ctx[CAM_SFE_CMN_BUS_RD_CTX_MAX];
	CAM_COMMON_RD_BUS_TOP_HALF          sfe_cmn_bus_rd_th;
	CAM_COMMON_RD_BUS_BOTTOM_HALF       sfe_cmn_bus_rd_bh;
	void                               *sfe_irq_controller;
	void                               *worker_ctx;
	struct cam_hw_intf                 *hw_intf;
	uint32_t                            sfe_cmn_bus_rd_num_active;
	int                                 sfe_cmn_bus_rd_irq_hdl;
	uint32_t                            sfe_cmn_bus_rd_streaming_count;
	bool                                sfe_cmn_bus_rd_irq_subscribed;
};

/*
 * Debug config to enable interrupts and debug features
 */
#define SFE_DEBUG_ENABLE_SOF_EOF_IRQ              BIT(0)
#define SFE_DEBUG_ENABLE_SENSOR_DIAG_INFO         BIT(1)
#define SFE_DEBUG_ENABLE_FRAME_COUNTER            BIT(2)
#define SFE_DEBUG_ENABLE_RD_DONE_IRQ              BIT(3)
#define SFE_DEBUG_DISABLE_MMU_PREFETCH            BIT(4)
#define SFE_DEBUG_ENABLE_TESTBUS1                 BIT(8)
#define SFE_DEBUG_ENABLE_TESTBUS2                 BIT(9)

/* Reserve 4 bits for future test-busses in debug config */
#define SFE_DEBUG_ENABLE_TESTBUS_RESERVED1        BIT(10)
#define SFE_DEBUG_ENABLE_TESTBUS_RESERVED2        BIT(11)
#define SFE_DEBUG_ENABLE_TESTBUS_RESERVED3        BIT(12)
#define SFE_DEBUG_ENABLE_TESTBUS_RESERVED4        BIT(13)

/**
 * cam_sfe_bus_wr_supported() - true if a bus WR path is present on this SFE
 *   instance, regardless of whether it uses the legacy or common bus driver.
 *
 * @core_info: pointer to struct cam_sfe_hw_core_info
 */
static inline bool cam_sfe_bus_wr_supported(
	const struct cam_sfe_hw_core_info *core_info)
{
	/*
	 * Today WR always uses the legacy cam_sfe_bus path, so the presence
	 * of sfe_bus_wr is the authoritative signal.  When WR migrates to the
	 * common bus driver this function is the single place to update.
	 */
	return core_info->sfe_bus_wr != NULL;
}

/**
 * cam_sfe_bus_rd_supported() - true if a bus RD path is present on this SFE
 *   instance, regardless of whether it uses the legacy or common bus driver.
 *
 * @core_info: pointer to struct cam_sfe_hw_core_info
 */
static inline bool cam_sfe_bus_rd_supported(
	const struct cam_sfe_hw_core_info *core_info)
{
	if (core_info->sfe_hw_info->use_common_bus)
		return core_info->sfe_cmn_bus_rd_hdl != NULL;

	return core_info->sfe_bus_rd != NULL;
}

int cam_sfe_get_hw_caps(void *device_priv,
	void *get_hw_cap_args, uint32_t arg_size);
int cam_sfe_reset(void *device_priv,
	void *reset_core_args, uint32_t arg_size);
int cam_sfe_read(void *device_priv,
	void *read_args, uint32_t arg_size);
int cam_sfe_write(void *device_priv,
	void *write_args, uint32_t arg_size);
int cam_sfe_init_hw(void *device_priv,
	void *init_hw_args, uint32_t arg_size);
int cam_sfe_deinit_hw(void *hw_priv,
	void *deinit_hw_args, uint32_t arg_size);
int cam_sfe_reserve(void *device_priv,
	void *reserve_args, uint32_t arg_size);
int cam_sfe_release(void *device_priv,
	void *reserve_args, uint32_t arg_size);
int cam_sfe_start(void *device_priv,
	void *start_args, uint32_t arg_size);
int cam_sfe_stop(void *device_priv,
	void *stop_args, uint32_t arg_size);
int cam_sfe_process_cmd(void *device_priv, uint32_t cmd_type,
	void *cmd_args, uint32_t arg_size);
int cam_sfe_test_irq_line(void *hw_priv);

irqreturn_t cam_sfe_irq(int irq_num, void *data);

int cam_sfe_core_init(struct cam_sfe_hw_core_info *core_info,
	struct cam_hw_soc_info             *soc_info,
	struct cam_hw_intf                 *hw_intf,
	struct cam_sfe_hw_info             *sfe_hw_info);

int cam_sfe_core_deinit(struct cam_sfe_hw_core_info *core_info,
	struct cam_sfe_hw_info             *sfe_hw_info);

#endif /* _CAM_SFE_CORE_H_ */
