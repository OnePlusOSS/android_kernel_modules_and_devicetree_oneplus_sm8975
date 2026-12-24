// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2026-2026 Oplus. All rights reserved.
 *
 * MPC7022 store catalog and getter slice tables for refresh/dump via reg_map.
 */

#include <linux/kernel.h>

#include "mpc7022_reg_tables.h"

#define MPC7022_STORE_SBS_I2(_reg, _member) \
	OPLUS_GAUGE_REG_STORE_SBS_I2(struct mpc7022_regs, _reg, _member)

#define MPC7022_STORE_SBS_U2(_reg, _member) \
	OPLUS_GAUGE_REG_STORE_SBS_U2(struct mpc7022_regs, _reg, _member)

#define MPC7022_STORE_MAC(_reg, _member, _min_fw, _max_fw) \
	OPLUS_GAUGE_REG_STORE_BLOCK(struct mpc7022_regs, _reg, _member, _min_fw, _max_fw)

#define MPC7022_SLICE_MAC(_reg, _member, _dump_off, _dump_len, _min_fw, _max_fw) \
	OPLUS_GAUGE_REG_SLICE_BLOCK(struct mpc7022_regs, _reg, _member, _dump_off, _dump_len, _min_fw, _max_fw)

#define MPC7022_SLICE_SBS(_reg, _member, _dump_off, _dump_len, _min_fw, _max_fw) \
	OPLUS_GAUGE_REG_SLICE_SBS(struct mpc7022_regs, _reg, _member, _dump_off, _dump_len, _min_fw, _max_fw)

