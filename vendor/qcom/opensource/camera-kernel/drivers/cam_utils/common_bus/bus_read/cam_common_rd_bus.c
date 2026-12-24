// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 */

#include "cam_common_rd_bus.h"
#include "cam_debug_util.h"
#include "cam_cdm_util.h"
#include "cam_mem_mgr_api.h"
#include "cam_io_util.h"

#define MAX_REG_VAL_PAIR_SIZE 64

/* Add reg/val pair to buffer array and update the index */
#define CAM_RD_BUS_ADD_REG_VAL_PAIR(buf_array, length, index, offset, val)        \
	do {                                                                          \
		if (unlikely((index + 2) >= length)) {                                    \
			CAM_ERR(CAM_UTIL,                                                     \
				"Exceed buf size %u when adding reg/val at index %u and %u",      \
				length, index, (index + 1));                                      \
		} else {                                                                  \
			buf_array[(index)++] = offset;                                        \
			buf_array[(index)++] = val;                                           \
		}                                                                         \
	} while (0)

struct cam_common_rd_bus_context {
	struct list_head               list;
	struct cam_common_rd_bus      *bus_hdl;
	uint64_t                       resource_acquired_mask;
	uint32_t                       ctx_id;
	struct list_head               res_list;
};

struct cam_common_rd_bus_reg_val_info {
	uint32_t     is_valid;
	uint32_t     num_val;
	uint32_t     reg_val_pair[MAX_REG_VAL_PAIR_SIZE];
};

struct cam_common_rd_bus_stripe_info {
	uint32_t                               num_stripes;
	struct cam_common_rd_bus_reg_val_info *stripe_info[CAM_COMMON_BUS_MAX_STRIPES];
};

struct cam_common_bus_pass_cfg {
	struct list_head                      list;
	uint32_t                              pass_id;
	uint32_t                              num_planes;
	uint32_t                              stride;
	uint32_t                              height;
	struct cam_common_rd_bus_reg_val_info sys_cache_info;
	struct cam_common_rd_bus_reg_val_info stream_cfg;
	struct cam_common_rd_bus_stripe_info  stripe_cfg;
	struct cam_common_rd_bus_reg_val_info ubwc_cfg;
};

struct cam_common_rd_bus_res {
	struct list_head  list;
	uint32_t          csl_res;
	uint32_t          valid_passes;
	struct list_head  pass_list;
};

enum cam_common_bus_unpacker_format {
	CAM_COMMON_BUS_RD_UNPACKER_FMT_PLAIN128,
	CAM_COMMON_BUS_RD_UNPACKER_FMT_PLAIN8,
	CAM_COMMON_BUS_RD_UNPACKER_FMT_PLAIN16_10,
	CAM_COMMON_BUS_RD_UNPACKER_FMT_PLAIN16_12,
	CAM_COMMON_BUS_RD_UNPACKER_FMT_PLAIN16_14,
	CAM_COMMON_BUS_RD_UNPACKER_FMT_PLAIN32_20,
	CAM_COMMON_BUS_RD_UNPACKER_FMT_ARGB16_10,
	CAM_COMMON_BUS_RD_UNPACKER_FMT_ARGB16_12,
	CAM_COMMON_BUS_RD_UNPACKER_FMT_ARGB16_14,
	CAM_COMMON_BUS_RD_UNPACKER_FMT_PLAIN32,
	CAM_COMMON_BUS_RD_UNPACKER_FMT_PLAIN64,
	CAM_COMMON_BUS_RD_UNPACKER_FMT_TP10,
	CAM_COMMON_BUS_RD_UNPACKER_FMT_MIPI8,
	CAM_COMMON_BUS_RD_UNPACKER_FMT_MIPI10,
	CAM_COMMON_BUS_RD_UNPACKER_FMT_MIPI12,
	CAM_COMMON_BUS_RD_UNPACKER_FMT_MIPI14,
	CAM_COMMON_BUS_RD_UNPACKER_FMT_PLAIN16_16,
	CAM_COMMON_BUS_RD_UNPACKER_FMT_BYPASS_SWAP,
	CAM_COMMON_BUS_RD_UNPACKER_FMT_PLAIN8_SWAP,
	CAM_COMMON_BUS_RD_UNPACKER_FMT_MIPI20,
	CAM_COMMON_BUS_RD_UNPACKER_FMT_PLAIN32_24,
	CAM_COMMON_BUS_RD_UNPACKER_FMT_PLAIN24,
	CAM_COMMON_BUS_RD_UNPACKER_FMT_PLAIN48
};

static inline void cam_common_rd_bus_try_dump_pairs(
	uint32_t **dump_addr, size_t *remaining_dump_size,
	const uint32_t *pairs, size_t num_dwords,
	uint64_t log_type, int ctx_id)
{
	int rc;

	/* Dump is optional: if any pointer/space missing, it's a no-op */
	if (!pairs || !dump_addr || !remaining_dump_size)
		return;

	if (!*dump_addr || !*remaining_dump_size)
		return;

	rc = cam_common_dump_reg_pairs_to_buf(pairs, num_dwords,
		dump_addr, remaining_dump_size);
	if (rc)
		CAM_ERR(log_type, "ctx: %d dump failed rc: %d", ctx_id, rc);
}

int cam_common_bus_rd_init_hw(uint32_t *bus_hdl)
{
	struct cam_common_rd_bus *rd_bus = NULL;
	struct cam_common_rd_bus_hw_info *hw_info = NULL;

	if (!bus_hdl) {
		CAM_ERR(CAM_UTIL, "Null bus handle pointer");
		return -EINVAL;
	}

	rd_bus = (struct cam_common_rd_bus *)bus_hdl;

	hw_info = rd_bus->hw_info;
	if (!hw_info) {
		CAM_ERR(CAM_UTIL, "Missing hw_info in rd_bus=%pK", rd_bus);
		return -EINVAL;
	}
	if (!hw_info->common_reg) {
		CAM_ERR(hw_info->log_type, "%s[%d]: Missing common_reg in hw_info=%pK",
			hw_info->hw_type, rd_bus->hw_idx, hw_info);
		return -EINVAL;
	}

	CAM_DBG(hw_info->log_type, "%s[%d]: Initializing read bus HW",
		hw_info->hw_type, rd_bus->hw_idx);

	cam_io_w(hw_info->irq_mask[0],
		rd_bus->hw_base + hw_info->rd_bus_base + hw_info->common_reg->irq_mask0);

	cam_io_w(hw_info->irq_mask[1],
		rd_bus->hw_base + hw_info->rd_bus_base + hw_info->common_reg->irq_mask1);
	return 0;
}

int cam_common_bus_rd_deinit_hw(uint32_t *bus_hdl)
{
	struct cam_common_rd_bus *rd_bus = NULL;
	struct cam_common_rd_bus_hw_info *hw_info = NULL;

	if (!bus_hdl) {
		CAM_ERR(CAM_UTIL, "Null bus handle pointer");
		return -EINVAL;
	}

	rd_bus = (struct cam_common_rd_bus *)bus_hdl;

	hw_info = rd_bus->hw_info;
	if (!hw_info) {
		CAM_ERR(CAM_UTIL, "hw_info is NULL for rd_bus %pK", rd_bus);
		return -EINVAL;
	}

	if (!hw_info->common_reg) {
		CAM_ERR(hw_info->log_type, "%s[%d]: common_reg is NULL in hw_info %pK",
			hw_info->hw_type, rd_bus->hw_idx, hw_info);
		return -EINVAL;
	}

	CAM_DBG(hw_info->log_type, "%s[%d]: Deinitializing RD bus HW",
		hw_info->hw_type, rd_bus->hw_idx);

	cam_io_w(0x0, rd_bus->hw_base + hw_info->rd_bus_base + hw_info->common_reg->irq_mask0);
	cam_io_w(0x0, rd_bus->hw_base + hw_info->rd_bus_base + hw_info->common_reg->irq_mask1);
	return 0;
}

static int cam_common_bus_rd_top_half(uint32_t *bus_hdl, void **th_payload)
{
	uint32_t irq_status0 = 0, irq_status1 = 0;
	struct cam_common_rd_bus *rd_bus = NULL;
	struct cam_common_rd_bus_hw_info *hw_info = NULL;
	struct cam_common_rd_bus_th_payload *evnt_param = NULL;
	unsigned long flags;

	if (unlikely(!bus_hdl || !th_payload)) {
		CAM_ERR(CAM_UTIL,
			"Invalid argument(s): bus_hdl=%pK, th_payload=%pK",
			bus_hdl, th_payload);
		return -EINVAL;
	}

	rd_bus = (struct cam_common_rd_bus *)bus_hdl;

	hw_info = rd_bus->hw_info;
	if (unlikely(!hw_info || !hw_info->common_reg)) {
		CAM_ERR(CAM_UTIL, "Missing HW info or register map");
		return -EINVAL;
	}

	irq_status0 = cam_io_r(rd_bus->hw_base +
			hw_info->rd_bus_base + hw_info->common_reg->irq_status0);

	irq_status1 = cam_io_r(rd_bus->hw_base +
			hw_info->rd_bus_base + hw_info->common_reg->irq_status1);

	/* No relevant bits to handle */
	if (!((irq_status0 & hw_info->irq_mask[0]) || (irq_status1 & hw_info->irq_mask[1])))
		return -EAGAIN;

	if (hw_info->common_reg->irq_clr0)
		cam_io_w(irq_status0,
			rd_bus->hw_base + hw_info->rd_bus_base + hw_info->common_reg->irq_clr0);

	if (hw_info->common_reg->irq_clr1)
		cam_io_w(irq_status1,
			rd_bus->hw_base + hw_info->rd_bus_base + hw_info->common_reg->irq_clr1);

	cam_io_w(1, rd_bus->hw_base + hw_info->rd_bus_base + hw_info->common_reg->irq_cmd);

	spin_lock_irqsave(&rd_bus->payload_lock, flags);
	if (list_empty(&rd_bus->payload_list)) {
		*th_payload = NULL;
		spin_unlock_irqrestore(&rd_bus->payload_lock, flags);
		CAM_ERR(hw_info->log_type, "%s[%d]: Payload list empty",
			hw_info->hw_type, rd_bus->hw_idx);
		return -ENOMEM;
	}

	evnt_param = list_first_entry(&rd_bus->payload_list,
			struct cam_common_rd_bus_th_payload, list);
	list_del_init(&evnt_param->list);
	spin_unlock_irqrestore(&rd_bus->payload_lock, flags);
	*th_payload = evnt_param;

	evnt_param->irq_status0 = irq_status0;
	evnt_param->irq_status1 = irq_status1;

	if (hw_info->common_reg->cons_violation_status)
		evnt_param->cons_violation_status = cam_io_r(rd_bus->hw_base +
			hw_info->rd_bus_base + hw_info->common_reg->cons_violation_status);

	if (hw_info->common_reg->ccif_violation_status)
		evnt_param->ccif_violation_status = cam_io_r(rd_bus->hw_base +
			hw_info->rd_bus_base + hw_info->common_reg->ccif_violation_status);

	CAM_DBG(hw_info->log_type, "%s[%d]: irq_status0: 0x%x irq_status1: 0x%x",
		hw_info->hw_type, rd_bus->hw_idx,
		evnt_param->irq_status0, evnt_param->irq_status1);

	return 0;
}

static int cam_common_bus_rd_bottom_half(uint32_t *bus_hdl, void *th_payload,
	struct cam_common_rd_bus_irq_status *irq_info)
{
	struct cam_common_rd_bus            *rd_bus = NULL;
	struct cam_common_rd_bus_hw_info    *hw_info = NULL;
	struct cam_common_rd_bus_th_payload *evnt_param = NULL;
	unsigned long flags;

	if (!bus_hdl) {
		CAM_ERR(CAM_UTIL, "Null bus handle");
		return -EINVAL;
	}
	rd_bus = (struct cam_common_rd_bus *)bus_hdl;

	hw_info = rd_bus->hw_info;
	if (!hw_info || !hw_info->shift_mask_info) {
		CAM_ERR(CAM_UTIL, "Missing hardware info or shift mask");
		return -EINVAL;
	}
	if (!th_payload) {
		CAM_ERR(hw_info->log_type, "%s[%d]: Null thread payload",
			hw_info->hw_type, rd_bus->hw_idx);
		return -EINVAL;
	}
	if (!irq_info) {
		CAM_ERR(hw_info->log_type, "%s[%d]: Null irq_info output pointer",
			hw_info->hw_type, rd_bus->hw_idx);
		return -EINVAL;
	}

