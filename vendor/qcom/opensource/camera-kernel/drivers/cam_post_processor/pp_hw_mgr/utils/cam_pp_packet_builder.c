// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 */

#include "cam_pp_packet_builder.h"
#include "cam_debug_util.h"
#include "cam_cdm_util.h"
#include "cam_mem_mgr_api.h"

static int __cam_pp_hw_clear_cdm_comp_events(
	uint32_t mask0, uint32_t mask1, uint32_t *kmd_buf_remain_size,
	uint32_t **kmd_buf_ptr, struct cam_cdm_utils_ops *cdm_ops)
{
	uint32_t size = cdm_ops->cdm_required_size_clear_comp_event();

	if ((size * sizeof(uint32_t)) > *kmd_buf_remain_size) {
		CAM_ERR(CAM_PP, "Insufficient size expected: %u remaining: %u",
			(size * 4), *kmd_buf_remain_size);
		return -EINVAL;
	}

	*kmd_buf_remain_size -= (size * sizeof(uint32_t));
	*kmd_buf_ptr = cdm_ops->cdm_write_clear_comp_event(*kmd_buf_ptr, mask0, mask1);

	return 0;
}

static int __cam_pp_hw_write_cdm_indirect(
	uint32_t *kmd_buf_remain_size, dma_addr_t iova_addr,
	uint32_t buf_len, uint32_t **kmd_buf_ptr, struct cam_cdm_utils_ops *cdm_ops)
{
	uint32_t size = cdm_ops->cdm_required_size_indirect();

	if ((size * sizeof(uint32_t)) > *kmd_buf_remain_size) {
		CAM_ERR(CAM_PP, "Insufficient size expected: %u remaining: %u",
			(size * sizeof(uint32_t)), *kmd_buf_remain_size);
		return -EINVAL;
	}

	*kmd_buf_remain_size -= (size * sizeof(uint32_t));
	*kmd_buf_ptr = cdm_ops->cdm_write_indirect(*kmd_buf_ptr, iova_addr, buf_len);

	return 0;
}

static int __cam_pp_hw_write_cdm_dmi(
	uint32_t *kmd_buf_remain_size, uint32_t **kmd_buf_ptr,
	uint32_t *temp_ptr, struct cam_cdm_utils_ops *cdm_ops)
{
	uint32_t *status;
	uint32_t size = cdm_ops->cdm_required_size_dmi();

	if ((size * sizeof(uint32_t)) > *kmd_buf_remain_size) {
		CAM_ERR(CAM_PP, "Insufficient size expected: %u remaining: %u",
			(size * sizeof(uint32_t)), *kmd_buf_remain_size);
		return -EINVAL;
	}

	status = cam_cdm_util_write_dmi(temp_ptr, *kmd_buf_ptr);
	if (IS_ERR_OR_NULL(status))
		return PTR_ERR(status);

	*kmd_buf_ptr = status;
	*kmd_buf_remain_size -= (size * sizeof(uint32_t));
	return 0;
}

static int __cam_pp_hw_wait_cdm_comp_events(
	uint32_t mask0, uint32_t mask1, uint32_t *kmd_buf_remain_size,
	uint32_t **kmd_buf_ptr, struct cam_cdm_utils_ops *cdm_ops)
{
	uint32_t size = cdm_ops->cdm_required_size_comp_wait();

	if ((size * sizeof(uint32_t)) > *kmd_buf_remain_size) {
		CAM_ERR(CAM_PP, "Insufficient size expected: %u remaining: %u",
			(size * sizeof(uint32_t)), *kmd_buf_remain_size);
		return -EINVAL;
	}

	*kmd_buf_remain_size -= (size * sizeof(uint32_t));
	*kmd_buf_ptr = cdm_ops->cdm_write_wait_comp_event(*kmd_buf_ptr, mask0, mask1);

	return 0;
}

static inline int __cam_pp_hw_validate_cmd_buf_offsets_size(
	struct cam_pp_cmd_buf_info *frame_cmd_buf, size_t cmd_buf_size)
{
	if ((cmd_buf_size <= frame_cmd_buf->offset) ||
		(frame_cmd_buf->size < frame_cmd_buf->length_used) ||
		((cmd_buf_size - frame_cmd_buf->offset) < frame_cmd_buf->length_used) ||
		!frame_cmd_buf->length_used) {
		CAM_ERR(CAM_PP,
			"Insufficient/invalid size: cmd_buf_size: %u offset: %u frame_size: %u length_used: %u remaining: %u expected: %u",
			cmd_buf_size, frame_cmd_buf->offset, frame_cmd_buf->size,
			frame_cmd_buf->length_used, (cmd_buf_size - frame_cmd_buf->offset),
			(frame_cmd_buf->length_used * sizeof(uint32_t)));
		return -EINVAL;
	}

	return 0;
}

static int __cam_pp_hw_populate_hw_update_entry(
	uint32_t len, bool set_arb,
	struct cam_pp_hw_cdm_bl_prep_params *prep_params)
{
	struct cam_hw_prepare_update_args *prepare = prep_params->prepare;
	int num_ent = prepare->num_hw_update_entries;

	prepare->hw_update_entries[num_ent].handle =
		prep_params->kmd_buf_info->handle;
	prepare->hw_update_entries[num_ent].offset =
		prep_params->kmd_buf_info->offset;
	prepare->hw_update_entries[num_ent].len = len;
	prepare->hw_update_entries[num_ent].set_arb = set_arb;

	prepare->num_hw_update_entries++;
	prep_params->kmd_buf_info->offset += len;
	prep_params->kmd_buf_info->used_bytes += len;

	CAM_DBG(CAM_PP,
		"%s entry: %d hdl: 0x%x offset: %u len: %u arb: %s used_bytes: %u",
		prep_params->caller_id, num_ent, prep_params->kmd_buf_info->handle,
		prepare->hw_update_entries[num_ent].offset, len,
		CAM_BOOL_TO_YESNO(set_arb), prep_params->kmd_buf_info->used_bytes);

	return 0;
}

