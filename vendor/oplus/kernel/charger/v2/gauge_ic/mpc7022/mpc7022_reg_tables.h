/* SPDX-License-Identifier: GPL-2.0-only  */
/*
 * Copyright (C) 2026-2026 Oplus. All rights reserved.
 *
 * MPC7022 per-getter slice table API and oplus_gauge_reg_map init hook.
 */

#ifndef __MPC7022_REG_TABLES_H__
#define __MPC7022_REG_TABLES_H__

#include "mpc7022.h"
#include "../oplus_gauge_reg_map.h"

struct mpc7022_reg_slice_table {
	const struct oplus_gauge_reg_slice *slices;
	unsigned int cnt;
};

const struct mpc7022_reg_slice_table *mpc7022_reg_info_slice_table(void);
const struct mpc7022_reg_slice_table *mpc7022_lifetime_slice_table(void);
const struct mpc7022_reg_slice_table *mpc7022_cis_slice_table(void);
const struct mpc7022_reg_slice_table *mpc7022_balance_slice_table(void);

void mpc7022_reg_map_tables_init(struct oplus_gauge_reg_map *reg_map,
				 const struct oplus_gauge_reg_map_ops *ops,
				 void *ops_ctx);

#endif /* __MPC7022_REG_TABLES_H__ */