	evnt_param = (struct cam_common_rd_bus_th_payload *)th_payload;

	if (evnt_param->irq_status0 &
		BIT(hw_info->shift_mask_info->rup_done_bit)) {
		irq_info->is_rup = true;
		CAM_DBG(hw_info->log_type, "%s[%d]: RUP done detected",
			hw_info->hw_type, rd_bus->hw_idx);
	}
	if (evnt_param->irq_status0 &
		BIT(hw_info->shift_mask_info->cons_violation_bit)) {
		irq_info->error_type |= CAM_COMMON_RD_BUS_CONS_VIOLATION;
		CAM_ERR(hw_info->log_type, "%s[%d]: Consumer violation detected",
			hw_info->hw_type, rd_bus->hw_idx);
	}
	if (evnt_param->irq_status0 &
		BIT(hw_info->shift_mask_info->ccif_violation_bit)) {
		irq_info->error_type |= CAM_COMMON_RD_BUS_ERROR_VIOLATON;
		CAM_ERR(hw_info->log_type, "%s[%d]: CCIF violation detected",
			hw_info->hw_type, rd_bus->hw_idx);
	}

	CAM_COMMON_SANITIZE_LIST_ENTRY(evnt_param, struct cam_common_rd_bus_th_payload);

	spin_lock_irqsave(&rd_bus->payload_lock, flags);
	list_add_tail(&evnt_param->list, &rd_bus->payload_list);
	evnt_param = NULL;
	spin_unlock_irqrestore(&rd_bus->payload_lock, flags);
	return 0;
}

uint32_t *cam_common_rd_bus_init(struct cam_common_rd_bus_hw_info *bus_info,
	void __iomem *hw_base, uint32_t hw_idx)
{
	int i;
	struct cam_common_rd_bus *rd_bus = NULL;

	if (!bus_info || !hw_base) {
		CAM_ERR(CAM_UTIL, "Invalid argument(s): bus_info=%pK hw_base=%pK",
			bus_info, hw_base);
		return NULL;
	}

	rd_bus = CAM_MEM_ZALLOC(sizeof(struct cam_common_rd_bus), GFP_KERNEL);
	if (!rd_bus) {
		CAM_ERR(bus_info->log_type, "%s[%d]: Failed to allocate cam_common_rd_bus",
			bus_info->hw_type, hw_idx);
		return NULL;
	}

	rd_bus->hw_info            = bus_info;
	rd_bus->hw_base            = hw_base;
	rd_bus->hw_idx             = hw_idx;
	rd_bus->top_half_handler   = cam_common_bus_rd_top_half;
	rd_bus->bottom_half_handler = cam_common_bus_rd_bottom_half;

	INIT_LIST_HEAD(&rd_bus->ctx_list);
	INIT_LIST_HEAD(&rd_bus->payload_list);

	for (i = 0; i < CAM_COMMON_RD_BUS_PAYLOAD_MAX; i++) {
		INIT_LIST_HEAD(&rd_bus->th_payload[i].list);
		list_add_tail(&rd_bus->th_payload[i].list,
			      &rd_bus->payload_list);
	}

	for (i = 0; i < CAM_COMMON_BUS_IN_MAX; i++)
		rd_bus->client_base[i] = bus_info->rd_bus_base + bus_info->client_reg_base +
			(i * bus_info->client_reg_size);

	/* Initialise payload protection lock */
	spin_lock_init(&rd_bus->payload_lock);

	CAM_DBG(bus_info->log_type, "%s[%d]: Read bus initialized",
		bus_info->hw_type, hw_idx);
	return (uint32_t *)rd_bus;
}

int cam_common_rd_bus_get_handlers(uint32_t *bus_hdl,
	CAM_COMMON_RD_BUS_TOP_HALF *top_half,
	CAM_COMMON_RD_BUS_BOTTOM_HALF *bottom_half)
{
	struct cam_common_rd_bus *rd_bus = (struct cam_common_rd_bus *)bus_hdl;

	if (!rd_bus || !top_half || !bottom_half) {
		CAM_ERR(CAM_UTIL, "Invalid argument(s)");
		return -EINVAL;
	}

	*top_half    = rd_bus->top_half_handler;
	*bottom_half = rd_bus->bottom_half_handler;

	return 0;
}

uint32_t *cam_common_rd_bus_top_acquire(uint32_t *bus_hdl, uint32_t ctx_id)
{
	struct cam_common_rd_bus_context *ctx = NULL;
	struct cam_common_rd_bus *rd_bus = NULL;

	if (!bus_hdl) {
		CAM_ERR(CAM_UTIL, "Invalid bus handle (NULL)");
		return NULL;
	}

	rd_bus = (struct cam_common_rd_bus *)bus_hdl;

	ctx = CAM_MEM_ZALLOC(sizeof(struct cam_common_rd_bus_context), GFP_KERNEL);
	if (!ctx) {
		CAM_ERR(rd_bus->hw_info->log_type, "%s[%d]: Failed to allocate rd_bus_context",
			rd_bus->hw_info->hw_type, rd_bus->hw_idx);
		return NULL;
	}

	ctx->ctx_id = ctx_id;
	ctx->bus_hdl = rd_bus;
	INIT_LIST_HEAD(&ctx->res_list);
	list_add_tail(&ctx->list, &rd_bus->ctx_list);
	CAM_DBG(rd_bus->hw_info->log_type,
		"%s[%d]: Acquired rd_bus_context ctx=%d",
		rd_bus->hw_info->hw_type, rd_bus->hw_idx, ctx_id);
	return (uint32_t *)ctx;
}

uint32_t cam_common_rd_bus_acquire(uint32_t *bus_ctx_hdl,
		struct cam_common_rd_bus_acquire *acquire_info)
{
	int i;
	struct cam_common_rd_bus_context *ctx = NULL;
	struct cam_common_rd_bus *rd_bus = NULL;
	struct cam_common_rd_bus_hw_info *hw_info = NULL;
	struct cam_common_rd_bus_res_hw_info *rd_hw_info = NULL;
	struct cam_common_rd_bus_res *res = NULL;

	if (!bus_ctx_hdl || !acquire_info) {
		CAM_ERR(CAM_UTIL,
			"Invalid input: bus_ctx_hdl=%pK, acquire_info=%pK",
			bus_ctx_hdl, acquire_info);
		return -EINVAL;
	}

	ctx = (struct cam_common_rd_bus_context *)bus_ctx_hdl;
	rd_bus = ctx->bus_hdl;
	hw_info = rd_bus->hw_info;

	if (ctx->resource_acquired_mask &
		BIT_ULL(acquire_info->csl_res % hw_info->in_res_base)) {
		CAM_ERR(hw_info->log_type,
			"%s[%d]: Port %d already acquired for context %d",
			hw_info->hw_type, rd_bus->hw_idx,
			acquire_info->csl_res, ctx->ctx_id);
		return -EINVAL;
	}

	if (!hw_info->is_res_sharing &&
		(rd_bus->resource_acquired_mask &
		BIT_ULL(acquire_info->csl_res  % hw_info->in_res_base))) {
		CAM_ERR(hw_info->log_type, "%s[%d]: Port %d already acquired by HW",
			hw_info->hw_type, rd_bus->hw_idx, acquire_info->csl_res);
		return -EINVAL;
	}

	for (i = 0; i < hw_info->num_in_res; i++) {
		if (hw_info->rd_hw_res_info[i].csl_res == acquire_info->csl_res) {
			rd_hw_info = &hw_info->rd_hw_res_info[i];
			break;
		}
	}
	if (!rd_hw_info) {
		CAM_ERR(hw_info->log_type,
			"%s[%d]: ctx %d Requested port %d not found in HW description",
			hw_info->hw_type, rd_bus->hw_idx,
			ctx->ctx_id, acquire_info->csl_res);
		return -EINVAL;
	}

	for (i = 0; i < rd_hw_info->max_num_planes; i++) {
		if (!(BIT(rd_hw_info->rm_idx[i]) &
			hw_info->core_caps.valid_rm_client_mask)) {
			CAM_ERR(hw_info->log_type,
				"%s[%d]: ctx %d RM %d not valid for port %d",
				hw_info->hw_type, rd_bus->hw_idx,
				ctx->ctx_id, rd_hw_info->rm_idx[i],
				acquire_info->csl_res);
			return -EINVAL;
		}
	}

	res = CAM_MEM_ZALLOC(sizeof(struct cam_common_rd_bus_res), GFP_KERNEL);
	if (!res) {
		CAM_ERR(hw_info->log_type,
			"%s[%d]: Failed to allocate rd_bus_res for port %d, ctx %d",
			hw_info->hw_type, rd_bus->hw_idx,
			acquire_info->csl_res, ctx->ctx_id);
		return -ENOMEM;
	}

	res->csl_res = acquire_info->csl_res;
	INIT_LIST_HEAD(&res->pass_list);
	list_add_tail(&res->list, &ctx->res_list);

	if (!hw_info->is_res_sharing)
		rd_bus->resource_acquired_mask |=
			BIT_ULL(acquire_info->csl_res  % hw_info->in_res_base);
	ctx->resource_acquired_mask |= BIT_ULL(acquire_info->csl_res  % hw_info->in_res_base);

	CAM_DBG(hw_info->log_type,
		"%s[%d]: Acquired port %d for ctx %d (bus mask 0x%X, ctx mask 0x%X)",
		hw_info->hw_type, rd_bus->hw_idx,
		acquire_info->csl_res,
		ctx->ctx_id,
		rd_bus->resource_acquired_mask,
		ctx->resource_acquired_mask);
	return 0;
}

static bool cam_common_rd_bus_ubwc_fmt_enabled(uint32_t format)
{
	switch (format) {
	case CAM_FORMAT_UBWC_TP10:
	case CAM_FORMAT_UBWC_P010:
	case CAM_FORMAT_UBWC_P210:
	case CAM_FORMAT_UBWC_NV12:
	case CAM_FORMAT_UBWC_NV12_4R:
	case CAM_FORMAT_GBR_UBWC_TP10:
	case CAM_FORMAT_BAYER_UBWC_TP10:
		return true;
	default:
		break;
	}
	return false;
}

static bool cam_common_rd_get_unpacker_alignment(uint32_t format, uint32_t log_type)
{
	bool alignment_bit = false;

	switch (format) {
	case CAM_FORMAT_PLAIN16_10:
		fallthrough;
	case CAM_FORMAT_YUV422_10:
		fallthrough;
	case CAM_FORMAT_UBWC_P010:
		fallthrough;
	case CAM_FORMAT_UBWC_P210:
		alignment_bit = true;
		CAM_DBG(log_type, "Format %u requires unpacker alignment", format);
		break;
	default:
		CAM_DBG(log_type, "Format %u does not require unpacker alignment", format);
		break;
	}
	return alignment_bit;
}

