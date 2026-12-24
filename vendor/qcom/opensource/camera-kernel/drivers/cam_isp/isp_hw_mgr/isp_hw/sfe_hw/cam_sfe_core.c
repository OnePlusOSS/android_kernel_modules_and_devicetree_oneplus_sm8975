// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (c) 2020-2021, The Linux Foundation. All rights reserved.
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 */

#include <linux/slab.h>
#include <linux/list.h>
#include "cam_sfe_hw_intf.h"
#include "cam_sfe_soc.h"
#include "cam_sfe_core.h"
#include "cam_debug_util.h"
#include "cam_common_rd_bus.h"
#include "cam_irq_controller.h"
#include "cam_mem_mgr_api.h"
#include "cam_sfe_bus_rd.h"

static const char drv_name[] = "sfe";

/* ================================================================== */
/* Common bus RD — thin helpers that invoke cam_common_rd_bus_* APIs  */
/*                                                                    */
/* Called only when sfe_hw_info->use_common_bus == true.           */
/* No register-level logic lives here; all bus work is done inside    */
/* the common bus driver.                                             */
/* ================================================================== */

/* IRQ top-half: forward to the common bus top-half handler */
static int cam_sfe_cmn_bus_rd_irq_top_half(uint32_t evt_id,
	struct cam_irq_th_payload *th_payload)
{
	struct cam_sfe_hw_core_info *core_info = th_payload->handler_priv;
	void *payload = NULL;
	int rc;

	rc = core_info->sfe_cmn_bus_rd_th(core_info->sfe_cmn_bus_rd_hdl, &payload);
	th_payload->evt_payload_priv = payload;
	return (rc == -EAGAIN) ? rc : 0;
}

/* IRQ bottom-half: forward to the common bus bottom-half handler */
static int cam_sfe_cmn_bus_rd_irq_bottom_half(void *handler_priv,
	void *evt_payload_priv)
{
	struct cam_sfe_hw_core_info        *core_info = handler_priv;
	struct cam_isp_hw_event_info        evt_info = {0};
	struct cam_isp_hw_error_event_info  err_evt_info = {0};
	struct cam_common_rd_bus_irq_status irq_info = {0};
	struct cam_sfe_cmn_bus_rd_ctx      *bus_ctx;
	int rc, i;

	rc = core_info->sfe_cmn_bus_rd_bh(core_info->sfe_cmn_bus_rd_hdl,
		evt_payload_priv, &irq_info);
	if (!irq_info.error_type)
		return rc;

	CAM_ERR(CAM_SFE, "SFE:%u bus RD error: type=0x%x",
		core_info->hw_intf->hw_idx, irq_info.error_type);

	evt_info.hw_type  = CAM_ISP_HW_TYPE_SFE;
	evt_info.hw_idx   = core_info->hw_intf->hw_idx;
	evt_info.res_type = CAM_ISP_RESOURCE_SFE_RD;
	err_evt_info.err_type = CAM_SFE_IRQ_STATUS_VIOLATION;
	evt_info.event_data = (void *)&err_evt_info;

	for (i = 0; i < CAM_SFE_CMN_BUS_RD_CTX_MAX; i++) {
		bus_ctx = &core_info->sfe_cmn_bus_rd_ctx[i];
		if (bus_ctx->event_cb)
			bus_ctx->event_cb(bus_ctx->priv,
				CAM_ISP_HW_EVENT_ERROR, (void *)&evt_info);
	}

	return rc;
}

/*
 * cam_sfe_cmn_bus_rd_reserve() - Allocate a resource node, acquire a context
 * and resource via cam_common_rd_bus_top_acquire() and
 * cam_common_rd_bus_acquire(). The node is freed in release().
 */
static struct cam_sfe_cmn_bus_rd_ctx *cam_sfe_cmn_bus_rd_get_ctx(
	struct cam_sfe_hw_core_info *core_info, void *priv)
{
	int i;

	for (i = 0; i < CAM_SFE_CMN_BUS_RD_CTX_MAX; i++) {
		if (core_info->sfe_cmn_bus_rd_ctx[i].priv == priv)
			return &core_info->sfe_cmn_bus_rd_ctx[i];
	}

	return NULL;
}

static int cam_sfe_cmn_bus_rd_reserve(struct cam_sfe_hw_core_info *core_info,
	struct cam_hw_intf *hw_intf, struct cam_sfe_acquire_args *acq)
{
	struct cam_sfe_hw_sfe_bus_rd_acquire_args *rd_acq = &acq->sfe_rd;
	struct cam_sfe_cmn_bus_rd_ctx      *bus_ctx;
	struct cam_common_rd_bus_acquire    common_acq;
	struct cam_isp_resource_node       *rsrc_node;
	struct cam_sfe_cmn_bus_rd_res_priv *res_priv;
	int i, rc;

	rsrc_node = CAM_MEM_ZALLOC(sizeof(*rsrc_node), GFP_KERNEL);
	if (!rsrc_node)
		return -ENOMEM;

	res_priv = CAM_MEM_ZALLOC(sizeof(*res_priv), GFP_KERNEL);
	if (!res_priv) {
		CAM_MEM_FREE(rsrc_node);
		return -ENOMEM;
	}

	/* Find or create a bus context for this ISP context (acq->priv) */
	bus_ctx = cam_sfe_cmn_bus_rd_get_ctx(core_info, acq->priv);
	if (!bus_ctx) {
		/* Allocate a free slot */
		for (i = 0; i < CAM_SFE_CMN_BUS_RD_CTX_MAX; i++) {
			if (!core_info->sfe_cmn_bus_rd_ctx[i].priv) {
				bus_ctx = &core_info->sfe_cmn_bus_rd_ctx[i];
				break;
			}
		}

		if (!bus_ctx) {
			CAM_ERR(CAM_SFE,
				"SFE:%u no free bus RD ctx slot (max=%u)",
				core_info->hw_intf->hw_idx,
				CAM_SFE_CMN_BUS_RD_CTX_MAX);
			rc = -ENOMEM;
			goto free_alloc;
		}

		bus_ctx->ctx_hdl = cam_common_rd_bus_top_acquire(
			core_info->sfe_cmn_bus_rd_hdl,
			(uint32_t)(uintptr_t)acq->priv);
		if (!bus_ctx->ctx_hdl) {
			CAM_ERR(CAM_SFE,
				"SFE:%u top_acquire failed for res_id=0x%x",
				core_info->hw_intf->hw_idx, rd_acq->res_id);
			memset(bus_ctx, 0, sizeof(*bus_ctx));
			rc = -ENOMEM;
			goto free_alloc;
		}
		bus_ctx->priv     = acq->priv;
		bus_ctx->event_cb = acq->event_cb;
	}

