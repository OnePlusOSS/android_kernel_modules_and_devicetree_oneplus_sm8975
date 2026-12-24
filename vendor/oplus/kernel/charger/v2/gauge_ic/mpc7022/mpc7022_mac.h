/* SPDX-License-Identifier: GPL-2.0-only  */
/*
 * Copyright (C) 2026-2026 Oplus. All rights reserved.
 *
 * MPC7022 MAC addresses, packed block structs, fw tokens, and struct mpc7022_mac_regs.
 */

#ifndef __MPC7022_MAC_H__
#define __MPC7022_MAC_H__

#include <linux/build_bug.h>
#include <linux/types.h>

#define MPC7022_REG_HMAC_CTRL				0x0000

/* 0x0001 Device Type, sec 13.2.1, 2B MAC */
#define MPC7022_REG_DEVICE_TYPE				0x0001
struct __packed mpc7022_mac_device_type {
	u16 type;	/* B0-B1, AAaa */
};
static_assert(sizeof(struct mpc7022_mac_device_type) == 2U, "size mismatch");

/* 0x0002 Firmware Version, sec 13.2.2, 11B MAC */
#define MPC7022_REG_FIRMWARE_VERSION			0x0002
struct __packed mpc7022_mac_firmware_version {
	u8 major;	/* B0, aa */
	u8 minor;	/* B1, AA */
	u8 patch;	/* B2, bb */
	u8 stage[8];	/* B3-B10, CC..JJ, e.g. "P0t3" */
};
static_assert(sizeof(struct mpc7022_mac_firmware_version) == 11U, "size mismatch");

#define MPC7022_FW_1_0_2_P0t2 \
	(&(const struct mpc7022_mac_firmware_version){ 0x01, 0x00, 0x02, \
		{ 'P', '0', 't', '2', 0, 0, 0, 0 } })
#define MPC7022_FW_1_0_2_P0t3 \
	(&(const struct mpc7022_mac_firmware_version){ 0x01, 0x00, 0x02, \
		{ 'P', '0', 't', '3', 0, 0, 0, 0 } })
#define MPC7022_FW_1_0_2_P0t4 \
	(&(const struct mpc7022_mac_firmware_version){ 0x01, 0x00, 0x02, \
		{ 'P', '0', 't', '4', 0, 0, 0, 0 } })

/* 0x0005 Static DF Signature, sec 13.2.4, 2B MAC */
#define MPC7022_REG_STATIC_DF_SIGNATURE			0x0005
struct __packed mpc7022_mac_static_df_signature {
	u16 signature;	/* B0-B1, AAaa */
};
static_assert(sizeof(struct mpc7022_mac_static_df_signature) == 2U, "size mismatch");

/* 0x0006 Chemical ID, sec 13.2.5, 8B MAC */
#define MPC7022_REG_CHEMICAL_ID				0x0006
struct __packed mpc7022_mac_chemical_id {
	u8 id[8];	/* B0-B7, aaAA-bbBB-ccCC-ddDD */
};
static_assert(sizeof(struct mpc7022_mac_chemical_id) == 8U, "size mismatch");

/* 0x0008 Static Chem DF Signature, sec 13.2.7, 2B MAC */
#define MPC7022_REG_STATIC_CHEM_DF_SIGNATURE		0x0008
struct __packed mpc7022_mac_static_chem_df_signature {
	u16 signature;	/* B0-B1, AAaa */
};
static_assert(sizeof(struct mpc7022_mac_static_chem_df_signature) == 2U, "size mismatch");

/* 0x000C Static Si Chem DF Signature, sec 13.2.72, 2B MAC */
#define MPC7022_REG_STATIC_SI_CHEM_DF_SIGNATURE		0x000C
struct __packed mpc7022_mac_static_si_chem_df_signature {
	u16 signature;	/* B0-B1, AAaa */
};
static_assert(sizeof(struct mpc7022_mac_static_si_chem_df_signature) == 2U, "size mismatch");

/* 0x0030 Seal Device, sec 13.2.23 */
#define MPC7022_SEALED_SUBCMD			0x0030
#define MPC7022_UNSEALED_SUBCMD1		0x7236
#define MPC7022_UNSEALED_SUBCMD2		0x1404

/* 0x0031 Set Full, sec 6.12, 2B write */
#define MPC7022_REG_SET_FULL				0x0031
struct __packed mpc7022_mac_set_full {
	u16 command;	/* B0-B1, AAaa; 0x55AA */
};
static_assert(sizeof(struct mpc7022_mac_set_full) == 2U, "size mismatch");
#define MPC7022_SET_FULL_DATA			0x55AA

/* 0x0042 CODE CRC16, sec 13.2.67, 2B MAC */
#define MPC7022_REG_CODE_CRC16				0x0042
struct __packed mpc7022_mac_code_crc16 {
	u16 crc16;	/* B0-B1, AAaa */
};
static_assert(sizeof(struct mpc7022_mac_code_crc16) == 2U, "size mismatch");

/* 0x004A Device Name, sec 13.2.27, 21B MAC */
#define MPC7022_REG_DEVICE_NAME				0x004A
struct __packed mpc7022_mac_device_name {
	u8 name[20];	/* B0-B19, S20 ASCII */
};
static_assert(sizeof(struct mpc7022_mac_device_name) == 20U, "size mismatch");

/* 0x004D Manufacture Date, sec 13.2.30, 2B MAC */
#define MPC7022_REG_MANUFACTURE_DATE			0x004D
struct __packed mpc7022_mac_manufacture_date {
	u16 date;	/* B0-B1, AAaa; day + month*32 + (year-1980)*512 */
};
static_assert(sizeof(struct mpc7022_mac_manufacture_date) == 2U, "size mismatch");

/* 0x004E Serial Number, sec 13.2.31, 2B MAC */
#define MPC7022_REG_SERIAL_NUMBER			0x004E
struct __packed mpc7022_mac_serial_number {
	u16 serial;	/* B0-B1, AAaa */
};
static_assert(sizeof(struct mpc7022_mac_serial_number) == 2U, "size mismatch");

