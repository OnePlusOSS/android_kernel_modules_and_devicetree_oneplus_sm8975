/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 */

#ifndef CAM_PP_PACKET_BUILDER_H
#define CAM_PP_PACKET_BUILDER_H

#include <linux/types.h>
#include <linux/completion.h>
#include "cam_pp_hw_mgr_intf.h"

/**
 * struct cam_pp_hw_io_buf_info
 *
 * @format: Buffer format
 * @width: Width
 * @height: Height
 * @stride: Stride
 * @x_init: X_init
 * @meta_size: Size of ubwc meta buffer
 * @alignment: Buffer Alignment
 * @pix_pattern: Pixel pattern
 * @packer_fmt: Packer format
 * @unpack_fmt: Unpacker format
 * @iova_addr: Buffer iova
 * @addr_offset: Addr offset
 * @addr_incr: Addr increment for batching
 * @is_valid: Config is valid
 */
struct cam_pp_hw_io_buf_info {
	uint32_t format;
	uint32_t width;
	uint32_t height;
	uint32_t stride;
	uint32_t x_init;
	uint32_t meta_size;
	uint32_t alignment;
	uint32_t pix_pattern;
	uint32_t packer_fmt;
	uint32_t unpack_fmt;
	dma_addr_t iova_addr;
	uint32_t addr_incr;
	bool is_valid;
};

/**
 * struct cam_pp_hw_io_config
 *
 * @res_type:      Resource type
 * @num_passes:    Number of passes
 * @num_planes:    Number of planes per pass
 * @io_buf:        IO buffer info per pass per plane
 */
struct cam_pp_hw_io_config {
	uint32_t res_type;
	uint32_t num_passes;
	uint32_t *num_planes;
	struct cam_pp_hw_io_buf_info (*io_buf)[CAM_PACKET_MAX_PLANES];
};

/**
 * struct cam_pp_hw_cdm_bl_prep_params
 *
 * @caller_id:          Identifier for the caller (used for logging/debugging)
 * @stream_type:        Type of stream (e.g., real-time or non-real-time)
 * @nrt_stripes_for_arb:Number of stripes for arbitration in non-real-time streams
 * @num_passes:         Total number of processing passes required
 * @num_stripes:        Pointer to array holding number of stripes per pass
 * @prepare:            Pointer to structure containing prepare update arguments
 * @kmd_buf_info:       Pointer to kernel-mode driver buffer info for command packets
 * @pp_config_meta:     Pointer to post-processing configuration cmd buffers
 * @wr_io_mask:         Bitmask indicating enabled write IO resources
 * @rd_io_mask:         Bitmask indicating enabled read IO resources
 * @wr_io_cfg:          Pointer to write IO configuration details
 * @rd_io_cfg:          Pointer to read IO configuration details
 * @iommu_hdl:          Handle for IOMMU mapping for post processor HW
 * @cdm_iommu_hdl:      Handle for IOMMU mapping specific to post processor cdm HW
 * @cdm_ops:            Pointer to CDM utility operations for command buffer handling
 * @setting_chk_mask:   Pointer to mask used for validating settings during preparation
 * @dev_intf:           Pointer to device interface data for hardware interaction
 * @bus_rd_ctx_hdl:     Pointer to bus read context handle(s) for resource mapping
 * @bus_wr_ctx_hdl:     Pointer to bus write context handle(s) for resource mapping
 * @striping_en:        Boolean flag indicating if striping is enabled for processing.
 */
struct cam_pp_hw_cdm_bl_prep_params {
	const char *caller_id;
	uint32_t stream_type;
	uint32_t nrt_stripes_for_arb;
	uint8_t num_passes;
	uint8_t *num_stripes;
	struct cam_hw_prepare_update_args *prepare;
	struct cam_kmd_buf_info *kmd_buf_info;
	struct cam_pp_config_meta *pp_config_meta;
	uint8_t wr_io_mask;
	uint8_t rd_io_mask;
	struct cam_pp_hw_io_config *wr_io_cfg;
	struct cam_pp_hw_io_config *rd_io_cfg;
	struct cam_iommu_handle *iommu_hdl;
	struct cam_iommu_handle *cdm_iommu_hdl;
	struct cam_cdm_utils_ops *cdm_ops;
	uint8_t *setting_chk_mask;
	struct cam_pp_hw_intf_data *dev_intf;
	uint32_t *bus_rd_ctx_hdl;
	uint32_t *bus_wr_ctx_hdl;
	bool striping_en;
};

/**
 * cam_pp_build_cdm_packet()
 *
 * @brief:         Builds the cdm packet for a given req in
 *                 a given stream
 *
 * @prep_params:   Prep params
 *
 * @return: Success or failure
 */
int cam_pp_build_cdm_packet(struct cam_pp_hw_cdm_bl_prep_params *prep_params);

#endif /* CAM_PP_PACKET_BUILDER_H */