	/* Acquire the RD port within this SFE stream's bus context */
	common_acq.csl_res = rd_acq->res_id;
	common_acq.format  = rd_acq->unpacker_fmt;
	rc = cam_common_rd_bus_acquire(bus_ctx->ctx_hdl, &common_acq);
	if (rc) {
		CAM_ERR(CAM_SFE,
			"SFE:%u acquire failed for res_id=0x%x rc=%d",
			core_info->hw_intf->hw_idx, rd_acq->res_id, rc);
		if (bus_ctx->acquire_count == 0) {
			cam_common_rd_bus_top_release(bus_ctx->ctx_hdl);
			memset(bus_ctx, 0, sizeof(*bus_ctx));
		}
		goto free_alloc;
	}

	bus_ctx->acquire_count++;
	core_info->sfe_cmn_bus_rd_num_active++;

	res_priv->csl_res = rd_acq->res_id;
	res_priv->ctx     = bus_ctx;

	rsrc_node->res_id     = rd_acq->res_id;
	rsrc_node->res_type   = CAM_ISP_RESOURCE_SFE_RD;
	rsrc_node->res_state  = CAM_ISP_RESOURCE_STATE_RESERVED;
	rsrc_node->res_priv   = res_priv;
	rsrc_node->hw_intf    = hw_intf;
	rsrc_node->worker_ctx = acq->worker_ctx;
	rsrc_node->cdm_ops    = rd_acq->cdm_ops;
	INIT_LIST_HEAD(&rsrc_node->list);

	rd_acq->rsrc_node = rsrc_node;

	CAM_DBG(CAM_SFE, "SFE:%u reserved RD res_id=0x%x (acquire_count=%u)",
		core_info->hw_intf->hw_idx, rd_acq->res_id,
		core_info->sfe_cmn_bus_rd_num_active);
	return 0;

free_alloc:
	CAM_MEM_FREE(res_priv);
	CAM_MEM_FREE(rsrc_node);
	return rc;
}

/*
 * cam_sfe_cmn_bus_rd_release() - Release resource via
 * cam_common_rd_bus_release() and cam_common_rd_bus_top_release(),
 * then free the dynamically allocated node and priv.
 */
static int cam_sfe_cmn_bus_rd_release(struct cam_sfe_hw_core_info *core_info,
	struct cam_isp_resource_node *rsrc_node)
{
	struct cam_sfe_cmn_bus_rd_res_priv *res_priv = rsrc_node->res_priv;
	struct cam_sfe_cmn_bus_rd_ctx      *bus_ctx  = res_priv->ctx;
	int rc;

	rc = cam_common_rd_bus_release(bus_ctx->ctx_hdl, res_priv->csl_res);
	if (rc) {
		CAM_ERR(CAM_SFE,
			"SFE:%u bus release failed for res=0x%x rc=%d",
			core_info->hw_intf->hw_idx, res_priv->csl_res, rc);
		goto free_alloc;
	}

	if (bus_ctx->acquire_count > 0)
		bus_ctx->acquire_count--;

	if (core_info->sfe_cmn_bus_rd_num_active > 0)
		core_info->sfe_cmn_bus_rd_num_active--;

	/*
	 * Last port for this context: drop the bus context.
	 */
	if (bus_ctx->acquire_count == 0 && bus_ctx->ctx_hdl) {
		CAM_DBG(CAM_SFE, "SFE:%u bus RD ctx released",
			core_info->hw_intf->hw_idx);
		cam_common_rd_bus_top_release(bus_ctx->ctx_hdl);
		memset(bus_ctx, 0, sizeof(*bus_ctx));
	}

free_alloc:
	CAM_MEM_FREE(res_priv);
	CAM_MEM_FREE(rsrc_node);
	return rc;
}

/*
 * cam_sfe_cmn_bus_rd_start() - Subscribe the SFE top-level IRQ on the
 * first streaming resource (streaming_count 0->1).
 */
static int cam_sfe_cmn_bus_rd_start(struct cam_sfe_hw_core_info *core_info,
	struct cam_isp_resource_node *rsrc_node)
{
	uint32_t top_irq_mask[CAM_SFE_IRQ_REGISTERS_MAX] = {0};

	if (rsrc_node->res_state != CAM_ISP_RESOURCE_STATE_RESERVED) {
		CAM_ERR(CAM_SFE,
			"SFE:%u start: invalid state %d for res_id=0x%x",
			core_info->hw_intf->hw_idx,
			rsrc_node->res_state, rsrc_node->res_id);
		return -EACCES;
	}

	if (!core_info->sfe_cmn_bus_rd_irq_subscribed) {
		top_irq_mask[0] =
			BIT(core_info->sfe_hw_info->bus_rd_top_irq_shift);

		core_info->sfe_cmn_bus_rd_irq_hdl =
			cam_irq_controller_subscribe_irq(
				core_info->sfe_irq_controller,
				CAM_IRQ_PRIORITY_0,
				top_irq_mask,
				core_info,
				cam_sfe_cmn_bus_rd_irq_top_half,
				cam_sfe_cmn_bus_rd_irq_bottom_half,
				rsrc_node->worker_ctx,
				"cam_sfe_cmn_bus_rd",
				CAM_IRQ_EVT_GROUP_0);
		if (core_info->sfe_cmn_bus_rd_irq_hdl < 1) {
			CAM_ERR(CAM_SFE,
				"SFE:%u failed to subscribe bus RD IRQ",
				core_info->hw_intf->hw_idx);
			core_info->sfe_cmn_bus_rd_irq_hdl = 0;
			return -EFAULT;
		}
		core_info->sfe_cmn_bus_rd_irq_subscribed = true;
	}

	core_info->sfe_cmn_bus_rd_streaming_count++;
	rsrc_node->res_state = CAM_ISP_RESOURCE_STATE_STREAMING;
	return 0;
}