static int32_t cam_common_rd_get_unpacker_fmt(uint32_t format, uint32_t plane, uint64_t log_type)
{
	int32_t unpacker_cfg = 0;

	switch (format) {
	case CAM_FORMAT_PLAIN128:
		unpacker_cfg = CAM_COMMON_BUS_RD_UNPACKER_FMT_PLAIN128;
		break;
	case CAM_FORMAT_PLAIN8_10:
	case CAM_FORMAT_PLAIN8:
	case CAM_FORMAT_PLAIN16_8:
	case CAM_FORMAT_NV12:
	case CAM_FORMAT_Y_ONLY:
	case CAM_FORMAT_PD8:
	case CAM_FORMAT_YV12:
	case CAM_FORMAT_YUV422:
		unpacker_cfg = CAM_COMMON_BUS_RD_UNPACKER_FMT_PLAIN8;
		break;

	case CAM_FORMAT_NV21:
		unpacker_cfg = (plane == 1) ?
			CAM_COMMON_BUS_RD_UNPACKER_FMT_PLAIN8_SWAP :
			CAM_COMMON_BUS_RD_UNPACKER_FMT_PLAIN8;
		break;
	case CAM_FORMAT_PD10:
	case CAM_FORMAT_YUV422_10:
	case CAM_FORMAT_UBWC_P210:
	case CAM_FORMAT_PLAIN16_10:
	case CAM_FORMAT_UBWC_P010:
		unpacker_cfg = CAM_COMMON_BUS_RD_UNPACKER_FMT_PLAIN16_10;
		break;
	case CAM_FORMAT_PLAIN16_12:
		unpacker_cfg = CAM_COMMON_BUS_RD_UNPACKER_FMT_PLAIN16_12;
		break;
	case CAM_FORMAT_PLAIN16_14:
		unpacker_cfg = CAM_COMMON_BUS_RD_UNPACKER_FMT_PLAIN16_14;
		break;
	case CAM_FORMAT_PLAIN16_16:
		unpacker_cfg = CAM_COMMON_BUS_RD_UNPACKER_FMT_PLAIN16_16;
		break;
	case CAM_FORMAT_PLAIN32_20:
		unpacker_cfg = CAM_COMMON_BUS_RD_UNPACKER_FMT_PLAIN32_20;
		break;

	case CAM_FORMAT_ARGB_10:
		unpacker_cfg = CAM_COMMON_BUS_RD_UNPACKER_FMT_ARGB16_10;
		break;
	case CAM_FORMAT_ARGB_12:
		unpacker_cfg = CAM_COMMON_BUS_RD_UNPACKER_FMT_ARGB16_12;
		break;
	case CAM_FORMAT_ARGB_14:
		unpacker_cfg = CAM_COMMON_BUS_RD_UNPACKER_FMT_ARGB16_14;
		break;

	case CAM_FORMAT_PLAIN32:
	case CAM_FORMAT_ARGB:
		unpacker_cfg = CAM_COMMON_BUS_RD_UNPACKER_FMT_PLAIN32;
		break;
	case CAM_FORMAT_PLAIN64:
	case CAM_FORMAT_ARGB_16:
		unpacker_cfg = CAM_COMMON_BUS_RD_UNPACKER_FMT_PLAIN64;
		break;
	case CAM_FORMAT_GBR_TP10:
	case CAM_FORMAT_TP10:
	case CAM_FORMAT_UBWC_TP10:
		unpacker_cfg = CAM_COMMON_BUS_RD_UNPACKER_FMT_TP10;
		break;

	case CAM_FORMAT_MIPI_RAW_8:
		unpacker_cfg = CAM_COMMON_BUS_RD_UNPACKER_FMT_MIPI8;
		break;
	case CAM_FORMAT_MIPI_RAW_10:
		unpacker_cfg = CAM_COMMON_BUS_RD_UNPACKER_FMT_MIPI10;
		break;
	case CAM_FORMAT_MIPI_RAW_12:
		unpacker_cfg = CAM_COMMON_BUS_RD_UNPACKER_FMT_MIPI12;
		break;
	case CAM_FORMAT_MIPI_RAW_14:
		unpacker_cfg = CAM_COMMON_BUS_RD_UNPACKER_FMT_MIPI14;
		break;
	case CAM_FORMAT_MIPI_RAW_20:
		unpacker_cfg = CAM_COMMON_BUS_RD_UNPACKER_FMT_MIPI20;
		break;

	case CAM_FORMAT_PLAIN8_SWAP:
		unpacker_cfg = CAM_COMMON_BUS_RD_UNPACKER_FMT_PLAIN8_SWAP;
		break;

	default:
		CAM_WARN(log_type, "Unsupported format %u (plane %u)", format, plane);
		unpacker_cfg = CAM_COMMON_BUS_RD_UNPACKER_FMT_PLAIN128;
		break;
	}

	CAM_DBG(log_type, "format %u, plane %u => unpacker_cfg 0x%X",
		format, plane, unpacker_cfg);
	return unpacker_cfg;
}

static void *cam_common_bus_rd_get_usr_ptr(struct cam_common_buf_cfg *buf_cfg,
	size_t expected_size, uint32_t log_type)
{
	void *usr_ptr = NULL;
	uintptr_t cpu_addr = 0;
	size_t buf_size = 0;
	int rc = 0;

	if (!buf_cfg) {
		CAM_ERR(log_type, "NULL buf_cfg argument");
		return ERR_PTR(-EINVAL);
	}

	if (buf_cfg->handle_type == CAM_HANDLE_MEM_HANDLE) {
		rc = cam_mem_get_cpu_buf(buf_cfg->mem_handle, &cpu_addr, &buf_size);
		if (rc) {
			CAM_ERR(log_type, "Failed to get CPU buffer, rc=%d", rc);
			return ERR_PTR(rc);
		}

		/* Verify that the requested range lies within the allocated buffer */
		if (buf_cfg->offset + expected_size > buf_size) {
			CAM_ERR(log_type,
				"Size less than expected, expected size %d offset %d buff size %d",
				expected_size, buf_cfg->offset, buf_cfg->size);
			cam_mem_put_cpu_buf(buf_cfg->mem_handle);
			return ERR_PTR(-EINVAL);
		}
		usr_ptr = (void *)cpu_addr;
	} else if (buf_cfg->handle_type == CAM_HANDLE_USER_POINTER) {
		if (buf_cfg->size < expected_size) {
			CAM_ERR(log_type, "Size not valid expected %d actual %d",
				expected_size, buf_cfg->size);
			return ERR_PTR(-EINVAL);
		}
		usr_ptr = CAM_MEM_ZALLOC(expected_size, GFP_KERNEL);
		if (!usr_ptr) {
			CAM_ERR(log_type, "memory allocation failed for %zu bytes", expected_size);
			return ERR_PTR(-ENOMEM);
		}

		if (copy_from_user(usr_ptr, u64_to_user_ptr(buf_cfg->mem_handle), expected_size)) {
			CAM_ERR(log_type, "copy_from_user failed");
			CAM_MEM_FREE(usr_ptr);
			return ERR_PTR(-EFAULT);
		}
	} else {
		CAM_ERR(log_type, "Unsupported handle_type %d", buf_cfg->handle_type);
		return ERR_PTR(-EINVAL);
	}
	return usr_ptr;
}


static int cam_common_rd_bus_syscache_update(uint32_t *bus_ctx_hdl,
	struct cam_common_buf_cfg *sys_cache_buf_cfg,
	struct cam_common_bus_pass_cfg *pass_cfg,
	struct cam_common_rd_bus_res_hw_info *rd_hw_info)
{
	int rc = 0;
	struct cam_common_rd_bus_context *ctx = NULL;
	struct cam_common_rd_bus_reg_val_info *reg_val_info = NULL;
	struct cam_common_sys_cache_cfg *sys_cache_info = NULL;
	struct cam_common_rd_bus_shift_mask_info *shift_mask_info = NULL;
	struct cam_common_rd_bus_reg_offset_bus_client *client_reg = NULL;
	void *usr_ptr = NULL;
	uint32_t sys_cache_cfg = 0;
	uint32_t i, j = 0, rm_idx, client_base;

	if (!bus_ctx_hdl || !sys_cache_buf_cfg || !pass_cfg || !rd_hw_info) {
		CAM_ERR(CAM_UTIL,
			"Null argument(s): bus_ctx_hdl=%pK sys_cache_buf_cfg=%pK pass_cfg=%pK rd_hw_info=%pK",
			bus_ctx_hdl, sys_cache_buf_cfg, pass_cfg, rd_hw_info);
		return -EINVAL;
	}

	ctx = (struct cam_common_rd_bus_context *)bus_ctx_hdl;

	shift_mask_info = ctx->bus_hdl->hw_info->shift_mask_info;
	client_reg = ctx->bus_hdl->hw_info->bus_client_reg;
	reg_val_info = &pass_cfg->sys_cache_info;

	usr_ptr = cam_common_bus_rd_get_usr_ptr(sys_cache_buf_cfg,
			sizeof(struct cam_common_sys_cache_cfg), ctx->bus_hdl->hw_info->log_type);
	if (IS_ERR(usr_ptr)) {
		rc = PTR_ERR(usr_ptr);
		CAM_ERR(ctx->bus_hdl->hw_info->log_type,
			"%s[%d]: ctx %d Failed to get user pointer, rc=%d",
			ctx->bus_hdl->hw_info->hw_type, ctx->bus_hdl->hw_idx,
			ctx->ctx_id, rc);
		return rc;
	}
	sys_cache_info = (struct cam_common_sys_cache_cfg *)usr_ptr;

	sys_cache_cfg |= (sys_cache_info->cache_alloc & shift_mask_info->syscache_alloc_mask)
		<< shift_mask_info->syscache_alloc_shift;
	sys_cache_cfg |= (sys_cache_info->cache_index & shift_mask_info->syscache_index_mask)
		<< shift_mask_info->syscache_index_shift;
	sys_cache_cfg |= (sys_cache_info->cache_trtype & shift_mask_info->syscache_trtype_mask)
		<< shift_mask_info->syscache_trtype_shift;
	if (sys_cache_info->cache_min_foot_print)
		sys_cache_cfg |= BIT(shift_mask_info->syscache_min_foot_print_bit);

	CAM_DBG(ctx->bus_hdl->hw_info->log_type,
		"%s[%d]: ctx %d sys_cache_cfg=0x%08X",
		ctx->bus_hdl->hw_info->hw_type, ctx->bus_hdl->hw_idx,
		ctx->ctx_id, sys_cache_cfg);

	for (i = 0; i < rd_hw_info->max_num_planes; i++) {
		rm_idx = rd_hw_info->rm_idx[i];
		client_base = ctx->bus_hdl->client_base[rm_idx];

		CAM_RD_BUS_ADD_REG_VAL_PAIR(reg_val_info->reg_val_pair,
			MAX_REG_VAL_PAIR_SIZE, j,
			client_base + client_reg->sys_cache,
			sys_cache_cfg);

		CAM_DBG(ctx->bus_hdl->hw_info->log_type,
			"%s[%d]: ctx %d Plane %u: rm_idx=%u base=0x%08X reg=0x%08X val=0x%08X",
			ctx->bus_hdl->hw_info->hw_type, ctx->bus_hdl->hw_idx,
			ctx->ctx_id, i, rm_idx, client_base,
			reg_val_info->reg_val_pair[j - 2],
			reg_val_info->reg_val_pair[j - 1]);
	}

	reg_val_info->num_val = j;
	reg_val_info->is_valid = true;

	if (sys_cache_buf_cfg->handle_type == CAM_HANDLE_MEM_HANDLE)
		cam_mem_put_cpu_buf(sys_cache_buf_cfg->mem_handle);
	else if (sys_cache_buf_cfg->handle_type == CAM_HANDLE_USER_POINTER)
		CAM_MEM_FREE(usr_ptr);
	return 0;
}


/*
 * TP10 packs 10-bit pixels into bytes -
 * Every 3 pixels (30 bits) occupy 4 bytes (32 bits), leaving 2 bits unused
 * Alignment matters due to leftover pixels and h_init offset - refer bus programming guide
 */
static inline size_t cam_common_bus_rd_buf_width_tp10(
	uint64_t log_type, uint32_t pxls, uint32_t h_init)
{
	uint32_t rem;
	uint32_t base_bytes, extra_bytes;

	if (h_init >= 0xffff) {
		CAM_WARN(log_type,
			"h_init value 0x%x exceeds expected range clamping", h_init);
		h_init = h_init % 3;
	}

	rem = pxls % 3;

	/* Base byte calculation - full groups of 3 pixels -> 4 bytes each */
	switch (rem) {
	case 0: {
		if (pxls / 3 > U32_MAX / 4) {
			CAM_ERR(log_type, "pixel count %u too large potential overflow", pxls);
			return 0;
		}

		base_bytes = ((pxls / 3) * 4);
		/* +1 byte if h_init % 3 != 0 */
		extra_bytes = (h_init % 3 == 0) ? 0 : 1;
	}
		break;
	case 1: {
		if ((pxls - 1) / 3 > U32_MAX / 4) {
			CAM_ERR(log_type, "pixel count %u too large potential overflow", pxls);
			return 0;
		}

		base_bytes = (((pxls - 1) / 3) * 4);
		/* One leftover pixel -> +2 bytes */
		extra_bytes = 2;
	}
		break;
	case 2: {
		if ((pxls - 2) / 3 > U32_MAX / 4) {
			CAM_ERR(log_type, "pixel count %u too large potential overflow", pxls);
			return 0;
		}

		base_bytes = (((pxls - 2) / 3) * 4);
		/* Two leftover pixels -> +3 bytes, and +1 if h_init % 3 == 2 */
		extra_bytes = 3 + ((h_init % 3 == 2) ? 1 : 0);
	}
		break;
	default:
		/* Not reachable */
		base_bytes = ((pxls / 3) * 4);
		extra_bytes = 0;
		break;
	}

	return base_bytes + extra_bytes;
}