static const struct oplus_gauge_reg_store_desc mpc7022_reg_store_table[] = {
	/* SBS */
	MPC7022_STORE_SBS_I2(MPC7022_REG_TEMP, sbs.temperature),
	MPC7022_STORE_SBS_U2(MPC7022_REG_VOLT, sbs.voltage),
	MPC7022_STORE_SBS_I2(MPC7022_REG_TI, sbs.instant_current),
	MPC7022_STORE_SBS_U2(MPC7022_REG_RM, sbs.remaining_capacity),
	MPC7022_STORE_SBS_U2(MPC7022_REG_FCC, sbs.full_charge_capacity),
	MPC7022_STORE_SBS_I2(MPC7022_REG_AI, sbs.average_current),
	MPC7022_STORE_SBS_U2(MPC7022_REG_CC, sbs.cycle_count),
	MPC7022_STORE_SBS_U2(MPC7022_REG_SOC, sbs.relative_state_of_charge),
	MPC7022_STORE_SBS_U2(MPC7022_REG_SOH, sbs.state_of_health),
	/* MAC addr asc */
	MPC7022_STORE_MAC(MPC7022_REG_STATIC_DF_SIGNATURE, mac.static_df_signature, NULL, NULL),
	MPC7022_STORE_MAC(MPC7022_REG_CHEMICAL_ID, mac.chemical_id, NULL, NULL),
	MPC7022_STORE_MAC(MPC7022_REG_STATIC_CHEM_DF_SIGNATURE, mac.static_chem_df_signature, NULL, NULL),
	MPC7022_STORE_MAC(MPC7022_REG_STATIC_SI_CHEM_DF_SIGNATURE, mac.static_si_chem_df_signature,
			  MPC7022_FW_1_0_2_P0t3, NULL),
	MPC7022_STORE_MAC(MPC7022_REG_CODE_CRC16, mac.code_crc16, NULL, NULL),
	MPC7022_STORE_MAC(MPC7022_REG_OPERATION_STATUS, mac.operation_status, NULL, NULL),
	MPC7022_STORE_MAC(MPC7022_REG_CHG_DELTA_V, mac.chg_delta_v, MPC7022_FW_1_0_2_P0t3, NULL),
	MPC7022_STORE_MAC(MPC7022_REG_LIFETIME_DATA_BLOCK_1, mac.lifetime_data_block_1_p0t2,
			  NULL, MPC7022_FW_1_0_2_P0t3),
	MPC7022_STORE_MAC(MPC7022_REG_LIFETIME_DATA_BLOCK_1, mac.lifetime_data_block_1, MPC7022_FW_1_0_2_P0t4, NULL),
	MPC7022_STORE_MAC(MPC7022_REG_LIFETIME_DATA_BLOCK_5, mac.lifetime_data_block_5_p0t2,
			  NULL, MPC7022_FW_1_0_2_P0t3),
	MPC7022_STORE_MAC(MPC7022_REG_LIFETIME_DATA_BLOCK_5, mac.lifetime_data_block_5, MPC7022_FW_1_0_2_P0t4, NULL),
	MPC7022_STORE_MAC(MPC7022_REG_DA_STATUS1, mac.da_status1, NULL, NULL),
	MPC7022_STORE_MAC(MPC7022_REG_IT_STATUS1, mac.it_status1, NULL, NULL),
	MPC7022_STORE_MAC(MPC7022_REG_IT_STATUS2, mac.it_status2, NULL, NULL),
	MPC7022_STORE_MAC(MPC7022_REG_IT_STATUS3, mac.it_status3, NULL, NULL),
	MPC7022_STORE_MAC(MPC7022_REG_STORE_DATA, mac.store_data, NULL, NULL),
	MPC7022_STORE_MAC(MPC7022_REG_OCV_CALIB_REASON, mac.ocv_calib_reason, NULL, NULL),
	MPC7022_STORE_MAC(MPC7022_REG_QMAX_BLOCK, mac.qmax_block, NULL, NULL),
	MPC7022_STORE_MAC(MPC7022_REG_SIMULATE_BLOCK, mac.simulate_block, NULL, NULL),
	MPC7022_STORE_MAC(MPC7022_REG_SIMULATE_CURRENT, mac.simulate_current, NULL, NULL),
	MPC7022_STORE_MAC(MPC7022_REG_RUNTIME, mac.runtime, NULL, NULL),
	MPC7022_STORE_MAC(MPC7022_REG_CIS_LIST, mac.cis_list, NULL, NULL),
	MPC7022_STORE_MAC(MPC7022_REG_CIS, mac.cis, NULL, NULL),
	MPC7022_STORE_MAC(MPC7022_REG_EIS_SOH, mac.eis_soh, NULL, NULL),
	MPC7022_STORE_MAC(MPC7022_REG_TERMINAL_VOLTAGE, mac.terminal_voltage, NULL, NULL),
	MPC7022_STORE_MAC(MPC7022_REG_SILI_LOSS_EXPANSION, mac.sili_loss_expansion, NULL, NULL),
	MPC7022_STORE_MAC(MPC7022_REG_PRESENT_GAUGING, mac.present_gauging, NULL, NULL),
	MPC7022_STORE_MAC(MPC7022_REG_CELL0_RA_TABLE_NT, mac.cell0_ra_table_nt, NULL, NULL),
	MPC7022_STORE_MAC(MPC7022_REG_CELL1_RA_TABLE_NT, mac.cell1_ra_table_nt, NULL, NULL),
	MPC7022_STORE_MAC(MPC7022_REG_CELL0_RA_TABLE_LT, mac.cell0_ra_table_lt, NULL, NULL),
	MPC7022_STORE_MAC(MPC7022_REG_CELL1_RA_TABLE_LT, mac.cell1_ra_table_lt, NULL, NULL),
	MPC7022_STORE_MAC(MPC7022_REG_ADC_250MS, mac.adc_250ms, NULL, MPC7022_FW_1_0_2_P0t3),
	MPC7022_STORE_MAC(MPC7022_REG_FCC_BALANCE_TIME, mac.fcc_balance_time, MPC7022_FW_1_0_2_P0t4, NULL),
	MPC7022_STORE_MAC(MPC7022_REG_BALANCE_DATA1, mac.balance_data1, MPC7022_FW_1_0_2_P0t4, NULL),
	MPC7022_STORE_MAC(MPC7022_REG_BALANCE_DATA2, mac.balance_data2, MPC7022_FW_1_0_2_P0t4, NULL),
	MPC7022_STORE_MAC(MPC7022_REG_BALANCE_DATA3, mac.balance_data3, MPC7022_FW_1_0_2_P0t4, NULL),
	MPC7022_STORE_MAC(MPC7022_REG_BALANCE_DATA4, mac.balance_data4, MPC7022_FW_1_0_2_P0t4, NULL),
	MPC7022_STORE_MAC(MPC7022_REG_CIS_DATA1, mac.cis_data1, MPC7022_FW_1_0_2_P0t3, NULL),
	MPC7022_STORE_MAC(MPC7022_REG_CIS_DATA2, mac.cis_data2, MPC7022_FW_1_0_2_P0t3, NULL),
};