/* 0x0054 OperationStatus, sec 13.2.36, 4B MAC; AAaa=OpStatus B, BBbb=OpStatus A */
#define MPC7022_REG_OPERATION_STATUS			0x0054
struct __packed mpc7022_mac_operation_status {
	/* B0-B1, AAaa */
	u16 cuvsel:1;		/* B0.b0, bit0 */
	u16 dsg:1;		/* B0.b1, bit1 */
	u16 chg:1;		/* B0.b2, bit2 */
	u16 dsg_bal:1;		/* B0.b3, bit3 */
	u16 bal_prot:1;		/* B0.b4, bit4 */
	u16 fcc_bal:1;		/* B0.b5, bit5 */
	u16 cbfcc:1;		/* B0.b6, bit6 */
	u16 cbdsg:1;		/* B0.b7, bit7 */
	u16 sec:2;		/* B1.b0-b1, bit8-9 */
	u16 sdv:1;		/* B1.b2, bit10 */
	u16 ss:1;		/* B1.b3, bit11 */
	u16 pf:1;		/* B1.b4, bit12 */
	u16 xdsg:1;		/* B1.b5, bit13 */
	u16 xchg:1;		/* B1.b6, bit14 */
	u16 sleep:1;		/* B1.b7, bit15 */
	/* B2-B3, BBbb */
	u16 sdm:1;		/* B2.b0, bit16 */
	u16 rsvd_17:1;		/* B2.b1, bit17 */
	u16 rsvd_18:1;		/* B2.b2, bit18 */
	u16 autocalm:1;		/* B2.b3, bit19 */
	u16 cal:1;		/* B2.b4, bit20 */
	u16 cal_offset:1;	/* B2.b5, bit21 */
	u16 rsvd_22:1;		/* B2.b6, bit22 */
	u16 sleepm:1;		/* B2.b7, bit23 */
	u16 init:1;		/* B3.b0, bit24 */
	u16 smblcal:1;		/* B3.b1, bit25 */
	u16 slpad:1;		/* B3.b2, bit26 */
	u16 slpcc:1;		/* B3.b3, bit27 */
	u16 cb:1;		/* B3.b4, bit28 */
	u16 emshut:1;		/* B3.b5, bit29 */
	u16 fbcell1:1;		/* B3.b6, bit30 */
	u16 fbcell2:1;		/* B3.b7, bit31 */
};
static_assert(sizeof(struct mpc7022_mac_operation_status) == 4U, "size mismatch");

/* 0x0056 GaugingStatus, sec 13.2.38, 4B MAC; AAaa=GaugingStatus B, BBbb=GaugingStatus A */
#define MPC7022_REG_GAUGING_STATUS			0x0056
struct __packed mpc7022_mac_gauging_status {
	/* B0-B1, AAaa */
	u16 fd:1;		/* B0.b0, bit0 */
	u16 fc:1;		/* B0.b1, bit1 */
	u16 td:1;		/* B0.b2, bit2 */
	u16 tc:1;		/* B0.b3, bit3 */
	u16 bal:1;		/* B0.b4, bit4 */
	u16 edv:1;		/* B0.b5, bit5 */
	u16 dsg:1;		/* B0.b6, bit6 */
	u16 rsvd_7:1;		/* B0.b7, bit7 */
	u16 rsvd_8_15:8;	/* B1, bit8-15 */
	/* B2-B3, BBbb */
	u16 rest:1;		/* B2.b0, bit16 */
	u16 rsvd_17:1;		/* B2.b1, bit17 */
	u16 rdis:1;		/* B2.b2, bit18 */
	u16 vok:1;		/* B2.b3, bit19 */
	u16 qen:1;		/* B2.b4, bit20 */
	u16 slpqmax:1;		/* B2.b5, bit21 */
	u16 rsvd_22:1;		/* B2.b6, bit22 */
	u16 vsfm:1;		/* B2.b7, bit23 */
	u16 vdq:1;		/* B3.b0, bit24 */
	u16 qmax:1;		/* B3.b1, bit25 */
	u16 rx:1;		/* B3.b2, bit26 */
	u16 ldmd:1;		/* B3.b3, bit27 */
	u16 ocvfr:1;		/* B3.b4, bit28 */
	u16 rsvd_29_31:3;	/* B3.b5-b7, bit29-31 */
};
static_assert(sizeof(struct mpc7022_mac_gauging_status) == 4U, "size mismatch");

/* 0x0059 ChgDeltaV, sec 11, 2B MAC */
#define MPC7022_REG_CHG_DELTA_V				0x0059
struct __packed mpc7022_mac_chg_delta_v {
	u16 delta_v_mv;	/* B0-B1, AAaa */
};
static_assert(sizeof(struct mpc7022_mac_chg_delta_v) == 2U, "size mismatch");
#define MPC7022_CHG_DELTA_V_MIN				0
#define MPC7022_CHG_DELTA_V_MAX				200

/* 0x0060 Lifetime Data Block 1 (fw P0t2/P0t3), sec 13.2.41, 14B MAC */
#define MPC7022_REG_LIFETIME_DATA_BLOCK_1		0x0060
struct __packed mpc7022_mac_lifetime_data_block_1_p0t2 {
	s16 cell1_max_voltage;		/* B0-B1, AAaa, mV */
	s16 cell2_max_voltage;		/* B2-B3, BBbb, mV */
	s16 max_charge_current;		/* B4-B5, CCcc, mA */
	s16 max_discharge_current;	/* B6-B7, DDdd, mA */
	s8 max_cell_temperature;	/* B8, EE, degC */
	s8 min_cell_temperature;	/* B9, FF, degC */
	u32 total_run_time;		/* B10-B13, HHhhGGgg, s */
};
static_assert(sizeof(struct mpc7022_mac_lifetime_data_block_1_p0t2) == 14U, "size mismatch");

/* 0x0060 Lifetime Data Block 1 (fw P0t4+), sec 13.2.41, 18B MAC */
struct __packed mpc7022_mac_lifetime_data_block_1 {
	s16 cell1_min_voltage;		/* B0-B1, AAaa, mV */
	s16 cell2_min_voltage;		/* B2-B3, BBbb, mV */
	s16 cell1_max_voltage;		/* B4-B5, CCcc, mV */
	s16 cell2_max_voltage;		/* B6-B7, DDdd, mV */
	s16 max_charge_current;		/* B8-B9, EEee, mA */
	s16 max_discharge_current;	/* B10-B11, FFff, mA */
	s8 max_cell_temperature;	/* B12, GG, degC */
	s8 min_cell_temperature;	/* B13, HH, degC */
	u32 total_run_time;		/* B14-B17, JJjjIIii, s */
};
static_assert(sizeof(struct mpc7022_mac_lifetime_data_block_1) == 18U, "size mismatch");

#define MPC7022_REG_LIFETIME_DATA_BLOCK_5		0x0064
/* 0x0064 Lifetime Data Block 5 (fw P0t2/P0t3, Block2 cmd), 8B MAC
 * CTO: Fast Charge Timeout
 */
struct __packed mpc7022_mac_lifetime_data_block_5_p0t2 {
	u16 cto_event_count;		/* B0-B1, AAaa */
	u16 cto_cycle_count;		/* B2-B3, BBbb */
	u32 cto_runtime;		/* B4-B7, DDddCCcc, s */
};
static_assert(sizeof(struct mpc7022_mac_lifetime_data_block_5_p0t2) == 8U, "size mismatch");

/* 0x0064 Lifetime Data Block 5 (fw P0t4+), sec 13.2.45, 24B MAC
 */
