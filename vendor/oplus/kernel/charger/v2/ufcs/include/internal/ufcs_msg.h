// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2023-2023 Oplus. All rights reserved.
 */

/* This file is used internally */

#ifndef __OPLUS_UFCS_MSG_H__
#define __OPLUS_UFCS_MSG_H__

#include <linux/kernel.h>

#define UFCS_MSG_SIZE_MAX		64
#define UFCS_DATA_MSG_DATA_SIZE_MAX	59
#define UFCS_VENDOR_MSG_DATA_SIZE_MAX	58
#define UFCS_MSG_MAGIC			0x10666

enum ufcs_msg_type {
	UFCS_CTRL_MSG = 0,
	UFCS_DATA_MSG,
	UFCS_VENDOR_MSG,
	UFCS_INVALID_MSG,
};

enum ufcs_device_addr {
	UFCS_DEVICE_SOURCE = 1,
	UFCS_DEVICE_SINK,
	UFCS_DEVICE_CABLE,
	UFCS_DEVICE_INVALID,
};

enum ufcs_version {
	UFCS_VER_1_0 = 1,
	UFCS_VER_CURR = UFCS_VER_1_0,
	UFCS_VER_INVALID,
};

struct ufcs_msg_head {
	u8 type;
	u8 version;
	u8 index;
	u8 addr;
} __attribute__((packed));

enum ufcs_ctrl_msg_type {
	CTRL_MSG_PING = 0x00,
	CTRL_MSG_ACK,
	CTRL_MSG_NCK,
	CTRL_MSG_ACCEPT,
	CTRL_MSG_SOFT_RESET,
	CTRL_MSG_POWER_READY,
	CTRL_MSG_GET_OUTPUT_CAPABILITIES,
	CTRL_MSG_GET_SOURCE_INFO,
	CTRL_MSG_GET_SINK_INFO,
	CTRL_MSG_GET_CABLE_INFO,
	CTRL_MSG_GET_DEVICE_INFO,
	CTRL_MSG_GET_ERROR_INFO,
	CTRL_MSG_DETECT_CABLE_INFO,
	CTRL_MSG_START_CABLE_DETECT,
	CTRL_MSG_END_CABLE_DETECT,
	CTRL_MSG_EXIT_UFCS_MODE,
	CTRL_MSG_GET_POWERBANK_BASIC_INFO = 0x12,
	CTRL_MSG_GET_POWERBANK_REALTIME_INFO,
	CTRL_MSG_NOTIFY_BATTERY_ABNORMAL,
};

struct ufcs_ctrl_msg {
	u8 command;
} __attribute__((packed));

enum ufcs_data_msg_type {
	DATA_MSG_OUTPUT_CAPABILITIES = 0x01,
	DATA_MSG_REQUEST,
	DATA_MSG_SOURCE_INFO,
	DATA_MSG_SINK_INFO,
	DATA_MSG_CABLE_INFO,
	DATA_MSG_DEVICE_INFO,
	DATA_MSG_ERROR_INFO,
	DATA_MSG_CONFIG_WATCHDOG,
	DATA_MSG_REFUSE,
	DATA_MSG_VERIFY_REQUEST,
	DATA_MSG_VERIFY_RESPONSE,
	DATA_MSG_POWER_CHANGE,
	DATA_MSG_POWERBANK_ABNORMAL_EVENT_TYPE = 0x0e,
	DATA_MSG_POWERBANK_BASIC_INFO,
	DATA_MSG_POWERBANK_REALTIME_INFO,
	DATA_MSG_POWERBANK_ABNORMAL_INFO,
	DATA_MSG_TEST_REQUEST = 0xff,
};

#define UFCS_OUTPUT_MODE_LEN			3
#define UFCS_OUTPUT_MODE_MAX			7
#define UFCS_OUTPUT_MODE_INDEX(mode)		(((mode) >> 60) & 0xf)
#define UFCS_OUTPUT_MODE_CURR_STEP(mode)	(((((mode) >> 57) & 0x7) + 1) * 10)
#define UFCS_OUTPUT_MODE_VOL_STEP(mode)		(((((mode) >> 56) & 0x1) + 1) * 10)
#define UFCS_OUTPUT_MODE_VOL_MAX(mode)		((((mode) >> 40) & 0xffff) * 10)
#define UFCS_OUTPUT_MODE_VOL_MIN(mode)		((((mode) >> 24) & 0xffff) * 10)
#define UFCS_OUTPUT_MODE_CURR_MAX(mode)		((((mode) >> 8) & 0xffff) * 10)
#define UFCS_OUTPUT_MODE_CURR_MIN(mode)		(((mode) & 0xff) * 10)
#define UFCS_OUTPUT_MODE_DATA(index, curr_step, vol_step, vol_max, vol_min, curr_max, curr_min)		\
	((((u64)(index) & 0xf) << 60) | ((((u64)(curr_step) / 10 - 1) & 0x7) << 57) |			\
	 ((((u64)(vol_step) / 10 - 1) & 0x1) << 56) | ((((u64)(vol_max) / 10) & 0xffff) << 40) |	\
	 ((((u64)(vol_min) / 10) & 0xffff) << 24) | ((((u64)(curr_max) / 10) & 0xffff) << 8) |		\
	 (((u64)(curr_min) / 10) & 0xff))