/*
 * cam_sfe_cmn_bus_rd_stop() - Decrement streaming count; unsubscribe IRQ
 * when the last streaming resource stops (count reaches 0).
 */
static int cam_sfe_cmn_bus_rd_stop(struct cam_sfe_hw_core_info *core_info,
	struct cam_isp_resource_node *rsrc_node)
{
	int rc = 0;

	if (rsrc_node->res_state == CAM_ISP_RESOURCE_STATE_AVAILABLE ||
		rsrc_node->res_state == CAM_ISP_RESOURCE_STATE_RESERVED)
		return 0;

	rsrc_node->res_state = CAM_ISP_RESOURCE_STATE_RESERVED;

	if (core_info->sfe_cmn_bus_rd_streaming_count > 0)
		core_info->sfe_cmn_bus_rd_streaming_count--;

	if (core_info->sfe_cmn_bus_rd_irq_subscribed &&
		core_info->sfe_cmn_bus_rd_streaming_count == 0) {
		rc = cam_irq_controller_unsubscribe_irq(
			core_info->sfe_irq_controller,
			core_info->sfe_cmn_bus_rd_irq_hdl);
		core_info->sfe_cmn_bus_rd_irq_hdl        = 0;
		core_info->sfe_cmn_bus_rd_irq_subscribed = false;
	}
	return rc;
}

/*
 * cam_sfe_cmn_bus_rd_process_cmd() - Dispatch each ISP HW command to
 * the appropriate cam_common_rd_bus_* API.
 */
static int cam_sfe_cmn_bus_rd_process_cmd(
	struct cam_sfe_hw_core_info *core_info,
	uint32_t cmd_type, void *cmd_args, uint32_t arg_size)
{
	struct cam_common_rd_bus_hw_info   *hw_info =
		core_info->sfe_hw_info->bus_rd_hw_info;
	struct cam_isp_hw_get_cmd_update   *update;
	struct cam_sfe_cmn_bus_rd_res_priv *res_priv;
	int rc = 0;

	switch (cmd_type) {

	/*
	 * GET_BUF_UPDATE_RM: ask the common bus to build the CDM BL
	 * for the current frame's image address.
	 */
	case CAM_ISP_HW_CMD_GET_BUF_UPDATE_RM: {
		struct cam_common_rd_bus_bl_update bl_update = {0};
		int i;

		update   = cmd_args;
		res_priv = update->res->res_priv;

		if (update->rm_update->num_buf < 1) {
			CAM_ERR(CAM_SFE, "No image buffers in rm_update");
			return -EINVAL;
		}

		bl_update.csl_res    = res_priv->csl_res;
		bl_update.num_planes = update->rm_update->num_buf;
		for (i = 0; i < update->rm_update->num_buf; i++) {
			bl_update.plane_io[i].valid_addr_mask =
				BIT(CAM_COMMON_RD_BUS_IMAGE_ADDR);
			bl_update.plane_io[i].image_addr =
				update->rm_update->image_buf[i];
		}
		bl_update.cpu_addr       = update->cmd.cmd_buf_addr;
		bl_update.remaining_size = update->cmd.size;
		bl_update.cdm_ops        = update->res->cdm_ops;

		rc = cam_common_rd_bus_get_bl_update(
			res_priv->ctx->ctx_hdl, &bl_update);
		if (!rc)
			update->cmd.used_bytes = bl_update.size;
		break;
	}

	/*
	 * FE_UPDATE_BUS_RD: pass the frame-engine config blob to the
	 * common bus so it can store width/height/stride/format
	 * internally for use in the next get_bl_update() call.
	 */
	case CAM_ISP_HW_CMD_BUF_UPDATE_RM: {
		struct cam_common_rd_bus_config config = {0};

		update   = cmd_args;
		res_priv = update->res->res_priv;

		config.config_blob =
			(struct cam_common_bus_rd_blob_config *)update->data;
		rc = cam_common_rd_bus_config_update(
			res_priv->ctx->ctx_hdl, &config);
		break;
	}

	/*
	 * RM_ENABLE_DISABLE: build a CDM command buffer that disables all
	 * read masters.  Called by cam_ife_hw_mgr before re-programming the
	 * bus so that stale client enables are cleared prior to the new
	 * stream configuration being applied.
	 */
	case CAM_ISP_HW_CMD_RM_ENABLE_DISABLE: {
		struct cam_isp_hw_get_cmd_update    *cmd_update = cmd_args;
		struct cam_sfe_cmn_bus_rd_res_priv  *res_priv   = cmd_update->res->res_priv;
		struct cam_common_rd_bus_go_cmd      disable_cmd = {0};

		disable_cmd.cpu_addr       = cmd_update->cmd.cmd_buf_addr;
		disable_cmd.remaining_size = cmd_update->cmd.size;
		disable_cmd.cdm_ops        = cmd_update->res->cdm_ops;

		rc = cam_common_rd_bus_disable_all_rm(
			res_priv->ctx->ctx_hdl, &disable_cmd);
		if (!rc)
			cmd_update->cmd.used_bytes = disable_cmd.size * 4;
		break;
	}

	/*
	 * DUMP_BUS_INFO: not applicable here — the common bus handles
	 * debug internally; the bus-WR path already covers the SFE-level
	 * dump in cam_sfe_process_cmd().
	 */
	case CAM_ISP_HW_CMD_DUMP_BUS_INFO:
		break;

	case CAM_ISP_HW_CMD_GET_RES_FOR_MID: {
		struct cam_isp_hw_get_cmd_update  *cmd     = cmd_args;
		struct cam_isp_hw_get_res_for_mid *get_res = cmd->data;

		rc = cam_common_rd_bus_get_res_for_mid(hw_info,
			get_res->mid, &get_res->out_res_id);
		break;
	}

	default:
		CAM_DBG(CAM_SFE,
			"SFE:%u common bus RD: unhandled cmd_type=%u",
			core_info->hw_intf->hw_idx, cmd_type);
		rc = -EINVAL;
		break;
	}
	return rc;
}

/*
 * cam_sfe_cmn_bus_rd_core_init() - Probe-time init for the common bus RD
 * path. Calls cam_common_rd_bus_init() with the instance hw_base and hw_idx.
 * Resource nodes are allocated dynamically at reserve time.
 */