struct __packed mpc7022_mac_lifetime_data_block_5 {
	u16 cto_event_count;		/* B0-B1, AAaa */
	u16 cto_cycle_count;		/* B2-B3, BBbb */
	u32 cto_runtime;		/* B4-B7, DDddCCcc, s */
	u32 cell1_balance_time;		/* B8-B11, FFffEEee, s */
	u32 cell2_balance_time;		/* B12-B15, HHhhGGgg, s */
	u32 cell1_hvht_time;		/* B16-B19, JJjjIIii, s */
	u32 cell2_hvht_time;		/* B20-B23, LLllKKkk, s */
};
static_assert(sizeof(struct mpc7022_mac_lifetime_data_block_5) == 24U, "size mismatch");

/* 0x0070 ManufacturerInfo, sec 13.2.46, 32B MAC */
#define MPC7022_REG_MANUFACTURER_INFO			0x0070
struct __packed mpc7022_mac_manufacturer_info {
	u8 batt_serial[19];	/* B0-B18 */
	u8 rsvd[13];		/* B19-B31 */
};
static_assert(sizeof(struct mpc7022_mac_manufacturer_info) == 32U, "size mismatch");
#define MPC7022_BATT_SERIAL_NUM_SIZE \
	sizeof(((struct mpc7022_mac_manufacturer_info *)0)->batt_serial)

/* 0x0071 DAStatus1, sec 13.2.47, 32B MAC */
#define MPC7022_REG_DA_STATUS1				0x0071
struct __packed mpc7022_mac_da_status1 {
	s16 cell_voltage_1;	/* B0-B1, AAaa, mV */
	s16 cell_voltage_2;	/* B2-B3, BBbb, mV */
	u16 rsvd_cc;		/* B4-B5, CCcc */
	u16 rsvd_dd;		/* B6-B7, DDdd */
	s16 bat_voltage;	/* B8-B9, EEee, mV */
	s16 pack_voltage;	/* B10-B11, FFff, mV */
	s16 cell_current_1;	/* B12-B13, GGgg, mA */
	s16 cell_current_2;	/* B14-B15, HHhh, mA */
	u16 rsvd_ii;		/* B16-B17, IIii */
	u16 rsvd_jj;		/* B18-B19, JJjj */
	s16 cell_power_1;	/* B20-B21, KKkk, mW */
	s16 cell_power_2;	/* B22-B23, LLll, mW */
	u16 rsvd_mm;		/* B24-B25, MMmm */
	u16 rsvd_nn;		/* B26-B27, NNnn */
	s16 power;		/* B28-B29, OOoo, mW */
	s16 average_power;	/* B30-B31, PPpp, mW */
};
static_assert(sizeof(struct mpc7022_mac_da_status1) == 32U, "size mismatch");

/* 0x0073 ITStatus1, sec 13.2.49, 24B MAC */
#define MPC7022_REG_IT_STATUS1				0x0073
struct __packed mpc7022_mac_it_status1 {
	s16 true_rem_q;		/* B0-B1, AAaa, mAh */
	s16 true_rem_e;		/* B2-B3, BBbb, mWh */
	s16 initial_q;		/* B4-B5, CCcc, mAh */
	s16 initial_e;		/* B6-B7, DDdd, mWh */
	s16 true_full_chg_q;	/* B8-B9, EEee, mAh */
	s16 true_full_chg_e;	/* B10-B11, FFff, mWh */
	s16 t_sim;		/* B12-B13, GGgg, 0.1K */
	s16 t_ambient;		/* B14-B15, HHhh, 0.1K */
	u16 ra_scale_0;		/* B16-B17, IIii, 0.1% */
	u16 ra_scale_1;		/* B18-B19, JJjj, 0.1% */
	u16 comp_res_1;		/* B20-B21, KKkk, mOhm */
	u16 comp_res_2;		/* B22-B23, LLll, mOhm */
};
static_assert(sizeof(struct mpc7022_mac_it_status1) == 24U, "size mismatch");

/* 0x0074 ITStatus2, sec 13.2.50, 24B MAC */
#define MPC7022_REG_IT_STATUS2				0x0074
struct __packed mpc7022_mac_it_status2_lstatus {
	u8 cf:2;	/* B1.b0-b1, CF0|CF1; 0=OK 1=first QMax 2=QMax+Ra update */
	u8 iten:1;	/* B1.b2 */
	u8 qmax:1;	/* B1.b3 */
	u8 rsvd:4;	/* B1.b4-b7 */
};
static_assert(sizeof(struct mpc7022_mac_it_status2_lstatus) == 1U, "size mismatch");

struct __packed mpc7022_mac_it_status2 {
	u8 pack_grid;		/* B0, AA */
	union {
		u8 raw;					/* B1, BB */
		struct mpc7022_mac_it_status2_lstatus bits; /* B1, BB.b0-b7 */
	} l_status;
	u8 cell_grid_1;		/* B2, CC */
	u8 cell_grid_2;		/* B3, DD */
	u8 rsvd[2];		/* B4-B5, EEee-FFff */
	u32 state_time;		/* B6-B9, HHhhGGgg, s */
	s16 dod0_1;		/* B10-B11, IIii, 0.01% */
	s16 dod0_2;		/* B12-B13, JJjj, 0.01% */
	s16 dod0_passed_q;	/* B14-B15, KKkk, mAh */
	s16 dod0_passed_energy; /* B16-B17, LLll, mWh */
	u16 dod0_time;		/* B18-B19, MMmm, hour/16 */
	u16 dodeoc_1;		/* B20-B21, NNnn, 0.01% */
	u16 dodeoc_2;		/* B22-B23, OOoo, 0.01% */
};
static_assert(sizeof(struct mpc7022_mac_it_status2) == 24U, "size mismatch");

/* 0x0075 ITStatus3, sec 13.2.51, 20B MAC */
#define MPC7022_REG_IT_STATUS3				0x0075
struct __packed mpc7022_mac_it_status3 {
	s16 qmax_1;		/* B0-B1, AAaa, mAh */
	s16 qmax_2;		/* B2-B3, BBbb, mAh */
	u16 qmax_dod0_1;	/* B4-B5, CCcc, 0.01% */
	u16 qmax_dod0_2;	/* B6-B7, DDdd, 0.01% */
	s16 qmax_passed_q;	/* B8-B9, EEee, mAh */
	u16 qmax_time;		/* B10-B11, FFff, hour/16 */
	u16 tk;			/* B12-B13, GGgg */
	u16 ta;			/* B14-B15, HHhh */
	u16 raw_dod0_1;		/* B16-B17, IIii, 0.01% */
	u16 raw_dod0_2;		/* B18-B19, JJjj, 0.01% */
};
static_assert(sizeof(struct mpc7022_mac_it_status3) == 20U, "size mismatch");

