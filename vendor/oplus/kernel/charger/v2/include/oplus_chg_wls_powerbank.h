// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2020-2022 Oplus. All rights reserved.
 */

#ifndef __OPLUS_CHG_WLS_POWERBANK_H__
#define __OPLUS_CHG_WLS_POWERBANK_H__

#include <linux/bits.h>
#include <linux/types.h>

struct oplus_chg_wls;

#define WLS_GB_POWERBANK_HW_ID		0x1A
/* Uncollected sentinel: online is 0/1; other fields default to -1 */
#define WLS_PB_INVALID			(-1)
/* 0x5F F2: byte2 Vendor_Name raw id 0x01~0x03 exposed as "1"/"2"/"3"; BANKNAME 8x 7-bit ASCII */
#define WLS_PB_PRODUCT_NAME_LEN		8
#define WLS_PB_DOCK_BRAND_LEN		8
#define WLS_PB_VENDOR_ID_MIN		0x01
#define WLS_PB_VENDOR_ID_MAX		0x03

/* First-collect RX bits (map to spec §3.2 / tx_battery_info fields) */
#define WLS_PB_RECV_DOCK		BIT(0) /* 0x4F F1: hw_id, dock_type, extended_hw_id(byte2) */
#define WLS_PB_RECV_BASIC		BIT(1) /* 0x5F F1: dock_soh(byte2), cycle_count */
#define WLS_PB_RECV_NOMINAL_POWER	BIT(2) /* 0x48 A1 -> 0x4F F1 payload byte3: nominal_power */
#define WLS_PB_RECV_REALTIME		BIT(3) /* 0x4F 85: TEMP_RANGE[7:6], 14-bit two's complement temp, soc */
#define WLS_PB_RECV_PRODUCT_NAME_F2	BIT(5) /* 0x19 B2 -> 0x5F F2: brand + name[0..2] */
#define WLS_PB_RECV_PRODUCT_NAME_F3	BIT(4) /* 0x19 B3 -> 0x5F F3: name[3..7] */
#define WLS_PB_RECV_PRODUCT_NAME	(WLS_PB_RECV_PRODUCT_NAME_F2 | WLS_PB_RECV_PRODUCT_NAME_F3)
#define WLS_PB_RECV_VOLTAGE		BIT(6) /* 0x19 A4 -> 0x3F F4 byte2~3: voltage_mv */
#define WLS_PB_RECV_ALL_FIRST		(WLS_PB_RECV_DOCK | WLS_PB_RECV_BASIC | \
					 WLS_PB_RECV_NOMINAL_POWER | WLS_PB_RECV_REALTIME | \
					 WLS_PB_RECV_PRODUCT_NAME | WLS_PB_RECV_VOLTAGE)
/* 0x4F 85 [7:6] TEMP_RANGE: 00 normal / 01 low / 02 high; [5:0]|E1 = 14-bit two's complement temp×10 */
#define WLS_PB_TEMP_LEVEL_NORMAL	0
#define WLS_PB_TEMP_LEVEL_LOW		1
#define WLS_PB_TEMP_LEVEL_HIGH		2

struct oplus_wls_powerbank_info {
	/* online: 1 when RX linked and dock hw_id==0x1A (GB powerbank), else 0 */
	bool online;
	/* Business fields use WLS_PB_INVALID(-1) when not collected, to distinguish from valid 0 */
	int hw_id;
	int dock_type;
	int dock_soh;
	int extended_hw_id;
	int cycle_count;
	int nominal_power;
	int voltage_mv;
	/* 0x5F F2 byte2 Vendor_Name: "1"/"2"/"3"; "-1" when not collected; brand map in userspace */
	char dock_brand[WLS_PB_DOCK_BRAND_LEN + 1];
	/* BANKNAME 8 ASCII (F2+F3); "-1" when not collected */
	char product_name[WLS_PB_PRODUCT_NAME_LEN + 1];
	int temp_c;
	/* 0x4F 85 [7:6] TEMP_RANGE; WLS_PB_INVALID when not collected */
	int temp_level;
	int soc;
};

void oplus_wls_powerbank_info_set_defaults(struct oplus_wls_powerbank_info *info);

/* sysfs under wireless/tx_battery_info (implemented in oplus_configfs.c) */
int oplus_wls_powerbank_sysfs_create(void);
void oplus_wls_powerbank_sysfs_destroy(void);
/* pull model: sysfs show reads live snapshot via this getter (0 on success, <0 error) */
int oplus_wls_powerbank_get_info(struct oplus_wls_powerbank_info *info);

int oplus_wls_powerbank_register_ops(
	int (*send_raw)(struct oplus_chg_wls *wls_dev, u8 msg[2], u8 data[3], int wait_time_s),
	int (*send_msg)(struct oplus_chg_wls *wls_dev, u8 msg, u8 data, int wait_time_s),
	int (*send_data)(struct oplus_chg_wls *wls_dev, u8 msg, u8 data[3], int wait_time_s));