static inline void cam_common_rd_get_width_in_bytes(uint32_t fmt,
	uint32_t h_init, uint32_t pxls, uint32_t *bytes, uint64_t log_type)
{
	switch (fmt) {
	case CAM_COMMON_BUS_RD_UNPACKER_FMT_PLAIN128:
		*bytes = pxls * 16;
		break;
	case CAM_COMMON_BUS_RD_UNPACKER_FMT_PLAIN8:
		*bytes = pxls;
		break;
	case CAM_COMMON_BUS_RD_UNPACKER_FMT_PLAIN16_10:
		fallthrough;
	case CAM_COMMON_BUS_RD_UNPACKER_FMT_PLAIN16_12:
		fallthrough;
	case CAM_COMMON_BUS_RD_UNPACKER_FMT_PLAIN16_14:
		fallthrough;
	case CAM_COMMON_BUS_RD_UNPACKER_FMT_ARGB16_10:
		fallthrough;
	case CAM_COMMON_BUS_RD_UNPACKER_FMT_ARGB16_12:
		fallthrough;
	case CAM_COMMON_BUS_RD_UNPACKER_FMT_ARGB16_14:
		*bytes = pxls * 2;
		break;
	case CAM_COMMON_BUS_RD_UNPACKER_FMT_PLAIN32_20:
	case CAM_COMMON_BUS_RD_UNPACKER_FMT_PLAIN32:
		*bytes = pxls * 4;
		break;
	case CAM_COMMON_BUS_RD_UNPACKER_FMT_PLAIN64:
		*bytes = pxls;
		break;
	case CAM_COMMON_BUS_RD_UNPACKER_FMT_TP10:
		*bytes = cam_common_bus_rd_buf_width_tp10(log_type, pxls, h_init);
		break;
	case CAM_COMMON_BUS_RD_UNPACKER_FMT_MIPI8:
		*bytes = pxls;
		break;
	case CAM_COMMON_BUS_RD_UNPACKER_FMT_MIPI10:
		*bytes = ALIGN(pxls * 5, 4) / 4;
		break;
	case CAM_COMMON_BUS_RD_UNPACKER_FMT_MIPI12:
		*bytes = ALIGN(pxls * 3, 2) / 2;
		break;
	case CAM_COMMON_BUS_RD_UNPACKER_FMT_MIPI14:
		*bytes = ALIGN(pxls * 7, 4) / 4;
		break;
	default:
		CAM_WARN(log_type, "Format: %u not supported", fmt);
		*bytes = 0;
		break;
	}
}

static int cam_common_rd_bus_streamcfg_update(uint32_t *bus_ctx_hdl,
	struct cam_common_buf_cfg *stream_buf_cfg,
	struct cam_common_bus_pass_cfg *pass_cfg,
	struct cam_common_rd_bus_res_hw_info *rd_hw_info)
{
	int rc = 0;
	struct cam_common_rd_bus_context *ctx = NULL;
	struct cam_common_rd_bus_reg_val_info *reg_val_info = NULL;
	struct cam_common_rd_stream_cfg *stream_cfg = NULL;
	struct cam_common_rd_bus_shift_mask_info *shift_mask_info = NULL;
	struct cam_common_rd_bus_reg_offset_bus_client *client_reg = NULL;
	void *usr_ptr = NULL;
	uint32_t format = 0, num_planes = 0;
	uint32_t client_base = 0, rm_idx = 0, val = 0, width_in_bytes = 0, unpacker_fmt;
	uint32_t i = 0, j = 0;
	bool ubwc_fmt_enabled = false;

	if (!bus_ctx_hdl || !stream_buf_cfg || !pass_cfg || !rd_hw_info) {
		CAM_ERR(CAM_UTIL,
			"Null input pointer(s): bus_ctx_hdl=%pK stream_buf_cfg=%pK pass_cfg=%pK rd_hw_info=%pK",
			bus_ctx_hdl, stream_buf_cfg, pass_cfg, rd_hw_info);
		return -EINVAL;
	}

	ctx = (struct cam_common_rd_bus_context *)bus_ctx_hdl;

	reg_val_info = &pass_cfg->stream_cfg;
	shift_mask_info = ctx->bus_hdl->hw_info->shift_mask_info;
	client_reg = ctx->bus_hdl->hw_info->bus_client_reg;

	usr_ptr = cam_common_bus_rd_get_usr_ptr(stream_buf_cfg,
		    sizeof(struct cam_common_rd_stream_cfg), ctx->bus_hdl->hw_info->log_type);
	if (IS_ERR(usr_ptr)) {
		rc = PTR_ERR(usr_ptr);
		CAM_ERR(ctx->bus_hdl->hw_info->log_type,
			"%s[%d]: ctx %d Failed to get user pointer, rc=%d",
			ctx->bus_hdl->hw_info->hw_type, ctx->bus_hdl->hw_idx,
			ctx->ctx_id, rc);
		return rc;
	}
	stream_cfg = (struct cam_common_rd_stream_cfg *)usr_ptr;

	format = stream_cfg->stream_cfg[0].format;
	ubwc_fmt_enabled = cam_common_rd_bus_ubwc_fmt_enabled(format);
	num_planes = stream_cfg->num_valid_planes;
	if (num_planes == 0 || num_planes > rd_hw_info->max_num_planes) {
		CAM_ERR(ctx->bus_hdl->hw_info->log_type,
			"%s[%d]: ctx %d Invalid plane count %u for res 0x%x max_num_planes %d",
			ctx->bus_hdl->hw_info->hw_type, ctx->bus_hdl->hw_idx,
			ctx->ctx_id, num_planes, rd_hw_info->csl_res, rd_hw_info->max_num_planes);
		rc = -EINVAL;
		goto end;
	}

	CAM_DBG(ctx->bus_hdl->hw_info->log_type,
		"%s[%d]: ctx %d Processing stream cfg: res %x format=%u num_planes=%u",
		ctx->bus_hdl->hw_info->hw_type, ctx->bus_hdl->hw_idx,
		ctx->ctx_id, rd_hw_info->csl_res, format, num_planes);

	for (i = 0; i < num_planes; i++) {
		rm_idx = rd_hw_info->rm_idx[i];
		client_base = ctx->bus_hdl->client_base[rm_idx];

		val = 0;
		if (stream_cfg->stream_cfg[i].client_enable) {
			val |= BIT(shift_mask_info->client_en_bit);
			/* cons check bit*/
			val |= BIT(shift_mask_info->client_cons_en_bit);
		}
		CAM_RD_BUS_ADD_REG_VAL_PAIR(reg_val_info->reg_val_pair,
			MAX_REG_VAL_PAIR_SIZE, j,
			client_base + client_reg->core_cfg,
			val);

		/*
		 * CCIF meta data register: STRIPE_LOCATION[1:0], PIXEL_PATTERN[7:2],
		 * and CONTEXT_ID[21:18] (only on hardware that advertises
		 * CAM_COMMON_RD_BUS_CONTEXT_ID_SUPPORT in core_caps.cap_mask).
		 */
		val = 0;
		val |= (stream_cfg->stream_cfg[i].pix_pattern &
			shift_mask_info->pix_pattern_en_mask)
			<< shift_mask_info->pix_pattern_en_shift;
		if ((ctx->bus_hdl->hw_info->core_caps.cap_mask &
			BIT(CAM_COMMON_RD_BUS_CONTEXT_ID_SUPPORT)) &&
			stream_cfg->stream_cfg[i].spare_params.num_params >= 1 &&
			(stream_cfg->stream_cfg[i].spare_params.param_mask &
			CAM_COMMON_RD_PARAM_CONTEXT_ID))
			val |= (stream_cfg->stream_cfg[i].spare_params.params[0] &
				shift_mask_info->context_id_mask)
				<< shift_mask_info->context_id_shift;
		CAM_RD_BUS_ADD_REG_VAL_PAIR(reg_val_info->reg_val_pair,
			MAX_REG_VAL_PAIR_SIZE, j,
			client_base + client_reg->ccif_meta,
			val);
		CAM_DBG(ctx->bus_hdl->hw_info->log_type,
			"ctx %d RM 0x%x plane %u: ccif_meta 0x%x (pix_pattern=0x%x stripe_loc=%u context_id=%u)",
			ctx->ctx_id, rm_idx, i, val,
			stream_cfg->stream_cfg[i].pix_pattern,
			CAM_COMMON_BUS_STRIPE_LOCATION_FULL,
			stream_cfg->stream_cfg[i].spare_params.params[0]);

		unpacker_fmt = cam_common_rd_get_unpacker_fmt(stream_cfg->stream_cfg[i].format, i,
			ctx->bus_hdl->hw_info->log_type);

		cam_common_rd_get_width_in_bytes(unpacker_fmt,
			stream_cfg->stream_cfg[i].h_init,
			stream_cfg->stream_cfg[i].width, &width_in_bytes,
			ctx->bus_hdl->hw_info->log_type);

		CAM_RD_BUS_ADD_REG_VAL_PAIR(reg_val_info->reg_val_pair,
			MAX_REG_VAL_PAIR_SIZE, j,
			client_base + client_reg->width,
			width_in_bytes);

		/* Height */
		CAM_RD_BUS_ADD_REG_VAL_PAIR(reg_val_info->reg_val_pair,
			MAX_REG_VAL_PAIR_SIZE, j,
			client_base + client_reg->height,
			stream_cfg->stream_cfg[i].height);

		/* Stride */
		CAM_RD_BUS_ADD_REG_VAL_PAIR(reg_val_info->reg_val_pair,
			MAX_REG_VAL_PAIR_SIZE, j,
			client_base + client_reg->stride,
			stream_cfg->stream_cfg[i].stride);

		val = 0;
		/*
		 * Unpacker configuration - if ubwc detiling is enabled, set unpacker to bypass
		 */
		if (ubwc_fmt_enabled)
			unpacker_fmt = CAM_COMMON_BUS_RD_UNPACKER_FMT_PLAIN128;

		val = unpacker_fmt;
		if (cam_common_rd_get_unpacker_alignment(format, ctx->bus_hdl->hw_info->log_type))
			val |= BIT(shift_mask_info->alignment_bit);
		CAM_RD_BUS_ADD_REG_VAL_PAIR(reg_val_info->reg_val_pair,
			MAX_REG_VAL_PAIR_SIZE, j,
			client_base + client_reg->unpacker_cfg,
			val);
		CAM_DBG(ctx->bus_hdl->hw_info->log_type,
			"%s[%d]: ctx %d RM 0x%x plane %u: unpacker_cfg 0x%x",
			ctx->bus_hdl->hw_info->hw_type, ctx->bus_hdl->hw_idx,
			ctx->ctx_id, rm_idx, i, val);

		CAM_RD_BUS_ADD_REG_VAL_PAIR(reg_val_info->reg_val_pair,
			MAX_REG_VAL_PAIR_SIZE, j,
			client_base + client_reg->lat_buff_alloc,
			rd_hw_info->latency_buf_alloc[i]);

		val = 0;
		val = (stream_cfg->stream_cfg[i].h_init & shift_mask_info->x_init_mask)
			<< shift_mask_info->x_init_shift;
		val |= (stream_cfg->stream_cfg[i].y_init & shift_mask_info->y_init_mask)
			<< shift_mask_info->y_init_shift;
		CAM_RD_BUS_ADD_REG_VAL_PAIR(reg_val_info->reg_val_pair,
			MAX_REG_VAL_PAIR_SIZE, j,
			client_base + client_reg->buffer_cfg,
			val);

		CAM_DBG(ctx->bus_hdl->hw_info->log_type,
			"%s[%d]: ctx %d res 0x%x RM: %u plane: %d width_pixels: 0x%x width_in_bytes: 0x%x height: 0x%x stride: 0x%x latency_buf: 0x%x x_init: 0x%x y_init: 0x%x",
			ctx->bus_hdl->hw_info->hw_type, ctx->bus_hdl->hw_idx,
			ctx->ctx_id, rd_hw_info->csl_res, rm_idx, i,
			stream_cfg->stream_cfg[i].width,
			width_in_bytes, stream_cfg->stream_cfg[i].height,
			stream_cfg->stream_cfg[i].stride, rd_hw_info->latency_buf_alloc[i],
			stream_cfg->stream_cfg[i].h_init, stream_cfg->stream_cfg[i].y_init);
	}

	pass_cfg->num_planes = num_planes;
	pass_cfg->stream_cfg.num_val = j;
	reg_val_info->is_valid = true;

end:
	if (stream_buf_cfg->handle_type == CAM_HANDLE_MEM_HANDLE)
		cam_mem_put_cpu_buf(stream_buf_cfg->mem_handle);
	else if (stream_buf_cfg->handle_type == CAM_HANDLE_USER_POINTER)
		CAM_MEM_FREE(usr_ptr);
	return rc;
}