/* 0x0076 CB Status, sec 13.2.52, 10B MAC */
#define MPC7022_REG_CB_STATUS				0x0076
struct __packed mpc7022_mac_cb_status {
	u16 cb_time_1;		/* B0-B1, AAaa, s */
	u16 cb_time_2;		/* B2-B3, BBbb, s */
	u16 cb_dod_1;		/* B4-B5, CCcc, 0.01% */
	u16 cb_dod_2;		/* B6-B7, DDdd, 0.01% */
	u16 cb_total_dod_chg;	/* B8-B9, EEee, 0.01% */
};
static_assert(sizeof(struct mpc7022_mac_cb_status) == 10U, "size mismatch");

/* 0x007B Oplus custom data, 32B MAC */
#define MPC7022_REG_STORE_DATA				0x007B
struct __packed mpc7022_mac_store_data {
	/* deep discharge persistence, B0-B8 */
	u16 deep_count;			/* B0-B1, deep discharge count */
	u8 deep_count_checksum;		/* B2, 0xFF - sum(B0-B1) */
	u16 deep_term_volt;		/* B3-B4, deep termination voltage, mV */
	u8 deep_term_volt_checksum;	/* B5, 0xFF - sum(B3-B4) */
	u16 deep_last_cc;		/* B6-B7, cycle count at last deep event */
	u8 deep_last_cc_checksum;	/* B8, 0xFF - sum(B6-B7) */
	u8 rsvd_b9_b19[11];		/* B9-B19 */
	/* eco design, B20-B29 */
	u16 first_usage_date;		/* B20-B21, packed Y/M/D */
	u8 first_usage_date_checksum;	/* B22, 0xFF - sum(B20-B21) */
	u8 ui_soh;			/* B23, UI state-of-health, percent */
	u8 ui_soh_checksum;		/* B24, 0xFF - sum(B23) */
	u16 ui_cc;			/* B25-B26, UI cycle count */
	u8 ui_cc_checksum;		/* B27, 0xFF - sum(B25-B26) */
	u8 used_flag;			/* B28, battery used flag */
	u8 used_flag_checksum;		/* B29, 0xFF - sum(B28) */
	u8 rsvd_b30_b31[2];		/* B30-B31 */
};
static_assert(sizeof(struct mpc7022_mac_store_data) == 32U, "size mismatch");
static_assert(offsetof(struct mpc7022_mac_store_data, deep_count) == 0U, "offset mismatch");
static_assert(offsetof(struct mpc7022_mac_store_data, deep_count_checksum) == 2U, "offset mismatch");
static_assert(offsetof(struct mpc7022_mac_store_data, deep_term_volt) == 3U, "offset mismatch");
static_assert(offsetof(struct mpc7022_mac_store_data, deep_term_volt_checksum) == 5U, "offset mismatch");
static_assert(offsetof(struct mpc7022_mac_store_data, deep_last_cc) == 6U, "offset mismatch");
static_assert(offsetof(struct mpc7022_mac_store_data, deep_last_cc_checksum) == 8U, "offset mismatch");
static_assert(offsetof(struct mpc7022_mac_store_data, first_usage_date) == 20U, "offset mismatch");
static_assert(offsetof(struct mpc7022_mac_store_data, first_usage_date_checksum) == 22U, "offset mismatch");
static_assert(offsetof(struct mpc7022_mac_store_data, ui_soh) == 23U, "offset mismatch");
static_assert(offsetof(struct mpc7022_mac_store_data, ui_soh_checksum) == 24U, "offset mismatch");
static_assert(offsetof(struct mpc7022_mac_store_data, ui_cc) == 25U, "offset mismatch");
static_assert(offsetof(struct mpc7022_mac_store_data, ui_cc_checksum) == 27U, "offset mismatch");
static_assert(offsetof(struct mpc7022_mac_store_data, used_flag) == 28U, "offset mismatch");
static_assert(offsetof(struct mpc7022_mac_store_data, used_flag_checksum) == 29U, "offset mismatch");

/* 0x007C Impedance Point, sec 6.12, 32B MAC */
#define MPC7022_REG_IMPEDANCE_POINT			0x007C
struct __packed mpc7022_mac_impedance_point {
	u16 ra[16];	/* B0-B31, AAaa..PPpp, mOhm */
};
static_assert(sizeof(struct mpc7022_mac_impedance_point) == 32U, "size mismatch");

/* 0x007D OCV Calib Reason, sec 6.12, 12B MAC */
#define MPC7022_REG_OCV_CALIB_REASON			0x007D
struct __packed mpc7022_mac_ocv_update_flag_bits {
	u16 normal_update:1;		/* bit0 */
	u16 force_update:1;		/* bit1 */
	u16 fast_ocv_normal_update:1;	/* bit2 */
	u16 fast_ocv_force_update:1;	/* bit3 */
	u16 rsvd_4_15:12;		/* bit4-15 */
};
static_assert(sizeof(struct mpc7022_mac_ocv_update_flag_bits) == 2U, "size mismatch");

struct __packed mpc7022_mac_ocv_calib_reason {
	union {
		u16 raw;		/* B0-B1, AAaa */
		struct mpc7022_mac_ocv_update_flag_bits bits;	/* B0-B1, AAaa */
	} ocv_update_flag;
	u16 first_read_ocv_time;	/* B2-B3, BBbb */
	u16 relax_hold_time;		/* B4-B5, CCcc, s */
	s16 quit_relax_current;		/* B6-B7, DDdd, mA */
	s16 acc_current_mah;		/* B8-B9, EEee */
	u16 first_read_fast_ocv_time;	/* B10-B11, FFff */
};
static_assert(sizeof(struct mpc7022_mac_ocv_calib_reason) == 12U, "size mismatch");

/* 0x0080 Qmax block, sec 6.14, 32B MAC */
#define MPC7022_REG_QMAX_BLOCK				0x0080
struct __packed mpc7022_mac_qmax_block {
	s16 cell1_avg_voltage;		/* B0-B1, AAaa, mV */
	s16 cell2_avg_voltage;		/* B2-B3, BBbb, mV */
	s16 cell1_valid_ocv;		/* B4-B5, CCcc, mV */
	s16 cell2_valid_ocv;		/* B6-B7, DDdd, mV */
	u16 cell1_absoc;		/* B8-B9, EEee, 0.01% */
	u16 cell2_absoc;		/* B10-B11, FFff, 0.01% */
	s16 cell1_fqabs;		/* B12-B13, GGgg, mAh */
	s16 cell2_fqabs;		/* B14-B15, HHhh, mAh */
	s16 cell1_cell_qmax;		/* B16-B17, IIii, mAh */
	s16 cell2_cell_qmax;		/* B18-B19, JJjj, mAh */
	u16 cell1_qabs_cycle_count;	/* B20-B21, KKkk */
	u16 cell2_qabs_cycle_count;	/* B22-B23, LLll */
	u16 cell1_fqabs_cycle_count;	/* B24-B25, MMmm */
	u16 cell2_fqabs_cycle_count;	/* B26-B27, NNnn */
	u16 cell1_cell_qmax_cycle_count;	/* B28-B29, OOoo */
	u16 cell2_cell_qmax_cycle_count;	/* B30-B31, PPpp */
};
static_assert(sizeof(struct mpc7022_mac_qmax_block) == 32U, "size mismatch");