static int __cam_pp_hw_prepare_cmd_buf_util(
	struct cam_pp_hw_cdm_bl_prep_params *prep_params,
	uint32_t **kmd_buf_ptr, uint16_t frame_idx, uint32_t *kmd_buf_remain_size,
	struct cam_pp_config_meta *pp_config_meta, uint32_t buf_type,
	uint32_t buffering_type_mask, uint32_t pass_idx, uint32_t stripe_idx)
{
	int rc = 0;
	size_t len;
	dma_addr_t iova_addr;
	uintptr_t cpu_addr;
	struct cam_pp_cmd_buf_info *frame_cmd_buf;
	bool dump_query = (buf_type == CAM_PP_CMD_BUF_FOR_DUMP);
	const char *caller_id_loc = prep_params->caller_id;

	for (int j = 0; j < pp_config_meta->num_cmd_bufs[frame_idx]; j++) {
		frame_cmd_buf = &pp_config_meta->cmd_buf[frame_idx][j];

		CAM_DBG(CAM_PP,
			"%s frame: %u cmd_buf_idx: %d scope: %u buf_type: %u pass_idx: %u [processing scope: %u buf_type_mask: %x pass_idx: %u stripe_idx: %u]",
			caller_id_loc, frame_idx, j, frame_cmd_buf->cmd_buf_scope,
			frame_cmd_buf->cmd_buf_type, frame_cmd_buf->pass_index,
			buf_type, buffering_type_mask, pass_idx, stripe_idx);

		/* Skip if buffer scope does not match the requested type */
		if (frame_cmd_buf->cmd_buf_scope != buf_type)
			continue;

		/*
		 * --- Dump scope handling: detect & return, never process here ---
		 * If a dump-scoped buffer matches this pass/stripe, return its index
		 * for the caller to handle elsewhere
		 */
		if (dump_query) {
			if (frame_cmd_buf->pass_index != pass_idx)
				continue;

			if (prep_params->striping_en &&
				frame_cmd_buf->stripe_index != stripe_idx)
				continue;

			return j;
		}

		/* Skip if pass index does not match for pass scoped buffers */
		if ((frame_cmd_buf->cmd_buf_scope == CAM_PP_CMD_BUF_FOR_PASS)
			&& (frame_cmd_buf->pass_index != pass_idx))
			continue;

		/* Skip if pass or stripe index does not match for stripe scoped buffers */
		if ((frame_cmd_buf->cmd_buf_scope == CAM_PP_CMD_BUF_FOR_STRIPE)
			&& ((frame_cmd_buf->pass_index != pass_idx) ||
			(frame_cmd_buf->stripe_index != stripe_idx)))
			continue;

		/* Skip if buffer type is not in the allowed mask */
		if (!(BIT(frame_cmd_buf->cmd_buf_type) & buffering_type_mask))
			continue;

		rc = cam_mem_get_io_buf(frame_cmd_buf->mem_handle,
			prep_params->cdm_iommu_hdl->non_secure, &iova_addr, &len,
			NULL, prep_params->prepare->buf_tracker);
		if (rc || !iova_addr)
			return rc;

		rc = __cam_pp_hw_validate_cmd_buf_offsets_size(frame_cmd_buf, len);
		if (rc) {
			CAM_ERR(CAM_PP,
				"%s Invalid offset:0x%x mem_hdl:0x%x length_used:%llu cmd_buf_size: %u on frame: %u for pass: %u for stripe: %u",
				caller_id_loc, frame_cmd_buf->offset, frame_cmd_buf->mem_handle,
				frame_cmd_buf->length_used, frame_cmd_buf->size,
				frame_idx, pass_idx, stripe_idx);
			return rc;
		}

		iova_addr += frame_cmd_buf->offset;

		if (frame_cmd_buf->cmd_config_type == CAM_PP_CMD_BUF_DMI_CONFIG) {
			int num_dmi_cmds;
			/* Convert dwords to bytes */
			size_t dmi_cmd_size = (prep_params->cdm_ops->cdm_required_size_dmi() << 2);
			uint32_t *temp_ptr;

			rc = cam_mem_get_cpu_buf(frame_cmd_buf->mem_handle, &cpu_addr, &len);
			if (rc)
				return rc;

			num_dmi_cmds = DIV_ROUND_UP(frame_cmd_buf->length_used, dmi_cmd_size);
			if (!num_dmi_cmds || (frame_cmd_buf->length_used > len)) {
				CAM_ERR(CAM_PP,
					"%s num_dmi_cmds: %u [each of size: %zu] not fitting in cmd buf of len:%zu",
					caller_id_loc, num_dmi_cmds, dmi_cmd_size, len);
				cam_mem_put_cpu_buf(frame_cmd_buf->mem_handle);
				return -EINVAL;
			}

			temp_ptr = (uint32_t *)cpu_addr;
			/* Add cmd buffer offset */
			temp_ptr += (frame_cmd_buf->offset / sizeof(uint32_t));

			for (int k = 0; k < num_dmi_cmds; k++) {
				rc = __cam_pp_hw_write_cdm_dmi(kmd_buf_remain_size,
					kmd_buf_ptr, temp_ptr, prep_params->cdm_ops);
				if (rc) {
					CAM_ERR(CAM_PP,
						"%s failed to add dmi cmd frame: %u for pass: %u for stripe: %u",
						caller_id_loc, frame_idx, pass_idx, stripe_idx);
					cam_mem_put_cpu_buf(frame_cmd_buf->mem_handle);
					return rc;
				}
				temp_ptr += (dmi_cmd_size / sizeof(uint32_t));
			}
			cam_mem_put_cpu_buf(frame_cmd_buf->mem_handle);
			CAM_DBG(CAM_PP,
				"%s Added %u dmi cmds scope: %u buffering_type: %u [mask: %u] on frame: %u for pass: %u for stripe: %u",
				caller_id_loc, num_dmi_cmds, frame_cmd_buf->cmd_buf_scope,
				frame_cmd_buf->cmd_buf_type, buffering_type_mask,
				frame_idx, pass_idx, stripe_idx);
		} else {
			rc = __cam_pp_hw_write_cdm_indirect(kmd_buf_remain_size,
				iova_addr, frame_cmd_buf->length_used, kmd_buf_ptr,
				prep_params->cdm_ops);
			if (rc)
				return rc;

			CAM_DBG(CAM_PP,
				"%s Indirect cmd added scope: %u buffering_type: %u [mask: %u] on frame: %u for pass: %u for stripe: %u length: %u",
				caller_id_loc, frame_cmd_buf->cmd_buf_scope,
				frame_cmd_buf->cmd_buf_type, buffering_type_mask,
				frame_idx, pass_idx, stripe_idx, frame_cmd_buf->length_used);
		}
	}

	/* Dump explicitly not found */
	if (dump_query)
		return -ENOENT;

	return rc;
}