static int cam_common_rd_bus_stripe_update(uint32_t *bus_ctx_hdl,
	struct cam_common_buf_cfg *stripe_buf_cfg,
	struct cam_common_bus_pass_cfg *pass_cfg,
	struct cam_common_rd_bus_res_hw_info *rd_hw_info)
{
	int rc = 0, i, k;
	struct cam_common_rd_bus_context *ctx = NULL;
	struct cam_common_rd_bus_reg_val_info *reg_val_info = NULL;
	struct cam_common_striping_cfg *striping_cfg = NULL;
	struct cam_common_striping_port_info *stripe_info = NULL;
	struct cam_common_rd_bus_shift_mask_info *shift_mask_info = NULL;
	struct cam_common_rd_bus_reg_offset_bus_client *client_reg = NULL;
	uint32_t client_base = 0, rm_idx = 0, num_planes = 0;
	uint32_t *reg_val_pair = NULL;
	uint32_t j = 0;
	void *usr_ptr = NULL;

	if (!bus_ctx_hdl || !stripe_buf_cfg || !pass_cfg || !rd_hw_info) {
		CAM_ERR(CAM_UTIL,
			"Null argument(s): bus_ctx_hdl=%pK stripe_buf_cfg=%pK pass_cfg=%pK rd_hw_info=%pK",
			bus_ctx_hdl, stripe_buf_cfg, pass_cfg, rd_hw_info);
		return -EINVAL;
	}

	ctx = (struct cam_common_rd_bus_context *)bus_ctx_hdl;

	usr_ptr = cam_common_bus_rd_get_usr_ptr(stripe_buf_cfg,
			sizeof(struct cam_common_striping_cfg), ctx->bus_hdl->hw_info->log_type);
	if (IS_ERR(usr_ptr)) {
		rc = PTR_ERR(usr_ptr);
		CAM_ERR(ctx->bus_hdl->hw_info->log_type,
			"%s[%d]: ctx %d Failed to get user stripe cfg, rc=%d",
			ctx->bus_hdl->hw_info->hw_type, ctx->bus_hdl->hw_idx,
			ctx->ctx_id, rc);
		return rc;
	}
	striping_cfg = (struct cam_common_striping_cfg *)usr_ptr;

	shift_mask_info = ctx->bus_hdl->hw_info->shift_mask_info;
	client_reg = ctx->bus_hdl->hw_info->bus_client_reg;

	num_planes = pass_cfg->num_planes;
	pass_cfg->stripe_cfg.num_stripes = striping_cfg->num_stripes;

	for (i = 0; i < striping_cfg->num_stripes; i++) {
		if (!pass_cfg->stripe_cfg.stripe_info[i]) {
			pass_cfg->stripe_cfg.stripe_info[i] =
				CAM_MEM_ZALLOC(sizeof(struct cam_common_rd_bus_reg_val_info),
						GFP_KERNEL);
			if (!pass_cfg->stripe_cfg.stripe_info[i]) {
				CAM_ERR(ctx->bus_hdl->hw_info->log_type,
					"%s[%d]: ctx: %d Failed to allocate reg_val_info for res 0x%x stripe %u",
					ctx->bus_hdl->hw_info->hw_type, ctx->bus_hdl->hw_idx,
					ctx->ctx_id, rd_hw_info->csl_res, i);
				rc = -ENOMEM;
				goto err_cleanup;
			}
		}
		reg_val_info = pass_cfg->stripe_cfg.stripe_info[i];
		reg_val_pair = reg_val_info->reg_val_pair;
		j = 0;
		for (k = 0; k < num_planes; k++) {
			rm_idx = rd_hw_info->rm_idx[k];
			client_base = ctx->bus_hdl->client_base[rm_idx];
			stripe_info = &striping_cfg->stripe_info[k][i];

			CAM_RD_BUS_ADD_REG_VAL_PAIR(reg_val_info->reg_val_pair,
				MAX_REG_VAL_PAIR_SIZE, j,
				client_base + client_reg->addr_cfg,
				stripe_info->offset);

			CAM_RD_BUS_ADD_REG_VAL_PAIR(reg_val_info->reg_val_pair,
				MAX_REG_VAL_PAIR_SIZE, j,
				client_base + client_reg->width,
				stripe_info->width);

			CAM_RD_BUS_ADD_REG_VAL_PAIR(reg_val_info->reg_val_pair,
				MAX_REG_VAL_PAIR_SIZE, j,
				client_base + client_reg->height,
				stripe_info->height);

			CAM_RD_BUS_ADD_REG_VAL_PAIR(reg_val_info->reg_val_pair,
				MAX_REG_VAL_PAIR_SIZE, j,
				client_base + client_reg->buffer_cfg,
				(stripe_info->x_init & shift_mask_info->x_init_mask)
				<< shift_mask_info->x_init_shift);
		}

		pass_cfg->stripe_cfg.stripe_info[i]->num_val = j;
		reg_val_info->is_valid = true;
	}

	if (stripe_buf_cfg->handle_type == CAM_HANDLE_MEM_HANDLE)
		cam_mem_put_cpu_buf(stripe_buf_cfg->mem_handle);
	else if (stripe_buf_cfg->handle_type == CAM_HANDLE_USER_POINTER)
		CAM_MEM_FREE(usr_ptr);
	return 0;
err_cleanup:
	for (i--; i >= 0; i--) {
		if (pass_cfg->stripe_cfg.stripe_info[i]) {
			CAM_MEM_FREE(pass_cfg->stripe_cfg.stripe_info[i]);
			pass_cfg->stripe_cfg.stripe_info[i] = NULL;
		}
	}
	if (stripe_buf_cfg->handle_type == CAM_HANDLE_MEM_HANDLE)
		cam_mem_put_cpu_buf(stripe_buf_cfg->mem_handle);
	else if (stripe_buf_cfg->handle_type == CAM_HANDLE_USER_POINTER)
		CAM_MEM_FREE(usr_ptr);
	return rc;
}

static int cam_common_rd_bus_ubwc_update(uint32_t *bus_ctx_hdl,
	struct cam_common_buf_cfg *ubwc_buf_cfg,
	struct cam_common_bus_pass_cfg *pass_cfg,
	struct cam_common_rd_bus_res_hw_info *rd_hw_info)
{
	int rc = 0;
	struct cam_common_rd_bus_context *ctx = NULL;
	struct cam_common_rd_bus_reg_val_info *reg_val_info = NULL;
	struct cam_common_rd_ubwc_cfg *ubwc_cfg = NULL;
	struct cam_common_rd_bus_shift_mask_info *shift_mask_info = NULL;
	struct cam_common_rd_bus_reg_offset_bus_client *client_reg = NULL;
	uint32_t *reg_val_pair = NULL;
	uint32_t num_planes = 0, j = 0, i = 0;
	uint32_t rm_idx = 0, client_base = 0;
	uint32_t val = 0;
	void *usr_ptr = NULL;

	if (!bus_ctx_hdl || !ubwc_buf_cfg || !pass_cfg || !rd_hw_info) {
		CAM_ERR(CAM_UTIL,
			"Null pointer argument(s): bus_ctx_hdl=%pK ubwc_buf_cfg=%pK pass_cfg=%pK rd_hw_info=%pK",
			bus_ctx_hdl, ubwc_buf_cfg, pass_cfg, rd_hw_info);
		return -EINVAL;
	}

	ctx = (struct cam_common_rd_bus_context *)bus_ctx_hdl;
	reg_val_info = &pass_cfg->ubwc_cfg;
	shift_mask_info = ctx->bus_hdl->hw_info->shift_mask_info;
	client_reg = ctx->bus_hdl->hw_info->bus_client_reg;
	reg_val_pair = reg_val_info->reg_val_pair;
	usr_ptr = cam_common_bus_rd_get_usr_ptr(ubwc_buf_cfg,
			sizeof(struct cam_common_rd_ubwc_cfg), ctx->bus_hdl->hw_info->log_type);
	if (IS_ERR(usr_ptr)) {
		rc = PTR_ERR(usr_ptr);
		CAM_ERR(ctx->bus_hdl->hw_info->log_type,
			"%s[%d]: Failed to get user UBWC cfg ptr, rc=%d",
			ctx->bus_hdl->hw_info->hw_type, ctx->bus_hdl->hw_idx, rc);
		return rc;
	}
	ubwc_cfg = (struct cam_common_rd_ubwc_cfg *)usr_ptr;
	num_planes = ubwc_cfg->num_valid_planes;
	if (num_planes == 0 || ubwc_cfg->num_valid_planes > rd_hw_info->max_num_planes) {
		CAM_ERR(ctx->bus_hdl->hw_info->log_type,
			"%s[%d]: ctx: %d Invalid num_planes %d for res: 0x%x max_num_planes %d",
			ctx->bus_hdl->hw_info->hw_type, ctx->bus_hdl->hw_idx,
			ctx->ctx_id, num_planes, rd_hw_info->csl_res, rd_hw_info->max_num_planes);
		rc = -EINVAL;
		goto end;
	}

	for (i = 0; i < num_planes; i++) {
		rm_idx = rd_hw_info->rm_idx[i];
		client_base = ctx->bus_hdl->client_base[rm_idx];

		CAM_RD_BUS_ADD_REG_VAL_PAIR(reg_val_info->reg_val_pair,
			MAX_REG_VAL_PAIR_SIZE, j,
			client_base + client_reg->ubwc_stride,
			ubwc_cfg->ubwc_cfg[i].meta_stride);

		val = 0;
		if (ubwc_cfg->ubwc_cfg[i].ubwc_en)
			val |= BIT(shift_mask_info->ubwc_en_bit);

		val |= (ubwc_cfg->ubwc_cfg[i].ubwc_ver & shift_mask_info->ubwc_ver_mask) <<
			shift_mask_info->ubwc_ver_shift;

		val |= (ubwc_cfg->ubwc_cfg[i].ubwc_format & shift_mask_info->ubwc_format_mask)
			<< shift_mask_info->ubwc_format_shift;

		CAM_RD_BUS_ADD_REG_VAL_PAIR(reg_val_info->reg_val_pair,
			MAX_REG_VAL_PAIR_SIZE, j,
			client_base + client_reg->ubwc_mode_cfg0,
			val);

		CAM_RD_BUS_ADD_REG_VAL_PAIR(reg_val_info->reg_val_pair,
			MAX_REG_VAL_PAIR_SIZE, j,
			client_base + client_reg->ubwc_mode_cfg1,
			ctx->bus_hdl->hw_info->ubwc_static_ctrl);

		CAM_RD_BUS_ADD_REG_VAL_PAIR(reg_val_info->reg_val_pair,
			MAX_REG_VAL_PAIR_SIZE, j,
			client_base + client_reg->ubwc_lat_buf_alloc,
			rd_hw_info->meta_latency_buf_alloc);

		CAM_DBG(ctx->bus_hdl->hw_info->log_type,
			"%s[%d]: ctx %d res 0x%x Plane: %u: rm_idx: %u meta_stride: 0x%x mode_cfg0: 0x%x mode_cfg1: 0x%x meta_latency_alloc: 0x%x",
			ctx->bus_hdl->hw_info->hw_type, ctx->bus_hdl->hw_idx,
			ctx->ctx_id, rd_hw_info->csl_res, i, rm_idx,
			ubwc_cfg->ubwc_cfg[i].meta_stride, val,
			ctx->bus_hdl->hw_info->ubwc_static_ctrl,
			rd_hw_info->meta_latency_buf_alloc);
	}
	pass_cfg->ubwc_cfg.num_val = j;
	reg_val_info->is_valid = true;

end:
	if (ubwc_buf_cfg->handle_type == CAM_HANDLE_MEM_HANDLE)
		cam_mem_put_cpu_buf(ubwc_buf_cfg->mem_handle);
	else if (ubwc_buf_cfg->handle_type == CAM_HANDLE_USER_POINTER)
		CAM_MEM_FREE(usr_ptr);
	return rc;
}

static int cam_common_rd_bus_rm_update(uint32_t *bus_ctx_hdl,
	struct cam_common_bus_rd_port_config *port_cfg)
{
	int rc = 0;
	int i;
	struct cam_common_rd_bus_context *ctx = NULL;
	struct cam_common_rd_bus *rd_bus = NULL;
	struct cam_common_rd_bus_res_hw_info *rd_hw_info = NULL;
	struct cam_common_rd_bus_res *res = NULL;
	struct cam_common_bus_pass_cfg *pass_cfg = NULL;
	bool is_match = false;

	if (!bus_ctx_hdl || !port_cfg) {
		CAM_ERR(CAM_UTIL,
			"Invalid argument(s): bus_ctx_hdl=%pK, port_cfg=%pK",
			bus_ctx_hdl, port_cfg);
		return -EINVAL;
	}