/* 0x0083 Simulate block, sec 6.14, 32B MAC */
#define MPC7022_REG_SIMULATE_BLOCK			0x0083
struct __packed mpc7022_mac_simulate_block {
	s16 cell1_fast_charge_eoc_voltage; /* B0-B1, AAaa, mV */
	s16 cell2_fast_charge_eoc_voltage; /* B2-B3, BBbb, mV */
	s16 cell1_sremc;		/* B4-B5, CCcc, mAh */
	s16 cell2_sremc;		/* B6-B7, DDdd, mAh */
	s16 cell1_sfcc;			/* B8-B9, EEee, mAh */
	s16 cell2_sfcc;			/* B10-B11, FFff, mAh */
	u16 cell1_heat_scale;		/* B12-B13, GGgg */
	u16 cell2_heat_scale;		/* B14-B15, HHhh */
	s16 cell1_ambient_temperature;	/* B16-B17, IIii, 0.1degC */
	s16 cell2_ambient_temperature;	/* B18-B19, JJjj, 0.1degC */
	u16 cell1_simulate_edv_absoc;	/* B20-B21, KKkk, 0.01% */
	u16 cell2_simulate_edv_absoc;	/* B22-B23, LLll, 0.01% */
	s16 cell1_simulate_voltage;	/* B24-B25, MMmm, mV */
	s16 cell2_simulate_voltage;	/* B26-B27, NNnn, mV */
	s16 cell1_simulate_temp;	/* B28-B29, OOoo, 0.1degC */
	s16 cell2_simulate_temp;	/* B30-B31, PPpp, 0.1degC */
};
static_assert(sizeof(struct mpc7022_mac_simulate_block) == 32U, "size mismatch");

/* 0x0084 Simulate current, sec 6.14, 4B MAC */
#define MPC7022_REG_SIMULATE_CURRENT			0x0084
struct __packed mpc7022_mac_simulate_current {
	u16 smooth_rate;		/* B0-B1, AAaa */
	s16 simulate_current;		/* B2-B3, BBbb, mA */
};
static_assert(sizeof(struct mpc7022_mac_simulate_current) == 4U, "size mismatch");

/* 0x0085 Runtime, gauge state, 4B MAC */
#define MPC7022_REG_RUNTIME				0x0085
struct __packed mpc7022_mac_runtime {
	u32 runtime;		/* B0-B3 */
};
static_assert(sizeof(struct mpc7022_mac_runtime) == 4U, "size mismatch");

/* 0x0090 CIS_List, sec 6.16, 20B MAC */
#define MPC7022_REG_CIS_LIST				0x0090
struct __packed mpc7022_mac_cis_list {
	s16 isc_list[10];	/* B0-B19, AAaa..JJjj, 0.1mA */
};
static_assert(sizeof(struct mpc7022_mac_cis_list) == 20U, "size mismatch");

/* 0x0093 CIS, sec 6.16, 32B MAC */
#define MPC7022_REG_CIS				0x0093
struct __packed mpc7022_mac_cis {
	u8 rsvd_b0_b21[22];		/* B0-B21, aaAA-kkKK */
	s16 isc_temp;			/* B22-B23, LLll, 0.1degC */
	u8 isc_alert_level;		/* B24, mm */
	u8 isc_alert_shortterm;		/* B25, MM */
	u16 r_isc_shortterm;		/* B26-B27, NNnn, 10mOhm */
	s16 i_isc;			/* B28-B29, OOoo, 0.1mA */
	u16 r_isc;			/* B30-B31, PPpp, ohm */
};
static_assert(sizeof(struct mpc7022_mac_cis) == 32U, "size mismatch");

/* 0x0096 EIS_SOH, sec 6.15, 8B MAC */
#define MPC7022_REG_EIS_SOH				0x0096
struct __packed mpc7022_mac_eis_soh {
	u16 eis_cycle;		/* B0-B1, AAaa */
	u16 eis_num;		/* B2-B3, BBbb */
	u16 eis_soh1;		/* B4-B5, CCcc, 0.1% */
	u16 eis_soh2;		/* B6-B7, DDdd, 0.1% */
};
static_assert(sizeof(struct mpc7022_mac_eis_soh) == 8U, "size mismatch");

/* 0x00C1 Terminal Voltage, sec 6.12, 2B MAC */
#define MPC7022_REG_TERMINAL_VOLTAGE			0x00C1
struct __packed mpc7022_mac_terminal_voltage {
	u16 terminal_voltage;	/* B0-B1, AAaa, mV */
};
static_assert(sizeof(struct mpc7022_mac_terminal_voltage) == 2U, "size mismatch");

/* 0x00C3 Force-to-0 delta-V / hold time, sec 6.12, 4B MAC */
#define MPC7022_REG_FORCE_TO0				0x00C3
struct __packed mpc7022_mac_force_to0 {
	u16 force_to0_delta_v;		/* B0-B1, AAaa, mV */
	u16 force_to0_hold_time;	/* B2-B3, BBbb, sec */
};
static_assert(sizeof(struct mpc7022_mac_force_to0) == 4U, "size mismatch");

/* 0x00D0 SiLi Loss Expansion, sec 6.12, 10B MAC */
#define MPC7022_REG_SILI_LOSS_EXPANSION			0x00D0
struct __packed mpc7022_mac_sili_loss_expansion {
	u16 sys_term_voltage;		/* B0-B1, AAaa, mV */
	u16 absoc;			/* B2-B3, BBbb, 0.01% */
	u16 backup_power_count;		/* B4-B5, CCcc */
	u16 report_si_loss_value;	/* B6-B7, DDdd, x100 */
	u16 report_swelling_value;	/* B8-B9, EEee, x100 */
};
static_assert(sizeof(struct mpc7022_mac_sili_loss_expansion) == 10U, "size mismatch");

/* 0x00D3 Present gauging block, 24B MAC */
#define MPC7022_REG_PRESENT_GAUGING			0x00D3
struct __packed mpc7022_mac_present_gauging {
	u16 present_absoc0;		/* B0-B1, AAaa, 0.01% */
	u16 present_absoc1;		/* B2-B3, BBbb, 0.01% */
	s16 present_ocv0;		/* B4-B5, CCcc, mV */
	s16 present_ocv1;		/* B6-B7, DDdd, mV */
	s16 present_delta_v0;		/* B8-B9, EEee, mV */
	s16 present_delta_v1;		/* B10-B11, FFff, mV */
	s16 cal_delta_v0;		/* B12-B13, GGgg, mV */
	s16 cal_delta_v1;		/* B14-B15, HHhh, mV */
	u16 cal_delta_v_absoc0;		/* B16-B17, IIii, 0.01% */
	u16 cal_delta_v_absoc1;		/* B18-B19, JJjj, 0.01% */
	s16 cal_delta_v_temp0;		/* B20-B21, KKkk, 0.1degC */
	s16 cal_delta_v_temp1;		/* B22-B23, LLll, 0.1degC */
};
static_assert(sizeof(struct mpc7022_mac_present_gauging) == 24U, "size mismatch");