static int cam_sfe_cmn_bus_rd_core_init(
	struct cam_sfe_hw_core_info *core_info,
	struct cam_hw_soc_info      *soc_info,
	struct cam_hw_intf          *hw_intf,
	struct cam_sfe_hw_info      *sfe_hw_info)
{
	struct cam_common_rd_bus_hw_info *hw_info = sfe_hw_info->bus_rd_hw_info;

	/* Initialise the common bus and obtain the bus-level handle */
	core_info->sfe_cmn_bus_rd_hdl = cam_common_rd_bus_init(hw_info,
		CAM_SOC_GET_REG_MAP_START(soc_info, SFE_CORE_BASE_IDX),
		soc_info->index);
	if (!core_info->sfe_cmn_bus_rd_hdl) {
		CAM_ERR(CAM_SFE, "SFE:%u cam_common_rd_bus_init failed",
			soc_info->index);
		return -ENOMEM;
	}

	cam_common_rd_bus_get_handlers(core_info->sfe_cmn_bus_rd_hdl,
		&core_info->sfe_cmn_bus_rd_th,
		&core_info->sfe_cmn_bus_rd_bh);

	core_info->sfe_cmn_bus_rd_irq_hdl          = 0;
	core_info->sfe_cmn_bus_rd_irq_subscribed   = false;
	core_info->sfe_cmn_bus_rd_streaming_count  = 0;

	CAM_DBG(CAM_SFE, "SFE:%u common bus RD init done", soc_info->index);
	return 0;
}

/*
 * cam_sfe_cmn_bus_rd_core_deinit() - Probe-time deinit for the common bus RD
 * path. Unsubscribes IRQ (if still active) and calls cam_common_rd_bus_deinit.
 */
static int cam_sfe_cmn_bus_rd_core_deinit(
	struct cam_sfe_hw_core_info *core_info)
{
	int rc;

	if (core_info->sfe_cmn_bus_rd_irq_subscribed) {
		cam_irq_controller_unsubscribe_irq(
			core_info->sfe_irq_controller,
			core_info->sfe_cmn_bus_rd_irq_hdl);
		core_info->sfe_cmn_bus_rd_irq_hdl        = 0;
		core_info->sfe_cmn_bus_rd_irq_subscribed = false;
	}

	rc = cam_common_rd_bus_deinit(core_info->sfe_cmn_bus_rd_hdl);
	if (rc)
		CAM_ERR(CAM_SFE, "cam_common_rd_bus_deinit failed rc=%d", rc);

	core_info->sfe_cmn_bus_rd_hdl = NULL;
	return rc;
}

/* ================================================================== */
/* End of common bus RD helpers                                       */
/* ================================================================== */

int cam_sfe_get_hw_caps(void *device_priv,
	void *get_hw_cap_args, uint32_t arg_size)
{
	return -EPERM;
}

int cam_sfe_reset(void *device_priv,
	void *reset_core_args, uint32_t arg_size)
{
	return -EPERM;
}

int cam_sfe_read(void *device_priv,
	void *read_args, uint32_t arg_size)
{
	return -EPERM;
}

int cam_sfe_write(void *device_priv,
	void *write_args, uint32_t arg_size)
{
	return -EPERM;
}

int cam_sfe_init_hw(void *hw_priv, void *init_hw_args, uint32_t arg_size)
{
	struct cam_hw_info          *sfe_hw    = hw_priv;
	struct cam_hw_soc_info      *soc_info  = NULL;
	struct cam_sfe_hw_core_info *core_info = NULL;
	int rc = 0;

	if (!hw_priv) {
		CAM_ERR(CAM_SFE, "Invalid arguments");
		return -EINVAL;
	}

	mutex_lock(&sfe_hw->hw_mutex);
	sfe_hw->open_count++;
	if (sfe_hw->open_count > 1) {
		mutex_unlock(&sfe_hw->hw_mutex);
		CAM_DBG(CAM_SFE, "SFE has already been initialized cnt: %d",
			sfe_hw->open_count);
		return 0;
	}
	mutex_unlock(&sfe_hw->hw_mutex);

	soc_info  = &sfe_hw->soc_info;
	core_info = (struct cam_sfe_hw_core_info *)sfe_hw->core_info;

	rc = cam_sfe_enable_soc_resources(soc_info);
	if (rc) {
		CAM_ERR(CAM_SFE, "Enable SOC failed");
		rc = -EFAULT;
		goto deinit_hw;
	}

	CAM_DBG(CAM_SFE, "SFE SOC resource enabled");

	if (core_info->sfe_top->hw_ops.init) {
		rc = core_info->sfe_top->hw_ops.init(
			core_info->sfe_top->top_priv, NULL, 0);
		if (rc) {
			CAM_ERR(CAM_SFE, "Top init failed rc=%d", rc);
			goto deinit_hw;
		}
	}

	if (core_info->sfe_bus_wr && core_info->sfe_bus_wr->hw_ops.init) {
		rc = core_info->sfe_bus_wr->hw_ops.init(
			core_info->sfe_bus_wr->bus_priv, NULL, 0);
		if (rc) {
			CAM_ERR(CAM_SFE, "Bus WR init failed rc=%d", rc);
			goto deinit_hw;
		}
	}

	/* Bus RD init: common bus or legacy path */
	if (core_info->sfe_hw_info->use_common_bus) {
		rc = cam_common_bus_rd_init_hw(
			core_info->sfe_cmn_bus_rd_hdl);
		if (rc) {
			CAM_ERR(CAM_SFE,
				"Common bus RD init HW failed rc=%d", rc);
			goto deinit_hw;
		}
	} else if (core_info->sfe_bus_rd->hw_ops.init) {
		rc = core_info->sfe_bus_rd->hw_ops.init(
			core_info->sfe_bus_rd->bus_priv, NULL, 0);
		if (rc) {
			CAM_ERR(CAM_SFE, "Bus RD init failed rc=%d", rc);
			goto deinit_hw;
		}
	}

	sfe_hw->hw_state = CAM_HW_STATE_POWER_UP;
	return rc;

deinit_hw:
	cam_sfe_deinit_hw(hw_priv, NULL, 0);
	return rc;
}