	ctx = (struct cam_common_rd_bus_context *)bus_ctx_hdl;
	rd_bus = ctx->bus_hdl;

	list_for_each_entry(res, &ctx->res_list, list) {
		if (res->csl_res == port_cfg->res_id) {
			is_match = true;
			break;
		}
	}
	if (!is_match) {
		CAM_ERR(ctx->bus_hdl->hw_info->log_type,
			"%s[%d]: ctx: %d Resource ID 0x%x not found",
			ctx->bus_hdl->hw_info->hw_type, ctx->bus_hdl->hw_idx,
			ctx->ctx_id, port_cfg->res_id);
		return -ENODEV;
	}

	if (!(BIT(port_cfg->pass_index) & res->valid_passes)) {
		pass_cfg = CAM_MEM_ZALLOC(sizeof(*pass_cfg), GFP_KERNEL);
		if (!pass_cfg) {
			CAM_ERR(ctx->bus_hdl->hw_info->log_type,
				"%s[%d]: ctx: %d Failed to allocate pass_cfg for pass %u, res_id 0x%x",
				ctx->bus_hdl->hw_info->hw_type, ctx->bus_hdl->hw_idx,
				ctx->ctx_id, port_cfg->pass_index, port_cfg->res_id);
			return -ENOMEM;
		}
		res->valid_passes |= BIT(port_cfg->pass_index);
		pass_cfg->pass_id = port_cfg->pass_index;
		list_add_tail(&pass_cfg->list, &res->pass_list);
		CAM_DBG(ctx->bus_hdl->hw_info->log_type,
			"%s[%d]: ctx: %d Created new pass_cfg  %u for res_id 0x%x",
			ctx->bus_hdl->hw_info->hw_type, ctx->bus_hdl->hw_idx,
			ctx->ctx_id, pass_cfg->pass_id, port_cfg->res_id);
	} else {
		pass_cfg = NULL;
		is_match = false;
		list_for_each_entry(pass_cfg, &res->pass_list, list) {
			if (pass_cfg->pass_id == port_cfg->pass_index) {
				is_match = true;
				break;
			}
		}
		if (!is_match) {
			CAM_ERR(ctx->bus_hdl->hw_info->log_type,
				"%s[%d]: ctx: %d Pass %u marked valid but not found in list for res_id 0x%x",
				ctx->bus_hdl->hw_info->hw_type, ctx->bus_hdl->hw_idx,
				ctx->ctx_id, port_cfg->pass_index, port_cfg->res_id);
			return -EINVAL;
		}
		CAM_DBG(ctx->bus_hdl->hw_info->log_type,
			"%s[%d]: ctx: %d Reusing existing pass_cfg pass %u for res_id 0x%x",
			ctx->bus_hdl->hw_info->hw_type, ctx->bus_hdl->hw_idx,
			ctx->ctx_id, pass_cfg->pass_id, port_cfg->res_id);
	}

	rd_hw_info = NULL;
	for (i = 0; i < rd_bus->hw_info->num_in_res; i++) {
		if (rd_bus->hw_info->rd_hw_res_info[i].csl_res == port_cfg->res_id) {
			rd_hw_info = &rd_bus->hw_info->rd_hw_res_info[i];
			break;
		}
	}

	for (i = 0; i < port_cfg->num_valid_cfg; i++) {
		switch (port_cfg->cfg[i].cfg_type) {
		case CAM_COMMON_SYS_CACHE_CFG_TYPE:
			rc = cam_common_rd_bus_syscache_update(bus_ctx_hdl,
				&port_cfg->cfg[i], pass_cfg, rd_hw_info);
			break;
		case CAM_COMMON_STREAM_CFG_TYPE:
			rc = cam_common_rd_bus_streamcfg_update(bus_ctx_hdl,
				&port_cfg->cfg[i], pass_cfg, rd_hw_info);
			break;
		case CAM_COMMON_STRIPE_CFG_TYPE:
			rc = cam_common_rd_bus_stripe_update(bus_ctx_hdl,
				&port_cfg->cfg[i], pass_cfg, rd_hw_info);
			break;
		case CAM_COMMON_UBWC_CFG_TYPE:
			rc = cam_common_rd_bus_ubwc_update(bus_ctx_hdl,
				&port_cfg->cfg[i], pass_cfg, rd_hw_info);
			break;
		default:
			CAM_ERR(ctx->bus_hdl->hw_info->log_type,
				"%s[%d]: ctx: %d Unsupported cfg_type %u for cfg idx %d, res_id 0x%x",
				ctx->bus_hdl->hw_info->hw_type, ctx->bus_hdl->hw_idx,
				ctx->ctx_id, port_cfg->cfg[i].cfg_type, i, port_cfg->res_id);
			rc = -EINVAL;
			break;
		}

		if (rc < 0) {
			CAM_ERR(ctx->bus_hdl->hw_info->log_type,
				"%s[%d]: Update failed for ctx %d cfg idx %d (type %u), rc=%d",
				ctx->bus_hdl->hw_info->hw_type, ctx->bus_hdl->hw_idx,
				ctx->ctx_id, i, port_cfg->cfg[i].cfg_type, rc);
			break;
		}
	}
	return rc;
}

static int cam_common_rd_bus_validate_config(uint32_t *bus_ctx_hdl,
	struct cam_common_rd_bus_config *update)
{
	struct cam_common_rd_bus_context *ctx = NULL;
	struct cam_common_bus_rd_port_config *port_cfg = NULL;
	int i, rc = 0;
	int num_stripes[CAM_COMMON_RD_BUS_MAX_PASSES];

	if (!bus_ctx_hdl || !update || !update->config_blob) {
		CAM_ERR(CAM_UTIL,
			"Invalid arguments: bus_ctx_hdl=%pK, update=%pK, config_blob=%pK",
			bus_ctx_hdl, update,
			update ? update->config_blob : NULL);
		return -EINVAL;
	}

	ctx = (struct cam_common_rd_bus_context *)bus_ctx_hdl;

	for (i = 0; i < CAM_COMMON_RD_BUS_MAX_PASSES; i++)
		num_stripes[i] = -1;

	CAM_DBG(ctx->bus_hdl->hw_info->log_type,
		"%s[%d]: Validating %u ports for ctx_id=%d",
		ctx->bus_hdl->hw_info->hw_type, ctx->bus_hdl->hw_idx,
		update->config_blob->num_ports, ctx->ctx_id);

	for (i = 0; i < update->config_blob->num_ports; i++) {
		port_cfg = &update->config_blob->port_cfg[i];

		if (!(ctx->resource_acquired_mask &
			BIT_ULL(port_cfg->res_id % ctx->bus_hdl->hw_info->in_res_base))) {
			CAM_ERR(ctx->bus_hdl->hw_info->log_type,
				"%s[%d]: Port %d (res_id=%d) not acquired for ctx_id=%d",
				ctx->bus_hdl->hw_info->hw_type, ctx->bus_hdl->hw_idx,
				i, port_cfg->res_id, ctx->ctx_id);
			rc = -EINVAL;
			goto out;
		}

		if (port_cfg->pass_index >= ctx->bus_hdl->hw_info->max_supported_passes) {
			CAM_ERR(ctx->bus_hdl->hw_info->log_type,
				"%s[%d]: Invalid pass_index %d for res_id=%d (max %d) in ctx_id=%d",
				ctx->bus_hdl->hw_info->hw_type, ctx->bus_hdl->hw_idx,
				port_cfg->pass_index, port_cfg->res_id,
				ctx->bus_hdl->hw_info->max_supported_passes, ctx->ctx_id);
			rc = -EINVAL;
			goto out;
		}
	}

out:
	if (rc == 0)
		CAM_DBG(ctx->bus_hdl->hw_info->log_type,
			"%s[%d]: Read bus config validation succeeded for ctx_id=%d",
			ctx->bus_hdl->hw_info->hw_type, ctx->bus_hdl->hw_idx,
			ctx->ctx_id);
	else
		CAM_ERR(ctx->bus_hdl->hw_info->log_type,
			"%s[%d]: Read bus config validation failed (rc=%d) for ctx_id=%d",
			ctx->bus_hdl->hw_info->hw_type, ctx->bus_hdl->hw_idx,
			rc, ctx->ctx_id);

	return rc;
}

int cam_common_rd_bus_config_update(uint32_t *bus_ctx_hdl,
	struct cam_common_rd_bus_config *update)
{
	int rc = 0;
	int i = 0;
	struct cam_common_bus_rd_port_config *port_cfg = NULL;
	struct cam_common_rd_bus_context *ctx = NULL;

	if (!bus_ctx_hdl) {
		CAM_ERR(CAM_UTIL, "bus_ctx_hdl is NULL");
		return -EINVAL;
	}
	ctx = (struct cam_common_rd_bus_context *)bus_ctx_hdl;
	if (!update) {
		CAM_ERR(ctx->bus_hdl->hw_info->log_type,
			"%s[%d]: ctx: %d update pointer is NULL",
			ctx->bus_hdl->hw_info->hw_type, ctx->bus_hdl->hw_idx,
			ctx->ctx_id);
		return -EINVAL;
	}
	if (!update->config_blob) {
		CAM_ERR(ctx->bus_hdl->hw_info->log_type,
			"%s[%d]: ctx: %d config_blob is NULL",
			ctx->bus_hdl->hw_info->hw_type, ctx->bus_hdl->hw_idx,
			ctx->ctx_id);
		return -EINVAL;
	}

	rc = cam_common_rd_bus_validate_config(bus_ctx_hdl, update);
	if (rc < 0) {
		CAM_ERR(ctx->bus_hdl->hw_info->log_type,
			"%s[%d]: ctx: %d configuration validation failed (rc=%d)",
			ctx->bus_hdl->hw_info->hw_type, ctx->bus_hdl->hw_idx,
			ctx->ctx_id, rc);
		return rc;
	}

	CAM_DBG(ctx->bus_hdl->hw_info->log_type,
		"%s[%d]: ctx: %d Processing %u ports",
		ctx->bus_hdl->hw_info->hw_type, ctx->bus_hdl->hw_idx,
		ctx->ctx_id, update->config_blob->num_ports);

	for (i = 0; i < update->config_blob->num_ports; i++) {
		port_cfg = &update->config_blob->port_cfg[i];
		rc = cam_common_rd_bus_rm_update(bus_ctx_hdl, port_cfg);
		if (rc < 0) {
			CAM_ERR(ctx->bus_hdl->hw_info->log_type,
				"%s[%d]: ctx: %d rm_update failed for port %d (res_id=0x%X, rc=%d)",
				ctx->bus_hdl->hw_info->hw_type, ctx->bus_hdl->hw_idx,
				ctx->ctx_id, i, port_cfg->res_id, rc);
			break;
		}
	}
	return rc;
}

static int cam_common_rd_bus_update_cdm_buf(uint32_t num_regval_pairs,
	uint32_t remaining_size, uint32_t *reg_val_pair, uint32_t *cmd_buf_addr,
	uint32_t *used_words, struct cam_cdm_utils_ops *cdm_util_ops, uint64_t log_type)
{
	*used_words = cdm_util_ops->cdm_required_size_reg_random(
		num_regval_pairs);

	/* cdm util returns dwords, need to convert to bytes */
	if ((*used_words * 4) > remaining_size) {
		CAM_ERR(log_type,
			"Failed! Buf size:%d insufficient, expected size:%d",
			remaining_size, *used_words);
		return -ENOMEM;
	}
	cdm_util_ops->cdm_write_regrandom(
		cmd_buf_addr,
		num_regval_pairs, reg_val_pair);
	return 0;
}

int cam_common_rd_bus_get_bl_update(uint32_t *bus_ctx_hdl,
	struct cam_common_rd_bus_bl_update *io_update)
{
	struct cam_common_rd_bus_context *ctx = NULL;
	struct cam_common_rd_bus *rd_bus = NULL;
	struct cam_common_rd_bus_res *res = NULL;
	struct cam_cdm_utils_ops *cdm_util_ops = NULL;
	struct cam_common_rd_bus_res_hw_info *rd_hw_info = NULL;
	struct cam_common_bus_pass_cfg *pass_cfg = NULL;
	int i, j = 0, num_regval_pairs, size, rc = 0;
	int regval_pair[32] = {0};
	uint32_t *cmd_buf_addr = NULL;
	uint32_t client_base, iova_addr = 0, img_offset = 0;
	bool is_match = false;

	if (!bus_ctx_hdl || !io_update) {
		CAM_ERR(CAM_UTIL, "NULL pointer(s): bus_ctx_hdl=%pK, io_update=%pK",
			bus_ctx_hdl, io_update);
		return -EINVAL;
	}