/* 0x0100-0x0103 impedance Ra tables, sec lifetime, 32B MAC each */
#define MPC7022_REG_CELL0_RA_TABLE_NT			0x0100
#define MPC7022_REG_CELL1_RA_TABLE_NT			0x0101
#define MPC7022_REG_CELL0_RA_TABLE_LT			0x0102
#define MPC7022_REG_CELL1_RA_TABLE_LT			0x0103
struct __packed mpc7022_mac_ra_table {
	u16 ra[16];			/* B0-B31, AAaa..PPpp, mOhm */
};
static_assert(sizeof(struct mpc7022_mac_ra_table) == 32U, "size mismatch");

/* 0x024E CUV CMD Deactive, sec 13.2.64, 8B MAC write */
#define MPC7022_REG_CUV_CMD_DEACTIVE			0x024E
struct __packed mpc7022_mac_cuv_cmd_deactive {
	u8 payload[8];	/* B0-B7, cmd 0x2143EFBE3412EDFE */
};
static_assert(sizeof(struct mpc7022_mac_cuv_cmd_deactive) == 8U, "size mismatch");
#define MPC7022_CUV_CMD_DEACTIVE \
	(&(const struct mpc7022_mac_cuv_cmd_deactive) \
		{ { 0x21, 0x43, 0xef, 0xbe, 0x34, 0x12, 0xed, 0xfe } })

/* 0x024F CUV CMD Active, sec 13.2.65, 8B MAC write */
#define MPC7022_REG_CUV_CMD_ACTIVE			0x024F
struct __packed mpc7022_mac_cuv_cmd_active {
	u8 payload[8];	/* B0-B7, cmd 0x2143BADC3412CDAB */
};
static_assert(sizeof(struct mpc7022_mac_cuv_cmd_active) == 8U, "size mismatch");
#define MPC7022_CUV_CMD_ACTIVE \
	(&(const struct mpc7022_mac_cuv_cmd_active) \
		{ { 0x21, 0x43, 0xba, 0xdc, 0x34, 0x12, 0xcd, 0xab } })

#define MPC7022_OP_STATUS_CUVSEL_MASK			BIT(0)
#define MPC7022_CUV_STATE_NUM_SIZE			1
#define MPC7022_CUV_CMD_SIZE \
	sizeof(struct mpc7022_mac_cuv_cmd_deactive)
static_assert(MPC7022_CUV_CMD_SIZE == sizeof(struct mpc7022_mac_cuv_cmd_active), "size mismatch");

/* 0x0250 ADC 250ms (fw P0t2/P0t3), sec 13.2.66, 10B MAC */
#define MPC7022_REG_ADC_250MS				0x0250
struct __packed mpc7022_mac_adc_250ms {
	s16 cell_voltage_1;	/* B0-B1, AAaa, mV */
	s16 cell_voltage_2;	/* B2-B3, BBbb, mV */
	s16 bat_voltage;	/* B4-B5, CCcc, mV */
	s16 pack_voltage;	/* B6-B7, DDdd, mV */
	s16 current_ma;		/* B8-B9, EEee, mA; avoid kernel current macro */
};
static_assert(sizeof(struct mpc7022_mac_adc_250ms) == 10U, "size mismatch");

/* 0x0250 FCC Balance Time (fw P0t4+), sec 7.4.3, 4B MAC */
#define MPC7022_REG_FCC_BALANCE_TIME			0x250
struct __packed mpc7022_mac_fcc_balance_time {
	u16 cell1_fcc_balance_time;	/* B0-B1, AAaa, s */
	u16 cell2_fcc_balance_time;	/* B2-B3, BBbb, s */
};
static_assert(sizeof(struct mpc7022_mac_fcc_balance_time) == 4U, "size mismatch");

/* 0x0251 Balance Data 1, sec 7.4.4, 32B MAC */
#define MPC7022_REG_BALANCE_DATA1			0x0251
struct __packed mpc7022_mac_balance_cause_bits {
	u16 volt_bal:1;		/* bit0 */
	u16 relax_bal:1;	/* bit1 */
	u16 dsg_bal:1;		/* bit2 */
	u16 chg_bal:1;		/* bit3 */
	u16 fcc_bal:1;		/* bit4 */
	u16 rsvd_5_11:7;	/* bit5-11 */
	u16 ch_switch_state:2;	/* bit12-13 */
	u16 rsvd_14:1;		/* bit14 */
	u16 ch_close:1;		/* bit15 */
};
static_assert(sizeof(struct mpc7022_mac_balance_cause_bits) == 2U, "size mismatch");

struct __packed mpc7022_mac_balance_data1 {
	u16 switch_counter;			/* B0-B1, AAaa */
	union {
		u16 raw;				/* B2-B3, BBbb */
		struct mpc7022_mac_balance_cause_bits bits; /* B2-B3, BBbb */
	} balance_cause;
	u32 switch_runtime;			/* B4-B7, DDddCCcc, s */
	s16 enter_cell1_voltage;		/* B8-B9, EEee, mV */
	s16 enter_cell2_voltage;		/* B10-B11, FFff, mV */
	u16 enter_cell1_balance_time;		/* B12-B13, GGgg, s */
	u16 enter_cell2_balance_time;		/* B14-B15, HHhh, s */
	u16 enter_cell1_fcc_balance_time;	/* B16-B17, IIii, s */
	u16 enter_cell2_fcc_balance_time;	/* B18-B19, JJjj, s */
	s16 enter_current;			/* B20-B21, KKkk, mA */
	s16 exit_cell1_voltage;			/* B22-B23, LLll, mV */
	s16 exit_cell2_voltage;			/* B24-B25, MMmm, mV */
	u16 exit_cell1_balance_time;		/* B26-B27, NNnn, s */
	u16 exit_cell2_balance_time;		/* B28-B29, OOoo, s */
	u16 exit_cell1_fcc_balance_time;	/* B30-B31, PPpp, s */
};
static_assert(sizeof(struct mpc7022_mac_balance_data1) == 32U, "size mismatch");