int cam_sfe_deinit_hw(void *hw_priv, void *deinit_hw_args, uint32_t arg_size)
{
	struct cam_hw_info          *sfe_hw    = hw_priv;
	struct cam_hw_soc_info      *soc_info  = NULL;
	struct cam_sfe_hw_core_info *core_info = NULL;
	int rc = 0;

	if (!hw_priv) {
		CAM_ERR(CAM_SFE, "Invalid arguments");
		return -EINVAL;
	}

	mutex_lock(&sfe_hw->hw_mutex);
	if (!sfe_hw->open_count) {
		mutex_unlock(&sfe_hw->hw_mutex);
		CAM_ERR(CAM_SFE, "Unbalanced deinit");
		return -EFAULT;
	}
	sfe_hw->open_count--;
	if (sfe_hw->open_count) {
		mutex_unlock(&sfe_hw->hw_mutex);
		CAM_DBG(CAM_SFE, "open_cnt non-zero: %d", sfe_hw->open_count);
		return 0;
	}
	mutex_unlock(&sfe_hw->hw_mutex);

	soc_info  = &sfe_hw->soc_info;
	core_info = (struct cam_sfe_hw_core_info *)sfe_hw->core_info;

	/* Bus RD deinit: common bus or legacy path */
	if (core_info->sfe_hw_info->use_common_bus) {
		rc = cam_common_bus_rd_deinit_hw(
			core_info->sfe_cmn_bus_rd_hdl);
		if (rc)
			CAM_ERR(CAM_SFE,
				"Common bus RD deinit HW failed rc=%d", rc);
	} else if (core_info->sfe_bus_rd->hw_ops.deinit) {
		rc = core_info->sfe_bus_rd->hw_ops.deinit(
			core_info->sfe_bus_rd->bus_priv, NULL, 0);
		if (rc)
			CAM_ERR(CAM_SFE, "Bus RD deinit failed rc=%d", rc);
	}

	if (core_info->sfe_bus_wr && core_info->sfe_bus_wr->hw_ops.deinit) {
		rc = core_info->sfe_bus_wr->hw_ops.deinit(
			core_info->sfe_bus_wr->bus_priv, NULL, 0);
		if (rc)
			CAM_ERR(CAM_SFE, "Bus WR deinit failed rc=%d", rc);
	}

	if (core_info->sfe_top->hw_ops.deinit) {
		rc = core_info->sfe_top->hw_ops.deinit(
			core_info->sfe_top->top_priv, NULL, 0);
		if (rc)
			CAM_ERR(CAM_SFE, "Top deinit failed rc=%d", rc);
	}

	CAM_DBG(CAM_SFE, "Disable SFE SOC resource");
	rc = cam_sfe_disable_soc_resources(soc_info);
	if (rc)
		CAM_ERR(CAM_SFE, "Disable SOC failed");

	sfe_hw->hw_state = CAM_HW_STATE_POWER_DOWN;
	CAM_DBG(CAM_SFE, "SFE deinit done rc: %d", rc);
	return rc;
}

int cam_sfe_test_irq_line(void *hw_priv)
{
	struct cam_hw_info          *sfe_hw = hw_priv;
	struct cam_sfe_hw_core_info *core_info;
	int rc = 0, local_ret;

	if (!hw_priv) {
		CAM_ERR(CAM_SFE, "Invalid arguments");
		return -EINVAL;
	}

	core_info = sfe_hw->core_info;

	local_ret = cam_sfe_init_hw(sfe_hw, NULL, 0);
	if (local_ret) {
		CAM_ERR(CAM_SFE, "SFE:%d failed to init hw",
			sfe_hw->soc_info.index);
		return local_ret;
	}

	local_ret = cam_irq_controller_test_irq_line(
		core_info->sfe_irq_controller, "SFE:%d",
		sfe_hw->soc_info.index);
	if (local_ret) {
		CAM_ERR(CAM_SFE, "failed to test SFE:%d",
			sfe_hw->soc_info.index);
		rc = local_ret;
	}

	local_ret = cam_sfe_deinit_hw(sfe_hw, NULL, 0);
	if (local_ret) {
		CAM_ERR(CAM_SFE, "SFE:%d failed to deinit hw",
			sfe_hw->soc_info.index);
		return local_ret;
	}

	return rc;
}

int cam_sfe_reserve(void *hw_priv, void *reserve_args, uint32_t arg_size)
{
	struct cam_sfe_hw_core_info *core_info = NULL;
	struct cam_hw_info          *sfe_hw    = hw_priv;
	struct cam_sfe_acquire_args *acquire;
	int rc = -ENODEV;

	if (!hw_priv || !reserve_args ||
		(arg_size != sizeof(struct cam_sfe_acquire_args))) {
		CAM_ERR(CAM_SFE, "Invalid input arguments");
		return -EINVAL;
	}

	core_info = (struct cam_sfe_hw_core_info *)sfe_hw->core_info;
	acquire   = (struct cam_sfe_acquire_args *)reserve_args;

	CAM_DBG(CAM_SFE, "SFE acquire for res type: %d", acquire->rsrc_type);

	mutex_lock(&sfe_hw->hw_mutex);
	if (acquire->rsrc_type == CAM_ISP_RESOURCE_SFE_IN) {
		rc = core_info->sfe_top->hw_ops.reserve(
			core_info->sfe_top->top_priv,
			reserve_args, arg_size);
	} else if (acquire->rsrc_type == CAM_ISP_RESOURCE_SFE_OUT) {
		if (!cam_sfe_bus_wr_supported(core_info)) {
			CAM_ERR(CAM_SFE, "SFE bus WR not present, cannot acquire OUT res");
			rc = -ENODEV;
		} else {
			rc = core_info->sfe_bus_wr->hw_ops.reserve(
			core_info->sfe_bus_wr->bus_priv,
			acquire, sizeof(*acquire));
		}
	} else if (acquire->rsrc_type == CAM_ISP_RESOURCE_SFE_RD) {
		if (core_info->sfe_hw_info->use_common_bus)
			rc = cam_sfe_cmn_bus_rd_reserve(core_info,
				core_info->hw_intf, acquire);
		else
			rc = core_info->sfe_bus_rd->hw_ops.reserve(
				core_info->sfe_bus_rd->bus_priv,
				acquire, sizeof(*acquire));
	} else {
		CAM_ERR(CAM_SFE, "Invalid SFE res_type: %d",
			acquire->rsrc_type);
	}
	mutex_unlock(&sfe_hw->hw_mutex);

	return rc;
}

