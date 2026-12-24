/* SPDX-License-Identifier: GPL-2.0-only  */
/*
 * Copyright (C) 2018-2020 Oplus. All rights reserved.
 */

#include "sensor_interface.h"
#include "hf_sensor_type.h"
#include <linux/rtc.h>
#include <linux/slab.h>
#include <linux/string.h>
#include <linux/platform_device.h>
#include <linux/device.h>
#include <linux/of.h>
#include <linux/of_platform.h>
#include <linux/irq_work.h>
#include "shub_common.h"
#include "shub_sipc.h"
#include "shub_core.h"

struct sensor_comm_ctrl {
	uint8_t sensor_type;
	uint8_t command;
	uint8_t length;
	uint8_t reserved;
	uint8_t data[0];
} __packed;

struct oplus_sensor_info {
	uint8_t sensor_type;
	char name[32];
};

#define SENSOR_TYPE_SENSOR_MAX 200
static struct oplus_sensor_info sensor_list[SENSOR_TYPE_SENSOR_MAX];

static struct shub_data *g_shub_data = NULL;

enum oplus_action_type {
	OPLUS_ACTION_SET_FACTORY_MODE = 1,
	OPLUS_ACTION_SELF_TEST = 2,
	OPLUS_ACTION_CONFIG_REG = 3,
	OPLUS_ACTION_SCP_SYNC_UTC = 4,
	OPLUS_ACTION_SET_LCD_INFO = 5,
#if IS_ENABLED(CONFIG_OPLUS_SENSOR_USE_SCREENSHOT_INFO)
	OPLUS_ACTION_SET_SF_INFO = 6,
#endif
};

static int device_match_of_compatible(struct device *dev, const void *data)
{
	if (dev && dev->of_node && of_device_is_compatible(dev->of_node, "sprd,sensor-hub")) {
		return 1;
	}
	return 0;
}

static struct shub_data *get_shub_data_instance(void)
{
	struct platform_device *pdev = NULL;
	struct device *dev = NULL;
	struct device_node *np = NULL;
	struct shub_data *sensor = NULL;

	if (g_shub_data) {
		if (g_shub_data->mcu_mode > SHUB_CALIDOWNLOAD) {
			return g_shub_data;
		}
		g_shub_data = NULL;
	}

	np = of_find_compatible_node(NULL, NULL, "sprd,sensor-hub");
	if (np) {
		pdev = of_find_device_by_node(np);
		of_node_put(np);
		if (pdev) {
			sensor = platform_get_drvdata(pdev);
			if (sensor && sensor->mcu_mode > SHUB_CALIDOWNLOAD) {
				g_shub_data = sensor;
				return sensor;
			}
		}
	}

	dev = bus_find_device(&platform_bus_type, NULL, NULL, device_match_of_compatible);
	if (dev) {
		pdev = to_platform_device(dev);
		if (pdev) {
			sensor = platform_get_drvdata(pdev);
			if (sensor && sensor->mcu_mode > SHUB_CALIDOWNLOAD) {
				g_shub_data = sensor;
				put_device(dev);
				return sensor;
			}
		}
		put_device(dev);
	}

	return NULL;
}

static int oplus_send_comm_to_hub(int sensor_type, int cmd, void *data, uint8_t length)
{
	int ret = 0;
	enum shub_subtype_id subtype;
	u16 handle = HANDLE_MAX;
	struct sensor_comm_ctrl *ctrl = NULL;
	size_t ctrl_size;
	struct shub_data *sensor = NULL;

	sensor = get_shub_data_instance();
	if (!sensor) {
		DEVINFO_LOG("get_shub_data_instance failed, MCU may not be ready\n");
		return -EAGAIN;
	}

	if (sensor->mcu_mode <= SHUB_CALIDOWNLOAD) {
		DEVINFO_LOG("mcu_mode == %d, MCU not ready\n", sensor->mcu_mode);
		return -EAGAIN;
	}

	switch (cmd) {
	case OPLUS_ACTION_SET_FACTORY_MODE:
		subtype = SHUB_SET_FACTORY_MODE_SUBTYPE;
		handle = (sensor_type < HANDLE_MAX) ? sensor_type : HANDLE_MAX;
		break;
	case OPLUS_ACTION_SELF_TEST:
		subtype = SHUB_SET_SELF_TEST_SUBTYPE;
		handle = (sensor_type < HANDLE_MAX) ? sensor_type : HANDLE_MAX;
		break;
	case OPLUS_ACTION_CONFIG_REG:
		subtype = SHUB_SET_REG_CONFIG_SUBTYPE;
		handle = (sensor_type < HANDLE_MAX) ? sensor_type : HANDLE_MAX;
		break;
	case OPLUS_ACTION_SCP_SYNC_UTC:
		subtype = SHUB_SET_UTC_SYNC_SUBTYPE;
		handle = HANDLE_MAX;
		break;
	case OPLUS_ACTION_SET_LCD_INFO:
		subtype = SHUB_SET_LCD_INFO_SUBTYPE;
		handle = (sensor_type < HANDLE_MAX) ? sensor_type : HANDLE_MAX;
		break;
#if IS_ENABLED(CONFIG_OPLUS_SENSOR_USE_SCREENSHOT_INFO)
	case OPLUS_ACTION_SET_SF_INFO:
		subtype = SHUB_SET_SF_INFO_SUBTYPE;
		handle = (sensor_type < HANDLE_MAX) ? sensor_type : HANDLE_MAX;
		break;
#endif
	default:
		DEVINFO_LOG("unsupported cmd: %d\n", cmd);
		return -EINVAL;
	}

	ctrl_size = sizeof(struct sensor_comm_ctrl) + length;
	ctrl = kzalloc(ctrl_size, GFP_KERNEL);
	if (!ctrl) {
		DEVINFO_LOG("kzalloc failed\n");
		return -ENOMEM;
	}

	ctrl->sensor_type = sensor_type;
	ctrl->command = cmd;
	ctrl->length = length;
	if (length && data) {
		memcpy(ctrl->data, data, length);
	}

	ret = shub_sipc_send_cmd(sensor->shub_sipc.sys_id,
		SHUB_GET_WORD(handle, subtype), (char *)ctrl, ctrl_size);

	if (ret < 0) {
		DEVINFO_LOG("shub_sipc_send_cmd failed: ret=%d, cmd=%d, sensor_type=%d\n",
			ret, cmd, sensor_type);
	} else {
		DEVINFO_LOG("shub_sipc_send_cmd success: cmd=%d, sensor_type=%d\n", cmd, sensor_type);
	}

	kfree(ctrl);
	return ret;
}