/* 0x0252 Balance Data 2, sec 7.4.4, 32B MAC */
#define MPC7022_REG_BALANCE_DATA2			0x0252
struct __packed mpc7022_mac_balance_data2 {
	u16 exit_cell2_fcc_balance_time;	/* B0-B1, AAaa, s */
	s16 exit_current;			/* B2-B3, BBbb, mA */
	u32 balance_time;			/* B4-B7, DDddCCcc, s */
	u32 fcc_balance_runtime;		/* B8-B11, FFffEEee, s */
	u16 fcc_balance_cell1_rsoc;		/* B12-B13, GGgg, 0.01% */
	u16 fcc_balance_cell2_rsoc;		/* B14-B15, HHhh, 0.01% */
	s16 fcc_balance_cell1_qmax;		/* B16-B17, IIii, mAh */
	s16 fcc_balance_cell2_qmax;		/* B18-B19, JJjj, mAh */
	s32 fcc_balance_cell1_q;		/* B20-B23, LLllKKkk, mAh */
	s32 fcc_balance_cell2_q;		/* B24-B27, NNnnMMmm, mAh */
	s16 fcc_balance_cell1_rest_rm;		/* B28-B29, OOoo, mAh */
	s16 fcc_balance_cell2_rest_rm;		/* B30-B31, PPpp, mAh */
};
static_assert(sizeof(struct mpc7022_mac_balance_data2) == 32U, "size mismatch");

/* 0x0253 Balance Data 3, sec 7.4.4, 32B MAC */
#define MPC7022_REG_BALANCE_DATA3			0x0253
struct __packed mpc7022_mac_balance_data3 {
	s16 fcc_balance_cell1_charge_rm;	/* B0-B1, AAaa, mAh */
	s16 fcc_balance_cell2_charge_rm;	/* B2-B3, BBbb, mAh */
	s16 fcc_balance_cell1_discharge_rm;	/* B4-B5, CCcc, mAh */
	s16 fcc_balance_cell2_discharge_rm;	/* B6-B7, DDdd, mAh */
	s16 fcc_balance_cell1_max_rm;		/* B8-B9, EEee, mAh */
	s16 fcc_balance_cell2_max_rm;		/* B10-B11, FFff, mAh */
	s16 fcc_balance_cell1_max_ocv;		/* B12-B13, GGgg, mV */
	s16 fcc_balance_cell2_max_ocv;		/* B14-B15, HHhh, mV */
	s16 fcc_balance_cell1_voltage;		/* B16-B17, IIii, mV */
	s16 fcc_balance_cell2_voltage;		/* B18-B19, JJjj, mV */
	s16 fcc_balance_temperature;		/* B20-B21, KKkk, 0.1degC */
	s16 fcc_balance_current;		/* B22-B23, LLll, mA */
	u8 balance_forbid;			/* B24, MM */
	u8 balance_active;			/* B25, NN */
	u16 fcc_balance_counter;		/* B26-B27, OOoo */
	u32 abnormal_runtime;			/* B28-B31, QQqqPPpp, s */
};
static_assert(sizeof(struct mpc7022_mac_balance_data3) == 32U, "size mismatch");

/* 0x0254 Balance Data 4, sec 7.4.4, 2B MAC */
#define MPC7022_REG_BALANCE_DATA4			0x0254
struct __packed mpc7022_mac_balance_data4 {
	u16 abnormal_count;			/* B0-B1, AAaa */
};
static_assert(sizeof(struct mpc7022_mac_balance_data4) == 2U, "size mismatch");

/* 0x0260-0x0262 balance mode write commands, sec 7.4.3 - write-only, not in mpc7022_regs */
#define MPC7022_REG_CMD_DSG_BAL				0x0260
struct __packed mpc7022_mac_cmd_dsg_bal {
	u8 payload[4];	/* activate 0x12345678, deactivate 0x87654321 */
};
static_assert(sizeof(struct mpc7022_mac_cmd_dsg_bal) == 4U, "size mismatch");

/* 0x0261 CMD_BAL_PROT, sec 7.4.3, 4B MAC write */
#define MPC7022_REG_CMD_BAL_PROT			0x0261
struct __packed mpc7022_mac_cmd_bal_prot {
	u8 payload[4];	/* activate 0x12345678, deactivate 0x87654321 */
};
static_assert(sizeof(struct mpc7022_mac_cmd_bal_prot) == 4U, "size mismatch");

/* 0x0262 CMD_FCC_BAL, sec 7.4.3, 4B MAC write */
#define MPC7022_REG_CMD_FCC_BAL				0x0262
struct __packed mpc7022_mac_cmd_fcc_bal {
	u8 payload[4];	/* activate 0x12345678, deactivate 0x87654321 */
};
static_assert(sizeof(struct mpc7022_mac_cmd_fcc_bal) == 4U, "size mismatch");

#define MPC7022_CMD_BAL_SIZE \
	sizeof(struct mpc7022_mac_cmd_dsg_bal)
static_assert(MPC7022_CMD_BAL_SIZE == sizeof(struct mpc7022_mac_cmd_bal_prot), "size mismatch");
static_assert(MPC7022_CMD_BAL_SIZE == sizeof(struct mpc7022_mac_cmd_fcc_bal), "size mismatch");
#define MPC7022_CMD_BAL_ACTIVATE \
	(&(const struct mpc7022_mac_cmd_dsg_bal) \
		{ { 0x78, 0x56, 0x34, 0x12 } })
#define MPC7022_CMD_BAL_DEACTIVATE \
	(&(const struct mpc7022_mac_cmd_dsg_bal) \
		{ { 0x21, 0x43, 0x65, 0x87 } })

/* balance mode control (OperationStatus bits + HAL helpers) */
#define MPC7022_BAL_MODE_DSG_BAL		BIT(0)
#define MPC7022_BAL_MODE_BAL_PROT		BIT(1)
#define MPC7022_BAL_MODE_FCC_BAL		BIT(2)
#define MPC7022_BAL_MODE_MASK			(MPC7022_BAL_MODE_DSG_BAL | \
						 MPC7022_BAL_MODE_BAL_PROT | \
						 MPC7022_BAL_MODE_FCC_BAL)
#define MPC7022_BAL_STATUS_REG			MPC7022_REG_OPERATION_STATUS
#define MPC7022_BAL_STATUS_BYTE_OFF		0
#define MPC7022_BAL_STATUS_READ_LEN		1
#define MPC7022_BAL_STATUS_DSG_BAL_MASK		BIT(3)
#define MPC7022_BAL_STATUS_BAL_PROT_MASK		BIT(4)
#define MPC7022_BAL_STATUS_FCC_BAL_MASK		BIT(5)
#define MPC7022_BAL_STATUS_DSG_BAL_ON		BIT(3)
#define MPC7022_BAL_STATUS_BAL_PROT_ON		BIT(4)
#define MPC7022_BAL_STATUS_FCC_BAL_ON		BIT(5)
#define MPC7022_BAL_MODE_INIT_NONE		0xFF
#define MPC7022_BAL_MODE_VFY_DELAY_MS		1500
#define MPC7022_BAL_MODE_INIT_DELAY_MS		5000