static const struct oplus_gauge_reg_slice mpc7022_reg_info_slices[] = {
	/* SBS */
	MPC7022_SLICE_SBS(MPC7022_REG_TEMP, sbs.temperature, 0, 2, NULL, NULL),
	MPC7022_SLICE_SBS(MPC7022_REG_VOLT, sbs.voltage, 0, 2, NULL, NULL),
	MPC7022_SLICE_SBS(MPC7022_REG_TI, sbs.instant_current, 0, 2, NULL, NULL),
	MPC7022_SLICE_SBS(MPC7022_REG_RM, sbs.remaining_capacity, 0, 2, NULL, NULL),
	MPC7022_SLICE_SBS(MPC7022_REG_FCC, sbs.full_charge_capacity, 0, 2, NULL, NULL),
	MPC7022_SLICE_SBS(MPC7022_REG_AI, sbs.average_current, 0, 2, NULL, NULL),
	MPC7022_SLICE_SBS(MPC7022_REG_CC, sbs.cycle_count, 0, 2, NULL, NULL),
	MPC7022_SLICE_SBS(MPC7022_REG_SOC, sbs.relative_state_of_charge, 0, 2, NULL, NULL),
	MPC7022_SLICE_SBS(MPC7022_REG_SOH, sbs.state_of_health, 0, 2, NULL, NULL),
	/* MAC */
	MPC7022_SLICE_MAC(MPC7022_REG_CHEMICAL_ID, mac.chemical_id, 0, 2, NULL, NULL),
	MPC7022_SLICE_MAC(MPC7022_REG_OPERATION_STATUS, mac.operation_status, 0, 4, NULL, NULL),
	MPC7022_SLICE_MAC(MPC7022_REG_DA_STATUS1, mac.da_status1, 0, 4, NULL, NULL),
	MPC7022_SLICE_MAC(MPC7022_REG_IT_STATUS1, mac.it_status1, 0, 14, NULL, NULL),
	MPC7022_SLICE_MAC(MPC7022_REG_IT_STATUS2, mac.it_status2, 10, 12, NULL, NULL),
	MPC7022_SLICE_MAC(MPC7022_REG_IT_STATUS3, mac.it_status3, 0, 8, NULL, NULL),
	MPC7022_SLICE_MAC(MPC7022_REG_OCV_CALIB_REASON, mac.ocv_calib_reason, 8, 2, NULL, NULL),
	MPC7022_SLICE_MAC(MPC7022_REG_QMAX_BLOCK, mac.qmax_block, 8, 12, NULL, NULL),
	MPC7022_SLICE_MAC(MPC7022_REG_SIMULATE_BLOCK, mac.simulate_block, 20, 12, NULL, NULL),
	MPC7022_SLICE_MAC(MPC7022_REG_SIMULATE_CURRENT, mac.simulate_current, 2, 2, NULL, NULL),
};

static const struct mpc7022_reg_slice_table mpc7022_reg_info_slice_table_desc = {
	.slices = mpc7022_reg_info_slices,
	.cnt = ARRAY_SIZE(mpc7022_reg_info_slices),
};