struct ufcs_data_msg_output_capabilities {
	u64 output_mode[UFCS_OUTPUT_MODE_MAX];
} __attribute__((packed));

#define UFCS_REQUEST_OUTPUT_MODE_INDEX(req)	(((req) >> 60) & 0xf)
#define UFCS_REQUEST_RESERVE(req)		(((req) >> 32) & 0xfffffff)
#define UFCS_REQUEST_VOL(req)			((((req) >> 16) & 0xffff) * 10)
#define UFCS_REQUEST_CURR(req)			(((req) & 0xffff) * 10)
#define UFCS_REQUEST_DATA(index, vol, curr)					\
	((((u64)(index) & 0xf) << 60) | ((((u64)(vol) / 10) & 0xffff) << 16) |	\
	 (((u64)(curr) / 10) & 0xffff))
struct ufcs_data_msg_request {
	u64 request;
} __attribute__((packed));

#define UFCS_SOURCE_INFO_RESERVE(info)		(((info) >> 48) & 0xffff)
#define UFCS_SOURCE_INFO_DEV_TEMP(info)		((int)(((info) >> 40) & 0xff) - 50)
#define UFCS_SOURCE_INFO_USB_TEMP(info)		((int)(((info) >> 32) & 0xff) - 50)
#define UFCS_SOURCE_INFO_VOL(info)		((((info) >> 16) & 0xffff) * 10)
#define UFCS_SOURCE_INFO_CURR(info)		(((info) & 0xffff) * 10)
#define UFCS_SOURCE_INFO_INVALID_TEMP		(-50)
#define UFCS_SOURCE_INFO_DATA(dev_temp, usb_temp, vol, curr)	\
	(((((u64)(dev_temp + 50)) & 0xff) << 40) |		\
	 ((((u64)(usb_temp + 50)) & 0xff) << 32) |		\
	 ((((u64)(vol) / 10) & 0xffff) << 16) |			\
	 (((u64)(curr) / 10) & 0xffff))
struct ufcs_data_msg_source_info {
	u64 info;
} __attribute__((packed));

#define UFCS_SINK_INFO_RESERVE(info)		(((info) >> 48) & 0xffff)
#define UFCS_SINK_INFO_TEMP(info)		((int)(((info) >> 40) & 0xff) - 50)
#define UFCS_SINK_INFO_USB_TEMP(info)		((int)(((info) >> 32) & 0xff) - 50)
#define UFCS_SINK_INFO_VOL(info)		((((info) >> 16) & 0xffff) * 10)
#define UFCS_SINK_INFO_CURR(info)		(((info) & 0xffff) * 10)
#define UFCS_SINK_INFO_INVALID_TEMP		(-50)
#define UFCS_SINK_INFO_DATA(batt_temp, usb_temp, vol, curr)	\
	(((((u64)(batt_temp + 50)) & 0xff) << 40) |		\
	 ((((u64)(usb_temp + 50)) & 0xff) << 32) |		\
	 ((((u64)(vol) / 10) & 0xffff) << 16) |			\
	 (((u64)(curr) / 10) & 0xffff))
struct ufcs_data_msg_sink_info {
	u64 info;
} __attribute__((packed));

#define UFCS_CABLE_INFO_SIZE			10
#define UFCS_CABLE_CURR_SIZE			4
#define UFCS_CABLE_INFO_STEP			10
#define UFCS_CABLE_INFO_IMP(cable_info) \
	((((cable_info)[4]) | ((cable_info)[5] << 8)) * UFCS_CABLE_INFO_STEP)
#define UFCS_CABLE_INFO_CURR_MAX(cable_info) \
	((((cable_info)[0]) | ((cable_info)[1] << 8)) * UFCS_CABLE_INFO_STEP)
#define UFCS_CABLE_INFO_VOL_MAX(cable_info) \
	((((cable_info)[2]) | ((cable_info)[3] << 8)) * UFCS_CABLE_INFO_STEP)

struct ufcs_data_msg_cable_info {
	u8 info[UFCS_CABLE_INFO_SIZE];
} __attribute__((packed));


#define UFCS_DEVICE_INFO_DEV_VENDOR(info)	(((info) >> 48) & 0xffff)
#define UFCS_DEVICE_INFO_IC_VENDOR(info)	(((info) >> 32) & 0xffff)
#define UFCS_DEVICE_INFO_HW_VER(info)		(((info) >> 16) & 0xffff)
#define UFCS_DEVICE_INFO_SW_VER(info)		((info) & 0xffff)
#define UFCS_DEVICE_INFO_DATA(dev_vnd, ic_vnd, hw_ver, sw_ver)			\
	((((u64)(dev_vnd) & 0xffff) << 48) | (((u64)(ic_vnd) & 0xffff) << 32) |	\
	 (((u64)(hw_ver) & 0xffff) << 16) | ((u64)(sw_ver) & 0xffff))