/* 0x3207 CIS_Data1, sec 9 CIS fusion, 32B MAC */
#define MPC7022_REG_CIS_DATA1				0x3207
struct __packed mpc7022_mac_cis_data1 {
	u8 rsvd_b0_b13[14];		/* B0-B13, aaAA-ggGG */
	s16 cis4_current;		/* B14-B15, HHhh, mA */
	s16 cis4_current1;		/* B16-B17, IIii, mA */
	s16 dvk_current;		/* B18-B19, JJjj, mA */
	s16 dvk_current1;		/* B20-B21, KKkk, mA */
	s16 svk_current;		/* B22-B23, LLll, mA */
	s16 svk_current1;		/* B24-B25, MMmm, mA */
	u8 rsvd_b26_b27[2];		/* B26-B27, nnNN */
	u32 cis4_detect_time;		/* B28-B31, PPppOOoo, s */
};
static_assert(sizeof(struct mpc7022_mac_cis_data1) == 32U, "size mismatch");

/* 0x3208 CIS_Data2, sec 9 CIS fusion, 32B MAC */
#define MPC7022_REG_CIS_DATA2				0x3208
struct __packed mpc7022_mac_cis_data2 {
	u32 cis4_detect_time1;		/* B0-B3, BBbbAAaa, s */
	u32 dvk_detect_time;		/* B4-B7, DDddCCcc, s */
	u32 dvk_detect_time1;		/* B8-B11, FFffEEee, s */
	u32 svk_detect_time;		/* B12-B15, HHhhGGgg, s */
	u32 svk_detect_time1;		/* B16-B19, JJjjIIii, s */
	u8 rsvd_b20_b23[4];		/* B20-B23, kkKK-llLL */
	u8 isc_algorithm;		/* B24, mm */
	u32 isc_detect_time;		/* B25-B28, ooNNnnMM, s */
	s16 isc_current;		/* B29-B30, ppOO, mA */
	s8 isc_fault_level;		/* B31, PP */
};
static_assert(sizeof(struct mpc7022_mac_cis_data2) == 32U, "size mismatch");

struct mpc7022_mac_regs {
	struct mpc7022_mac_device_type device_type;			/* 0x0001 */
	struct mpc7022_mac_firmware_version firmware_version;		/* 0x0002 */
	struct mpc7022_mac_static_df_signature static_df_signature;	/* 0x0005 */
	struct mpc7022_mac_chemical_id chemical_id;			/* 0x0006 */
	struct mpc7022_mac_static_chem_df_signature static_chem_df_signature; /* 0x0008 */
	struct mpc7022_mac_static_si_chem_df_signature static_si_chem_df_signature; /* 0x000C, fw >= P0t3 */
	struct mpc7022_mac_set_full set_full;				/* 0x0031 */
	struct mpc7022_mac_code_crc16 code_crc16;			/* 0x0042 */
	struct mpc7022_mac_device_name device_name;			/* 0x004A */
	struct mpc7022_mac_manufacture_date manufacture_date;		/* 0x004D */
	struct mpc7022_mac_serial_number serial_number;			/* 0x004E */
	struct mpc7022_mac_operation_status operation_status;		/* 0x0054 */
	struct mpc7022_mac_gauging_status gauging_status;		/* 0x0056 */
	struct mpc7022_mac_chg_delta_v chg_delta_v;			/* 0x0059, fw >= P0t3 */
	struct mpc7022_mac_lifetime_data_block_1_p0t2 lifetime_data_block_1_p0t2; /* 0x0060, fw <= P0t3 */
	struct mpc7022_mac_lifetime_data_block_1 lifetime_data_block_1; /* 0x0060, fw >= P0t4 */
	struct mpc7022_mac_lifetime_data_block_5_p0t2 lifetime_data_block_5_p0t2; /* 0x0064, fw <= P0t3 */
	struct mpc7022_mac_lifetime_data_block_5 lifetime_data_block_5; /* 0x0064, fw >= P0t4 */
	struct mpc7022_mac_manufacturer_info manufacturer_info;		/* 0x0070 */
	struct mpc7022_mac_da_status1 da_status1;			/* 0x0071 */
	struct mpc7022_mac_it_status1 it_status1;			/* 0x0073 */
	struct mpc7022_mac_it_status2 it_status2;			/* 0x0074 */
	struct mpc7022_mac_it_status3 it_status3;			/* 0x0075 */
	struct mpc7022_mac_cb_status cb_status;				/* 0x0076 */
	struct mpc7022_mac_store_data store_data;			/* 0x007B */
	struct mpc7022_mac_impedance_point impedance_point;		/* 0x007C */
	struct mpc7022_mac_ocv_calib_reason ocv_calib_reason;		/* 0x007D */
	struct mpc7022_mac_qmax_block qmax_block;			/* 0x0080 */
	struct mpc7022_mac_simulate_block simulate_block;		/* 0x0083 */
	struct mpc7022_mac_simulate_current simulate_current;		/* 0x0084 */
	struct mpc7022_mac_runtime runtime;				/* 0x0085 */
	struct mpc7022_mac_cis_list cis_list;				/* 0x0090 */
	struct mpc7022_mac_cis cis;					/* 0x0093 */
	struct mpc7022_mac_eis_soh eis_soh;				/* 0x0096 */
	struct mpc7022_mac_terminal_voltage terminal_voltage;		/* 0x00C1 */
	struct mpc7022_mac_force_to0 force_to0;				/* 0x00C3 */
	struct mpc7022_mac_sili_loss_expansion sili_loss_expansion;	/* 0x00D0 */
	struct mpc7022_mac_present_gauging present_gauging;		/* 0x00D3 */
	struct mpc7022_mac_ra_table cell0_ra_table_nt;			/* 0x0100 */
	struct mpc7022_mac_ra_table cell1_ra_table_nt;			/* 0x0101 */
	struct mpc7022_mac_ra_table cell0_ra_table_lt;			/* 0x0102 */
	struct mpc7022_mac_ra_table cell1_ra_table_lt;			/* 0x0103 */
	struct mpc7022_mac_cuv_cmd_deactive cuv_cmd_deactive;		/* 0x024E */
	struct mpc7022_mac_cuv_cmd_active cuv_cmd_active;		/* 0x024F */
	struct mpc7022_mac_adc_250ms adc_250ms;				/* 0x0250, fw <= P0t3 */
	struct mpc7022_mac_fcc_balance_time fcc_balance_time;		/* 0x0250, fw >= P0t4 */
	struct mpc7022_mac_balance_data1 balance_data1;			/* 0x0251, fw >= P0t4 */
	struct mpc7022_mac_balance_data2 balance_data2;			/* 0x0252, fw >= P0t4 */
	struct mpc7022_mac_balance_data3 balance_data3;			/* 0x0253, fw >= P0t4 */
	struct mpc7022_mac_balance_data4 balance_data4;			/* 0x0254, fw >= P0t4 */
	struct mpc7022_mac_cis_data1 cis_data1;				/* 0x3207, fw >= P0t3 */
	struct mpc7022_mac_cis_data2 cis_data2;				/* 0x3208, fw >= P0t3 */
};

#endif /* __MPC7022_MAC_H__ */