static const struct oplus_gauge_reg_slice mpc7022_lifetime_slices[] = {
	/* SBS */
	MPC7022_SLICE_SBS(MPC7022_REG_CC, sbs.cycle_count, 0, 2, NULL, NULL),
	MPC7022_SLICE_SBS(MPC7022_REG_SOH, sbs.state_of_health, 0, 2, NULL, NULL),
	/* MAC */
	MPC7022_SLICE_MAC(MPC7022_REG_IT_STATUS3, mac.it_status3, 0, 4, NULL, NULL),
	MPC7022_SLICE_MAC(MPC7022_REG_STATIC_DF_SIGNATURE, mac.static_df_signature, 0, 2, NULL, NULL),
	MPC7022_SLICE_MAC(MPC7022_REG_STATIC_CHEM_DF_SIGNATURE, mac.static_chem_df_signature, 0, 2, NULL, NULL),
	MPC7022_SLICE_MAC(MPC7022_REG_STATIC_SI_CHEM_DF_SIGNATURE, mac.static_si_chem_df_signature,
			  0, 2, MPC7022_FW_1_0_2_P0t3, NULL),
	MPC7022_SLICE_MAC(MPC7022_REG_CODE_CRC16, mac.code_crc16, 0, 2, NULL, NULL),
	MPC7022_SLICE_MAC(MPC7022_REG_SILI_LOSS_EXPANSION, mac.sili_loss_expansion, 0, 10, NULL, NULL),
	MPC7022_SLICE_MAC(MPC7022_REG_LIFETIME_DATA_BLOCK_1, mac.lifetime_data_block_1_p0t2,
			  0, 10, NULL, MPC7022_FW_1_0_2_P0t3),
	MPC7022_SLICE_MAC(MPC7022_REG_LIFETIME_DATA_BLOCK_1, mac.lifetime_data_block_1,
			  0, 14, MPC7022_FW_1_0_2_P0t4, NULL),
	MPC7022_SLICE_MAC(MPC7022_REG_LIFETIME_DATA_BLOCK_5, mac.lifetime_data_block_5,
			  8, 16, MPC7022_FW_1_0_2_P0t4, NULL),
	MPC7022_SLICE_MAC(MPC7022_REG_STORE_DATA, mac.store_data, 0, 9, NULL, NULL),
	MPC7022_SLICE_MAC(MPC7022_REG_TERMINAL_VOLTAGE, mac.terminal_voltage, 0, 2, NULL, NULL),
	MPC7022_SLICE_MAC(MPC7022_REG_CELL0_RA_TABLE_NT, mac.cell0_ra_table_nt, 0, 32, NULL, NULL),
	MPC7022_SLICE_MAC(MPC7022_REG_CELL1_RA_TABLE_NT, mac.cell1_ra_table_nt, 0, 32, NULL, NULL),
	MPC7022_SLICE_MAC(MPC7022_REG_CELL0_RA_TABLE_LT, mac.cell0_ra_table_lt, 0, 32, NULL, NULL),
	MPC7022_SLICE_MAC(MPC7022_REG_CELL1_RA_TABLE_LT, mac.cell1_ra_table_lt, 0, 32, NULL, NULL),
	MPC7022_SLICE_MAC(MPC7022_REG_QMAX_BLOCK, mac.qmax_block, 20, 12, NULL, NULL),
	MPC7022_SLICE_MAC(MPC7022_REG_SIMULATE_BLOCK, mac.simulate_block, 24, 4, NULL, NULL),
	MPC7022_SLICE_MAC(MPC7022_REG_EIS_SOH, mac.eis_soh, 0, 8, NULL, NULL),
	/* P0t2 only: CIS_LIST + CIS */
	MPC7022_SLICE_MAC(MPC7022_REG_CIS_LIST, mac.cis_list, 0, 20, NULL, MPC7022_FW_1_0_2_P0t2),
	MPC7022_SLICE_MAC(MPC7022_REG_CIS, mac.cis, 24, 8, NULL, MPC7022_FW_1_0_2_P0t2),
};

static const struct mpc7022_reg_slice_table mpc7022_lifetime_slice_table_desc = {
	.slices = mpc7022_lifetime_slices,
	.cnt = ARRAY_SIZE(mpc7022_lifetime_slices),
};