bool oplus_wls_powerbank_is_supported(void);
/* support=false (DTS unset): not supported; no sysfs/collect; RX handlers no-op */
void oplus_wls_powerbank_init(struct oplus_chg_wls *wls_dev, bool support);
void oplus_wls_powerbank_deinit(struct oplus_chg_wls *wls_dev);

/*
 * WLS RX entry points (hooked from oplus_chg_wls.c).
 *
 * Userspace sysfs exposes only two nodes (created under wireless, not on RX):
 *   tx_battery_info/online
 *   tx_battery_info/info  (JSON: dock_online/dock_brand/dock_soh/cycle_count/
 *                          nominal_power/voltage_mv/temp_c/temp_level/soc/product_name)
 * Parsed protocol fields live in g_wls_pb.info; sysfs show pulls a snapshot via
 * oplus_wls_powerbank_get_info(); disconnect clears content only (nodes kept).
 *
 * | Spec# | Protocol RX        | Handler                                 | Fields |
 * |-------|--------------------|-----------------------------------------|--------|
 * | 1,2   | 0x48A1->0x4F F1    | oplus_wls_powerbank_handle_dock_identify | hw_id,dock_type,extended_hw_id(byte2); online -> dock_online |
 * | 3,4   | 0x19B1->0x5F F1    | oplus_wls_powerbank_handle_basic_info    | dock_soh(byte2),cycle_count |
 * | 5     | 0x48A1->0x4F F1    | oplus_wls_powerbank_handle_nominal_power | nominal_power |
 * | 6     | 0x19A4->0x3F F4    | oplus_wls_powerbank_handle_voltage       | voltage_mv |
 * | 7,8   | 0x48C5->0x4F 85    | oplus_wls_powerbank_handle_temp_soc      | temp_c(14-bit two's complement),TEMP_RANGE[7:6],soc |
 * | 9     | 0x19A1->0x3F F1    | (kernel wls_dev->tx_ploss)               | - |
 * | 10    | 0x19B2->0x5F F2    | oplus_wls_powerbank_handle_product_name_f2 | dock_brand, name CHAR1~3 (+CHAR4 high bits) |
 * | 10b   | 0x19B3->0x5F F3    | oplus_wls_powerbank_handle_product_name_f3 | name CHAR4~8 |
 * | 11    | 0x1F 0x0C/0x0D    | oplus_wls_powerbank_handle_time_sync     | (API kept; not invoked; disabled) |
 *
 * Field-level parsing: pb_apply_*() in oplus_chg_wls_powerbank.c.
 */
void oplus_wls_powerbank_handle_dock_identify(struct oplus_chg_wls *wls_dev,
					      u8 hw_id, u8 dock_type, u8 extended_hw_id);
bool oplus_wls_powerbank_handle_basic_info(struct oplus_chg_wls *wls_dev, u8 data[3]);
bool oplus_wls_powerbank_handle_nominal_power(struct oplus_chg_wls *wls_dev, u8 nominal_power);
bool oplus_wls_powerbank_handle_voltage(struct oplus_chg_wls *wls_dev, u16 voltage_mv);
/* data[0..3] = protocol byte2..byte5 */
bool oplus_wls_powerbank_handle_product_name_f2(struct oplus_chg_wls *wls_dev, u8 data[4]);
bool oplus_wls_powerbank_handle_product_name_f3(struct oplus_chg_wls *wls_dev, u8 data[4]);
void oplus_wls_powerbank_handle_temp_soc(struct oplus_chg_wls *wls_dev,
					 int temp_raw, u8 temp_level, u8 soc);
bool oplus_wls_powerbank_handle_time_sync(struct oplus_chg_wls *wls_dev, u8 fsk_code);
/* Clear PB cache if RX still down (no present/online); no-op if link alive */
void oplus_wls_powerbank_clear_if_offline(struct oplus_chg_wls *wls_dev);
bool oplus_wls_powerbank_need_first_collect(struct oplus_chg_wls *wls_dev, u8 recv_bit);
void oplus_wls_powerbank_collect_model_cycle_count_info(struct oplus_chg_wls *wls_dev);
void oplus_wls_powerbank_collect_product_name_info(struct oplus_chg_wls *wls_dev);
void oplus_wls_powerbank_collect_voltage_info(struct oplus_chg_wls *wls_dev);
/* First-collect ASK round finished: one silent burypoint, complete or not */
void oplus_wls_powerbank_track_first_collect(struct oplus_chg_wls *wls_dev);

bool oplus_chg_wls_pb_rx_link_online(struct oplus_chg_wls *wls_dev);
/* present or online: link back during status_keep, skip PB clear */
bool oplus_chg_wls_pb_rx_link_alive(struct oplus_chg_wls *wls_dev);
u8 oplus_chg_wls_pb_phone_id(struct oplus_chg_wls *wls_dev);
u8 oplus_chg_wls_pb_protocol_version(struct oplus_chg_wls *wls_dev);
int oplus_chg_wls_pb_get_phone_temp_soc(struct oplus_chg_wls *wls_dev, int *temp, int *soc);

void oplus_chg_wls_pb_notify_power_supply(struct oplus_chg_wls *wls_dev);

#endif /* __OPLUS_CHG_WLS_POWERBANK_H__ */