static int _cam_pp_hw_reapply_for_arb(
	struct cam_pp_hw_cdm_bl_prep_params *prep_params,
	struct cam_pp_config_meta *pp_config_meta,
	uint16_t frame_idx, uint16_t pass_idx,
	uint32_t **kmd_buf_ptr, uint32_t *kmd_buf_remain_size,
	bool apply_pass)
{
	int rc = 0;
	const char *caller_id_loc = prep_params->caller_id;
	int sb_db_mask = (BIT(CAM_PP_CMD_BUF_SINGLE_BUFFERED) |
		BIT(CAM_PP_CMD_BUF_DOUBLE_BUFFERED));
	uint32_t clear_mask = prep_params->dev_intf->wait_for_idle |
		prep_params->dev_intf->wait_for_rup_done;

	/* Clear comp events */
	rc = __cam_pp_hw_clear_cdm_comp_events(clear_mask, 0x0,
		kmd_buf_remain_size, kmd_buf_ptr, prep_params->cdm_ops);
	if (rc)
		return rc;

	/* Add both sb and db config for batch indexed at zero */
	if (prep_params->setting_chk_mask[0] & BIT(CAM_PP_CMD_BUF_FOR_BATCH)) {
		rc = __cam_pp_hw_prepare_cmd_buf_util(prep_params, kmd_buf_ptr, 0,
			kmd_buf_remain_size, pp_config_meta, CAM_PP_CMD_BUF_FOR_BATCH,
			sb_db_mask, 0x0, 0x0);
		if (rc) {
			CAM_ERR(CAM_PP,
				"%s Failed to process reapply batch config on frame: %u for pass: %u",
				caller_id_loc, frame_idx, pass_idx);
			return rc;
		}
	}

	/* Add DB/SB config for frame */
	if (prep_params->setting_chk_mask[frame_idx] & BIT(CAM_PP_CMD_BUF_FOR_FRAME)) {
		rc = __cam_pp_hw_prepare_cmd_buf_util(prep_params, kmd_buf_ptr, frame_idx,
			kmd_buf_remain_size, pp_config_meta, CAM_PP_CMD_BUF_FOR_FRAME,
			sb_db_mask, 0x0, 0x0);
		if (rc) {
			CAM_ERR(CAM_PP,
				"%s Failed to process reapply frame config on frame: %u for pass: %u",
				caller_id_loc, frame_idx, pass_idx);
			return rc;
		}
	}

	/* Add DB/SB config for pass */
	if (apply_pass && (prep_params->setting_chk_mask[frame_idx] &
		BIT(CAM_PP_CMD_BUF_FOR_PASS))) {
		rc = __cam_pp_hw_prepare_cmd_buf_util(prep_params, kmd_buf_ptr, frame_idx,
			kmd_buf_remain_size, pp_config_meta, CAM_PP_CMD_BUF_FOR_PASS,
			sb_db_mask, pass_idx, 0x0);
		if (rc) {
			CAM_ERR(CAM_PP,
				"%s Failed to process reapply pass config on frame: %u for pass: %u",
				caller_id_loc, frame_idx, pass_idx);
			return rc;
		}
	}

	CAM_DBG(CAM_PP,
		"%s added reapply config post arbitration on frame: %u for pass: %u",
		caller_id_loc, frame_idx, pass_idx);

	return rc;
}

static int __cam_pp_hw_prepare_wr_config_util(
	struct cam_pp_hw_cdm_bl_prep_params *prep_params,
	struct cam_pp_hw_io_config *io_cfg, uint32_t pass_idx,
	uint32_t stripe_idx, bool apply_stripe,
	uint32_t **kmd_buf_ptr, uint32_t *kmd_buf_remain_size,
	uint32_t **dump_buf_ptr, size_t *dump_size)
{
	int rc = 0;
	struct cam_pp_hw_io_buf_info *io_buf;
	struct cam_common_wr_bus_bl_update wr_bus_bl_upd = {0};
	struct cam_common_wr_bus_emit_cmd emit_cmd = {
		.type = CAM_COMMON_WR_BUS_EMIT_BL_UPDATE,
		.u.bl_update = &wr_bus_bl_upd,
	};

	wr_bus_bl_upd.cdm_ops = prep_params->cdm_ops;
	wr_bus_bl_upd.csl_res = io_cfg->res_type;
	wr_bus_bl_upd.is_stripe_based = apply_stripe;
	wr_bus_bl_upd.pass_idx = pass_idx;
	wr_bus_bl_upd.stripe_idx = stripe_idx;
	wr_bus_bl_upd.num_planes = io_cfg->num_planes[pass_idx];
	wr_bus_bl_upd.dump_addr = dump_buf_ptr;
	wr_bus_bl_upd.remaining_dump_size = dump_size;

	for (int plane_itr = 0; plane_itr < io_cfg->num_planes[pass_idx]; plane_itr++) {
		io_buf = &io_cfg->io_buf[pass_idx][plane_itr];
		wr_bus_bl_upd.remaining_size = *kmd_buf_remain_size;
		wr_bus_bl_upd.cpu_addr       = *kmd_buf_ptr;

		if (io_buf->meta_size) {
			wr_bus_bl_upd.plane_io[plane_itr].ubwc_meta_addr =
				io_buf->iova_addr;
			wr_bus_bl_upd.plane_io[plane_itr].valid_addr_mask |=
				BIT(CAM_COMMON_WR_BUS_UBWC_META_ADDR);
		}
		wr_bus_bl_upd.plane_io[plane_itr].image_addr =
			io_buf->iova_addr + io_buf->meta_size;
		wr_bus_bl_upd.plane_io[plane_itr].valid_addr_mask |=
			BIT(CAM_COMMON_WR_BUS_IMAGE_ADDR);

		CAM_DBG(CAM_PP,
			"%s Updated wr config for res: 0x%x plane: %u pass: 0x%x striping: %s [stripe_idx: %u] image_addr: 0x%llx ubwc_meta: 0x%llx frame_header: 0x%x",
			prep_params->caller_id, io_cfg->res_type, plane_itr, pass_idx,
			CAM_BOOL_TO_YESNO(apply_stripe), stripe_idx,
			wr_bus_bl_upd.plane_io[plane_itr].image_addr,
			wr_bus_bl_upd.plane_io[plane_itr].ubwc_meta_addr,
			wr_bus_bl_upd.plane_io[plane_itr].frame_header_addr);
	}

	rc = cam_common_wr_bus_emit_cmd(prep_params->bus_wr_ctx_hdl, &emit_cmd);
	if (rc) {
		CAM_ERR(CAM_PP,
			"%s failed to update wr config for res: 0x%x num_planes: %u pass: 0x%x striping: %s [stripe_idx: %u]",
			prep_params->caller_id, io_cfg->res_type, wr_bus_bl_upd.num_planes,
			pass_idx, CAM_BOOL_TO_YESNO(apply_stripe), stripe_idx);
		return rc;
	}

	*kmd_buf_ptr += (wr_bus_bl_upd.size / 4);
	*kmd_buf_remain_size = wr_bus_bl_upd.remaining_size;

	return rc;
}