struct ufcs_data_msg_device_info {
	u64 info;
} __attribute__((packed));

#define UFCS_ERROR_INFO_RESERVE(info)		(((info) >> 15) & 0x1ff)
#define UFCS_ERROR_INFO_WATCHDOG(info)		(((info) >> 14) & 0x1)
#define UFCS_ERROR_INFO_CRC_ERR(info)		(((info) >> 13) & 0x1)
#define UFCS_ERROR_INFO_INPUT_ONOFF(info)	(((info) >> 12) & 0x1)
#define UFCS_ERROR_INFO_LEAKAGE(info)		(((info) >> 11) & 0x1)
#define UFCS_ERROR_INFO_INPUT_UVP(info)		(((info) >> 10) & 0x1)
#define UFCS_ERROR_INFO_INPUT_OVP(info)		(((info) >> 9) & 0x1)
#define UFCS_ERROR_INFO_DP_OVP(info)		(((info) >> 8) & 0x1)
#define UFCS_ERROR_INFO_DM_OVP(info)		(((info) >> 7) & 0x1)
#define UFCS_ERROR_INFO_CC_OVP(info)		(((info) >> 6) & 0x1)
#define UFCS_ERROR_INFO_BATT_OTP(info)		(((info) >> 5) & 0x1)
#define UFCS_ERROR_INFO_DEV_OTP(info)		(((info) >> 5) & 0x1)
#define UFCS_ERROR_INFO_USB_OTP(info)		(((info) >> 4) & 0x1)
#define UFCS_ERROR_INFO_OUTPUT_SCP(info)	(((info) >> 3) & 0x1)
#define UFCS_ERROR_INFO_OUTPUT_OCP(info)	(((info) >> 2) & 0x1)
#define UFCS_ERROR_INFO_OUTPUT_UVP(info)	(((info) >> 1) & 0x1)
#define UFCS_ERROR_INFO_OUTPUT_OVP(info)	((info) & 0x1)

#define UFCS_ERROR_INFO_WATCHDOG_BIT		14
#define UFCS_ERROR_INFO_CRC_ERR_BIT		13
#define UFCS_ERROR_INFO_INPUT_ONOFF_BIT		12
#define UFCS_ERROR_INFO_LEAKAGE_BIT		11
#define UFCS_ERROR_INFO_INPUT_UVP_BIT		10
#define UFCS_ERROR_INFO_INPUT_OVP_BIT		9
#define UFCS_ERROR_INFO_DP_OVP_BIT		8
#define UFCS_ERROR_INFO_DM_OVP_BIT		7
#define UFCS_ERROR_INFO_CC_OVP_BIT		6
#define UFCS_ERROR_INFO_BATT_OTP_BIT		5
#define UFCS_ERROR_INFO_DEV_OTP_BIT		5
#define UFCS_ERROR_INFO_USB_OTP_BIT		4
#define UFCS_ERROR_INFO_OUTPUT_SCP_BIT		3
#define UFCS_ERROR_INFO_OUTPUT_OCP_BIT		2
#define UFCS_ERROR_INFO_OUTPUT_UVP_BIT		1
#define UFCS_ERROR_INFO_OUTPUT_OVP_BIT		0

#define UFCS_ERROR_INFO_RESERVE_MASK		0x1ff
#define UFCS_ERROR_INFO_WATCHDOG_MASK		BIT(UFCS_ERROR_INFO_WATCHDOG_BIT)
#define UFCS_ERROR_INFO_CRC_ERR_MASK		BIT(UFCS_ERROR_INFO_CRC_ERR_BIT)
#define UFCS_ERROR_INFO_INPUT_ONOFF_MASK	BIT(UFCS_ERROR_INFO_INPUT_ONOFF_BIT)
#define UFCS_ERROR_INFO_LEAKAGE_MASK		BIT(UFCS_ERROR_INFO_LEAKAGE_BIT)
#define UFCS_ERROR_INFO_INPUT_UVP_MASK		BIT(UFCS_ERROR_INFO_INPUT_UVP_BIT)
#define UFCS_ERROR_INFO_INPUT_OVP_MASK		BIT(UFCS_ERROR_INFO_INPUT_OVP_BIT)
#define UFCS_ERROR_INFO_DP_OVP_MASK		BIT(UFCS_ERROR_INFO_DP_OVP_BIT)
#define UFCS_ERROR_INFO_DM_OVP_MASK		BIT(UFCS_ERROR_INFO_DM_OVP_BIT)
#define UFCS_ERROR_INFO_CC_OVP_MASK		BIT(UFCS_ERROR_INFO_CC_OVP_BIT)
#define UFCS_ERROR_INFO_BATT_OTP_MASK		BIT(UFCS_ERROR_INFO_BATT_OTP_BIT)
#define UFCS_ERROR_INFO_DEV_OTP_MASK		BIT(UFCS_ERROR_INFO_DEV_OTP_BIT)
#define UFCS_ERROR_INFO_USB_OTP_MASK		BIT(UFCS_ERROR_INFO_USB_OTP_BIT)
#define UFCS_ERROR_INFO_OUTPUT_SCP_MASK		BIT(UFCS_ERROR_INFO_OUTPUT_SCP_BIT)
#define UFCS_ERROR_INFO_OUTPUT_OCP_MASK		BIT(UFCS_ERROR_INFO_OUTPUT_OCP_BIT)
#define UFCS_ERROR_INFO_OUTPUT_UVP_MASK		BIT(UFCS_ERROR_INFO_OUTPUT_UVP_BIT)
#define UFCS_ERROR_INFO_OUTPUT_OVP_MASK		BIT(UFCS_ERROR_INFO_OUTPUT_OVP_BIT)
struct ufcs_data_msg_error_info {
	u32 info;
} __attribute__((packed));

