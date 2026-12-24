/* SPDX-License-Identifier: GPL-2.0-only WITH Linux-syscall-note */
/*
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 */

#ifndef __UAPI_CAM_CUSTOM_POSTPROCESSOR_H__
#define __UAPI_CAM_CUSTOM_POSTPROCESSOR_H__

#include <media/cam_defs.h>
#include <media/cam_cpas.h>
#include <media/cam_postprocessor_defs.h>

/* HW types supported */
#define CAM_PP_HW_TYPE_CPP     0x1
#define CAM_PP_HW_TYPE_CPP_CDM 0x2

/*
 *  31    28                        0
 *  +------+------------------------+
 *  | pass |       resource         |
 *  +------+------------------------+
 *
 *  Specify pass index in MSB[28:31]
 *  Bits [0:27] will define the resource input/output port
 *  Use the resource when acquiring, submit with corresponding pass index
 *  if relevant in the IO config
 *
 *  Note: A pass_idx value of N should be specified as N-1
 */

/*
 * Define CPP blob types within this range, if applicable,
 * to avoid overlap with common PP blobs and any other post-processors
 */
#define CAM_CPP_GENERIC_BLOB_TYPE_BASE 0x0
#define CAM_CPP_GENERIC_BLOB_TYPE_MAX  0x8

/* Input port definitions */
#define CAM_CPP_IN_RES_BASE           100

#define CAM_CPP_IN_RES_FULL           (CAM_CPP_IN_RES_BASE + 0)
#define CAM_CPP_IN_RES_GRID_STATS     (CAM_CPP_IN_RES_BASE + 1)
#define CAM_CPP_IN_RES_FRAME_STATS    (CAM_CPP_IN_RES_BASE + 2)
#define CAM_CPP_IN_RES_GRID_2_STATS   (CAM_CPP_IN_RES_BASE + 3)

/* Output port definitions */
#define CAM_CPP_OUT_RES_BASE          200

#define CAM_CPP_OUT_RES_FULL          (CAM_CPP_OUT_RES_BASE + 0)
#define CAM_CPP_OUT_RES_GRID_STATS    (CAM_CPP_OUT_RES_BASE + 1)
#define CAM_CPP_OUT_RES_FRAME_STATS   (CAM_CPP_OUT_RES_BASE + 2)
#define CAM_CPP_OUT_RES_GRID_2_STATS  (CAM_CPP_OUT_RES_BASE + 3)

#endif /* __UAPI_CAM_CUSTOM_POSTPROCESSOR_H__ */