static int __cam_pp_hw_prepare_rd_config_util(
	struct cam_pp_hw_cdm_bl_prep_params *prep_params,
	struct cam_pp_hw_io_config *io_cfg, uint32_t pass_idx,
	uint32_t stripe_idx, bool apply_stripe,
	uint32_t **kmd_buf_ptr, uint32_t *kmd_buf_remain_size,
	uint32_t **dump_buf_ptr, size_t *dump_size)
{
	int rc = 0;
	struct cam_pp_hw_io_buf_info *io_buf;
	struct cam_common_rd_bus_bl_update rd_bus_bl_upd = {0};

	rd_bus_bl_upd.cdm_ops = prep_params->cdm_ops;
	rd_bus_bl_upd.csl_res = io_cfg->res_type;
	rd_bus_bl_upd.is_stripe_based = apply_stripe;
	rd_bus_bl_upd.pass_idx = pass_idx;
	rd_bus_bl_upd.stripe_idx = stripe_idx;
	rd_bus_bl_upd.num_planes = io_cfg->num_planes[pass_idx];
	rd_bus_bl_upd.dump_addr = dump_buf_ptr;
	rd_bus_bl_upd.remaining_dump_size = dump_size;

	for (int plane_itr = 0; plane_itr < io_cfg->num_planes[pass_idx]; plane_itr++) {
		io_buf = &io_cfg->io_buf[pass_idx][plane_itr];
		rd_bus_bl_upd.remaining_size = *kmd_buf_remain_size;
		rd_bus_bl_upd.cpu_addr       = *kmd_buf_ptr;

		if (io_buf->meta_size) {
			rd_bus_bl_upd.plane_io[plane_itr].ubwc_meta_addr =
				io_buf->iova_addr;
			rd_bus_bl_upd.plane_io[plane_itr].valid_addr_mask |=
				BIT(CAM_COMMON_RD_BUS_UBWC_META_ADDR);
		}

		rd_bus_bl_upd.plane_io[plane_itr].image_addr =
			io_buf->iova_addr + io_buf->meta_size;
		rd_bus_bl_upd.plane_io[plane_itr].valid_addr_mask |=
			BIT(CAM_COMMON_RD_BUS_IMAGE_ADDR);

		CAM_DBG(CAM_PP,
			"%s Updated rd config for res: 0x%x plane: %u pass: 0x%x striping: %s [stripe_idx: %u] image_addr: 0x%llx ubwc_meta: 0x%llx",
			prep_params->caller_id, io_cfg->res_type, plane_itr, pass_idx,
			CAM_BOOL_TO_YESNO(apply_stripe), stripe_idx,
			rd_bus_bl_upd.plane_io[plane_itr].image_addr,
			rd_bus_bl_upd.plane_io[plane_itr].ubwc_meta_addr);
	}

	/* Provide KMD buf info */
	rc = cam_common_rd_bus_get_bl_update(prep_params->bus_rd_ctx_hdl, &rd_bus_bl_upd);
	if (rc) {
		CAM_ERR(CAM_PP,
			"%s failed to update rd config for res: 0x%x num_planes: %u pass: 0x%x striping: %s [stripe_idx: %u]",
			prep_params->caller_id, io_cfg->res_type, rd_bus_bl_upd.num_planes,
			pass_idx, CAM_BOOL_TO_YESNO(apply_stripe), stripe_idx);
		return rc;
	}

	*kmd_buf_ptr += (rd_bus_bl_upd.size/4);
	*kmd_buf_remain_size = rd_bus_bl_upd.remaining_size;

	return rc;
}

static int __cam_pp_hw_prepare_wr_config(
	struct cam_pp_hw_cdm_bl_prep_params *prep_params,
	uint32_t **kmd_buf_ptr, uint16_t frame_idx, uint16_t pass_idx,
	uint16_t stripe_idx, bool apply_stripe, uint32_t *kmd_buf_remain_size,
	uint32_t **dump_buf_ptr, size_t *dump_size)
{
	int rc = -EINVAL;
	uint16_t num_wm_cfg = hweight32(prep_params->wr_io_mask);
	unsigned long wr_io_mask = (unsigned long) prep_params->wr_io_mask;
	struct cam_pp_hw_io_config *wr_io_cfg;
	struct cam_pp_hw_io_buf_info *io_buf;
	struct cam_common_wr_bus_dis_cmd dis_cmd = {0};
	struct cam_common_wr_bus_emit_cmd emit_cmd = {
		.type = CAM_COMMON_WR_BUS_EMIT_DISABLE_ALL_WM,
		.u.disable_cmd = &dis_cmd,
	};

	/* Disable all clients prior to programming */
	dis_cmd.cdm_ops = prep_params->cdm_ops;
	dis_cmd.cpu_addr = *kmd_buf_ptr;
	dis_cmd.remaining_size = *kmd_buf_remain_size;
	dis_cmd.dump_addr = dump_buf_ptr;
	dis_cmd.remaining_dump_size = dump_size;
	rc = cam_common_wr_bus_emit_cmd(prep_params->bus_wr_ctx_hdl, &emit_cmd);
	if (rc) {
		CAM_ERR(CAM_PP,
			"Failed to disable all clients on frame: %u for pass: %u",
			frame_idx, pass_idx);
		return rc;
	}
	*kmd_buf_remain_size = dis_cmd.remaining_size;
	*kmd_buf_ptr += dis_cmd.size;

	for (int l = 0; l < num_wm_cfg; l++) {
		wr_io_cfg = &prep_params->wr_io_cfg[ffs(wr_io_mask) - 1];
		clear_bit((ffs(wr_io_mask) - 1), &wr_io_mask);

		io_buf = &wr_io_cfg->io_buf[pass_idx][0];
		if (!io_buf->is_valid)
			continue;

		rc = __cam_pp_hw_prepare_wr_config_util(prep_params,
			wr_io_cfg, pass_idx, stripe_idx, apply_stripe,
			kmd_buf_ptr, kmd_buf_remain_size, dump_buf_ptr, dump_size);
		if (rc) {
			CAM_ERR(CAM_PP,
				"%s Failed to process for wr res: %u striping: %s [stripe_idx: %u] config on pass: %u for frame: %u",
				prep_params->caller_id, wr_io_cfg->res_type,
				CAM_BOOL_TO_YESNO(apply_stripe),
				stripe_idx, pass_idx, frame_idx);
			return rc;
		}

		CAM_DBG(CAM_PP,
			"%s Adding write config res: %u frame: %u pass: %u striping: %s [stripe_idx: %u]",
			prep_params->caller_id, wr_io_cfg->res_type, frame_idx, pass_idx,
			CAM_BOOL_TO_YESNO(apply_stripe), stripe_idx);
	}

	return rc;
}