struct ufcs_data_msg_config_watchdog {
	u16 over_time_ms;
} __attribute__((packed));

#define UFCS_REFUSE_INFO_RESERVE0(data)		(((data) >> 28) & 0xf)
#define UFCS_REFUSE_INFO_MSG_INDEX(data)	(((data) >> 24) & 0xf)
#define UFCS_REFUSE_INFO_RESERVE1(data)		(((data) >> 19) & 0x1f)
#define UFCS_REFUSE_INFO_MSG_TYPE(data)		(((data) >> 16) & 0x7)
#define UFCS_REFUSE_INFO_MSG_CMD(data)		(((data) >> 8) & 0xf)
#define UFCS_REFUSE_INFO_REASON(data)		((data) & 0xf)
#define UFCS_REFUSE_INFO_DATA(msg_index, msg_type, msg_cmd, reason)		\
	((((u32)(msg_index) & 0xf) << 24) | (((u32)(msg_type) & 0x7) << 16) |	\
	 (((u32)(msg_cmd) & 0xf) << 8) | ((u32)(reason) & 0xf))

enum ufcs_refuse_reason {
	REFUSE_UNKNOWN_CMD = 0x1,
	REFUSE_NOT_SUPPORT_CMD,
	REFUSE_DEVICE_BUSY,
	REFUSE_OUT_OF_RANGE,
	REFUSE_OTHER,
};

struct ufcs_data_msg_refuse {
	u32 data;
} __attribute__((packed));

#define UFCS_VERIFY_RANDOM_DATA_SIZE		16
#define UFCS_VERIFY_ENCRYPTED_DATA_SIZE		32
#define UFCS_VERIFY_AUTH_DATA_SIZE		16
#define UFCS_USER_ENCRYPT_RANDOM_DATA_SIZE	32
#define UFCS_USER_ENCRYPT_AUTH_DATA_SIZE	32
struct ufcs_data_msg_verify_request {
	u8 index;
	u8 random_data[UFCS_VERIFY_RANDOM_DATA_SIZE];
} __attribute__((packed));

struct ufcs_data_msg_verify_response {
	u8 encrypted_data[UFCS_VERIFY_ENCRYPTED_DATA_SIZE];
	u8 random_data[UFCS_VERIFY_RANDOM_DATA_SIZE];
} __attribute__((packed));

#define UFCS_POWER_CHANGE_INDEX(data)		(((data) >> 20) & 0xf)
#define UFCS_POWER_CHANGE_RESERVE(data)		(((data) >> 16) & 0xf)
#define UFCS_POWER_CHANGE_CURR_MAX(data)	(((data) & 0xffff) * 10)
#define UFCS_PWR_CHANGE_DATA(data)	\
	((((u32)((data)[0])) << 16) | (((u32)((data)[1])) << 8) | ((u32)((data)[2])))

struct ufcs_data_msg_power_change {
	u8 data[UFCS_OUTPUT_MODE_MAX][3];
	u8 length;
} __attribute__((packed));

#define UFCS_TEST_REQUEST_ENABLE_TEST_MODE(data)		(((data) >> 15) & 0x1)
#define UFCS_TEST_REQUEST_ENABLE_VOL_ACC_TEST_MODE(data)	(((data) >> 14) & 0x1)
#define UFCS_TEST_REQUEST_DEV_ADDR(data)			(((data) >> 11) & 0x7)
#define UFCS_TEST_REQUEST_MSG_TYPE(data)			(((data) >> 8) & 0x7)
#define UFCS_TEST_REQUEST_MSG_CMD(data)				((data) & 0xf)
#define UFCS_TEST_REQUEST_DATA(test_mode, vol_acc_test_mode, dev_addr, msg_type, msg_cmd)		\
	((((u16)(test_mode) & 0x1) << 15) | (((u16)(vol_acc_test_mode) & 0x1) << 14) |			\
	 (((u16)(dev_addr) & 0x7) << 11) | (((u16)(msg_type) & 0x7) << 8) | ((u16)(msg_cmd) & 0xf))
#define UFCS_IS_TEST_CTRL_MSG(data) ({		\
	(((data) & 0x3fff) == 0x3fff) ? 1 : 0;	\
})

struct ufcs_data_msg_test_request {
	u16 data;
} __attribute__((packed));