	ctx = (struct cam_common_rd_bus_context *)bus_ctx_hdl;
	rd_bus = ctx->bus_hdl;
	cdm_util_ops = (struct cam_cdm_utils_ops *)io_update->cdm_ops;
	if (!(ctx->resource_acquired_mask &
		BIT_ULL(io_update->csl_res % ctx->bus_hdl->hw_info->in_res_base))) {
		CAM_ERR(ctx->bus_hdl->hw_info->log_type,
			"%s[%d]: ctx %d CSL resource %d not acquired",
			ctx->bus_hdl->hw_info->hw_type, ctx->bus_hdl->hw_idx,
			ctx->ctx_id, io_update->csl_res);
		return -EINVAL;
	}


	for (i = 0; i < rd_bus->hw_info->num_in_res; i++) {
		if (rd_bus->hw_info->rd_hw_res_info[i].csl_res == io_update->csl_res) {
			rd_hw_info = &rd_bus->hw_info->rd_hw_res_info[i];
			break;
		}
	}
	if (!rd_hw_info) {
		CAM_ERR(ctx->bus_hdl->hw_info->log_type,
			"%s[%d]: ctx: %d No HW info for CSL resource %d",
			ctx->bus_hdl->hw_info->hw_type, ctx->bus_hdl->hw_idx,
			ctx->ctx_id, io_update->csl_res);
		return -EINVAL;
	}

	if (io_update->num_planes > rd_hw_info->max_num_planes) {
		CAM_ERR(ctx->bus_hdl->hw_info->log_type,
			"%s[%d]: ctx %d num_planes %d exceeds max %d for CSL resource %d",
			ctx->bus_hdl->hw_info->hw_type, ctx->bus_hdl->hw_idx,
			ctx->ctx_id, io_update->num_planes, rd_hw_info->max_num_planes,
			io_update->csl_res);
		return -EINVAL;
	}
	list_for_each_entry(res, &ctx->res_list, list) {
		if (res->csl_res == io_update->csl_res) {
			is_match = true;
			break;
		}
	}
	if (!is_match) {
		CAM_ERR(ctx->bus_hdl->hw_info->log_type,
			"%s[%d]: ctx: %d Resource entry not found for CSL %d",
			ctx->bus_hdl->hw_info->hw_type, ctx->bus_hdl->hw_idx,
			ctx->ctx_id, io_update->csl_res);
		return -EINVAL;
	}

	is_match = false;
	list_for_each_entry(pass_cfg, &res->pass_list, list) {
		if (pass_cfg->pass_id == io_update->pass_idx) {
			is_match = true;
			break;
		}
	}
	if (!is_match) {
		CAM_ERR(ctx->bus_hdl->hw_info->log_type,
			"%s[%d]: ctx: %d Pass %d not found for CSL %d",
			ctx->bus_hdl->hw_info->hw_type, ctx->bus_hdl->hw_idx,
			ctx->ctx_id, io_update->pass_idx, io_update->csl_res);
		return -EINVAL;
	}

	if (!io_update->is_stripe_based && pass_cfg->stripe_cfg.num_stripes > 0) {
		CAM_ERR(ctx->bus_hdl->hw_info->log_type,
			"%s[%d]: ctx %d Frame based update requested but pass %d has %d stripes",
			ctx->bus_hdl->hw_info->hw_type, ctx->bus_hdl->hw_idx,
			ctx->ctx_id, io_update->pass_idx, pass_cfg->stripe_cfg.num_stripes);
		return -EINVAL;
	}
	if (io_update->is_stripe_based &&
		io_update->stripe_idx >= pass_cfg->stripe_cfg.num_stripes) {
		CAM_ERR(ctx->bus_hdl->hw_info->log_type,
			"%s[%d]: ctx %d Requested stripe %d exceeds available %d for pass %d",
			ctx->bus_hdl->hw_info->hw_type, ctx->bus_hdl->hw_idx,
			ctx->ctx_id, io_update->stripe_idx, pass_cfg->stripe_cfg.num_stripes,
			io_update->pass_idx);
		return -EINVAL;
	}

	io_update->size = 0;
	cmd_buf_addr = io_update->cpu_addr;

	if (pass_cfg->stream_cfg.is_valid) {
		rc = cam_common_rd_bus_update_cdm_buf(pass_cfg->stream_cfg.num_val / 2,
			io_update->remaining_size, pass_cfg->stream_cfg.reg_val_pair,
			cmd_buf_addr, &size, cdm_util_ops, ctx->bus_hdl->hw_info->log_type);
		if (rc) {
			CAM_ERR(ctx->bus_hdl->hw_info->log_type,
				"%s[%d]: ctx %d res 0x%x cmd buffer packing failed for stream_cfg",
				ctx->bus_hdl->hw_info->hw_type, ctx->bus_hdl->hw_idx,
				ctx->ctx_id, io_update->csl_res);
			return rc;
		}
		CAM_DBG(ctx->bus_hdl->hw_info->log_type,
			"%s[%d]: ctx %d res 0x%x cmd buffer packed for stream_cfg num_regval_pair %d",
			ctx->bus_hdl->hw_info->hw_type, ctx->bus_hdl->hw_idx,
			ctx->ctx_id, io_update->csl_res, pass_cfg->stream_cfg.num_val / 2);
		cmd_buf_addr += size;
		io_update->size += size * 4;
		io_update->remaining_size -= (size*4);
		cam_common_rd_bus_try_dump_pairs(io_update->dump_addr,
			io_update->remaining_dump_size,
			pass_cfg->stream_cfg.reg_val_pair,
			pass_cfg->stream_cfg.num_val,
			ctx->bus_hdl->hw_info->log_type, ctx->ctx_id);
	}

	if (pass_cfg->sys_cache_info.is_valid) {
		rc = cam_common_rd_bus_update_cdm_buf(pass_cfg->sys_cache_info.num_val / 2,
			io_update->remaining_size, pass_cfg->sys_cache_info.reg_val_pair,
			cmd_buf_addr, &size, cdm_util_ops, ctx->bus_hdl->hw_info->log_type);
		if (rc) {
			CAM_ERR(ctx->bus_hdl->hw_info->log_type,
				"%s[%d]: ctx %d res 0x%x cmd buffer packing failed for syscache_cfg",
				ctx->bus_hdl->hw_info->hw_type, ctx->bus_hdl->hw_idx,
				ctx->ctx_id, io_update->csl_res);
			return rc;
		}
		CAM_DBG(ctx->bus_hdl->hw_info->log_type,
			"%s[%d]: ctx %d res 0x%x cmd buffer packed for syscache_cfg num_regval_pair %d",
			ctx->bus_hdl->hw_info->hw_type, ctx->bus_hdl->hw_idx,
			ctx->ctx_id, io_update->csl_res, pass_cfg->sys_cache_info.num_val / 2);
		cmd_buf_addr += size;
		io_update->size += size * 4;
		io_update->remaining_size -= (size*4);
		cam_common_rd_bus_try_dump_pairs(io_update->dump_addr,
			io_update->remaining_dump_size,
			pass_cfg->sys_cache_info.reg_val_pair,
			pass_cfg->sys_cache_info.num_val,
			ctx->bus_hdl->hw_info->log_type, ctx->ctx_id);
	}

	if (pass_cfg->ubwc_cfg.is_valid) {
		rc = cam_common_rd_bus_update_cdm_buf(pass_cfg->ubwc_cfg.num_val / 2,
			io_update->remaining_size, pass_cfg->ubwc_cfg.reg_val_pair,
			cmd_buf_addr, &size, cdm_util_ops, ctx->bus_hdl->hw_info->log_type);
		if (rc) {
			CAM_ERR(ctx->bus_hdl->hw_info->log_type,
				"%s[%d]: ctx %d res 0x%x cmd buffer packing failed for ubwc_cfg",
				ctx->bus_hdl->hw_info->hw_type, ctx->bus_hdl->hw_idx,
				ctx->ctx_id, io_update->csl_res);
			return rc;
		}
		CAM_DBG(ctx->bus_hdl->hw_info->log_type,
			"%s[%d]: ctx %d res 0x%x cmd buffer packed for ubwc_cfg num_regval_pair %d",
			ctx->bus_hdl->hw_info->hw_type, ctx->bus_hdl->hw_idx,
			ctx->ctx_id, io_update->csl_res, pass_cfg->ubwc_cfg.num_val / 2);
		cmd_buf_addr += size;
		io_update->size += size * 4;
		io_update->remaining_size -= (size*4);
		cam_common_rd_bus_try_dump_pairs(io_update->dump_addr,
			io_update->remaining_dump_size,
			pass_cfg->ubwc_cfg.reg_val_pair,
			pass_cfg->ubwc_cfg.num_val,
			ctx->bus_hdl->hw_info->log_type, ctx->ctx_id);
	}

	if (io_update->is_stripe_based) {
		rc = cam_common_rd_bus_update_cdm_buf(
			pass_cfg->stripe_cfg.stripe_info[io_update->stripe_idx]->num_val / 2,
			io_update->remaining_size,
			pass_cfg->stripe_cfg.stripe_info[io_update->stripe_idx]->reg_val_pair,
			cmd_buf_addr, &size, cdm_util_ops, ctx->bus_hdl->hw_info->log_type);
		if (rc) {
			CAM_ERR(ctx->bus_hdl->hw_info->log_type,
				"%s[%d]: ctx %d res 0x%x stripe_idx %d cmdbuff pack failed for stripe_cfg",
				ctx->bus_hdl->hw_info->hw_type, ctx->bus_hdl->hw_idx,
				ctx->ctx_id, io_update->csl_res, io_update->stripe_idx);
			return rc;
		}
		CAM_DBG(ctx->bus_hdl->hw_info->log_type,
			"%s[%d]: ctx %d res 0x%x stripe_idx %d cmdbuff packed for stripe_cfg num_regval_pair %d",
			ctx->bus_hdl->hw_info->hw_type, ctx->bus_hdl->hw_idx,
			ctx->ctx_id, io_update->csl_res, io_update->stripe_idx,
			pass_cfg->stripe_cfg.stripe_info[io_update->stripe_idx]->num_val / 2);
		cmd_buf_addr += size;
		io_update->size += size * 4;
		io_update->remaining_size -= (size*4);
		cam_common_rd_bus_try_dump_pairs(io_update->dump_addr,
			io_update->remaining_dump_size,
			pass_cfg->stripe_cfg.stripe_info[io_update->stripe_idx]->reg_val_pair,
			pass_cfg->stripe_cfg.stripe_info[io_update->stripe_idx]->num_val,
			ctx->bus_hdl->hw_info->log_type, ctx->ctx_id);
	}

	for (i = 0; i < io_update->num_planes; i++) {
		client_base = ctx->bus_hdl->client_base[rd_hw_info->rm_idx[i]];
		if (io_update->plane_io[i].valid_addr_mask & BIT(CAM_COMMON_RD_BUS_IMAGE_ADDR)) {
			img_offset =
				CAM_36BIT_INTF_GET_IOVA_OFFSET(io_update->plane_io[i].image_addr);
			iova_addr = CAM_36BIT_INTF_GET_IOVA_BASE(io_update->plane_io[i].image_addr);
			regval_pair[j++] = client_base +
						rd_bus->hw_info->bus_client_reg->image_addr;
			regval_pair[j++] = iova_addr;
			regval_pair[j++] = client_base +
						rd_bus->hw_info->bus_client_reg->addr_cfg;
			regval_pair[j++] = img_offset;
			CAM_DBG(ctx->bus_hdl->hw_info->log_type,
				"%s[%d]: ctx: %d Res: %u plane: %u added image_addr: 0x%x offset: 0x%x",
				ctx->bus_hdl->hw_info->hw_type, ctx->bus_hdl->hw_idx,
				ctx->ctx_id, io_update->csl_res, i, iova_addr, img_offset);
		}
		if (io_update->plane_io[i].valid_addr_mask &
			BIT(CAM_COMMON_RD_BUS_UBWC_META_ADDR)) {
			iova_addr =
				CAM_36BIT_INTF_GET_IOVA_BASE(io_update->plane_io[i].ubwc_meta_addr);

			regval_pair[j++] = client_base + rd_bus->hw_info->bus_client_reg->ubwc_addr;
			regval_pair[j++] = iova_addr;
			CAM_DBG(ctx->bus_hdl->hw_info->log_type,
				"%s[%d]: ctx: %d Res: %u plane: %d added ubwc_meta 0x%x",
				ctx->bus_hdl->hw_info->hw_type, ctx->bus_hdl->hw_idx,
				ctx->ctx_id, io_update->csl_res, i, iova_addr);
		}
	}