static int __cam_pp_hw_prepare_rd_config(
	struct cam_pp_hw_cdm_bl_prep_params *prep_params,
	uint32_t **kmd_buf_ptr, uint16_t frame_idx, uint16_t pass_idx,
	uint16_t stripe_idx, bool apply_stripe, uint32_t *kmd_buf_remain_size,
	uint32_t **dump_buf_ptr, size_t *dump_size)
{
	int rc = -EINVAL;
	uint16_t num_rd_cfg = hweight32(prep_params->rd_io_mask);
	unsigned long rd_io_mask = (unsigned long) prep_params->rd_io_mask;
	struct cam_pp_hw_io_config *rd_io_cfg;
	struct cam_pp_hw_io_buf_info *io_buf;
	struct cam_common_rd_bus_go_cmd dis_cmd = {0};

	/* Disable all clients prior to programming */
	dis_cmd.cdm_ops = prep_params->cdm_ops;
	dis_cmd.cpu_addr = *kmd_buf_ptr;
	dis_cmd.remaining_size = *kmd_buf_remain_size;
	dis_cmd.dump_addr = dump_buf_ptr;
	dis_cmd.remaining_dump_size = dump_size;
	rc = cam_common_rd_bus_disable_all_rm(prep_params->bus_rd_ctx_hdl, &dis_cmd);
	if (rc) {
		CAM_ERR(CAM_PP,
			"Failed to disable all clients on frame: %u for pass: %u",
			frame_idx, pass_idx);
		return rc;
	}
	*kmd_buf_remain_size = dis_cmd.remaining_size;
	*kmd_buf_ptr += dis_cmd.size;

	for (int l = 0; l < num_rd_cfg; l++) {
		rd_io_cfg = &prep_params->rd_io_cfg[ffs(rd_io_mask) - 1];
		clear_bit((ffs(rd_io_mask) - 1), &rd_io_mask);

		io_buf = &rd_io_cfg->io_buf[pass_idx][0];
		if (!io_buf->is_valid)
			continue;

		rc = __cam_pp_hw_prepare_rd_config_util(prep_params,
			rd_io_cfg, pass_idx, stripe_idx, apply_stripe,
			kmd_buf_ptr, kmd_buf_remain_size, dump_buf_ptr, dump_size);
		if (rc) {
			CAM_ERR(CAM_PP,
				"Failed to process for rd res: %u striping: %s [stripe_idx: %u] config on pass: %u for frame: %u",
				rd_io_cfg->res_type, CAM_BOOL_TO_YESNO(apply_stripe),
				stripe_idx, pass_idx, frame_idx);
			return rc;
		}

		CAM_DBG(CAM_PP,
			"Adding read config res: %u frame: %u pass: %u  striping: %s [stripe_idx: %u]",
			rd_io_cfg->res_type, frame_idx, pass_idx,
			CAM_BOOL_TO_YESNO(apply_stripe), stripe_idx);
	}

	return rc;
}