static int oplus_send_factory_mode_cmd_to_hub(int sensor_type, int mode, void *result)
{
	return oplus_send_comm_to_hub(sensor_type, OPLUS_ACTION_SET_FACTORY_MODE, &mode, sizeof(mode));
}

static int oplus_send_selftest_cmd_to_hub(int sensor_type, void *testresult)
{
	return oplus_send_comm_to_hub(sensor_type, OPLUS_ACTION_SELF_TEST, NULL, 0);
}

static int send_utc_time_to_hub(void)
{
	struct timespec64 tv = {0};
	struct rtc_time tm;
	uint32_t utc_data[4] = {0};

	ktime_get_real_ts64(&tv);
	rtc_time64_to_tm(tv.tv_sec, &tm);

	utc_data[0] = (uint32_t)tm.tm_mday;
	utc_data[1] = (uint32_t)tm.tm_hour;
	utc_data[2] = (uint32_t)tm.tm_min;
	utc_data[3] = (uint32_t)tm.tm_sec;
	return oplus_send_comm_to_hub(0, OPLUS_ACTION_SCP_SYNC_UTC, utc_data, sizeof(utc_data));
}

static int oplus_send_config_cmd_to_hub(int sensor_type, uint32_t reg, uint32_t val)
{
	uint32_t config_data[2] = {0};

	config_data[0] = reg;
	config_data[1] = val;
	return oplus_send_comm_to_hub(sensor_type, OPLUS_ACTION_CONFIG_REG, config_data, sizeof(config_data));
}

static int send_lcdinfo_to_hub(struct als_info *lcd_info)
{
	if (!lcd_info) {
		DEVINFO_LOG("lcd_info is NULL\n");
		return -EINVAL;
	}

	DEVINFO_LOG("type:%u, brightness:%u, dc_mode:%u, pwm_turbo:%u\n",
		(uint32_t)lcd_info->senstype,
		(uint32_t)lcd_info->brightness,
		(uint32_t)lcd_info->dc_mode,
		(uint32_t)lcd_info->pwm_turbo);

	return oplus_send_comm_to_hub(lcd_info->senstype, OPLUS_ACTION_SET_LCD_INFO, lcd_info, sizeof(struct als_info));
}

#if IS_ENABLED(CONFIG_OPLUS_SENSOR_USE_SCREENSHOT_INFO)
static int send_sf_info_to_hub(struct screen_sf_info *sf_info)
{
	if (!sf_info) {
		DEVINFO_LOG("sf_info is NULL\n");
		return -EINVAL;
	}

	DEVINFO_LOG("type:%u, start_ts:%lld, end_ts:%lld, index:%d\n",
		sf_info->senstype,
		sf_info->start_ts,
		sf_info->end_ts,
		sf_info->index);

	return oplus_send_comm_to_hub(sf_info->senstype, OPLUS_ACTION_SET_SF_INFO, sf_info, sizeof(struct screen_sf_info));
}
#endif