int cam_sfe_release(void *hw_priv, void *release_args, uint32_t arg_size)
{
	struct cam_sfe_hw_core_info  *core_info = NULL;
	struct cam_hw_info           *sfe_hw    = hw_priv;
	struct cam_isp_resource_node *sfe_res;
	int rc = -ENODEV;

	if (!hw_priv || !release_args ||
		(arg_size != sizeof(struct cam_isp_resource_node))) {
		CAM_ERR(CAM_SFE, "Invalid input arguments");
		return -EINVAL;
	}

	core_info = (struct cam_sfe_hw_core_info *)sfe_hw->core_info;
	sfe_res   = (struct cam_isp_resource_node *)release_args;

	CAM_DBG(CAM_SFE, "SFE release for res type: %d", sfe_res->res_type);

	mutex_lock(&sfe_hw->hw_mutex);
	if (sfe_res->res_type == CAM_ISP_RESOURCE_SFE_IN) {
		rc = core_info->sfe_top->hw_ops.release(
			core_info->sfe_top->top_priv, sfe_res,
			sizeof(struct cam_isp_resource_node));
	} else if (sfe_res->res_type == CAM_ISP_RESOURCE_SFE_OUT) {
		if (!cam_sfe_bus_wr_supported(core_info)) {
			CAM_ERR(CAM_SFE, "SFE bus WR not present, cannot release OUT res");
			rc = -ENODEV;
		} else {
			rc = core_info->sfe_bus_wr->hw_ops.release(
				core_info->sfe_bus_wr->bus_priv,
				sfe_res, sizeof(*sfe_res));
		}
	} else if (sfe_res->res_type == CAM_ISP_RESOURCE_SFE_RD) {
		if (core_info->sfe_hw_info->use_common_bus)
			rc = cam_sfe_cmn_bus_rd_release(core_info, sfe_res);
		else
			rc = core_info->sfe_bus_rd->hw_ops.release(
				core_info->sfe_bus_rd->bus_priv,
				sfe_res, sizeof(*sfe_res));
	} else {
		CAM_ERR(CAM_SFE, "Invalid SFE res type: %d",
			sfe_res->res_type);
	}
	mutex_unlock(&sfe_hw->hw_mutex);

	return rc;
}

int cam_sfe_start(void *hw_priv, void *start_args, uint32_t arg_size)
{
	struct cam_sfe_hw_core_info  *core_info = NULL;
	struct cam_hw_info           *sfe_hw    = hw_priv;
	struct cam_isp_resource_node *sfe_res;
	int rc;

	if (!hw_priv || !start_args ||
		(arg_size != sizeof(struct cam_isp_resource_node))) {
		CAM_ERR(CAM_SFE, "Invalid input arguments");
		return -EINVAL;
	}

	core_info = (struct cam_sfe_hw_core_info *)sfe_hw->core_info;
	sfe_res   = (struct cam_isp_resource_node *)start_args;
	core_info->worker_ctx = sfe_res->worker_ctx;

	mutex_lock(&sfe_hw->hw_mutex);
	if (sfe_res->res_type == CAM_ISP_RESOURCE_SFE_IN) {
		rc = core_info->sfe_top->hw_ops.start(
			core_info->sfe_top->top_priv, sfe_res,
			sizeof(struct cam_isp_resource_node));
		if (rc)
			CAM_ERR(CAM_SFE, "Failed to start SFE IN rc: %d", rc);
	} else if (sfe_res->res_type == CAM_ISP_RESOURCE_SFE_OUT) {
		if (!cam_sfe_bus_wr_supported(core_info)) {
			CAM_ERR(CAM_SFE, "SFE bus WR not present, cannot start OUT res");
			rc = -ENODEV;
		} else {
			rc = core_info->sfe_bus_wr->hw_ops.start(sfe_res, NULL, 0);
			if (rc)
				CAM_ERR(CAM_SFE,
					"Failed to start SFE BUS WR rc: %d", rc);
		}
	} else if (sfe_res->res_type == CAM_ISP_RESOURCE_SFE_RD) {
		if (core_info->sfe_hw_info->use_common_bus)
			rc = cam_sfe_cmn_bus_rd_start(core_info, sfe_res);
		else
			rc = core_info->sfe_bus_rd->hw_ops.start(
				sfe_res, NULL, 0);
		if (rc)
			CAM_ERR(CAM_SFE,
				"Failed to start SFE BUS RD rc: %d", rc);
	} else {
		CAM_ERR(CAM_SFE, "Invalid SFE res type:%d",
			sfe_res->res_type);
		rc = -EINVAL;
	}

	mutex_unlock(&sfe_hw->hw_mutex);
	CAM_DBG(CAM_SFE,
		"Start for SFE res type: %u res id: %u res_state: %d rc: %d",
		sfe_res->res_type, sfe_res->res_id,
		sfe_res->res_state, rc);
	return rc;
}

int cam_sfe_stop(void *hw_priv, void *stop_args, uint32_t arg_size)
{
	struct cam_sfe_hw_core_info  *core_info = NULL;
	struct cam_hw_info           *sfe_hw    = hw_priv;
	struct cam_isp_resource_node *sfe_res;
	int rc = -EINVAL;

	if (!hw_priv || !stop_args ||
		(arg_size != sizeof(struct cam_isp_resource_node))) {
		CAM_ERR(CAM_SFE, "Invalid input arguments");
		return -EINVAL;
	}

	core_info = (struct cam_sfe_hw_core_info *)sfe_hw->core_info;
	sfe_res   = (struct cam_isp_resource_node *)stop_args;

	mutex_lock(&sfe_hw->hw_mutex);
	if (sfe_res->res_type == CAM_ISP_RESOURCE_SFE_IN) {
		rc = core_info->sfe_top->hw_ops.stop(
			core_info->sfe_top->top_priv, sfe_res,
			sizeof(struct cam_isp_resource_node));
	} else if (sfe_res->res_type == CAM_ISP_RESOURCE_SFE_OUT) {
		if (!cam_sfe_bus_wr_supported(core_info)) {
			CAM_ERR(CAM_SFE, "SFE bus WR not present, cannot stop OUT res");
			rc = -ENODEV;
		} else {
			rc = core_info->sfe_bus_wr->hw_ops.stop(sfe_res, NULL, 0);
		}
	} else if (sfe_res->res_type == CAM_ISP_RESOURCE_SFE_RD) {
		if (core_info->sfe_hw_info->use_common_bus)
			rc = cam_sfe_cmn_bus_rd_stop(core_info, sfe_res);
		else
			rc = core_info->sfe_bus_rd->hw_ops.stop(
				sfe_res, NULL, 0);
	} else {
		CAM_ERR(CAM_SFE, "Invalid SFE res type: %d",
			sfe_res->res_type);
	}

	mutex_unlock(&sfe_hw->hw_mutex);
	CAM_DBG(CAM_SFE,
		"Stop for SFE res type: %u res id: %u res_state: %d rc: %d",
		sfe_res->res_type, sfe_res->res_id,
		sfe_res->res_state, rc);
	return rc;
}