	num_regval_pairs = j / 2;

	if (num_regval_pairs) {
		rc = cam_common_rd_bus_update_cdm_buf(num_regval_pairs,
			io_update->remaining_size, regval_pair,
			cmd_buf_addr, &size, cdm_util_ops, ctx->bus_hdl->hw_info->log_type);
		if (rc) {
			CAM_ERR(ctx->bus_hdl->hw_info->log_type,
				"%s[%d]: ctx %d res 0x%x cmd buffer packing failed for addresses",
				ctx->bus_hdl->hw_info->hw_type, ctx->bus_hdl->hw_idx,
				ctx->ctx_id, io_update->csl_res);
			return rc;
		}
		CAM_DBG(ctx->bus_hdl->hw_info->log_type,
			"%s[%d]: ctx %d res 0x%x cmd buffer packed for addresses num_regval_pair %d",
			ctx->bus_hdl->hw_info->hw_type, ctx->bus_hdl->hw_idx,
			ctx->ctx_id, io_update->csl_res, num_regval_pairs);
		cmd_buf_addr += size;
		io_update->size += size * 4;
		io_update->remaining_size -= (size*4);
		cam_common_rd_bus_try_dump_pairs(io_update->dump_addr,
			io_update->remaining_dump_size,
			regval_pair, (size_t)j,
			ctx->bus_hdl->hw_info->log_type, ctx->ctx_id);
	}
	return 0;
}

int cam_common_rd_bus_disable_all_rm(uint32_t *bus_ctx_hdl,
	struct cam_common_rd_bus_go_cmd *disable_cmd)
{
	struct cam_common_rd_bus_context *ctx = NULL;
	struct cam_common_rd_bus *rd_bus = NULL;
	int j = 0, num_regval_pairs, size, rc = 0;
	int regval_pair[48];
	uint32_t *cmd_buf_addr, client_idx, client_base;
	uint64_t valid_mask;
	struct cam_cdm_utils_ops         *cdm_util_ops = NULL;

	if (!bus_ctx_hdl || !disable_cmd) {
		CAM_ERR(CAM_UTIL, "NULL pointer(s): bus_ctx_hdl=%pK, go_cmd=%pK",
			bus_ctx_hdl, disable_cmd);
		return -EINVAL;
	}

	ctx = (struct cam_common_rd_bus_context *) bus_ctx_hdl;
	rd_bus = ctx->bus_hdl;
	cdm_util_ops = (struct cam_cdm_utils_ops *)disable_cmd->cdm_ops;

	valid_mask = rd_bus->hw_info->core_caps.valid_rm_client_mask;
	while (valid_mask) {
		client_idx = ffs(valid_mask) - 1;
		client_base = rd_bus->client_base[client_idx];

		regval_pair[j++] = client_base + rd_bus->hw_info->bus_client_reg->core_cfg;
		regval_pair[j++] = 0;

		valid_mask &= ~BIT_ULL(client_idx);
		CAM_DBG(rd_bus->hw_info->log_type, "%s[%d]: Disabling client %d ctx %d",
			rd_bus->hw_info->hw_type, rd_bus->hw_idx,
			client_idx, ctx->ctx_id);
	}

	num_regval_pairs = j / 2;
	cmd_buf_addr = disable_cmd->cpu_addr;

	if (num_regval_pairs) {
		rc = cam_common_rd_bus_update_cdm_buf(num_regval_pairs,
			disable_cmd->remaining_size, regval_pair,
			cmd_buf_addr, &size, cdm_util_ops, ctx->bus_hdl->hw_info->log_type);
		if (rc) {
			CAM_ERR(ctx->bus_hdl->hw_info->log_type,
				"%s[%d]: ctx %d cmd buffer packing failed",
				ctx->bus_hdl->hw_info->hw_type, ctx->bus_hdl->hw_idx,
				ctx->ctx_id);
			return rc;
		}
		CAM_DBG(ctx->bus_hdl->hw_info->log_type,
			"%s[%d]: ctx %d cmd buffer packed num_regval_pair %d",
			ctx->bus_hdl->hw_info->hw_type, ctx->bus_hdl->hw_idx,
			ctx->ctx_id, num_regval_pairs);
		disable_cmd->size = size;
		disable_cmd->remaining_size -= (size*4);
		cam_common_rd_bus_try_dump_pairs(disable_cmd->dump_addr,
			disable_cmd->remaining_dump_size, regval_pair,
			(size_t)j, ctx->bus_hdl->hw_info->log_type, ctx->ctx_id);
	}
	return 0;
}

int cam_common_rd_bus_go_cmd(uint32_t *bus_ctx_hdl, struct cam_common_rd_bus_go_cmd *go_cmd)
{
	struct cam_common_rd_bus_context *ctx = NULL;
	struct cam_common_rd_bus *rd_bus = NULL;
	int j = 0, num_regval_pairs, size, rc = 0;
	int regval_pair[48];
	uint32_t *cmd_buf_addr;
	struct cam_cdm_utils_ops         *cdm_util_ops = NULL;

	if (!bus_ctx_hdl || !go_cmd) {
		CAM_ERR(CAM_UTIL, "NULL pointer(s): bus_ctx_hdl=%pK, go_cmd=%pK",
			bus_ctx_hdl, go_cmd);
		return -EINVAL;
	}

	ctx = (struct cam_common_rd_bus_context *) bus_ctx_hdl;
	rd_bus = ctx->bus_hdl;
	cdm_util_ops = (struct cam_cdm_utils_ops *)go_cmd->cdm_ops;

	regval_pair[j++] = rd_bus->hw_info->rd_bus_base + rd_bus->hw_info->common_reg->input_if_cmd;
	regval_pair[j++] = 1;

	num_regval_pairs = j / 2;
	cmd_buf_addr = go_cmd->cpu_addr;

	if (num_regval_pairs) {
		rc = cam_common_rd_bus_update_cdm_buf(num_regval_pairs,
			go_cmd->remaining_size, regval_pair,
			cmd_buf_addr, &size, cdm_util_ops, ctx->bus_hdl->hw_info->log_type);
		if (rc) {
			CAM_ERR(ctx->bus_hdl->hw_info->log_type,
				"%s[%d]: ctx %d cmd buffer packing failed",
				ctx->bus_hdl->hw_info->hw_type, ctx->bus_hdl->hw_idx,
				ctx->ctx_id);
			return rc;
		}
		CAM_DBG(ctx->bus_hdl->hw_info->log_type,
			"%s[%d]: ctx %d cmd buffer packed num_regval_pair %d",
			ctx->bus_hdl->hw_info->hw_type, ctx->bus_hdl->hw_idx,
			ctx->ctx_id, num_regval_pairs);
		go_cmd->size = size;
		go_cmd->remaining_size -= (size*4);
		cam_common_rd_bus_try_dump_pairs(go_cmd->dump_addr,
			go_cmd->remaining_dump_size, regval_pair,
			(size_t)j, ctx->bus_hdl->hw_info->log_type, ctx->ctx_id);
	}
	return 0;
}

int cam_common_rd_bus_release(uint32_t *bus_ctx_hdl, uint32_t csl_res)
{
	struct cam_common_rd_bus_context *ctx = NULL;
	struct cam_common_rd_bus_res   *res = NULL;
	struct cam_common_bus_pass_cfg *pass_cfg = NULL, *tpass_cfg = NULL;
	int i, rc = 0;

	/* Validate input handle */
	if (!bus_ctx_hdl) {
		CAM_ERR(CAM_UTIL, "NULL bus context handle");
		return -EINVAL;
	}
	ctx = (struct cam_common_rd_bus_context *)bus_ctx_hdl;

	if (!(ctx->resource_acquired_mask &
		BIT_ULL(csl_res % ctx->bus_hdl->hw_info->in_res_base))) {
		CAM_ERR(ctx->bus_hdl->hw_info->log_type,
			"%s[%d]: ctx %d Resource 0x%x not acquired",
			ctx->bus_hdl->hw_info->hw_type, ctx->bus_hdl->hw_idx,
			ctx->ctx_id, csl_res);
		return -EINVAL;
	}

	list_for_each_entry(res, &ctx->res_list, list)
		if (res->csl_res == csl_res)
			break;

	list_for_each_entry_safe(pass_cfg, tpass_cfg, &res->pass_list, list) {
		for (i = 0; i < CAM_COMMON_BUS_MAX_STRIPES; i++) {
			if (!pass_cfg->stripe_cfg.stripe_info[i])
				break;
			CAM_MEM_FREE(pass_cfg->stripe_cfg.stripe_info[i]);
			pass_cfg->stripe_cfg.stripe_info[i] = NULL;
		}
		list_del_init(&pass_cfg->list);
		CAM_MEM_FREE(pass_cfg);
		pass_cfg = NULL;
	}

	list_del_init(&res->list);
	CAM_MEM_FREE(res);
	res = NULL;

	if (!ctx->bus_hdl->hw_info->is_res_sharing)
		ctx->bus_hdl->resource_acquired_mask &=
			~BIT_ULL(csl_res % ctx->bus_hdl->hw_info->in_res_base);
	ctx->resource_acquired_mask &= ~BIT_ULL(csl_res % ctx->bus_hdl->hw_info->in_res_base);

	CAM_DBG(ctx->bus_hdl->hw_info->log_type,
		"%s[%d]: ctx: %d Released read bus resource 0x%x",
		ctx->bus_hdl->hw_info->hw_type, ctx->bus_hdl->hw_idx,
		ctx->ctx_id, csl_res);
	return rc;
}

int cam_common_rd_bus_top_release(uint32_t *bus_ctx_hdl)
{
	struct cam_common_rd_bus_context *ctx = (struct cam_common_rd_bus_context *) bus_ctx_hdl;
	struct cam_common_rd_bus_res   *res, *tres;

	list_for_each_entry_safe(res, tres, &ctx->res_list, list) {
		CAM_WARN(ctx->bus_hdl->hw_info->log_type,
			"%s[%d]: res 0x%x not released for ctx %d",
			ctx->bus_hdl->hw_info->hw_type, ctx->bus_hdl->hw_idx,
			res->csl_res, ctx->ctx_id);
		cam_common_rd_bus_release(bus_ctx_hdl, res->csl_res);
	}
	CAM_DBG(ctx->bus_hdl->hw_info->log_type,
		"%s[%d]: releasing ctx %d",
		ctx->bus_hdl->hw_info->hw_type, ctx->bus_hdl->hw_idx,
		ctx->ctx_id);
	list_del_init(&ctx->list);
	CAM_MEM_FREE(ctx);
	return 0;
}

int cam_common_rd_bus_deinit(uint32_t *bus_hdl)
{
	int rc = 0, ctx_rc;
	struct cam_common_rd_bus *rd_bus = (struct cam_common_rd_bus *) bus_hdl;
	struct cam_common_rd_bus_context *ctx, *tctx;

	list_for_each_entry_safe(ctx, tctx, &rd_bus->ctx_list, list) {
		CAM_WARN(rd_bus->hw_info->log_type, "%s[%d]: ctx %d not released",
			rd_bus->hw_info->hw_type, rd_bus->hw_idx, ctx->ctx_id);
		ctx_rc = cam_common_rd_bus_top_release((uint32_t *)ctx);
		if (ctx_rc) {
			CAM_ERR(rd_bus->hw_info->log_type,
				"%s[%d]: Failed to release context %d rc=%d",
				rd_bus->hw_info->hw_type, rd_bus->hw_idx,
				ctx->ctx_id, ctx_rc);
			rc = ctx_rc;
		}
	}
	CAM_MEM_FREE(rd_bus);
	return rc;
}

int cam_common_rd_bus_get_res_for_mid(
	struct cam_common_rd_bus_hw_info *hw_info,
	uint32_t mid, uint32_t *out_res_id)
{
	int i, plane, j;
	uint32_t client_idx;

	if (!hw_info || !out_res_id)
		return -EINVAL;

	for (i = 0; i < hw_info->num_in_res; i++) {
		for (plane = 0; plane < hw_info->rd_hw_res_info[i].max_num_planes; plane++) {
			client_idx = hw_info->rd_hw_res_info[i].rm_idx[plane];
			for (j = 0; j < hw_info->client_caps[client_idx].num_mid; j++) {
				if (hw_info->client_caps[client_idx].mid[j] == mid) {
					*out_res_id = hw_info->rd_hw_res_info[i].csl_res;
					return 0;
				}
			}
		}
	}

	return -ENOENT;
}