static int init_sensorlist(void)
{
	struct shub_data *sensor = NULL;
	struct sensor_info_t *info_buf = NULL;
	int32_t number = 0;
	u32 len = 0;
	u32 copy_len = 0;
	int i = 0;
	int ret = 0;

	memset(sensor_list, 0, sizeof(sensor_list));

	sensor = get_shub_data_instance();
	if (!sensor) {
		DEVINFO_LOG("get_shub_data_instance failed, skip sensorlist init\n");
		return -EAGAIN;
	}

	ret = shub_sipc_cmd_read(sensor->shub_sipc.sys_id,
		SHUB_GET_WORD(HANDLE_MAX, SHUB_GET_PHYSICAL_SENSOR_NUMBER_SUBTYPE),
		(u8 *)&number, sizeof(number));
	if (ret < 0) {
		DEVINFO_LOG("read sensor number failed: %d\n", ret);
		return ret;
	}

	DEVINFO_LOG("physical sensor count: %d\n", number);
	if (number <= 0 || number > SENSOR_TYPE_SENSOR_MAX) {
		DEVINFO_LOG("invalid sensor count: %d\n", number);
		return -EINVAL;
	}

	len = number * sizeof(struct sensor_info_t);
	info_buf = kzalloc(len, GFP_KERNEL);
	if (!info_buf) {
		DEVINFO_LOG("kzalloc sensor info buf failed\n");
		return -ENOMEM;
	}

	ret = shub_sipc_cmd_read(sensor->shub_sipc.sys_id,
		SHUB_GET_WORD(HANDLE_MAX, SHUB_GET_SENSORINFO_SUBTYPE),
		(u8 *)info_buf, len);
	if (ret < 0) {
		DEVINFO_LOG("read sensor info failed: %d\n", ret);
		kfree(info_buf);
		return ret;
	}

	copy_len = len < (DRV_SENSOR_COUNT * sizeof(struct sensor_info_t))
		? len : (DRV_SENSOR_COUNT * sizeof(struct sensor_info_t));
	memcpy(sensor->sensor_info_list, info_buf, copy_len);

	for (i = 0; i < number && i < SENSOR_TYPE_SENSOR_MAX; i++) {
		if (info_buf[i].name[0] != '\0') {
			sensor_list[i].sensor_type = (uint8_t)info_buf[i].handle;
			strncpy(sensor_list[i].name, info_buf[i].name,
				sizeof(sensor_list[i].name) - 1);
			sensor_list[i].name[sizeof(sensor_list[i].name) - 1] = '\0';
			DEVINFO_LOG("sensor[%d]: type=%u name=%s\n",
				i, sensor_list[i].sensor_type, sensor_list[i].name);
		}
	}

	kfree(info_buf);
	DEVINFO_LOG("init_sensorlist done, %d sensors populated\n", i);
	return 0;
}

bool is_sensor_available(char *name)
{
	bool find = false;
	int handle = 0;

	if (!name) {
		return false;
	}

	for (handle = 0; handle < SENSOR_TYPE_SENSOR_MAX; ++handle) {
		if (sensor_list[handle].name[0] != '\0' &&
		    strstr(sensor_list[handle].name, name)) {
			find = true;
			break;
		}
	}

	return find;
}

bool is_sensor_type_available(uint8_t sensor_type)
{
	bool find = false;
	int handle = 0;

	for (handle = 0; handle < SENSOR_TYPE_SENSOR_MAX; ++handle) {
		if (sensor_list[handle].sensor_type == sensor_type) {
			find = true;
			break;
		}
	}

	return find;
}

static bool get_sensor_name(uint8_t sensor_type, char **name)
{
	bool find = false;
	int handle = 0;

	if (!name) {
		return false;
	}

	for (handle = 0; handle < SENSOR_TYPE_SENSOR_MAX; ++handle) {
		if (sensor_list[handle].sensor_type == sensor_type) {
			*name = sensor_list[handle].name;
			find = true;
			break;
		}
	}

	return find;
}

static int get_lcdinfo_brocast_type(void)
{
	int type = 0;

	if (is_sensor_available("pwm_rgb")) {
		type = SENSOR_TYPE_PWM_RGB;
	} else if (is_sensor_available("rgbw")) {
		type = SENSOR_TYPE_RGBW;
	} else if (is_sensor_available("cct")) {
		type = SENSOR_TYPE_FRONT_CCT;
	} else {
		type = SENSOR_TYPE_PWM_RGB;
	}
	DEVINFO_LOG("lcd_senstype %d\n", type);
	return type;
}

struct sensorhub_interface sensorhub_v2 = {
	.send_factory_mode = oplus_send_factory_mode_cmd_to_hub,
	.send_selft_test = oplus_send_selftest_cmd_to_hub,
	.send_reg_config = oplus_send_config_cmd_to_hub,
	.send_cfg = NULL,
	.send_utc_time = send_utc_time_to_hub,
	.send_lcdinfo = send_lcdinfo_to_hub,
#if IS_ENABLED(CONFIG_OPLUS_SENSOR_USE_SCREENSHOT_INFO)
	.send_sf_info = send_sf_info_to_hub,
#endif
	.init_sensorlist = init_sensorlist,
	.is_sensor_available = is_sensor_available,
	.is_sensor_type_available = is_sensor_type_available,
	.get_lcdinfo_brocast_type = get_lcdinfo_brocast_type,
	.get_sensor_name = get_sensor_name,
};

void init_sensorhub_interface(struct sensorhub_interface **si)
{
	if (!si) {
		DEVINFO_LOG("si is NULL\n");
		return;
	}
	*si = &sensorhub_v2;
}
