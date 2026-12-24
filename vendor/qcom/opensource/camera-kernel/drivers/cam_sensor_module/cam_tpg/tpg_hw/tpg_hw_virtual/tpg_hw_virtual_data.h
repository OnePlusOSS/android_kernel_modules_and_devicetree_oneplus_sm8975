/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 */

#ifndef __TPG_HW_VIRTUAL_DATA_H__
#define __TPG_HW_VIRTUAL_DATA_H__

#include "../tpg_hw.h"

/**
 * tpg_virtual_layer_init - Layer init for virtual (no-hardware) TPG.
 *
 * This is a no-op initializer used when the TPG device node is backed by
 * the "qcom,cam-tpg-virtual" compatible string.  No physical registers are
 * touched; the function simply returns success so that the rest of the
 * driver's initialization path can complete normally.
 *
 * @hw: tpg_hw instance
 * @return: 0 on success
 */
static int tpg_virtual_layer_init(struct tpg_hw *hw)
{
	if (!hw)
		return -EINVAL;

	CAM_DBG(CAM_TPG, "TPG[%d] Virtual TPG layer init (no physical HW)",
		hw->hw_idx);
	return 0;
}

/*
 * tpg_virtual_hw_ops - All operation pointers are NULL.
 *
 * The virtual TPG never programs real hardware, so no ops callbacks are
 * needed.  The tpg_hw_info::no_hw flag prevents the common tpg_hw_*()
 * helpers from invoking these ops.
 */
static struct tpg_hw_ops tpg_virtual_hw_ops = {
	.init           = NULL,
	.start          = NULL,
	.stop           = NULL,
	.deinit         = NULL,
	.read           = NULL,
	.write          = NULL,
	.process_cmd    = NULL,
	.dump_status    = NULL,
	.write_settings = NULL,
	.handle_irq     = NULL,
};

/**
 * tpg_virtual_hw_info - Hardware descriptor for the virtual TPG.
 *
 * Targets that expose a third TPG node to user-space but only have two
 * physical TPG blocks should use the device-tree  compatible string
 * "qcom,cam-tpg-virtual" for the extra node. The driver will then
 * select this hw_info automatically and skip all hardware programming
 * and platform-resource requests.
 */
static struct tpg_hw_info tpg_virtual_hw_info = {
	.version                = TPG_HW_VERSION_VIRTUAL,
	.max_vc_channels        = 4,
	.max_dt_channels_per_vc = 4,
	.ops                    = &tpg_virtual_hw_ops,
	.hw_data                = NULL,
	.layer_init             = tpg_virtual_layer_init,
	.xcfa_debug             = 0,
	.shdr_overlap           = 0,
	.shdr_offset_num_batch  = 0,
	.shdr_line_offset0      = 0,
	.shdr_line_offset1      = 0,
	.no_hw                  = true,
};

#endif /* __TPG_HW_VIRTUAL_DATA_H__ */