static int __cam_pp_hw_prepare_stripe_config(
	struct cam_pp_hw_cdm_bl_prep_params *prep_params,
	struct cam_pp_config_meta *pp_config_meta,
	uint32_t **kmd_buf_ptr, uint32_t **kmd_buf_start_ptr,
	uint16_t frame_idx, uint16_t pass_idx,
	uint32_t *kmd_buf_remain_size, bool set_arb)
{
	int rc = -EINVAL, dump_idx = -1;
	const char *caller_id_loc = prep_params->caller_id;
	struct cam_common_rd_bus_go_cmd go_cmd = {0};
	uint32_t wait_rup_mask = prep_params->dev_intf->wait_for_rup_done;
	int32_t nrt_stripes_for_arb = prep_params->nrt_stripes_for_arb;
	int32_t stripes_for_arb = prep_params->nrt_stripes_for_arb;
	size_t init_dump_size = 0, dump_size = 0;
	struct cam_pp_cmd_buf_info *dump = NULL;
	struct cam_reg_dump_out_buffer *reg_dump_buf = NULL;
	bool dump_enabled = false;
	size_t len;
	uintptr_t cpu_addr;
	uint32_t *dump_addr;

	if (nrt_stripes_for_arb <= 0) {
		CAM_ERR(CAM_PP,
			"%s Invalid no of stripes provided for arb on frame: %u pass: %u",
			caller_id_loc, frame_idx, pass_idx);
		return -EINVAL;
	}

	for (int k = 0; k < prep_params->num_stripes[pass_idx]; k++) {
		CAM_DBG(CAM_PP, "%s frame: %u pass: %u stripe: %d arb: %s stripes_for_arb: %d",
			caller_id_loc, frame_idx, pass_idx, k, CAM_BOOL_TO_YESNO(set_arb),
			nrt_stripes_for_arb);

		if (set_arb && !stripes_for_arb) {
			int bl_len = 0;

			/* Add cdm bl entry */
			if (*kmd_buf_ptr >= *kmd_buf_start_ptr)
				bl_len = (*kmd_buf_ptr - *kmd_buf_start_ptr) * sizeof(uint32_t);
			else
				CAM_WARN(CAM_PP,
					"%s kmd buf start: %p is greater than current kmd buf ptr: %p",
					caller_id_loc, *kmd_buf_start_ptr, *kmd_buf_ptr);

			if (bl_len) {
				rc = __cam_pp_hw_populate_hw_update_entry(bl_len,
					true, prep_params);
				if (rc)
					return rc;
			}
			*kmd_buf_start_ptr = *kmd_buf_ptr;

			rc = _cam_pp_hw_reapply_for_arb(prep_params, pp_config_meta,
				frame_idx, pass_idx, kmd_buf_ptr, kmd_buf_remain_size, true);
			if (rc) {
				CAM_ERR(CAM_PP,
					"%s Failed to reapply config on frame: %u for pass: %u for stripe: %u",
					caller_id_loc, frame_idx, pass_idx, k);
				return rc;
			}
			CAM_DBG(CAM_PP,
				"%s Arbitrating on stripe: %u [stripes_for_arb: %u] on frame: %u for pass: %u",
				caller_id_loc, k, nrt_stripes_for_arb,
				frame_idx, pass_idx);
			stripes_for_arb = nrt_stripes_for_arb;
		}

		/* Add config for stripe k */
		if (prep_params->setting_chk_mask[frame_idx] &
			BIT(CAM_PP_CMD_BUF_FOR_STRIPE)) {
			rc = __cam_pp_hw_prepare_cmd_buf_util(prep_params, kmd_buf_ptr,
				frame_idx, kmd_buf_remain_size, pp_config_meta,
				CAM_PP_CMD_BUF_FOR_STRIPE, (BIT(CAM_PP_CMD_BUF_SINGLE_BUFFERED) |
				BIT(CAM_PP_CMD_BUF_DOUBLE_BUFFERED)), pass_idx, k);
			if (rc) {
				CAM_ERR(CAM_PP,
					"%s Failed to process stripe: %u config on frame: %u for pass: %u",
					caller_id_loc, k, frame_idx, pass_idx);
				return rc;
			}
		}

		if (prep_params->setting_chk_mask[frame_idx] & BIT(CAM_PP_CMD_BUF_FOR_DUMP)) {
			dump_idx = __cam_pp_hw_prepare_cmd_buf_util(prep_params, kmd_buf_ptr,
				frame_idx, kmd_buf_remain_size, pp_config_meta,
				CAM_PP_CMD_BUF_FOR_DUMP, 0x0, pass_idx, k);
			if (dump_idx < 0) {
				if (dump_idx != -ENOENT) {
					CAM_ERR(CAM_PP,
						"%s Failed to process pass dump buffer on frame: %u for pass: %u stripe: %u",
						caller_id_loc, frame_idx, pass_idx, k);
					return dump_idx;
				}
				/* -ENOENT => dump not present continue without dump */
			} else {
				dump = &pp_config_meta->cmd_buf[frame_idx][dump_idx];
				rc = cam_mem_get_cpu_buf(dump->mem_handle, &cpu_addr, &len);
				if (rc)
					return rc;

				dump_enabled = true;
				if (dump->offset > len) {
					CAM_ERR(CAM_PP,
					"%s Insufficient size to process dump buf on frame: %u for pass: %u stripe: %u offset: %u len: %u",
					caller_id_loc, frame_idx, pass_idx, k, dump->offset, len);
					rc = -EINVAL;
					goto err;
				}

				dump_addr = (uint32_t *)cpu_addr;
				dump_addr += (dump->offset / sizeof(uint32_t));
				reg_dump_buf = (struct cam_reg_dump_out_buffer *)dump_addr;
				dump_addr += (offsetof(struct cam_reg_dump_out_buffer,
					dump_data) / sizeof(uint32_t));
				dump_size = len - dump->offset -
					offsetof(struct cam_reg_dump_out_buffer, dump_data);
				init_dump_size = dump_size;
			}
		}

		/* Add stripe WR config */
		rc = __cam_pp_hw_prepare_wr_config(prep_params, kmd_buf_ptr,
			frame_idx, pass_idx, k, true, kmd_buf_remain_size,
			(dump_enabled ? &dump_addr : NULL),
			(dump_enabled ? &dump_size : NULL));
		if (rc) {
			CAM_ERR(CAM_PP,
				"%s Failed to process write stripe: %u config on frame: %u for pass: %u",
				caller_id_loc, k, frame_idx, pass_idx);
			goto err;
		}

		/* Add stripe RD config */
		rc = __cam_pp_hw_prepare_rd_config(prep_params, kmd_buf_ptr,
			frame_idx, pass_idx, k, true, kmd_buf_remain_size,
			(dump_enabled ? &dump_addr : NULL),
			(dump_enabled ? &dump_size : NULL));
		if (rc) {
			CAM_ERR(CAM_PP,
				"%s Failed to process read stripe: %u config on frame: %u for pass: %u",
				caller_id_loc, k, frame_idx, pass_idx);
			goto err;
		}

		/* Populate GO CMD config */
		go_cmd.cdm_ops = prep_params->cdm_ops;
		go_cmd.cpu_addr = *kmd_buf_ptr;
		go_cmd.remaining_size = *kmd_buf_remain_size;
		go_cmd.dump_addr = dump_enabled ? &dump_addr : NULL;
		go_cmd.remaining_dump_size = dump_enabled ? &dump_size : NULL;
		rc = cam_common_rd_bus_go_cmd(prep_params->bus_rd_ctx_hdl, &go_cmd);
		if (rc) {
			CAM_ERR(CAM_PP,
				"%s Failed to add go cmd on frame: %u for pass: %u for stripe: %u",
				caller_id_loc, frame_idx, pass_idx, k);
			goto err;
		}
		*kmd_buf_remain_size = go_cmd.remaining_size;
		*kmd_buf_ptr += go_cmd.size;

		/* Wait for RUP */
		rc = __cam_pp_hw_wait_cdm_comp_events(wait_rup_mask,
			0x0, kmd_buf_remain_size, kmd_buf_ptr, prep_params->cdm_ops);
		if (rc) {
			CAM_ERR(CAM_PP,
				"%s Failed to add wait for rup on frame: %u for pass: %u for stripe: %u",
				caller_id_loc, frame_idx, pass_idx, k);
			goto err;
		}
		CAM_DBG(CAM_PP, "%s Added wait for rup on frame: %u for pass: %u for stripe: %u",
			caller_id_loc, frame_idx, pass_idx, k);
		stripes_for_arb--;
		if (dump_enabled) {
			reg_dump_buf->bytes_written = init_dump_size - dump_size;
			cam_mem_put_cpu_buf(dump->mem_handle);
			dump_enabled = false;
			dump = NULL;
		}
	}

	return rc;
err:
	if (dump_enabled)
		cam_mem_put_cpu_buf(dump->mem_handle);
	return rc;
}

