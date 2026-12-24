/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 */

#ifndef _RMNET_SHS_NGENL_H_
#define _RMNET_SHS_NGENL_H_

#include <uapi/linux/rmnet_shs.h>

int rmnet_shs_ngenl_register(void);
void rmnet_shs_ngenl_unregister(void);
void rmnet_shs_ngenl_send_flows(void);
void rmnet_shs_ngenl_cmd_ping_ind_multicast(u32 perf_duration);
void rmnet_shs_ngenl_cmd_pause_ind_multicast(void);
#endif /*_RMNET_SHS_GENL_H_*/
