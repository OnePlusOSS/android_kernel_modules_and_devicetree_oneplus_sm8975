/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (c) 2018-2021, The Linux Foundation. All rights reserved.
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 */

#ifndef __H_CVP_HAWI_HAL_H__
#define __H_CVP_HAWI_HAL_H__

#include "cvp_core_hfi.h"
#include "cvp_hfi.h"
#include "cvp_hfi_io.h"
#include "msm_cvp_clocks.h"
#include "cvp_presil.h"
#include "msm_cvp_debug.h"
#include <linux/delay.h>

static const struct {
	const char *core;
	const char *noc_port;
} initid_map_hawi[10] = {
	[0] = { "mpu", "mpu_rd" },
	[1] = { "gce", "gce_rd" },
	[2] = { "fdx", "fdx_rd" },
	[3] = { "mpu", "mpu_wr" },
	[4] = { "mpu", "mpu_wr" },
	[5] = { "gce", "gce_wr" },
	[6] = { "fdx", "fdx_wr" },
	[7] = { "gce", "gce_cdm" },
	[8] = { "fdx", "fdx_cdm" },
	[9] = { "mpu", "mpu_cdm" },
};

static const char *const opc_names_hawi[8] = {
	"RDI (Incremental read)",
	"WRI (Incremental write)",
	"RDE (Exclusive read)",
	"WRE (Exclusive write)",
	"CTL (Control)",
	"WRO (Ordered write)",
	"RDW (Read wrap)",
	"ATOM (Atomic read-write)",
};

int set_hawi_hal_functions(void);
#endif