static int __cam_pp_hw_prepare_pass_config(
	struct cam_pp_hw_cdm_bl_prep_params *prep_params,
	struct cam_pp_config_meta *pp_config_meta,
	uint32_t **kmd_buf_ptr, uint32_t **kmd_buf_start_ptr,
	uint16_t frame_idx, uint32_t *kmd_buf_remain_size, bool set_arb)
{
	int rc = -EINVAL;
	struct cam_pp_cmd_buf_info *dump = NULL;
	struct cam_common_rd_bus_go_cmd go_cmd = {0};
	const char *caller_id_loc = prep_params->caller_id;
	uint32_t idle_mask = prep_params->dev_intf->wait_for_idle;
	uint32_t clear_mask = prep_params->dev_intf->wait_for_idle |
		prep_params->dev_intf->wait_for_rup_done;
	size_t init_dump_size = 0, dump_size = 0;
	struct cam_reg_dump_out_buffer *reg_dump_buf = NULL;
	bool dump_enabled = false;

	for (int j = 0; j < prep_params->num_passes; j++) {
		CAM_DBG(CAM_PP, "%s frame: %u current_pass: %d arb: %s",
			caller_id_loc, frame_idx, j, CAM_BOOL_TO_YESNO(set_arb));

		/* Arbitration added for passes beyond 1 */
		if (set_arb && j) {
			int bl_len = 0;

			/* Add cdm bl entry */
			if (*kmd_buf_ptr >= *kmd_buf_start_ptr)
				bl_len = (*kmd_buf_ptr - *kmd_buf_start_ptr) * sizeof(uint32_t);
			else
				CAM_WARN(CAM_PP,
					"%s kmd buf start: %p is greater than current kmd buf ptr: %p",
					caller_id_loc, *kmd_buf_start_ptr, *kmd_buf_ptr);

			if (bl_len) {
				rc = __cam_pp_hw_populate_hw_update_entry(bl_len,
					true, prep_params);
				if (rc)
					return rc;

				CAM_DBG(CAM_PP, "%s Arbitrating on pass: %u frame: %u",
					caller_id_loc, j, frame_idx);
			}
			*kmd_buf_start_ptr = *kmd_buf_ptr;

			rc = _cam_pp_hw_reapply_for_arb(prep_params, pp_config_meta,
				frame_idx, 0x0, kmd_buf_ptr, kmd_buf_remain_size, false);
			if (rc) {
				CAM_ERR(CAM_PP,
					"%s Failed to reapply config on frame: %u for pass: %u",
					caller_id_loc, frame_idx, j);
				return rc;
			}
		}

		rc = __cam_pp_hw_clear_cdm_comp_events(clear_mask, 0x0,
			kmd_buf_remain_size, kmd_buf_ptr, prep_params->cdm_ops);
		if (rc) {
			CAM_ERR(CAM_PP,
				"%s Failed to clear cdm comp events on frame: %u for pass: %u",
				caller_id_loc, frame_idx, j);
			return rc;
		}

		/* Add config for pass j */
		if (prep_params->setting_chk_mask[frame_idx] & BIT(CAM_PP_CMD_BUF_FOR_PASS)) {
			rc = __cam_pp_hw_prepare_cmd_buf_util(prep_params, kmd_buf_ptr, frame_idx,
				kmd_buf_remain_size, pp_config_meta, CAM_PP_CMD_BUF_FOR_PASS,
				(BIT(CAM_PP_CMD_BUF_SINGLE_BUFFERED) |
				BIT(CAM_PP_CMD_BUF_DOUBLE_BUFFERED)), j, 0x0);
			if (rc) {
				CAM_ERR(CAM_PP,
					"%s Failed to process pass config on frame: %u for pass: %u",
					caller_id_loc, frame_idx, j);
				return rc;
			}
		}

		if (prep_params->striping_en && prep_params->num_stripes[j]) {
			/* Stripe config for pass j */
			rc = __cam_pp_hw_prepare_stripe_config(prep_params,
				pp_config_meta, kmd_buf_ptr, kmd_buf_start_ptr, frame_idx, j,
				kmd_buf_remain_size, set_arb);
			if (rc) {
				CAM_ERR(CAM_PP,
					"%s Failed to process stripe config on frame: %u for pass: %u",
					caller_id_loc, frame_idx, j);
				return rc;
			}
		} else {
			int dump_idx = -1;
			size_t len;
			uintptr_t cpu_addr;
			uint32_t *dump_addr;

			dump_enabled = false;
			if (prep_params->setting_chk_mask[frame_idx] &
				BIT(CAM_PP_CMD_BUF_FOR_DUMP)) {

				dump_idx = __cam_pp_hw_prepare_cmd_buf_util(prep_params,
					kmd_buf_ptr, frame_idx, kmd_buf_remain_size, pp_config_meta,
					CAM_PP_CMD_BUF_FOR_DUMP, 0x0, j, 0x0);
				if (dump_idx < 0) {
					if (dump_idx != -ENOENT) {
						CAM_ERR(CAM_PP,
							"%s Failed to process pass dump buffer on frame: %u for pass: %u",
							caller_id_loc, frame_idx, j);
						return dump_idx;
					}
					/* -ENOENT => dump not present continue without dump */
				} else {
					dump = &pp_config_meta->cmd_buf[frame_idx][dump_idx];
					rc = cam_mem_get_cpu_buf(dump->mem_handle, &cpu_addr, &len);
					if (rc)
						return rc;

					dump_enabled = true;
					if (dump->offset > len) {
						CAM_ERR(CAM_PP,
						"%s Insufficient size to process dump buf on frame: %u for pass: %u offset: %u len: %u",
						caller_id_loc, frame_idx, j, dump->offset, len);
						rc = -EINVAL;
						goto err;
					}
					dump_addr = (uint32_t *)cpu_addr;
					dump_addr += (dump->offset / sizeof(uint32_t));
					reg_dump_buf = (struct cam_reg_dump_out_buffer *)dump_addr;
					dump_addr += (offsetof(struct cam_reg_dump_out_buffer,
						dump_data) / sizeof(uint32_t));
					dump_size = len - dump->offset -
						offsetof(struct cam_reg_dump_out_buffer, dump_data);
					init_dump_size = dump_size;
				}
			}

			/* Pass config for write and read  */
			rc = __cam_pp_hw_prepare_wr_config(prep_params, kmd_buf_ptr,
				frame_idx, j, 0x0, false, kmd_buf_remain_size,
				(dump_enabled ? &dump_addr : NULL),
				(dump_enabled ? &dump_size : NULL));
			if (rc) {
				CAM_ERR(CAM_PP,
					"%s Failed to process pass wr config on frame: %u for pass: %u",
					caller_id_loc, frame_idx, j);
				goto err;
			}

			rc = __cam_pp_hw_prepare_rd_config(prep_params, kmd_buf_ptr,
				frame_idx, j, 0x0, false, kmd_buf_remain_size,
				(dump_enabled ? &dump_addr : NULL),
				(dump_enabled ? &dump_size : NULL));
			if (rc) {
				CAM_ERR(CAM_PP,
					"%s Failed to process pass rd config on frame: %u for pass: %u",
					caller_id_loc, frame_idx, j);
				goto err;
			}

			go_cmd.cdm_ops = prep_params->cdm_ops;
			go_cmd.cpu_addr = *kmd_buf_ptr;
			go_cmd.remaining_size = *kmd_buf_remain_size;
			go_cmd.dump_addr = dump_enabled ? &dump_addr : NULL;
			go_cmd.remaining_dump_size = dump_enabled ? &dump_size : NULL;
			rc = cam_common_rd_bus_go_cmd(prep_params->bus_rd_ctx_hdl, &go_cmd);
			if (rc) {
				CAM_ERR(CAM_PP,
					"%s Failed to add go cmd on frame: %u for pass: %u",
					caller_id_loc, frame_idx, j);
				goto err;
			}
			*kmd_buf_remain_size = go_cmd.remaining_size;
			*kmd_buf_ptr += go_cmd.size;
		}

		/* Wait for IDLE */
		rc = __cam_pp_hw_wait_cdm_comp_events(idle_mask,
			0x0, kmd_buf_remain_size, kmd_buf_ptr, prep_params->cdm_ops);
		if (rc) {
			CAM_ERR(CAM_PP,
				"%s Failed to add idle wait on frame: %u for pass: %u",
				caller_id_loc, frame_idx, j);
			goto err;
		}
		CAM_DBG(CAM_PP,
			"%s Added wait for idle on frame: %u for pass: %u",
			caller_id_loc, frame_idx, j);

		if (dump_enabled) {
			reg_dump_buf->bytes_written = init_dump_size - dump_size;
			cam_mem_put_cpu_buf(dump->mem_handle);
			dump_enabled = false;
			dump = NULL;
		}
	}

	return rc;

err:
	if (dump_enabled)
		cam_mem_put_cpu_buf(dump->mem_handle);
	return rc;
}