#define UFCS_POWERBANK_BASIC_INFO_SIZE			50
#define UFCS_POWERBANK_BASIC_FIELD_SIZE			4
#define UFCS_POWERBANK_REALTIME_INFO_CELL_SIZE		3
#define UFCS_POWERBANK_REALTIME_INFO_HEAD_SIZE		4
#define UFCS_POWERBANK_REALTIME_INFO_TAIL_SIZE		4
#define UFCS_POWERBANK_REALTIME_INFO_CELL_MAX		15
#define UFCS_POWERBANK_REALTIME_INFO_SIZE_MAX					\
	(UFCS_POWERBANK_REALTIME_INFO_HEAD_SIZE +				\
	 UFCS_POWERBANK_REALTIME_INFO_CELL_SIZE *				\
	 UFCS_POWERBANK_REALTIME_INFO_CELL_MAX +				\
	 UFCS_POWERBANK_REALTIME_INFO_TAIL_SIZE)
#define UFCS_POWERBANK_ABNORMAL_INFO_SIZE		18
#define UFCS_POWERBANK_BATTERY_CODE_SIZE		30
#define UFCS_POWERBANK_BASIC_OFFSET_OCV			UFCS_POWERBANK_BATTERY_CODE_SIZE
#define UFCS_POWERBANK_BASIC_OFFSET_ODV						\
	(UFCS_POWERBANK_BASIC_OFFSET_OCV + UFCS_POWERBANK_BASIC_FIELD_SIZE)
#define UFCS_POWERBANK_BASIC_OFFSET_TEMP					\
	(UFCS_POWERBANK_BASIC_OFFSET_ODV + UFCS_POWERBANK_BASIC_FIELD_SIZE)
#define UFCS_POWERBANK_BASIC_OFFSET_CYCLE					\
	(UFCS_POWERBANK_BASIC_OFFSET_TEMP + UFCS_POWERBANK_BASIC_FIELD_SIZE)
#define UFCS_POWERBANK_BASIC_OFFSET_UPDATE_OCV					\
	(UFCS_POWERBANK_BASIC_OFFSET_CYCLE + UFCS_POWERBANK_BASIC_FIELD_SIZE)

enum ufcs_powerbank_abnormal_event_type {
	UFCS_POWERBANK_ABNORMAL_EVENT_SESSION = 0,
	UFCS_POWERBANK_ABNORMAL_EVENT_ALL,
};

enum ufcs_powerbank_abnormal_type {
	UFCS_POWERBANK_ABNORMAL_OVER_CHARGE = 0,
	UFCS_POWERBANK_ABNORMAL_OVER_TEMP,
};

struct ufcs_data_msg_powerbank_abnormal_event_type {
	u8 data;
} __attribute__((packed));

struct ufcs_data_msg_powerbank_basic_info {
	u8 data[UFCS_POWERBANK_BASIC_INFO_SIZE];
} __attribute__((packed));

struct ufcs_data_msg_powerbank_realtime_info {
	u8 data[UFCS_POWERBANK_REALTIME_INFO_SIZE_MAX];
	u8 cell_num;
} __attribute__((packed));

struct ufcs_data_msg_powerbank_abnormal_info {
	u8 data[UFCS_POWERBANK_ABNORMAL_INFO_SIZE];
} __attribute__((packed));

struct ufcs_powerbank_basic_info {
	u32 update_over_charge_vol_mv;
	u8 use_month;
	u16 cycle_count;
	u8 discharge_max_temp;
	u8 charge_max_temp;
	u32 over_discharge_vol_mv;
	u32 over_charge_vol_mv;
	u8 battery_code[UFCS_POWERBANK_BATTERY_CODE_SIZE];
};

struct ufcs_powerbank_realtime_info {
	u8 temp;
	u8 soc;
	u8 soh;
	u8 temp_level;
	u8 cell_num;
	u8 cell_index[UFCS_POWERBANK_REALTIME_INFO_CELL_MAX];
	u16 cell_vol_mv[UFCS_POWERBANK_REALTIME_INFO_CELL_MAX];
	u8 topology;
	u8 series;
	u8 parallel;
	u32 pack_vol_mv;
};

struct ufcs_powerbank_abnormal_info {
	u16 total_cnt;
	u8 session_cnt;
	u16 abnormal_id;
	u8 session_abnormal_id;
	u8 abnormal_type;
	u32 detail;
	u64 timestamp;
	u16 timestamp_year;
	u8 timestamp_month;
	u8 timestamp_day;
	u8 timestamp_hour;
	u8 timestamp_minute;
	u8 timestamp_second;
	u16 over_charge_vol_mv;
	u8 over_charge_cell_index;
	u8 over_temp;
	u8 charge_state;
};

static inline u32 ufcs_powerbank_get_be24(const u8 *data)
{
	return (((u32)data[0]) << 16) | (((u32)data[1]) << 8) | data[2];
}

static inline u32 ufcs_powerbank_get_be32(const u8 *data)
{
	return (((u32)data[0]) << 24) | (((u32)data[1]) << 16) |
		(((u32)data[2]) << 8) | data[3];
}