int cam_sfe_process_cmd(void *hw_priv, uint32_t cmd_type,
	void *cmd_args, uint32_t arg_size)
{
	struct cam_hw_info          *sfe_hw    = hw_priv;
	struct cam_hw_soc_info      *soc_info  = NULL;
	struct cam_sfe_hw_core_info *core_info = NULL;
	int rc = 0;

	if (!hw_priv) {
		CAM_ERR(CAM_SFE, "Invalid arguments");
		return -EINVAL;
	}

	soc_info  = &sfe_hw->soc_info;
	core_info = (struct cam_sfe_hw_core_info *)sfe_hw->core_info;

	switch (cmd_type) {
	case CAM_ISP_HW_CMD_GET_CHANGE_BASE:
	case CAM_ISP_HW_CMD_CLOCK_UPDATE:
	case CAM_ISP_HW_CMD_BW_UPDATE_V2:
	case CAM_ISP_HW_CMD_BW_CONTROL:
	case CAM_ISP_HW_CMD_CORE_CONFIG:
	case CAM_ISP_HW_NOTIFY_OVERFLOW:
	case CAM_ISP_HW_CMD_APPLY_CLK_BW_UPDATE:
	case CAM_ISP_HW_CMD_FCG_CONFIG:
		rc = core_info->sfe_top->hw_ops.process_cmd(
			core_info->sfe_top->top_priv, cmd_type,
			cmd_args, arg_size);
		break;
	case CAM_ISP_HW_CMD_GET_BUF_UPDATE:
	case CAM_ISP_HW_CMD_BUF_UPDATE:
	case CAM_ISP_HW_CMD_GET_HFR_UPDATE:
	case CAM_ISP_HW_CMD_STRIPE_UPDATE:
	case CAM_ISP_HW_CMD_WM_CONFIG_UPDATE:
	case CAM_ISP_HW_CMD_GET_WM_SECURE_MODE:
	case CAM_ISP_HW_SFE_SYS_CACHE_WM_CONFIG:
	case CAM_ISP_HW_CMD_WM_BW_LIMIT_CONFIG:
	case CAM_ISP_HW_SFE_BUS_MINI_DUMP:
	case CAM_ISP_HW_USER_DUMP:
	case CAM_ISP_HW_CMD_GET_LAST_CONSUMED_ADDR:
	case CAM_ISP_HW_CMD_READ_RST_PERF_CNTRS:
		if (!cam_sfe_bus_wr_supported(core_info)) {
			CAM_ERR(CAM_SFE, "SFE bus WR not present for cmd: %d", cmd_type);
			rc = -ENODEV;
			break;
		}
		rc = core_info->sfe_bus_wr->hw_ops.process_cmd(
			core_info->sfe_bus_wr->bus_priv, cmd_type,
			cmd_args, arg_size);
		break;
	case CAM_ISP_HW_CMD_GET_HFR_UPDATE_RM:
	case CAM_ISP_HW_CMD_GET_BUF_UPDATE_RM:
	case CAM_ISP_HW_CMD_BUF_UPDATE_RM:
	case CAM_ISP_HW_CMD_FE_UPDATE_BUS_RD:
	case CAM_ISP_HW_SFE_SYS_CACHE_RM_CONFIG:
	case CAM_ISP_HW_CMD_RM_ENABLE_DISABLE:
	case CAM_ISP_HW_CMD_GET_RM_SECURE_MODE:
		if (core_info->sfe_hw_info->use_common_bus)
			rc = cam_sfe_cmn_bus_rd_process_cmd(core_info,
				cmd_type, cmd_args, arg_size);
		else
			rc = core_info->sfe_bus_rd->hw_ops.process_cmd(
				core_info->sfe_bus_rd->bus_priv, cmd_type,
				cmd_args, arg_size);
		break;
	case CAM_ISP_HW_CMD_UNMASK_BUS_WR_IRQ:
		/* Not supported */
		break;
	case CAM_ISP_HW_CMD_SET_SFE_DEBUG_CFG:
		/* propagate to SFE top */
		core_info->sfe_top->hw_ops.process_cmd(
			core_info->sfe_top->top_priv, cmd_type,
			cmd_args, arg_size);
		fallthrough;
	case CAM_ISP_HW_CMD_GET_RES_FOR_MID:
	case CAM_ISP_HW_CMD_DUMP_BUS_INFO:
	case CAM_ISP_HW_CMD_IRQ_INJECTION:
	case CAM_ISP_HW_CMD_DUMP_IRQ_DESCRIPTION:
		/* propagate to SFE bus wr if present */
		if (cam_sfe_bus_wr_supported(core_info))
			core_info->sfe_bus_wr->hw_ops.process_cmd(
				core_info->sfe_bus_wr->bus_priv, cmd_type,
				cmd_args, arg_size);

		/* propagate to SFE bus rd */
		if (core_info->sfe_hw_info->use_common_bus)
			cam_sfe_cmn_bus_rd_process_cmd(core_info,
				cmd_type, cmd_args, arg_size);
		else
			core_info->sfe_bus_rd->hw_ops.process_cmd(
				core_info->sfe_bus_rd->bus_priv, cmd_type,
				cmd_args, arg_size);
		break;
	case CAM_ISP_HW_CMD_QUERY_CAP:
		/* propagate to SFE top */
		core_info->sfe_top->hw_ops.process_cmd(
			core_info->sfe_top->top_priv, cmd_type,
			cmd_args, arg_size);

		/* propagate to SFE bus wr if present */
		if (cam_sfe_bus_wr_supported(core_info))
			core_info->sfe_bus_wr->hw_ops.process_cmd(
				core_info->sfe_bus_wr->bus_priv, cmd_type,
				cmd_args, arg_size);
		break;
	case CAM_ISP_HW_CMD_QUERY_REGSPACE_DATA:
		*((struct cam_hw_soc_info **)cmd_args) = soc_info;
		rc = 0;
		break;
	default:
		CAM_ERR(CAM_SFE, "Invalid cmd type: %d", cmd_type);
		rc = -EINVAL;
		break;
	}

	return rc;
}