static int __cam_pp_hw_prepare_cdm_bl(
	struct cam_pp_hw_cdm_bl_prep_params *prep_params)
{
	int rc = 0;
	const char *caller_id_loc = prep_params->caller_id;
	int sb_db_mask = (BIT(CAM_PP_CMD_BUF_SINGLE_BUFFERED) |
		BIT(CAM_PP_CMD_BUF_DOUBLE_BUFFERED));
	uint32_t *kmd_buf_ptr, *start_kmd_buf_ptr;
	uint32_t kmd_buf_remain_size, clear_mask, idle_mask, bl_len = 0;
	struct cam_pp_config_meta *pp_config_meta = prep_params->pp_config_meta;
	bool set_arb = (prep_params->stream_type == CAM_PP_STREAM_TYPE_NRT);

	kmd_buf_ptr = (uint32_t *)prep_params->kmd_buf_info->cpu_addr;
	start_kmd_buf_ptr = kmd_buf_ptr;
	kmd_buf_remain_size = prep_params->kmd_buf_info->size -
		prep_params->kmd_buf_info->used_bytes;

	clear_mask = prep_params->dev_intf->wait_for_idle |
		prep_params->dev_intf->wait_for_rup_done;
	idle_mask = prep_params->dev_intf->wait_for_idle;

	/* Process for each frame in the batch */
	for (int i = 0; i < pp_config_meta->batch_size; i++) {

		CAM_DBG(CAM_PP,
			"%s batch_num: %d setting_mask: 0x%x passes: %u stripe_en: %d nrt_stripes_for_arb: ",
			caller_id_loc, i, prep_params->setting_chk_mask[i], prep_params->num_passes,
			prep_params->striping_en, prep_params->nrt_stripes_for_arb);

		/* Clear comp events */
		rc = __cam_pp_hw_clear_cdm_comp_events(clear_mask, 0x0,
			&kmd_buf_remain_size, &kmd_buf_ptr, prep_params->cdm_ops);
		if (rc)
			return rc;

		/* Batch level config - only once */
		if ((i == 0) && (prep_params->setting_chk_mask[i] &
			BIT(CAM_PP_CMD_BUF_FOR_BATCH))) {
			rc = __cam_pp_hw_prepare_cmd_buf_util(prep_params, &kmd_buf_ptr, 0,
				&kmd_buf_remain_size, pp_config_meta, CAM_PP_CMD_BUF_FOR_BATCH,
				sb_db_mask, 0x0, 0x0);
			if (rc) {
				CAM_ERR(CAM_PP,
					"%s Failed to process batch config", caller_id_loc);
				return rc;
			}
			CAM_DBG(CAM_PP, "%s Added batch setting", caller_id_loc);
		}

		/* Frame level config */
		if (prep_params->setting_chk_mask[i] & BIT(CAM_PP_CMD_BUF_FOR_FRAME)) {
			rc = __cam_pp_hw_prepare_cmd_buf_util(prep_params, &kmd_buf_ptr, i,
				&kmd_buf_remain_size, pp_config_meta, CAM_PP_CMD_BUF_FOR_FRAME,
				sb_db_mask, 0x0, 0x0);
			if (rc) {
				CAM_ERR(CAM_PP,
					"%s Failed to process frame config on frame: %d",
					caller_id_loc, i);
				return rc;
			}
			CAM_DBG(CAM_PP, "%s Added frame: %d setting", caller_id_loc, i);
		}

		/* Pass & Stripes config */
		if (prep_params->num_passes) {
			rc = __cam_pp_hw_prepare_pass_config(prep_params, pp_config_meta,
				&kmd_buf_ptr, &start_kmd_buf_ptr, i, &kmd_buf_remain_size, set_arb);
			if (rc) {
				CAM_ERR(CAM_PP,
					"%s Failed to process pass config on frame: %d",
					caller_id_loc, i);
				return rc;
			}
			CAM_DBG(CAM_PP, "%s Added %d passes on frame: %d", caller_id_loc,
				prep_params->num_passes, i);
		} else {
			/* Adding idle wait for frame i completion */
			rc = __cam_pp_hw_wait_cdm_comp_events(idle_mask,
				0x0, &kmd_buf_remain_size, &kmd_buf_ptr, prep_params->cdm_ops);
			if (rc) {
				CAM_ERR(CAM_PP, "%s Failed to add idle config on frame: %d",
					caller_id_loc, i);
				return rc;
			}
			CAM_DBG(CAM_PP, "%s Added wait for idle on frame: %d",
				caller_id_loc, i);
		}
	}

	/* Finalize and populate HW update entry */
	if (kmd_buf_ptr >= start_kmd_buf_ptr)
		bl_len = (kmd_buf_ptr - start_kmd_buf_ptr) * sizeof(uint32_t);
	else
		CAM_WARN(CAM_PP,
			"%s kmd buf start: %p is greater than current kmd buf ptr: %p",
			caller_id_loc, start_kmd_buf_ptr, kmd_buf_ptr);

	if (bl_len) {
		rc = __cam_pp_hw_populate_hw_update_entry(bl_len, false, prep_params);
		CAM_DBG(CAM_PP, "%s populated entries for len: %u", caller_id_loc, bl_len);
	}

	return rc;
}

int cam_pp_build_cdm_packet(
	struct cam_pp_hw_cdm_bl_prep_params *prep_params)
{
	if (!prep_params) {
		CAM_ERR(CAM_PP, "prep_params is NULL");
		return -EINVAL;
	}

	if (!prep_params->prepare || !prep_params->pp_config_meta
		|| !prep_params->kmd_buf_info || !prep_params->cdm_ops || !prep_params->dev_intf
		|| !prep_params->bus_rd_ctx_hdl || !prep_params->bus_wr_ctx_hdl) {
		CAM_ERR(CAM_PP,
			"Invalid args prepare: %pK pp_config: %pK kmd_buf: %pK cdm_ops: %pK dev_intf: %pK bus_rd_ctx: %pK bus_wr_ctx: %pK",
			prep_params->prepare, prep_params->pp_config_meta,
			prep_params->kmd_buf_info, prep_params->cdm_ops, prep_params->dev_intf,
			prep_params->bus_rd_ctx_hdl, prep_params->bus_wr_ctx_hdl);
		return -EINVAL;
	}

	return  __cam_pp_hw_prepare_cdm_bl(prep_params);
}