static inline u64 ufcs_powerbank_get_be64(const u8 *data)
{
	return (((u64)data[0]) << 56) | (((u64)data[1]) << 48) |
		(((u64)data[2]) << 40) | (((u64)data[3]) << 32) |
		(((u64)data[4]) << 24) | (((u64)data[5]) << 16) |
		(((u64)data[6]) << 8) | data[7];
}

#define UFCS_POWERBANK_ABNORMAL_EVENT_TYPE(data)	((data) & 0x07)
#define UFCS_POWERBANK_BASIC_UPDATE_OCV(data)		((data) & 0xfffff)
#define UFCS_POWERBANK_BASIC_USE_MONTH(data)		((data) & 0xff)
#define UFCS_POWERBANK_BASIC_CYCLE_COUNT(data)		(((data) >> 8) & 0x7fff)
#define UFCS_POWERBANK_BASIC_DISCHG_MAX_TEMP(data)	((data) & 0xff)
#define UFCS_POWERBANK_BASIC_CHG_MAX_TEMP(data)		(((data) >> 8) & 0xff)
#define UFCS_POWERBANK_BASIC_ODV(data)			((data) & 0xfffff)
#define UFCS_POWERBANK_BASIC_OCV(data)			((data) & 0xfffff)

#define UFCS_POWERBANK_REALTIME_TEMP(data)		((data) & 0xff)
#define UFCS_POWERBANK_REALTIME_SOC(data)		(((data) >> 8) & 0x7f)
#define UFCS_POWERBANK_REALTIME_SOH(data)		(((data) >> 15) & 0x7f)
#define UFCS_POWERBANK_REALTIME_TEMP_LEVEL(data)	(((data) >> 22) & 0x03)
#define UFCS_POWERBANK_REALTIME_CELL_INDEX(data)	((data) & 0x0f)
#define UFCS_POWERBANK_REALTIME_CELL_VOL(data)		(((data) >> 4) & 0xffff)
#define UFCS_POWERBANK_REALTIME_TOPOLOGY(data)		((data) & 0x03)
#define UFCS_POWERBANK_REALTIME_SERIES(data)		((((data) >> 2) & 0x0f) + 1)
#define UFCS_POWERBANK_REALTIME_PARALLEL(data)		((((data) >> 6) & 0x0f) + 1)
#define UFCS_POWERBANK_REALTIME_PACK_VOL(data)		(((data) >> 10) & 0xfffff)

#define UFCS_POWERBANK_ABNORMAL_TOTAL_CNT(data)					\
	(((((u16)(data)[0]) & 0x07) << 13) | (((u16)(data)[1]) << 5) | ((data)[2] >> 3))
#define UFCS_POWERBANK_ABNORMAL_SESSION_CNT(data)				\
	(((((u8)(data)[2]) & 0x07) << 5) | ((data)[3] >> 3))
#define UFCS_POWERBANK_ABNORMAL_ID(data)					\
	(((((u16)(data)[3]) & 0x07) << 13) | (((u16)(data)[4]) << 5) | ((data)[5] >> 3))
#define UFCS_POWERBANK_ABNORMAL_SESSION_ID(data)				\
	(((((u8)(data)[5]) & 0x07) << 5) | ((data)[6] >> 3))
#define UFCS_POWERBANK_ABNORMAL_TYPE(data)		((data)[6] & 0x07)
#define UFCS_POWERBANK_ABNORMAL_DETAIL(data)					\
	((((u32)(data)[7]) << 16) | (((u32)(data)[8]) << 8) | (data)[9])
#define UFCS_POWERBANK_ABNORMAL_OC_VOL(detail)		((detail) & 0xfffff)
#define UFCS_POWERBANK_ABNORMAL_OC_CELL(detail)		(((detail) >> 20) & 0x0f)
#define UFCS_POWERBANK_ABNORMAL_OT_TEMP(detail)		((detail) & 0xff)
#define UFCS_POWERBANK_ABNORMAL_OT_CHARGE_STATE(detail)	(((detail) >> 8) & 0x03)

struct ufcs_data_msg {
	u8 command;
	u8 length;
	union {
		u8 data[UFCS_DATA_MSG_DATA_SIZE_MAX];
		struct ufcs_data_msg_output_capabilities output_cap;
		struct ufcs_data_msg_request request;
		struct ufcs_data_msg_source_info src_info;
		struct ufcs_data_msg_sink_info sink_info;
		struct ufcs_data_msg_cable_info cable_info;
		struct ufcs_data_msg_device_info dev_info;
		struct ufcs_data_msg_error_info err_info;
		struct ufcs_data_msg_config_watchdog config_wd;
		struct ufcs_data_msg_refuse refuse;
		struct ufcs_data_msg_verify_request verify_request;
		struct ufcs_data_msg_verify_response verify_response;
		struct ufcs_data_msg_power_change power_change;
		struct ufcs_data_msg_test_request test_request;
		struct ufcs_data_msg_powerbank_abnormal_event_type pb_abnormal_event;
		struct ufcs_data_msg_powerbank_basic_info pb_basic_info;
		struct ufcs_data_msg_powerbank_realtime_info pb_realtime_info;
		struct ufcs_data_msg_powerbank_abnormal_info pb_abnormal_info;
	};
} __attribute__((packed));