irqreturn_t cam_sfe_irq(int irq_num, void *data)
{
	struct cam_hw_info          *sfe_hw;
	struct cam_sfe_hw_core_info *core_info;

	if (!data)
		return IRQ_NONE;

	sfe_hw    = (struct cam_hw_info *)data;
	core_info = (struct cam_sfe_hw_core_info *)sfe_hw->core_info;

	return cam_irq_controller_handle_irq(irq_num,
		core_info->sfe_irq_controller, CAM_IRQ_EVT_GROUP_0);
}

int cam_sfe_core_init(
	struct cam_sfe_hw_core_info *core_info,
	struct cam_hw_soc_info      *soc_info,
	struct cam_hw_intf          *hw_intf,
	struct cam_sfe_hw_info      *sfe_hw_info)
{
	int rc;

	/* Store hw_intf for use in reserve() which only receives hw_priv */
	core_info->hw_intf = hw_intf;

	rc = cam_irq_controller_init(drv_name,
		CAM_SOC_GET_REG_MAP_START(soc_info, SFE_CORE_BASE_IDX),
		sfe_hw_info->irq_reg_info, &core_info->sfe_irq_controller);
	if (rc) {
		CAM_ERR(CAM_SFE, "SFE irq controller init failed");
		return rc;
	}

	rc = cam_sfe_top_init(sfe_hw_info->top_version, soc_info, hw_intf,
		sfe_hw_info->top_hw_info, core_info->sfe_irq_controller,
		&core_info->sfe_top);
	if (rc) {
		CAM_ERR(CAM_SFE, "SFE top init failed rc: %d", rc);
		goto deinit_controller;
	}

	/* Bus WR is optional: SFE Lite has no write engine */
	if (sfe_hw_info->bus_wr_hw_info) {
		rc = cam_sfe_bus_init(sfe_hw_info->bus_wr_version, BUS_TYPE_SFE_WR,
			soc_info, hw_intf, sfe_hw_info->bus_wr_hw_info,
			core_info->sfe_irq_controller, &core_info->sfe_bus_wr);
		if (rc) {
			CAM_ERR(CAM_SFE, "SFE bus wr init failed rc: %d", rc);
			goto deinit_top;
		}
	}

	/*
	 * Probe-time bus RD selection:
	 *   use_common_bus == true  → common bus path
	 *                                cam_sfe_cmn_bus_rd_core_init() calls
	 *                                cam_common_rd_bus_init() and sets up
	 *                                core_info->sfe_cmn_bus_rd_hdl
	 *   use_common_bus == false → legacy cam_sfe_bus_rd path
	 *                                cam_sfe_bus_init() sets up
	 *                                core_info->sfe_bus_rd
	 */
	if (sfe_hw_info->use_common_bus) {
		rc = cam_sfe_cmn_bus_rd_core_init(core_info, soc_info,
			hw_intf, sfe_hw_info);
		if (rc) {
			CAM_ERR(CAM_SFE,
				"SFE common bus rd init failed rc: %d", rc);
			goto deinit_bus_wr;
		}
	} else {
		rc = cam_sfe_bus_init(sfe_hw_info->bus_rd_version,
			BUS_TYPE_SFE_RD, soc_info, hw_intf,
			sfe_hw_info->bus_rd_hw_info,
			core_info->sfe_irq_controller,
			&core_info->sfe_bus_rd);
		if (rc) {
			CAM_ERR(CAM_SFE,
				"SFE bus rd init failed rc: %d", rc);
			goto deinit_bus_wr;
		}
	}

	CAM_DBG(CAM_SFE, "SFE device [%u] INIT success", hw_intf->hw_idx);
	return rc;

deinit_bus_wr:
	if (core_info->sfe_bus_wr)
		cam_sfe_bus_deinit(sfe_hw_info->bus_wr_version,
			BUS_TYPE_SFE_WR, &core_info->sfe_bus_wr);
deinit_top:
	cam_sfe_top_deinit(sfe_hw_info->top_version, &core_info->sfe_top);
deinit_controller:
	if (cam_irq_controller_deinit(&core_info->sfe_irq_controller))
		CAM_ERR(CAM_SFE,
			"Error cam_irq_controller_deinit failed rc=%d", rc);
	return rc;
}

int cam_sfe_core_deinit(
	struct cam_sfe_hw_core_info *core_info,
	struct cam_sfe_hw_info      *sfe_hw_info)
{
	int rc;

	if (sfe_hw_info->use_common_bus) {
		rc = cam_sfe_cmn_bus_rd_core_deinit(core_info);
		if (rc)
			CAM_ERR(CAM_SFE,
				"SFE common bus rd deinit failed rc: %d", rc);
	} else {
		rc = cam_sfe_bus_deinit(sfe_hw_info->bus_rd_version,
			BUS_TYPE_SFE_RD, &core_info->sfe_bus_rd);
		if (rc)
			CAM_ERR(CAM_SFE,
				"SFE bus rd deinit failed rc: %d", rc);
	}

	/* Bus WR is optional: only deinit if it was initialised */
	if (core_info->sfe_bus_wr) {
		rc = cam_sfe_bus_deinit(sfe_hw_info->bus_wr_version,
			BUS_TYPE_SFE_WR, &core_info->sfe_bus_wr);
		if (rc)
			CAM_ERR(CAM_SFE, "SFE bus wr deinit failed rc: %d", rc);
	}

	rc = cam_sfe_top_deinit(sfe_hw_info->top_version,
		&core_info->sfe_top);
	if (rc)
		CAM_ERR(CAM_SFE, "SFE top deinit failed rc: %d", rc);

	rc = cam_irq_controller_deinit(&core_info->sfe_irq_controller);
	if (rc)
		CAM_ERR(CAM_SFE,
			"Error cam_irq_controller_deinit failed rc=%d", rc);

	return rc;
}