static const struct oplus_gauge_reg_slice mpc7022_cis_slices[] = {
	/* SBS */
	MPC7022_SLICE_SBS(MPC7022_REG_CC, sbs.cycle_count, 0, 2, NULL, NULL),
	MPC7022_SLICE_SBS(MPC7022_REG_SOH, sbs.state_of_health, 0, 2, NULL, NULL),
	/* MAC */
	MPC7022_SLICE_MAC(MPC7022_REG_IT_STATUS3, mac.it_status3, 0, 4, NULL, NULL),
	MPC7022_SLICE_MAC(MPC7022_REG_CIS_LIST, mac.cis_list, 0, 20, NULL, NULL),
	MPC7022_SLICE_MAC(MPC7022_REG_CIS, mac.cis, 24, 8, NULL, NULL),
	MPC7022_SLICE_MAC(MPC7022_REG_CIS_DATA1, mac.cis_data1, 14, 12, MPC7022_FW_1_0_2_P0t3, NULL),
	MPC7022_SLICE_MAC(MPC7022_REG_CIS_DATA2, mac.cis_data2, 24, 8, MPC7022_FW_1_0_2_P0t3, NULL),
};

static const struct mpc7022_reg_slice_table mpc7022_cis_slice_table_desc = {
	.slices = mpc7022_cis_slices,
	.cnt = ARRAY_SIZE(mpc7022_cis_slices),
};

static const struct oplus_gauge_reg_slice mpc7022_balance_slices[] = {
	/* SBS */
	MPC7022_SLICE_SBS(MPC7022_REG_CC, sbs.cycle_count, 0, 2, NULL, NULL),
	MPC7022_SLICE_SBS(MPC7022_REG_SOH, sbs.state_of_health, 0, 2, NULL, NULL),
	/* MAC */
	MPC7022_SLICE_MAC(MPC7022_REG_OPERATION_STATUS, mac.operation_status, 0, 4, NULL, NULL),
	MPC7022_SLICE_MAC(MPC7022_REG_QMAX_BLOCK, mac.qmax_block, 16, 4, NULL, NULL),
	MPC7022_SLICE_MAC(MPC7022_REG_LIFETIME_DATA_BLOCK_5, mac.lifetime_data_block_5,
			  8, 8, MPC7022_FW_1_0_2_P0t4, NULL),
	MPC7022_SLICE_MAC(MPC7022_REG_FCC_BALANCE_TIME, mac.fcc_balance_time, 0, 4,
			  MPC7022_FW_1_0_2_P0t4, NULL),
	MPC7022_SLICE_MAC(MPC7022_REG_BALANCE_DATA1, mac.balance_data1, 0, 32,
			  MPC7022_FW_1_0_2_P0t4, NULL),
	MPC7022_SLICE_MAC(MPC7022_REG_BALANCE_DATA2, mac.balance_data2, 0, 32,
			  MPC7022_FW_1_0_2_P0t4, NULL),
	MPC7022_SLICE_MAC(MPC7022_REG_BALANCE_DATA3, mac.balance_data3, 0, 32,
			  MPC7022_FW_1_0_2_P0t4, NULL),
	MPC7022_SLICE_MAC(MPC7022_REG_BALANCE_DATA4, mac.balance_data4, 0, 2,
			  MPC7022_FW_1_0_2_P0t4, NULL),
};

static const struct mpc7022_reg_slice_table mpc7022_balance_slice_table_desc = {
	.slices = mpc7022_balance_slices,
	.cnt = ARRAY_SIZE(mpc7022_balance_slices),
};

const struct mpc7022_reg_slice_table *mpc7022_reg_info_slice_table(void)
{
	return &mpc7022_reg_info_slice_table_desc;
}

const struct mpc7022_reg_slice_table *mpc7022_lifetime_slice_table(void)
{
	return &mpc7022_lifetime_slice_table_desc;
}

const struct mpc7022_reg_slice_table *mpc7022_cis_slice_table(void)
{
	return &mpc7022_cis_slice_table_desc;
}

const struct mpc7022_reg_slice_table *mpc7022_balance_slice_table(void)
{
	return &mpc7022_balance_slice_table_desc;
}

void mpc7022_reg_map_tables_init(struct oplus_gauge_reg_map *reg_map,
				 const struct oplus_gauge_reg_map_ops *ops, void *ops_ctx)
{
	if (!reg_map || !ops)
		return;

	oplus_gauge_reg_map_init(reg_map, sizeof(struct mpc7022_regs), mpc7022_reg_store_table,
				 ARRAY_SIZE(mpc7022_reg_store_table), ops, ops_ctx);
}