/* vendor msg */

enum ufcs_oplus_vnd_msg_type {
	OPLUS_MSG_GET_EMARK_INFO = 0x01,
	OPLUS_MSG_RESP_EMARK_INFO,
	OPLUS_MSG_GET_POWER_INFO_EXT,
	OPLUS_MSG_RESP_POWER_INFO_EXT,
	OPLUS_MSG_GET_POWERBANK_PRODUCT_INFO = 0x0b,
	OPLUS_MSG_POWERBANK_PRODUCT_INFO,
	OPLUS_MSG_GET_POWERBANK_BATTERY_INFO,
	OPLUS_MSG_POWERBANK_BATTERY_INFO,
};

enum ufcs_oplus_vnd_emark_info {
	UFCS_OPLUS_EMARK_INFO_ERR = 0,
	UFCS_OPLUS_EMARK_INFO_OTHER_CABLE,
	UFCS_OPLUS_EMARK_INFO_OPLUS_CABLE,
	UFCS_OPLUS_EMARK_INFO_OTHER,
};

#define UFCS_OPLUS_VND_EMARK_RESERVE(data)	(((data) >> 42) & 0xfffc)
#define UFCS_OPLUS_VND_EMARK_INFO(data)		(((data) >> 40) & 0x3)
#define UFCS_OPLUS_VND_EMARK_HW_VER(data)	(((data) >> 32) & 0xff)
#define UFCS_OPLUS_VND_EMARK_VOL_MAX(data)	((((data) >> 16) & 0xffff) * 10)
#define UFCS_OPLUS_VND_EMARK_CURR_MAX(data)	(((data) & 0xffff) * 10)
#define UFCS_OPLUS_VND_EMARK_DATA(info, hw_ver, vol_max, curr_max)			\
	((((u64)(info) & 0x3) << 40) | (((u64)(hw_ver) & 0xff) << 32) |			\
	 (((u64)(vol_max / 10) & 0xffff) << 16) | ((u64)(curr_max / 10) & 0xffff))
struct ufcs_oplus_data_msg_resp_emark_info {
	u64 data;
};

enum ufcs_oplus_vnd_power_info_type {
	UFCS_OPLUS_POWER_INFO_UFCS = 0,
	UFCS_OPLUS_POWER_INFO_PPS,
	UFCS_OPLUS_POWER_INFO_SVOOC
};

#define UFCS_OPLUS_VND_POWER_INFO_MAX	7

#define UFCS_OPLUS_VND_POWER_INFO_RESERVE(data)		(((data) >> 40) & 0x3fffff)
#define UFCS_OPLUS_VND_POWER_INFO_INDEX(data)		(((data) >> 35) & 0x1f)
#define UFCS_OPLUS_VND_POWER_INFO_TYPE(data)		(((data) >> 32) & 0x7)
#define UFCS_OPLUS_VND_POWER_INFO_VOL_MAX(data)		((((data) >> 16) & 0xffff) * 10)
#define UFCS_OPLUS_VND_POWER_INFO_CURR_MAX(data)	(((data) & 0xffff) * 10)
#define UFCS_OPLUS_VND_POWER_INFO_DATA(index, type, vol_max, curr_max)	\
	((((u64)(index) & 0x1f) << 35) |				\
	 (((u64)(type) & 0x7) << 32) |					\
	 (((u64)(vol_max / 10) & 0xffff) << 16) |			\
	 ((u64)(curr_max / 10) & 0xffff))

struct ufcs_oplus_data_msg_resp_power_info_ext {
	u64 data[UFCS_OPLUS_VND_POWER_INFO_MAX];
} __attribute__((packed));

#define UFCS_OPLUS_VND_POWERBANK_PRODUCT_RESERVED_SIZE	9
#define UFCS_OPLUS_VND_POWERBANK_PRODUCT_SN_SIZE		22
#define UFCS_OPLUS_VND_POWERBANK_PRODUCT_NAME_SIZE	26
#define UFCS_OPLUS_VND_POWERBANK_PRODUCT_INFO_SIZE	\
	(UFCS_OPLUS_VND_POWERBANK_PRODUCT_RESERVED_SIZE + \
	 UFCS_OPLUS_VND_POWERBANK_PRODUCT_SN_SIZE + \
	 UFCS_OPLUS_VND_POWERBANK_PRODUCT_NAME_SIZE)

/*
 * Product name is ASCII text in the format:
 * "brand standard_power name Nominal_Capacity", separated by spaces.
 */
struct ufcs_oplus_data_msg_powerbank_product_info {
	u8 reserved[UFCS_OPLUS_VND_POWERBANK_PRODUCT_RESERVED_SIZE];
	u8 sn[UFCS_OPLUS_VND_POWERBANK_PRODUCT_SN_SIZE];
	u8 product_name[UFCS_OPLUS_VND_POWERBANK_PRODUCT_NAME_SIZE];
} __attribute__((packed));

#define UFCS_OPLUS_VND_POWERBANK_BATTERY_INFO_SIZE	31
#define UFCS_OPLUS_VND_POWERBANK_CELL_MODEL_SIZE	10
#define UFCS_OPLUS_VND_POWERBANK_BATTERY_CODE_SIZE	30
#define UFCS_OPLUS_VND_POWERBANK_BATTERY_INFO_TYPE_ALL	0
#define UFCS_OPLUS_VND_POWERBANK_BATTERY_INFO_TYPE_MAX	100
#define UFCS_OPLUS_VND_POWERBANK_BATTERY_INFO_MSG_LEN \
	(1 + UFCS_OPLUS_VND_POWERBANK_BATTERY_INFO_SIZE)
#define UFCS_OPLUS_VND_POWERBANK_BATTERY_INFO_TYPE_OFFSET	0
#define UFCS_OPLUS_VND_POWERBANK_CELL_COUNT_OFFSET	20
#define UFCS_OPLUS_VND_POWERBANK_CELL_MODEL_OFFSET	21
#define UFCS_OPLUS_VND_POWERBANK_BATTERY_CODE_OFFSET	1

struct ufcs_oplus_data_msg_get_powerbank_battery_info {
	u8 info_type;
} __attribute__((packed));

struct ufcs_oplus_data_msg_powerbank_battery_info {
	u8 data[UFCS_OPLUS_VND_POWERBANK_BATTERY_INFO_SIZE];
} __attribute__((packed));

struct ufcs_oplus_powerbank_battery_info {
	u8 info_type;
	u8 cell_count;
	u8 cell_model[UFCS_OPLUS_VND_POWERBANK_CELL_MODEL_SIZE];
	u8 battery_code[UFCS_OPLUS_VND_POWERBANK_BATTERY_CODE_SIZE];
} __attribute__((packed));

struct ufcs_oplus_vnd_data_msg {
	union {
		struct ufcs_oplus_data_msg_resp_emark_info emark_info;
		struct ufcs_oplus_data_msg_resp_power_info_ext power_info;
		struct ufcs_oplus_data_msg_powerbank_product_info pb_product_info;
		struct ufcs_oplus_data_msg_get_powerbank_battery_info get_pb_batt_info;
		struct ufcs_oplus_data_msg_powerbank_battery_info pb_batt_info;
	};
} __attribute__((packed));

struct ufcs_oplus_vnd_msg {
	u8 type;
	struct ufcs_oplus_vnd_data_msg data_msg;
} __attribute__((packed));

struct ufcs_vendor_msg {
	u16 vnd_id;
	u8 length;
	union {
		u8 data[UFCS_VENDOR_MSG_DATA_SIZE_MAX];
		struct ufcs_oplus_vnd_msg vnd_msg;
	};
} __attribute__((packed));

struct ufcs_msg {
	u32 magic;
	struct ufcs_msg_head head;
	union {
		struct ufcs_ctrl_msg ctrl_msg;
		struct ufcs_data_msg data_msg;
		struct ufcs_vendor_msg vendor_msg;
	};
	u8 crc;
	u8 crc_good;
} __attribute__((packed));

#define MSG_RETRY_COUNT_MAX	3
#define MSG_NUMBER_COUNT_MAX	15
static const char *const oplus_emark_info_str[] = {
	[UFCS_OPLUS_EMARK_INFO_ERR]		= "error",
	[UFCS_OPLUS_EMARK_INFO_OTHER_CABLE]	= "other",
	[UFCS_OPLUS_EMARK_INFO_OPLUS_CABLE]	= "oplus",
	[UFCS_OPLUS_EMARK_INFO_OTHER]		= "unknown",
};

static const char *const oplus_power_info_type_str[] = {
	[UFCS_OPLUS_POWER_INFO_UFCS]		= "UFCS",
	[UFCS_OPLUS_POWER_INFO_PPS]		= "PPS",
	[UFCS_OPLUS_POWER_INFO_SVOOC]		= "SVOOC",
};

__maybe_unused static const char *ufcs_get_oplus_emark_info_str(enum ufcs_oplus_vnd_emark_info info)
{
	switch (info) {
	case UFCS_OPLUS_EMARK_INFO_ERR:
	case UFCS_OPLUS_EMARK_INFO_OTHER_CABLE:
	case UFCS_OPLUS_EMARK_INFO_OPLUS_CABLE:
	case UFCS_OPLUS_EMARK_INFO_OTHER:
		break;
	default:
		return "invalid";
	}
	return oplus_emark_info_str[info];
}

__maybe_unused static const char *ufcs_get_oplus_power_info_type_str(enum ufcs_oplus_vnd_power_info_type type)
{
	switch (type) {
	case UFCS_OPLUS_POWER_INFO_UFCS:
	case UFCS_OPLUS_POWER_INFO_PPS:
	case UFCS_OPLUS_POWER_INFO_SVOOC:
		break;
	default:
		return "invalid";
	}
	return oplus_power_info_type_str[type];
}
#endif /* __OPLUS_UFCS_MSG_H__ */
