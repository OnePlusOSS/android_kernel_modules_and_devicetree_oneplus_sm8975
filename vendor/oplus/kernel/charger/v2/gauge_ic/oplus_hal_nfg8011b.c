// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2024-2026 Oplus. All rights reserved.
 */
#define pr_fmt(fmt) "[NFG8011B]([%s][%d]): " fmt, __func__, __LINE__

#include <linux/module.h>
#include <linux/param.h>
#include <linux/jiffies.h>
#include <linux/workqueue.h>
#include <linux/delay.h>
#include <linux/platform_device.h>
#include <linux/power_supply.h>
#include <linux/idr.h>
#include <linux/i2c.h>
#include <linux/slab.h>
#include <linux/acpi.h>
#include <linux/version.h>
#if (LINUX_VERSION_CODE >= KERNEL_VERSION(6, 12, 0))
#include <linux/unaligned.h>
#else
#include <asm/unaligned.h>
#endif
#include <linux/uaccess.h>
#include <linux/interrupt.h>
#include <linux/of_gpio.h>
#include <linux/gpio.h>
#include <linux/gpio/consumer.h>
#include <linux/iio/consumer.h>
#include <linux/debugfs.h>
#include <linux/kernel.h>
#include <linux/errno.h>
#include <linux/of.h>
#include <oplus_mms_gauge.h>
#include "oplus_hal_bq27541.h"
#include "oplus_hal_nfg8011b.h"

static struct gauge_sili_ic_alg_cfg_map cfg_mapping_table[] = {
	{ BIT(SILI_OCV_HYSTERESIS), NFG8011B_SILI_OCV_HYSTERESIS_MASK },
	{ BIT(SILI_OCV_AGING_OFFSET), NFG8011B_SILI_OCV_AGING_OFFSET_MASK },
	{ BIT(SILI_DYNAMIC_DSG_CTRL), NFG8011B_SILI_DYNAMIC_DSG_CTRL_MASK },
	{ BIT(SILI_STATIC_DSG_CTRL), NFG8011B_SILI_STATIC_DSG_CTRL_MASK },
	{ BIT(SILI_MONITOR_MODE), NFG8011B_SILI_MONITOR_MODE_MASK},
};

static bool nfg8011b_firmware_support_fast_sampling(struct chip_bq27541 *chip);
static int nfg8011b_sealed(struct chip_bq27541 *chip);
static int nfg8011b_deep_init(struct chip_bq27541 *chip);
static void nfg8011b_deep_deinit(struct chip_bq27541 *chip);

bool nfg8011b_sha256_hmac_authenticate(struct chip_bq27541 *chip)
{
	int i;
	int ret;
	int count;
	u8 checksum = 0;
	u8 data_buf[2] = {0};
	u8 *p_temp = chip->sha256_authenticate_data->random;
	int len = ARRAY_SIZE(chip->sha256_authenticate_data->random);
	int half_len = len / 2;

	mutex_lock(&chip->bq28z610_alt_manufacturer_access);
	for (i = 0; i < len; i++)
		checksum = checksum + chip->sha256_authenticate_data->random[i];
	checksum = 0xff - (checksum & 0xff);

	ret = bq27541_write_i2c_block(chip, NFG8011B_DATAFLASHBLOCK, sizeof(data_buf), data_buf);
	if (ret < 0)
		goto error;

	ret = bq27541_write_i2c_block(chip, NFG8011B_AUTHENDATA_1ST, half_len, p_temp);
	if (ret < 0)
		goto error;

	ret = bq27541_write_i2c_block(chip, NFG8011B_AUTHENDATA_2ND, half_len, p_temp + half_len);
	if (ret < 0)
		goto error;

	ret = bq27541_i2c_txsubcmd_onebyte(chip, NFG8011B_AUTHENCHECKSUM, checksum);
	if (ret < 0)
		goto error;

	ret = bq27541_i2c_txsubcmd_onebyte(chip, NFG8011B_AUTHENLEN, 0x24);
	if (ret < 0)
		goto error;

	p_temp = chip->sha256_authenticate_data->gauge_encode;

	for (count = 0; count< NFG8011B_I2C_TRY_COUNT; count++) {
		msleep(20);
		ret = bq27541_read_i2c_block(chip, NFG8011B_AUTHENDATA_1ST, half_len, p_temp);
		if (ret < 0) {
			chg_info("ret=%d, count=%d\n", ret, count);
			msleep(20);
		} else {
			break;
		}
	}

	ret = bq27541_read_i2c_block(chip, NFG8011B_AUTHENDATA_2ND, half_len, p_temp + half_len);
	if (ret < 0)
		goto error;

	mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
	return true;

error:
	mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
	return false;
}

int nfg8011b_get_car_c_parameters(struct chip_bq27541 *chip, int *car_c_ptr)
{
	int ret;
	int data_check;
	int value;
	int try_count = NFG8011B_SUBCMD_TRY_COUNT;
	u8 extend_data[14] = {0};
	struct gauge_track_info_reg extend = { NFG8011B_SUBCMD_ALG_ADDR_1 , 12 };

	if (!chip || !car_c_ptr)
		return -EINVAL;

	for (; try_count > 0; try_count--) {
		mutex_lock(&chip->bq28z610_alt_manufacturer_access);
		ret = bq27541_i2c_txsubcmd(chip, NFG8011B_DATAFLASHBLOCK, extend.addr);
		if (ret < 0)
			goto error;
		usleep_range(1000, 1000);
		ret = bq27541_read_i2c_block(chip, NFG8011B_DATAFLASHBLOCK, (extend.len + 2), extend_data);
		if (ret < 0)
			goto error;
		data_check = (extend_data[1] << 0x8) | extend_data[0];
		mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
		if (data_check != extend.addr) {
			chg_info("not match. add=0x%4x, count=%d, extend_data[0]=0x%2x, extend_data[1]=0x%2x\n",
				extend.addr, try_count, extend_data[0], extend_data[1]);
			usleep_range(2000, 2000);
		} else {
			break;
		}
	}
	if (!try_count)
		return -EINVAL;

	/* data10 and data11 represent car values */
	value = (extend_data[11] << 0x08) | extend_data[10];
	if (value & 0x8000)
		value = -((~(value - 1)) & 0xFFFF);
	*car_c_ptr = value;
	return 0;

error:
	mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
	return ret;
}

int nfg8011b_get_qmax_parameters(struct chip_bq27541 *chip, int *cell_qmax)
{
	int ret;
	int data_check;
	int try_count = NFG8011B_SUBCMD_TRY_COUNT;
	u8 extend_data[12] = {0};
	struct gauge_track_info_reg extend = { NFG8011B_SUBCMD_DA_STATUS1 , 10 };

	if (!chip || !cell_qmax)
		return -EINVAL;

	for (; try_count > 0; try_count--) {
		mutex_lock(&chip->bq28z610_alt_manufacturer_access);
		ret = bq27541_i2c_txsubcmd(chip, NFG8011B_DATAFLASHBLOCK, extend.addr);
		if (ret < 0)
			goto error;
		usleep_range(1000, 1000);
		ret = bq27541_read_i2c_block(chip, NFG8011B_DATAFLASHBLOCK, (extend.len + 2), extend_data);
		if (ret < 0)
			goto error;
		data_check = (extend_data[1] << 0x8) | extend_data[0];
		mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
		if (data_check != extend.addr) {
			chg_info("not match. add=0x%4x, count=%d, extend_data[0]=0x%2x, extend_data[1]=0x%2x\n",
				extend.addr, try_count, extend_data[0], extend_data[1]);
			usleep_range(2000, 2000);
		} else {
			break;
		}
	}
	if (!try_count)
		return -EINVAL;

	*cell_qmax = (extend_data[11] << 0x08) | extend_data[10];
	chg_debug("cell_qmax:%d\n", *cell_qmax);
	return 0;

error:
	mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
	return ret;
}

int nfg8011b_get_dod0_parameters(struct chip_bq27541 *chip, int *dod)
{
	int ret;
	int data_check;
	int try_count = NFG8011B_SUBCMD_TRY_COUNT;
	u8 extend_data[6] = {0};
	struct gauge_track_info_reg extend = { NFG8011B_SUBCMD_DA_STATUS1 , 4 };

	if (!chip || !dod)
		return -EINVAL;

	for (; try_count > 0; try_count--) {
		mutex_lock(&chip->bq28z610_alt_manufacturer_access);
		ret = bq27541_i2c_txsubcmd(chip, NFG8011B_DATAFLASHBLOCK, extend.addr);
		if (ret < 0)
			goto error;
		usleep_range(1000, 1000);
		ret = bq27541_read_i2c_block(chip, NFG8011B_DATAFLASHBLOCK, (extend.len + 2), extend_data);
		if (ret < 0)
			goto error;
		data_check = (extend_data[1] << 0x8) | extend_data[0];
		mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
		if (data_check != extend.addr) {
			chg_info("not match. add=0x%4x, count=%d, extend_data[0]=0x%2x, extend_data[1]=0x%2x\n",
			extend.addr, try_count, extend_data[0], extend_data[1]);
			usleep_range(2000, 2000);
		} else {
			break;
		}
	}

	if (!try_count)
		return -EINVAL;

	*dod = (extend_data[5] << 0x08) | extend_data[4];
	chg_debug("cell_dod0:%d\n", *dod);
	return 0;

error:
	mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
	return ret;
}

int nfg8011b_get_calib_time(struct chip_bq27541 *chip, int *dod_time, int *qmax_time)
{
	int ret;
	int check_args[CALIB_TIME_CHECK_ARGS] = {0};
	int try_count = NFG8011B_SUBCMD_TRY_COUNT;
	int data_check;
	u8 extend_data[22] = {0};
	struct gauge_track_info_reg extend = { NFG8011B_SUBCMD_DA_STATUS1 , 20};

	if (!chip || !dod_time || !qmax_time)
		return -EINVAL;

	for (; try_count > 0; try_count--) {
		mutex_lock(&chip->bq28z610_alt_manufacturer_access);
		ret = bq27541_i2c_txsubcmd(chip, NFG8011B_DATAFLASHBLOCK, extend.addr);
		if (ret < 0)
			goto error;
		usleep_range(1000, 1000);
		ret = bq27541_read_i2c_block(chip, NFG8011B_DATAFLASHBLOCK, (extend.len + 2), extend_data);
		if (ret < 0)
			goto error;
		data_check = (extend_data[1] << 0x8) | extend_data[0];
		mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
		if (data_check != extend.addr) {
			chg_info("not match. add=0x%4x, count=%d, extend_data[0]=0x%2x, extend_data[1]=0x%2x\n",
			extend.addr, try_count, extend_data[0], extend_data[1]);
			usleep_range(2000, 2000);
		} else {
			break;
		}
	}
	if (!try_count)
		return -EINVAL;

	check_args[0] = (extend_data[21] << 0x08) | extend_data[20];
	check_args[1] = (extend_data[13] << 0x08) | extend_data[12];
	check_args[2] = (extend_data[7] << 0x08) | extend_data[6];
	check_args[3] = (extend_data[15] << 0x08) | extend_data[14];
	check_args[4] = (extend_data[9] << 0x08) | extend_data[8];
	if (check_args[0] != chip->calib_check_args_pre[0])
		chip->dod_time = 1;
	else
		chip->dod_time++;

	if (check_args[2] != chip->calib_check_args_pre[2] ||
		check_args[4] != chip->calib_check_args_pre[4] ||
		check_args[1] != chip->calib_check_args_pre[1] || check_args[3] != chip->calib_check_args_pre[3])
		chip->qmax_time = 1;
	else
		chip->qmax_time++;

	memcpy(chip->calib_check_args_pre, check_args, sizeof(check_args));
	*dod_time = chip->dod_time;
	*qmax_time = chip->qmax_time;
	return ret;

error:
	mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
	return -EINVAL;
}

int nfg8011b_get_info(struct chip_bq27541 *chip, u8 *info, int len)
{
	int i;
	int j;
	int ret;
	int size;
	int data = 0;
	int index = 0;
	int data_check;
	int try_count = NFG8011B_SUBCMD_TRY_COUNT;
	u8 extend_data[34] = {0};
	struct gauge_track_info_reg *extend;
	struct gauge_track_info_reg standard[] = {
		{ chip->cmd_addr.reg_temp, 2 },
		{ chip->cmd_addr.reg_volt , 2 },
		{ chip->cmd_addr.reg_flags  , 2 },
		{ chip->cmd_addr.reg_nac , 2 },
		{ chip->cmd_addr.reg_rm , 2 },
		{ chip->cmd_addr.reg_fcc , 2 },
		{ chip->cmd_addr.reg_cc , 2 },
		{ chip->cmd_addr.reg_soc , 2 },
		{ chip->cmd_addr.reg_soh , 2 },
		{ BQ27541_REG_AI, 2 },
	};
	struct gauge_track_info_reg nfg8011b_extend[] = {
		{ NFG8011B_SUBCMD_CHEMID, 2, 0, 1 },
		{ NFG8011B_SUBCMD_GAUGE_STATUS  , 3, 0, 2 },
		{ NFG8011B_SUBCMD_DA_STATUS1 , 32, 0, 31 },
		{ NFG8011B_SUBCMD_IT_STATUS1 , 18, 0, 17 },
		{ NFG8011B_SUBCMD_FASTOCV_ADDR, 2, 0, 1 },
		{ NFG8011B_SUBCMD_DEEP_TERM_VOLT_ADDR, 2, 0, 1 },
		{ NFG8011B_SUBCMD_ALG_ADDR_1, 10, 8, 9 },
		{ NFG8011B_SUBCMD_PRESENT_INFO_ADDR, 12, 0, 11 },
	};

	extend = nfg8011b_extend;
	size = ARRAY_SIZE(nfg8011b_extend);

	for (i = 0; i < ARRAY_SIZE(standard); i++) {
		if (chip->fpga_support && is_return_pre_value(chip))
			return index;
		ret = bq27541_read_i2c(chip, standard[i].addr, &data);
		if (ret < 0)
			continue;
		index += snprintf(info + index, len - index,
			  "0x%02x=%02x,%02x|", standard[i].addr, (data & 0xff), ((data >> 8) & 0xff));
	}

	for (i = 0; i < size; i++) {
		if (chip->fpga_support && is_return_pre_value(chip))
			return index;
		try_count = NFG8011B_SUBCMD_TRY_COUNT;
try:
		mutex_lock(&chip->bq28z610_alt_manufacturer_access);
		ret = bq27541_i2c_txsubcmd(chip, NFG8011B_DATAFLASHBLOCK, extend[i].addr);
		if (ret < 0) {
			mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
			continue;
		}

		if (sizeof(extend_data) >= extend[i].len + 2) {
			usleep_range(1000, 1000);
			ret = bq27541_read_i2c_block(chip, NFG8011B_DATAFLASHBLOCK, (extend[i].len + 2), extend_data);
			mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
			if (ret < 0)
				continue;
			data_check = (extend_data[1] << 0x8) | extend_data[0];
			if (try_count-- > 0 && data_check != extend[i].addr) {
				chg_info("0x%4x not match. try_count=%d, extend_data[0]=0x%2x, extend_data[1]=0x%2x\n",
					extend[i].addr, try_count, extend_data[0], extend_data[1]);
				usleep_range(2000, 2000);
				goto try;
			}
			if (try_count < 0)
				continue;
			index += snprintf(info + index, len - index, "0x%04x=", extend[i].addr);
			for (j = extend[i].start_index; j < extend[i].end_index; j++)
				index += snprintf(info + index, len - index, "%02x,", extend_data[j + 2]);
			index += snprintf(info + index, len - index, "%02x", extend_data[j + 2]);
			if (i < size - 1)
				usleep_range(2000, 2000);
		} else {
			mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
		}
		if (i  <  size - 1)
			index += snprintf(info + index, len - index, "|");
	}

	return index;
}

int nfg8011b_set_spare_power_enable(struct chip_bq27541 *chip)
{
	int i;
	int ret;
	u8 extend_data[4] = {0xC0, 0x00, 0x01, 0x00};
	u8 checksum = 0;

	if (is_return_pre_value(chip) || atomic_read(&chip->locked))
		return -EINVAL;

	mutex_lock(&chip->bq28z610_alt_manufacturer_access);
	ret = bq27541_write_i2c_block(chip, NFG8011B_DATAFLASHBLOCK, ARRAY_SIZE(extend_data), extend_data);
	if (ret < 0)
		goto error;

	for (i = 0; i < ARRAY_SIZE(extend_data); i++)
		checksum = checksum + extend_data[i];
	checksum = 0xff - (checksum & 0xff);
	ret = bq27541_i2c_txsubcmd_onebyte(chip, NFG8011B_AUTHENCHECKSUM, checksum);
	if (ret < 0)
		goto error;
	ret = bq27541_i2c_txsubcmd_onebyte(chip, NFG8011B_AUTHENLEN, 0x06);
	if (ret < 0)
		goto error;
	mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
	chg_info("success\n");
	return 0;

error:
	chg_err("fail\n");
	mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
	return -EINVAL;
}


int nfg8011b_get_sili_ic_alg_term_volt(struct chip_bq27541 *chip, int *volt)
{
	int ret;
	int data_check;
	int try_count = NFG8011B_SUBCMD_TRY_COUNT;
	u8 extend_data[4] = {0};
	struct gauge_track_info_reg extend = { NFG8011B_SUBCMD_ALG_ADDR_0 , 2 };

	if (!chip || !volt)
		return -EINVAL;

	if (is_return_pre_value(chip) || atomic_read(&chip->locked))
		return -EINVAL;

try:
	mutex_lock(&chip->bq28z610_alt_manufacturer_access);
	ret = bq27541_i2c_txsubcmd(chip, NFG8011B_DATAFLASHBLOCK, extend.addr);
	if (ret < 0)
		goto error;
	usleep_range(1000, 1000);
	ret = bq27541_read_i2c_block(chip, NFG8011B_DATAFLASHBLOCK, (extend.len + 2), extend_data);
	if (ret < 0)
		goto error;

	data_check = (extend_data[1] << 0x8) | extend_data[0];
	if (try_count-- > 0 && data_check != extend.addr) {
		chg_err("0x%4x not match. try_count=%d, extend_data[0]=0x%2x, extend_data[1]=0x%2x\n",
		extend.addr, try_count, extend_data[0], extend_data[1]);
		mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
		usleep_range(2000, 2000);
		goto try;
	}
	if (try_count < 0)
		goto error;

	*volt = (extend_data[3] << 0x08) | extend_data[2];
	chg_info("sys_term_volt:%d\n", *volt);
	mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
	return 0;

error:
	*volt = 0;
	mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
	return -EINVAL;
}

int nfg8011b_get_sili_simulate_term_volt(struct chip_bq27541 *chip, int *volt)
{
	int ret;
	int data_check;
	int try_count = NFG8011B_SUBCMD_TRY_COUNT;
	u8 extend_data[16] = {0};
	struct gauge_track_info_reg extend = { NFG8011B_SUBCMD_IT_STATUS1 , 14 };

	if (!chip || !volt)
		return -EINVAL;

	if (is_return_pre_value(chip) || atomic_read(&chip->locked))
		return -EINVAL;

try:
	mutex_lock(&chip->bq28z610_alt_manufacturer_access);
	ret = bq27541_i2c_txsubcmd(chip, NFG8011B_DATAFLASHBLOCK, extend.addr);
	if (ret < 0)
		goto error;
	usleep_range(1000, 1000);
	ret = bq27541_read_i2c_block(chip, NFG8011B_DATAFLASHBLOCK, (extend.len + 2), extend_data);
	if (ret < 0)
		goto error;

	data_check = (extend_data[1] << 0x8) | extend_data[0];
	if (try_count-- > 0 && data_check != extend.addr) {
		chg_err("0x%4x not match. try_count=%d, extend_data[0]=0x%2x, extend_data[1]=0x%2x\n",
		extend.addr, try_count, extend_data[0], extend_data[1]);
		mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
		usleep_range(2000, 2000);
		goto try;
	}
	if (try_count < 0)
		goto error;

	*volt = (extend_data[15] << 0x08) | extend_data[14];
	chg_info("simulate_term_volt:%d\n", *volt);
	mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
	return 0;

error:
	*volt = 0;
	mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
	return -EINVAL;
}

int nfg8011b_get_deep_dischg_counts(struct chip_bq27541 *chip, int *count)
{
	int ret;
	int data_check;
	int try_count = NFG8011B_SUBCMD_TRY_COUNT;
	u8 extend_data[14] = {0};
	struct gauge_track_info_reg extend = { NFG8011B_SUBCMD_DEEP_INFO_ADDR , 12 };

	if (!chip || !count)
		return -EINVAL;

	if (is_return_pre_value(chip) || atomic_read(&chip->locked))
		return chip->deep_dischg_count_pre;

try:
	mutex_lock(&chip->bq28z610_alt_manufacturer_access);
	ret = bq27541_i2c_txsubcmd(chip, NFG8011B_DATAFLASHBLOCK, extend.addr);
	if (ret < 0)
		goto error;
	usleep_range(1000, 1000);
	ret = bq27541_read_i2c_block(chip, NFG8011B_DATAFLASHBLOCK, (extend.len + 2), extend_data);
	if (ret < 0)
		goto error;

	data_check = (extend_data[1] << 0x8) | extend_data[0];
	if (try_count-- > 0 && data_check != extend.addr) {
		chg_err("0x%4x not match. try_count=%d, extend_data[0]=0x%2x, extend_data[1]=0x%2x\n",
		extend.addr, try_count, extend_data[0], extend_data[1]);
		mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
		usleep_range(2000, 2000);
		goto try;
	}
	if (try_count < 0)
		goto error;

	if (extend_data[4] != (NFG8011B_DEEP_DISCHG_CHECK - (extend_data[2] + extend_data[3]) & NFG8011B_DEEP_DISCHG_CHECK)) {
		chg_err("check sum not match. extend_data[0x%2x, 0x%2x, 0x%2x]\n", extend_data[2], extend_data[3], extend_data[4]);
		goto error;
	}

	*count = (extend_data[3] << 0x08) | extend_data[2];
	chg_info("count:%d\n", *count);
	chip->deep_dischg_count_pre = *count;
	mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
	return 0;

error:
	*count = 0;
	mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
	return -EINVAL;
}

int nfg8011b_get_define_term_volt(struct chip_bq27541 *chip, int *volt)
{
	int ret;
	int data_check;
	int try_count = NFG8011B_SUBCMD_TRY_COUNT;
	u8 extend_data[14] = {0};
	struct gauge_track_info_reg extend = { NFG8011B_SUBCMD_DEEP_INFO_ADDR , 12 };

	if (!chip || !volt)
		return -EINVAL;

	if (is_return_pre_value(chip) || atomic_read(&chip->locked))
		return chip->deep_term_volt_pre;

try:
	mutex_lock(&chip->bq28z610_alt_manufacturer_access);
	ret = bq27541_i2c_txsubcmd(chip, NFG8011B_DATAFLASHBLOCK, extend.addr);
	if (ret < 0)
		goto error;
	usleep_range(1000, 1000);
	ret = bq27541_read_i2c_block(chip, NFG8011B_DATAFLASHBLOCK, (extend.len + 2), extend_data);
	if (ret < 0)
		goto error;

	data_check = (extend_data[1] << 0x8) | extend_data[0];
	if (try_count-- > 0 && data_check != extend.addr) {
		chg_err("0x%4x not match. try_count=%d, extend_data[0]=0x%2x, extend_data[1]=0x%2x\n",
		extend.addr, try_count, extend_data[0], extend_data[1]);
		mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
		usleep_range(2000, 2000);
		goto try;
	}
	if (try_count < 0)
		goto error;

	if (extend_data[7] != (NFG8011B_DEEP_DISCHG_CHECK - (extend_data[5] + extend_data[6]) & NFG8011B_DEEP_DISCHG_CHECK)) {
		chg_err("check sum not match. extend_data[0x%2x, 0x%2x, 0x%2x]\n", extend_data[5], extend_data[6], extend_data[7]);
		goto error;
	}

	*volt = (extend_data[6] << 0x08) | extend_data[5];
	chg_info("get term_volt:%d\n", *volt);
	chip->deep_term_volt_pre = *volt;
	mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
	return 0;

error:
	*volt = 0;
	mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
	return -EINVAL;
}

int nfg8011b_set_deep_dischg_counts(struct chip_bq27541 *chip, int count)
{
	int i;
	int ret;
	int data_check;
	int try_count = NFG8011B_SUBCMD_TRY_COUNT;
	u8 extend_data[36] = {0};
	u8 checksum = 0;
	struct gauge_track_info_reg extend = { NFG8011B_SUBCMD_DEEP_INFO_ADDR , 32 };

	if (is_return_pre_value(chip) || atomic_read(&chip->locked))
		return -EINVAL;

try:
	mutex_lock(&chip->bq28z610_alt_manufacturer_access);
	ret = bq27541_i2c_txsubcmd(chip, NFG8011B_DATAFLASHBLOCK, extend.addr);
	if (ret < 0)
		goto error;
	usleep_range(1000, 1000);
	ret = bq27541_read_i2c_block(chip, NFG8011B_DATAFLASHBLOCK, (extend.len + 2), extend_data);
	if (ret < 0)
		goto error;

	data_check = (extend_data[1] << 0x8) | extend_data[0];
	if (try_count-- > 0 && data_check != extend.addr) {
		chg_err("0x%4x not match. try_count=%d, extend_data[0]=0x%2x, extend_data[1]=0x%2x\n",
		extend.addr, try_count, extend_data[0], extend_data[1]);
		mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
		usleep_range(2000, 2000);
		goto try;
	}
	if (try_count < 0)
		goto error;
	extend_data[2] = count & NFG8011B_DEEP_DISCHG_CHECK;
	extend_data[3] = (count  >> NFG8011B_DEEP_SHIFT) & NFG8011B_DEEP_DISCHG_CHECK;
	extend_data[4] = (NFG8011B_DEEP_DISCHG_CHECK - (extend_data[2] + extend_data[3]) & NFG8011B_DEEP_DISCHG_CHECK);
	ret = bq27541_i2c_txsubcmd(chip, NFG8011B_DATAFLASHBLOCK, extend.addr);
	if (ret < 0)
		goto error;
	ret = bq27541_write_i2c_block(chip, NFG8011B_AUTHENDATA_1ST, extend.len, extend_data + 2);
	if (ret < 0)
		goto error;

	extend_data[0] = extend.addr & NFG8011B_DEEP_DISCHG_CHECK;
	extend_data[1] =  (extend.addr  >> NFG8011B_DEEP_SHIFT) & NFG8011B_DEEP_DISCHG_CHECK;
	for (i = 0; i < extend.len + 2; i++)
		checksum = checksum + extend_data[i];
	checksum = 0xff - (checksum & 0xff);
	ret = bq27541_i2c_txsubcmd_onebyte(chip, NFG8011B_AUTHENCHECKSUM, checksum);
	if (ret < 0)
		goto error;
	ret = bq27541_i2c_txsubcmd_onebyte(chip, NFG8011B_AUTHENLEN, 0x24);
	if (ret < 0)
		goto error;

	try_count = NFG8011B_SUBCMD_TRY_COUNT;
	do {
		data_check = true;
		usleep_range(15000, 15000);
		ret = bq27541_i2c_txsubcmd(chip, NFG8011B_DATAFLASHBLOCK, extend.addr);
		if (ret < 0)
			goto error;
		usleep_range(1000, 1000);
		ret = bq27541_read_i2c_block(chip, NFG8011B_DATAFLASHBLOCK, 5, extend_data);
		if (extend_data[4] != (NFG8011B_DEEP_DISCHG_CHECK - (extend_data[2] + extend_data[3]) & NFG8011B_DEEP_DISCHG_CHECK) ||
			count != ((extend_data[3] << 0x08) | extend_data[2])) {
			chg_err("count not match. extend_data[0x%2x, 0x%2x, 0x%2x]\n", extend_data[2], extend_data[3], extend_data[4]);
			data_check = false;
		}
	} while (!data_check && try_count--);
	if (!data_check)
		goto error;
	mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
	chg_info("set deep count %d success\n", count);
	return 0;

error:
	chg_info("set deep count fail\n");
	mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
	return -EINVAL;
}

static int nfg8011b_set_define_term_volt(struct chip_bq27541 *chip, int volt_mv)
{
	int i;
	int ret;
	int data_check;
	int try_count = NFG8011B_SUBCMD_TRY_COUNT;
	u8 extend_data[36] = {0};
	u8 checksum = 0;
	struct gauge_track_info_reg extend = { NFG8011B_SUBCMD_DEEP_INFO_ADDR , 32 };

	if (is_return_pre_value(chip) || atomic_read(&chip->locked))
		return -EINVAL;

try:
	mutex_lock(&chip->bq28z610_alt_manufacturer_access);
	ret = bq27541_i2c_txsubcmd(chip, NFG8011B_DATAFLASHBLOCK, extend.addr);
	if (ret < 0)
		goto error;
	usleep_range(1000, 1000);
	ret = bq27541_read_i2c_block(chip, NFG8011B_DATAFLASHBLOCK, (extend.len + 2), extend_data);
	if (ret < 0)
		goto error;
	data_check = (extend_data[1] << 0x8) | extend_data[0];
	if (try_count-- > 0 && data_check != extend.addr) {
		chg_err("0x%4x not match. try_count=%d, extend_data[0]=0x%2x, extend_data[1]=0x%2x\n",
		extend.addr, try_count, extend_data[0], extend_data[1]);
		mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
		usleep_range(2000, 2000);
		goto try;
	}
	if (try_count < 0)
		goto error;

	extend_data[5] = volt_mv & NFG8011B_DEEP_DISCHG_CHECK;
	extend_data[6] = (volt_mv  >> NFG8011B_DEEP_SHIFT) & NFG8011B_DEEP_DISCHG_CHECK;
	extend_data[7] = (NFG8011B_DEEP_DISCHG_CHECK - (extend_data[5] + extend_data[6]) & NFG8011B_DEEP_DISCHG_CHECK);
	ret = bq27541_i2c_txsubcmd(chip, NFG8011B_DATAFLASHBLOCK, extend.addr);
	if (ret < 0)
		goto error;
	ret = bq27541_write_i2c_block(chip, NFG8011B_AUTHENDATA_1ST, extend.len, extend_data + 2);
	if (ret < 0)
		goto error;
	extend_data[0] = extend.addr & NFG8011B_DEEP_DISCHG_CHECK;
	extend_data[1] =  (extend.addr  >> NFG8011B_DEEP_SHIFT) & NFG8011B_DEEP_DISCHG_CHECK;
	for (i = 0; i < extend.len + 2; i++)
		checksum = checksum + extend_data[i];
	checksum = 0xff - (checksum & 0xff);
	ret = bq27541_i2c_txsubcmd_onebyte(chip, NFG8011B_AUTHENCHECKSUM, checksum);
	if (ret < 0)
		goto error;
	ret = bq27541_i2c_txsubcmd_onebyte(chip, NFG8011B_AUTHENLEN, 0x24);
	if (ret < 0)
		goto error;

	memset(extend_data, 0, sizeof(extend_data));
	try_count = NFG8011B_SUBCMD_TRY_COUNT;
	do {
		usleep_range(15000, 15000);
		ret = bq27541_i2c_txsubcmd(chip, NFG8011B_DATAFLASHBLOCK, extend.addr);
		if (ret < 0)
			goto error;
		usleep_range(1000, 1000);
		data_check = true;
		ret = bq27541_read_i2c_block(chip, NFG8011B_DATAFLASHBLOCK, (extend.len + 2), extend_data);
		if (extend_data[7] != (NFG8011B_DEEP_DISCHG_CHECK - (extend_data[5] + extend_data[6]) & NFG8011B_DEEP_DISCHG_CHECK) ||
			volt_mv != ((extend_data[6] << 0x08) | extend_data[5])) {
			chg_err("volt not match. extend_data[0x%2x, 0x%2x, 0x%2x, 0x%2x, 0x%2x]\n",
				extend_data[0], extend_data[1], extend_data[5], extend_data[6], extend_data[7]);
			data_check = false;
		}
	} while (!data_check && try_count--);
	if (!data_check)
		goto error;
	mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
	chg_info("set define term volt %d success\n", volt_mv);
	return 0;

error:
	chg_err("set define term volt fail\n");
	mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
	return -EINVAL;
}

static int nfg8011b_set_effect_term_volt(struct chip_bq27541 *chip, int volt_mv)
{
	int i;
	int ret;
	int try_count = NFG8011B_SUBCMD_TRY_COUNT;
	u8 extend_data[4] = {0};
	u8 checksum = 0;
	struct gauge_track_info_reg extend = { NFG8011B_SUBCMD_DEEP_TERM_VOLT_ADDR , 2 };

	if (!chip)
		return -EINVAL;

	if (is_return_pre_value(chip) || atomic_read(&chip->locked))
		return -EINVAL;

	extend_data[0] = extend.addr & NFG8011B_DEEP_DISCHG_CHECK;
	extend_data[1] =  (extend.addr  >> NFG8011B_DEEP_SHIFT) & NFG8011B_DEEP_DISCHG_CHECK;
	extend_data[2] = volt_mv & NFG8011B_DEEP_DISCHG_CHECK;
	extend_data[3] = (volt_mv  >> NFG8011B_DEEP_SHIFT) & NFG8011B_DEEP_DISCHG_CHECK;

	mutex_lock(&chip->bq28z610_alt_manufacturer_access);
	ret = bq27541_i2c_txsubcmd(chip, NFG8011B_DATAFLASHBLOCK, extend.addr);
	if (ret < 0)
		goto error;
	ret = bq27541_write_i2c_block(chip, NFG8011B_AUTHENDATA_1ST, extend.len, extend_data+2);
	if (ret < 0)
		goto error;
	for (i = 0; i < extend.len + 2; i++)
		checksum = checksum + extend_data[i];
	checksum = 0xff - (checksum & 0xff);
	ret = bq27541_i2c_txsubcmd_onebyte(chip, NFG8011B_AUTHENCHECKSUM, checksum);
	if (ret < 0)
		goto error;
	ret = bq27541_i2c_txsubcmd_onebyte(chip, NFG8011B_AUTHENLEN, 0x6);
	if (ret < 0)
		goto error;

try:
	usleep_range(5000, 5000);
	ret = bq27541_i2c_txsubcmd(chip, NFG8011B_DATAFLASHBLOCK, extend.addr);
	if (ret < 0)
		goto error;
	usleep_range(1000, 1000);
	ret = bq27541_read_i2c_block(chip, NFG8011B_DATAFLASHBLOCK, 4, extend_data);
	if (ret < 0)
		goto error;
	if (((extend_data[3] << 0x8) + extend_data[2]) == volt_mv) {
		chg_info("deep term volt %d set success\n", volt_mv);
	} else {
		if (try_count--) {
			chg_info("%s, count=%d\n", __func__, try_count);
			goto try;
		} else {
			chg_err("deep term volt set fail\n");
		}
	}
	mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
	return 0;

error:
	chg_err("deep term volt set error\n");
	mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
	return -EINVAL;
}

static int nfg8011b_df_unseal(struct chip_bq27541 *chip)
{
	/* nfg8011b_deep_init: 1=unsealed ok, 0=failed (legacy, not kernel errno) */
	if (!nfg8011b_deep_init(chip)) {
		chg_err("unseal fail\n");
		return -EINVAL;
	}

	chg_info("unseal ok\n");
	return 0;
}

static void nfg8011b_df_seal(struct chip_bq27541 *chip)
{
	if (!chip)
		return;

	nfg8011b_deep_deinit(chip);
	if (nfg8011b_sealed(chip))
		chg_info("seal ok\n");
	else
		chg_err("df seal incomplete, gauge may stay unsealed\n");
}

static int nfg8011b_fast_current_sim_write_en(struct chip_bq27541 *chip, bool enable)
{
	u8 byte;
	u8 old_val, new_val;
	int rc;

	rc = nfg8011b_read_block(chip, NFG8011B_SUBCMD_SI_ALG_CTRL_ADDR, &byte, 1,
				 NFG8011B_FAST_CURRENT_SIM_EN_OFFSET, false);
	if (rc < 0) {
		chg_err("read 0x%04x fail\n", NFG8011B_SUBCMD_SI_ALG_CTRL_ADDR);
		return rc;
	}

	old_val = byte;
	if (enable)
		new_val = old_val | NFG8011B_FAST_CURRENT_SIM_EN_MASK;
	else
		new_val = old_val & ~NFG8011B_FAST_CURRENT_SIM_EN_MASK;

	if (new_val == old_val) {
		chg_info("fast_current_sim_en=%d already match byte[%d]=0x%02x, skip write\n",
			 enable, NFG8011B_FAST_CURRENT_SIM_EN_OFFSET, old_val);
		return 0;
	}

	rc = nfg8011b_write_block(chip, NFG8011B_SUBCMD_SI_ALG_CTRL_ADDR, &new_val, 1,
				  NFG8011B_FAST_CURRENT_SIM_EN_OFFSET, false, true);
	if (rc < 0) {
		chg_err("write 0x%04x fast_current_sim_en=%d fail\n",
			NFG8011B_SUBCMD_SI_ALG_CTRL_ADDR, enable);
		return rc;
	}

	chg_info("fast_current_sim_en=%d ok, byte[%d] 0x%02x -> 0x%02x\n",
		 enable, NFG8011B_FAST_CURRENT_SIM_EN_OFFSET, old_val, new_val);
	return 0;
}

static int nfg8011b_fast_current_sim_write_config(struct chip_bq27541 *chip)
{
	u8 block[NFG8011B_BLOCK_SIZE] = { 0 };
	int len = chip->nfg8011b_fast_current_sim_config_len;
	int rc;

	rc = nfg8011b_read_block(chip, NFG8011B_FAST_CURRENT_SIM_CONFIG_ADDR, block, len,
				 0, false);
	if (rc < 0) {
		chg_err("read 0x%04x fast_current_sim_config fail\n",
			NFG8011B_FAST_CURRENT_SIM_CONFIG_ADDR);
		return rc;
	}

	if (!memcmp(block, chip->nfg8011b_fast_current_sim_config, len)) {
		chg_info("0x%04x fast_current_sim_config len=%d already match, skip write\n",
			 NFG8011B_FAST_CURRENT_SIM_CONFIG_ADDR, len);
		return 0;
	}

	rc = nfg8011b_write_block(chip, NFG8011B_FAST_CURRENT_SIM_CONFIG_ADDR,
				  chip->nfg8011b_fast_current_sim_config, len, 0, false, true);
	if (rc < 0) {
		chg_err("write 0x%04x fast_current_sim_config len=%d fail\n",
			NFG8011B_FAST_CURRENT_SIM_CONFIG_ADDR, len);
		return rc;
	}

	chg_info("0x%04x fast_current_sim_config len=%d write ok\n",
		 NFG8011B_FAST_CURRENT_SIM_CONFIG_ADDR, len);
	return 0;
}

static void nfg8011b_fast_current_sim_parse_dt(struct chip_bq27541 *chip,
					       struct device_node *node)
{
	int count, rc;
	u32 en;

	if (of_property_read_u32(node, "oplus,fast_current_sim_en", &en))
		goto err;

	chip->nfg8011b_fast_current_sim_en = !!en;

	count = of_property_count_u8_elems(node, "oplus,fast_current_sim_config");
	if (count <= 0 || count > NFG8011B_BLOCK_SIZE)
		goto err;

	rc = of_property_read_u8_array(node, "oplus,fast_current_sim_config",
				       chip->nfg8011b_fast_current_sim_config, count);
	if (rc) {
		chg_err("read fast_current_sim_config fail, rc=%d\n", rc);
		goto err;
	}

	chip->nfg8011b_fast_current_sim_config_len = count;
	chip->nfg8011b_fast_current_sim_valid = true;
	chg_info("fast_current_sim en=%d config_len=%d config=[%*ph]\n",
		 chip->nfg8011b_fast_current_sim_en, count,
		 count, chip->nfg8011b_fast_current_sim_config);
	return;

err:
	chip->nfg8011b_fast_current_sim_valid = false;
	chip->nfg8011b_fast_current_sim_en = false;
	chip->nfg8011b_fast_current_sim_config_len = 0;
	chg_info("fast_current_sim dts invalid\n");
}

void nfg8011b_parse_dt(struct chip_bq27541 *chip, struct device_node *node)
{
	int rc;

	if (!chip || !node)
		return;

	nfg8011b_fast_current_sim_parse_dt(chip, node);

	rc = of_property_read_u32(node, "oplus,cis_curr_thr", &chip->cis_curr_thr);
	if (rc)
		chip->cis_curr_thr = NFG8011B_DEFAULT_CIS_CURR_THR;
}

void nfg8011b_effect_term_volt_init(struct chip_bq27541 *chip)
{
	int rc;
	int deep_term_volt;

	rc = nfg8011b_get_define_term_volt(chip, &deep_term_volt);
	if (!rc)
		nfg8011b_set_effect_term_volt(chip, deep_term_volt);
}

int nfg8011b_set_term_volt(struct chip_bq27541 *chip, int volt_mv)
{
	int ret;

	if (!chip)
		return -EINVAL;

	ret = nfg8011b_set_define_term_volt(chip, volt_mv);
	ret |= nfg8011b_set_effect_term_volt(chip, volt_mv);

	return ret;
}

static int nfg8011b_i2c_deep_int(struct chip_bq27541 *chip)
{
	int rc = 0;

	if (!chip->client)
		return 0;

	if (oplus_is_rf_ftm_mode())
		return 0;

	mutex_lock(&chip->chip_mutex);
	rc = i2c_smbus_write_word_data(chip->client, NFG8011B_DATAFLASHBLOCK, NFG8011B_UNSEAL_SUBCMD1);
	usleep_range(5000, 5000);
	rc = i2c_smbus_write_word_data(chip->client, NFG8011B_DATAFLASHBLOCK, NFG8011B_UNSEAL_SUBCMD2);
	if (rc < 0)
		chg_err("write err, rc = %d\n", rc);
	mutex_unlock(&chip->chip_mutex);
	return 0;
}

static int nfg8011b_sealed(struct chip_bq27541 *chip)
{
	int value = 0;
	u8 data[4] = {0};

	mutex_lock(&chip->bq28z610_alt_manufacturer_access);
	bq27541_i2c_txsubcmd(chip, NFG8011B_DATAFLASHBLOCK, NFG8011B_SEAL_STATUS);
	usleep_range(2000, 2000);
	bq27541_read_i2c_block(chip, NFG8011B_DATAFLASHBLOCK, 4, data);
	mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
	chg_info("data:0x%x, 0x%x, 0x%x, 0x%x\n", data[0], data[1], data[2], data[3]);
	value = (data[3] & NFG8011B_SEAL_BIT);
	if (value == NFG8011B_SEAL_VALUE) {
		chg_info("sealed, value = %x return 1\n", value);
		return 1;
	} else {
		chg_info("unsealed, value = %x return 0\n", value);
		return 0;
	}
}

static int nfg8011b_deep_init(struct chip_bq27541 *chip)
{
	if (!nfg8011b_sealed(chip)) {
		chg_err("already unsealed\n");
		return 1;
	}
	nfg8011b_i2c_deep_int(chip);

	usleep_range(50000, 50000);
	if (!nfg8011b_sealed(chip)) {
		return 1;
	} else {
		chg_err("unseal failed\n");
		return 0;
	}
}

#define NFG8011B_SEAL_CMD_RETRY_LIMIT	3

static void nfg8011b_deep_deinit(struct chip_bq27541 *chip)
{
	int i;
	int attempt;
	int ret;

	if (!chip)
		return;

	if (nfg8011b_sealed(chip))
		return;

	for (attempt = 0; attempt < NFG8011B_SEAL_CMD_RETRY_LIMIT; attempt++) {
		if (attempt > 0)
			usleep_range(20000, 20000);

		usleep_range(1000, 1000);
		mutex_lock(&chip->bq28z610_alt_manufacturer_access);
		ret = bq27541_i2c_txsubcmd(chip, NFG8011B_DATAFLASHBLOCK, NFG8011B_SEAL_SUBCMD);
		mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
		if (ret < 0) {
			chg_err("seal subcmd fail, attempt=%d ret=%d\n", attempt + 1, ret);
			continue;
		}

		usleep_range(100000, 100000);
		for (i = 0; i < NFG8011B_SEAL_POLLING_RETRY_LIMIT; i++) {
			if (nfg8011b_sealed(chip)) {
				chg_info("sealed, cmd_try=%d poll=%d x10ms\n",
					 attempt + 1, i);
				return;
			}
			usleep_range(10000, 10000);
		}
		chg_err("seal polling timeout, attempt=%d/%d\n",
			attempt + 1, NFG8011B_SEAL_CMD_RETRY_LIMIT);
	}

	chg_err("seal failed after %d cmd retries\n", NFG8011B_SEAL_CMD_RETRY_LIMIT);
}

static int nfg8011b_mapping_alg_cfg(int src_config)
{
	int i;
	int des_config = 0;

	for (i = 0; i < ARRAY_SIZE(cfg_mapping_table); i++) {
		if (cfg_mapping_table[i].map_src & src_config)
			des_config |= cfg_mapping_table[i].map_des;
	}
	des_config &= NFG8011B_SILI_ALG_CTRL_MASK;

	return des_config;
}

int nfg8011b_set_sili_ic_alg_cfg(struct chip_bq27541 *chip, int config)
{
	int i;
	int ret;
	int data_check;
	int try_count = NFG8011B_SUBCMD_TRY_COUNT;
	u8 extend_data[36] = {0};
	u8 checksum = 0;
	struct gauge_track_info_reg extend = { NFG8011B_SUBCMD_SI_ALG_CTRL_ADDR , 32 };

	if (!chip)
		return -EINVAL;

	if (!nfg8011b_deep_init(chip))
		return -EINVAL;

	config = nfg8011b_mapping_alg_cfg(config);
try:
	mutex_lock(&chip->bq28z610_alt_manufacturer_access);
	ret = bq27541_i2c_txsubcmd(chip, NFG8011B_DATAFLASHBLOCK, extend.addr);
	if (ret < 0)
		goto error;
	usleep_range(1000, 1000);
	ret = bq27541_read_i2c_block(chip, NFG8011B_DATAFLASHBLOCK, (extend.len + 2), extend_data);
	if (ret < 0)
		goto error;

	data_check = (extend_data[1] << 0x8) | extend_data[0];
	if (try_count-- > 0 && data_check != extend.addr) {
		chg_err("0x%4x not match. try_count=%d, extend_data[0]=0x%2x, extend_data[1]=0x%2x\n",
		extend.addr, try_count, extend_data[0], extend_data[1]);
		mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
		usleep_range(2000, 2000);
		goto try;
	}
	if (try_count < 0)
		goto error;

	extend_data[21] &= ~NFG8011B_SILI_ALG_CTRL_MASK;
	extend_data[21] |= config;
	ret = bq27541_i2c_txsubcmd(chip, NFG8011B_DATAFLASHBLOCK, extend.addr);
	if (ret < 0)
		goto error;
	ret = bq27541_write_i2c_block(chip, NFG8011B_AUTHENDATA_1ST, extend.len, extend_data+2);
	if (ret < 0)
		goto error;
	extend_data[0] = extend.addr & NFG8011B_DEEP_DISCHG_CHECK;
	extend_data[1] =  (extend.addr  >> NFG8011B_DEEP_SHIFT) & NFG8011B_DEEP_DISCHG_CHECK;
	for (i = 0; i < extend.len + 2; i++)
		checksum = checksum + extend_data[i];
	checksum = 0xff - (checksum & 0xff);
	ret = bq27541_i2c_txsubcmd_onebyte(chip, NFG8011B_AUTHENCHECKSUM, checksum);
	if (ret < 0)
		goto error;
	ret = bq27541_i2c_txsubcmd_onebyte(chip, NFG8011B_AUTHENLEN, 0x24);
	if (ret < 0)
		goto error;

	usleep_range(1000, 1000);
	ret = bq27541_i2c_txsubcmd(chip, NFG8011B_DATAFLASHBLOCK, extend.addr);
	if (ret < 0)
		goto error;
	usleep_range(1000, 1000);
	ret = bq27541_read_i2c_block(chip, NFG8011B_DATAFLASHBLOCK, 4, extend_data);
	if (ret < 0)
		goto error;
	if ((extend_data[21] & NFG8011B_SILI_ALG_CTRL_MASK) == config)
		chg_info("set config=0x%x success\n", config);
	else
		chg_err("set config=0x%x fail\n", config);
	if (config & NFG8011B_SI_ALG_DSG_ENABLE_MASK)
		chip->dsg_enable = true;
	else
		chip->dsg_enable = false;
	mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
	nfg8011b_deep_deinit(chip);
	return 0;

error:
	chg_err("set config=0x%x error\n", config);
	mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
	nfg8011b_deep_deinit(chip);
	return -EINVAL;
}

int nfg8011b_set_sili_ic_alg_term_volt(struct chip_bq27541 *chip, int sys_term_vol)
{
	int i;
	int ret;
	int data_check;
	int try_count = NFG8011B_SUBCMD_TRY_COUNT;
	u8 extend_data[36] = {0};
	u8 checksum = 0;
	struct gauge_track_info_reg extend = { NFG8011B_SUBCMD_DEEP_INFO_ADDR , 32 };

	if (is_return_pre_value(chip) || atomic_read(&chip->locked))
		return -EINVAL;

try:
	mutex_lock(&chip->bq28z610_alt_manufacturer_access);
	ret = bq27541_i2c_txsubcmd(chip, NFG8011B_DATAFLASHBLOCK, extend.addr);
	if (ret < 0)
		goto error;
	usleep_range(1000, 1000);
	ret = bq27541_read_i2c_block(chip, NFG8011B_DATAFLASHBLOCK, (extend.len + 2), extend_data);
	if (ret < 0)
		goto error;

	data_check = (extend_data[1] << 0x8) | extend_data[0];
	if (try_count-- > 0 && data_check != extend.addr) {
		chg_err("0x%4x not match. try_count=%d, extend_data[0]=0x%2x, extend_data[1]=0x%2x\n",
		extend.addr, try_count, extend_data[0], extend_data[1]);
		mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
		usleep_range(2000, 2000);
		goto try;
	}
	if (try_count < 0)
		goto error;

	extend_data[8] = sys_term_vol & NFG8011B_DEEP_DISCHG_CHECK;
	extend_data[9] = (sys_term_vol  >> NFG8011B_DEEP_SHIFT) & NFG8011B_DEEP_DISCHG_CHECK;
	extend_data[10] = (NFG8011B_DEEP_DISCHG_CHECK - (extend_data[8] + extend_data[9]) & NFG8011B_DEEP_DISCHG_CHECK);
	ret = bq27541_i2c_txsubcmd(chip, NFG8011B_DATAFLASHBLOCK, extend.addr);
	if (ret < 0)
		goto error;
	ret = bq27541_write_i2c_block(chip, NFG8011B_AUTHENDATA_1ST, extend.len, extend_data + 2);
	if (ret < 0)
		goto error;

	extend_data[0] = extend.addr & NFG8011B_DEEP_DISCHG_CHECK;
	extend_data[1] =  (extend.addr  >> NFG8011B_DEEP_SHIFT) & NFG8011B_DEEP_DISCHG_CHECK;
	for (i = 0; i < extend.len + 2; i++)
		checksum = checksum + extend_data[i];
	checksum = 0xff - (checksum & 0xff);
	ret = bq27541_i2c_txsubcmd_onebyte(chip, NFG8011B_AUTHENCHECKSUM, checksum);
	if (ret < 0)
		goto error;
	ret = bq27541_i2c_txsubcmd_onebyte(chip, NFG8011B_AUTHENLEN, 0x24);
	if (ret < 0)
		goto error;

	try_count = NFG8011B_SUBCMD_TRY_COUNT;
	do {
		data_check = true;
		usleep_range(15000, 15000);
		ret = bq27541_i2c_txsubcmd(chip, NFG8011B_DATAFLASHBLOCK, extend.addr);
		if (ret < 0)
			goto error;
		usleep_range(1000, 1000);
		ret = bq27541_read_i2c_block(chip, NFG8011B_DATAFLASHBLOCK, 5, extend_data);
		if (extend_data[10] != (NFG8011B_DEEP_DISCHG_CHECK - (extend_data[8] + extend_data[9]) & NFG8011B_DEEP_DISCHG_CHECK) ||
			sys_term_vol != ((extend_data[9] << 0x08) | extend_data[8])) {
			chg_err("count not match. extend_data[0x%2x, 0x%2x, 0x%2x]\n", extend_data[8], extend_data[9], extend_data[10]);
			data_check = false;
		}
	} while (!data_check && try_count--);
	if (!data_check)
		goto error;
	mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
	chg_info("set sys_term_voltage %d success\n", sys_term_vol);
	return 0;

error:
	chg_info("set sys_term_voltage fail\n");
	mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
	return -EINVAL;
}

int nfg8011b_get_sili_lifetime_status(struct chip_bq27541 *chip, struct oplus_gauge_lifetime *lifetime)
{
	int ret;
	int data_check;
	int try_count = NFG8011B_SUBCMD_TRY_COUNT;
	u8 extend_data[10] = {0};
	struct gauge_track_info_reg extend = { NFG8011B_SUBCMD_LIFETIME_1_ADDR , 8};

	if (!chip || !lifetime)
		return -EINVAL;

	if (is_return_pre_value(chip) || atomic_read(&chip->locked))
		return -EINVAL;

try:
	mutex_lock(&chip->bq28z610_alt_manufacturer_access);
	ret = bq27541_i2c_txsubcmd(chip, NFG8011B_DATAFLASHBLOCK, extend.addr);
	if (ret < 0)
		goto error;
	usleep_range(1000, 1000);
	ret = bq27541_read_i2c_block(chip, NFG8011B_DATAFLASHBLOCK, (extend.len + 2), extend_data);
	if (ret < 0)
		goto error;

	data_check = (extend_data[1] << 0x8) | extend_data[0];
	if (try_count-- > 0 && data_check != extend.addr) {
		chg_err("0x%4x not match. try_count=%d, extend_data[0]=0x%2x, extend_data[1]=0x%2x\n",
		extend.addr, try_count, extend_data[0], extend_data[1]);
		mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
		usleep_range(2000, 2000);
		goto try;
	}
	if (try_count < 0)
		goto error;

	lifetime->max_cell_vol = (extend_data[3] << 0x08) | extend_data[2];
	lifetime->max_charge_curr = (extend_data[5] << 0x08) | extend_data[4];
	lifetime->max_dischg_curr = (extend_data[7] << 0x08) | extend_data[6];
	lifetime->max_cell_temp = extend_data[8];
	lifetime->min_cell_temp = extend_data[9];
	chg_info("lifetime status:%d %d %d %d %d\n", lifetime->max_cell_vol, lifetime->max_charge_curr,
		lifetime->max_dischg_curr, lifetime->max_cell_temp, lifetime->min_cell_temp);
	mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
	return 0;

error:
	mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
	return -EINVAL;
}

/* Check if firmware version >= min_version */
static bool bq27541_check_fw_version(struct chip_bq27541 *chip, const char *min_version)
{
	u8 version_cmd[2] = {NFG8011B_FW_VERSION, 0x00};
	u8 version_data[14] = {0};
	int ret;

	if (min_version == NULL) {
		chg_info("min_version is NULL\n");
		return false;
	}

	/* Read firmware version information */
	ret = bq27541_write_i2c_block(chip, NFG8011B_DATAFLASHBLOCK, sizeof(version_cmd), version_cmd);
	if (ret < 0)
		return false;

	ret = bq27541_read_i2c_block(chip, NFG8011B_DATAFLASHBLOCK, sizeof(version_data), version_data);
	if (ret < 0 || version_data[0] != NFG8011B_FW_VERSION || version_data[1] != 0x00) {
		chg_info("version read failed\n");
		return false;
	}

	/* version string comparison */
	return (memcmp(&(version_data[2]), min_version, 7) >= 0);
}

/*
 * DataFlash access via 0x3E: write 2-byte little-endian sub-address, then read.
 * Same framing as bq27541_check_fw_version (leading bytes echo sub-address).
 */
static int nfg8011b_df_write_addr_read(struct chip_bq27541 *chip, u16 addr, u8 *buf, size_t read_len)
{
	u8 wr[2] = { (u8)(addr & 0xff), (u8)((addr >> 8) & 0xff) };
	int ret;

	if (read_len > 255)
		return -EINVAL;

	ret = bq27541_write_i2c_block(chip, NFG8011B_DATAFLASHBLOCK, sizeof(wr), wr);
	if (ret < 0)
		return ret;
	usleep_range(1000, 1000);
	return bq27541_read_i2c_block(chip, NFG8011B_DATAFLASHBLOCK, (u8)read_len, buf);
}

static void nfg8011b_df_ascii_string(char *out, size_t out_sz, const u8 *data, size_t len)
{
	size_t i, j = 0;

	for (i = 0; i < len && j + 1 < out_sz; i++) {
		u8 c = data[i];

		out[j++] = (c >= 0x20 && c < 0x7f) ? c : '.';
	}
	out[j] = 0;
}

static void nfg8011b_log_df_manu_name(struct chip_bq27541 *chip, u8 *buf, char *asc, size_t asc_sz)
{
	int ret;

	ret = nfg8011b_df_write_addr_read(chip, NFG8011B_SUBCMD_MANU_NAME_ADDR, buf, 8);
	if (ret < 0) {
		chg_err("Manufacturer Name (0x004C) read fail, rc=%d\n", ret);
		return;
	}
	nfg8011b_df_ascii_string(asc, asc_sz, &buf[2], 6);
	chg_info("Manufacturer Name (0x004C): %s\n", asc);
}

static void nfg8011b_log_df_manu_date(struct chip_bq27541 *chip, u8 *buf)
{
	int ret;
	u16 manu_date;
	int year, month, day;

	ret = nfg8011b_df_write_addr_read(chip, NFG8011B_SUBCMD_MANU_DATE_ADDR, buf, 6);
	if (ret < 0) {
		chg_err("Manufacturer Date (0x004D) read fail, rc=%d\n", ret);
		return;
	}
	manu_date = (u16)buf[2] | ((u16)buf[3] << 8);
	year = ((manu_date >> 9) & 0x7F) + 1980;
	month = (manu_date >> 5) & 0x0F;
	day = manu_date & 0x1F;
	chg_info("Manufacturer Date (0x004D): raw=%02x %02x %02x %02x, packed=0x%04x(%u), date=%04d-%02d-%02d\n",
		 buf[2], buf[3], buf[4], buf[5], manu_date, manu_date, year, month, day);
}

static void nfg8011b_log_df_serial_num(struct chip_bq27541 *chip, u8 *buf)
{
	int ret;
	u32 sn;

	ret = nfg8011b_df_write_addr_read(chip, NFG8011B_SUBCMD_SERIAL_NUM_ADDR, buf, 6);
	if (ret < 0) {
		chg_err("Serial Number (0x004E) read fail, rc=%d\n", ret);
		return;
	}
	sn = buf[2] | ((u32)buf[3] << 8) | ((u32)buf[4] << 16) | ((u32)buf[5] << 24);
	chg_info("Serial Number (0x004E): 0x%08x\n", sn);
}

static void nfg8011b_log_df_device_name(struct chip_bq27541 *chip, u8 *buf, char *asc, size_t asc_sz)
{
	int ret;

	ret = nfg8011b_df_write_addr_read(chip, NFG8011B_SUBCMD_DEVICE_NAME_ADDR, buf, 20);
	if (ret < 0) {
		chg_err("Device Name (0x004A) read fail, rc=%d\n", ret);
		return;
	}
	nfg8011b_df_ascii_string(asc, asc_sz, &buf[2], 18);
	chg_info("Device Name (0x004A): %s\n", asc);
}

static void nfg8011b_log_df_fw_version(struct chip_bq27541 *chip, u8 *buf, char *asc, size_t asc_sz)
{
	int ret;

	ret = nfg8011b_df_write_addr_read(chip, NFG8011B_FW_VERSION, buf, 14);
	if (ret < 0) {
		chg_err("Firmware Version (0x0002) read fail, rc=%d\n", ret);
		return;
	}
	if (buf[0] != NFG8011B_FW_VERSION || buf[1] != 0x00) {
		chg_err("Firmware Version (0x0002) header mismatch %02x %02x\n", buf[0], buf[1]);
		return;
	}
	nfg8011b_df_ascii_string(asc, asc_sz, &buf[2], 7);
	chg_info("Firmware Version (0x0002): %s (full %*ph)\n", asc, 14, buf);
}

static void nfg8011b_log_df_chemid(struct chip_bq27541 *chip, u8 *buf)
{
	int ret;

	ret = nfg8011b_df_write_addr_read(chip, NFG8011B_SUBCMD_CHEMID, buf, 10);
	if (ret < 0)
		chg_err("ChemID (0x0006) read fail, rc=%d\n", ret);
	else
		chg_info("ChemID (0x0006): %*ph\n", 10, buf);
}

int nfg8011b_log_df_static_info(struct chip_bq27541 *chip)
{
	u8 buf[32] = {0};
	char asc[24] = {0};

	if (!chip)
		return -EINVAL;

	if (is_return_pre_value(chip) || atomic_read(&chip->locked))
		return -EINVAL;

	mutex_lock(&chip->bq28z610_alt_manufacturer_access);
	nfg8011b_log_df_manu_name(chip, buf, asc, sizeof(asc));
	nfg8011b_log_df_manu_date(chip, buf);
	nfg8011b_log_df_serial_num(chip, buf);
	nfg8011b_log_df_device_name(chip, buf, asc, sizeof(asc));
	nfg8011b_log_df_fw_version(chip, buf, asc, sizeof(asc));
	nfg8011b_log_df_chemid(chip, buf);
	mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
	return 0;
}

#define FW_VERSION_1_3_0_P1T4 (u8[]) {0x01, 0x03, 0x00, 'P', '1', 't', '4'}
#define FW_VERSION_1_3_0_P2T0 (u8[]) {0x01, 0x03, 0x00, 'P', '2', 't', '0'}
#define FW_VERSION_1_3_0_P2T1 (u8[]) {0x01, 0x03, 0x00, 'P', '2', 't', '1'}

static bool nfg8011b_fast_current_sim_fw_supported(struct chip_bq27541 *chip)
{
	bool support = false;

	if (!chip)
		return false;

	mutex_lock(&chip->bq28z610_alt_manufacturer_access);
	support = bq27541_check_fw_version(chip, FW_VERSION_1_3_0_P2T1);
	mutex_unlock(&chip->bq28z610_alt_manufacturer_access);

	if (!support)
		chg_info("firmware version too old for fast_current_sim, need >= 1.3.0P2T1\n");

	return support;
}

static int nfg8011b_fast_current_sim_apply(struct chip_bq27541 *chip)
{
	int rc;

	if (!chip->nfg8011b_fast_current_sim_valid)
		return 0;

	if (!nfg8011b_fast_current_sim_fw_supported(chip))
		return 0;

	rc = nfg8011b_fast_current_sim_write_en(chip, chip->nfg8011b_fast_current_sim_en);
	if (rc < 0)
		chg_err("fast_current_sim_en=%d fail rc=%d\n",
			chip->nfg8011b_fast_current_sim_en, rc);

	rc = nfg8011b_fast_current_sim_write_config(chip);
	if (rc < 0)
		chg_err("fast_current_sim_config fail rc=%d\n", rc);

	return rc;
}

static bool nfg8011b_reg_need_init(struct chip_bq27541 *chip)
{
	return chip->nfg8011b_fast_current_sim_valid;
}

static int nfg8011b_reg_init_apply(struct chip_bq27541 *chip)
{
	return nfg8011b_fast_current_sim_apply(chip);
}

void nfg8011b_reg_init(struct chip_bq27541 *chip)
{
	int rc;

	if (!chip || !chip->batt_nfg8011b)
		return;

	if (oplus_is_rf_ftm_mode())
		return;

	if (!nfg8011b_reg_need_init(chip))
		return;

	if (!nfg8011b_deep_init(chip)) {
		chg_err("reg init unseal fail\n");
		return;
	}

	rc = nfg8011b_reg_init_apply(chip);
	if (rc < 0)
		chg_err("reg init fail rc=%d\n", rc);

	nfg8011b_deep_deinit(chip);
}

/*
 * Read ChgDeltaV (mV) from DataFlash block 0x0059 via 0x3E:
 * 0x3E write 59 00; 0x3E read 4 bytes -> 59 00 [LSB][MSB] of ChgDeltaV.
 * Caller must hold chip->bq28z610_alt_manufacturer_access when applicable.
 */
static int nfg8011b_read_chg_delta_mv_i2c(struct chip_bq27541 *chip, int *delta_mv)
{
	u8 buf[4] = {0};
	int ret;

	if (!delta_mv)
		return -EINVAL;

	ret = bq27541_i2c_txsubcmd(chip, NFG8011B_DATAFLASHBLOCK, NFG8011B_SUBCMD_CHG_DELTA_V_ADDR);
	if (ret < 0)
		return ret;
	usleep_range(1000, 1000);
	ret = bq27541_read_i2c_block(chip, NFG8011B_DATAFLASHBLOCK, 4, buf);
	if (ret < 0)
		return ret;

	*delta_mv = (buf[3] << 8) | buf[2];
	return 0;
}

int nfg8011b_get_chg_delta_mv(struct chip_bq27541 *chip, int *delta_mv)
{
	int ret;

	if (!chip || !delta_mv)
		return -EINVAL;

	if (!bq27541_check_fw_version(chip, (const char *)FW_VERSION_1_3_0_P2T1)) {
		chg_info("fw < 1.3.0P2t1, ChgDeltaV read not supported\n");
		return -EOPNOTSUPP;
	}

	if (is_return_pre_value(chip) || atomic_read(&chip->locked))
		return -EINVAL;

	mutex_lock(&chip->bq28z610_alt_manufacturer_access);
	ret = nfg8011b_read_chg_delta_mv_i2c(chip, delta_mv);
	mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
	return ret;
}

/*
 * Set ChgDeltaV (mV). Supported only on fw >= 1.3.0P2t1.
 * Sequence: read current -> if already delta_mv, skip write; else write + AUTH + readback.
 * Valid range: [0, NFG8011B_CHG_DELTA_MV_MAX]; values above max are rejected.
 */
static int nfg8011b_norm_chg_delta_mv(int delta_mv)
{
	if (delta_mv < 0)
		delta_mv = 0;
	if (delta_mv > NFG8011B_CHG_DELTA_MV_MAX) {
		chg_err("ChgDeltaV %d mV exceeds max %d, invalid\n", delta_mv,
			NFG8011B_CHG_DELTA_MV_MAX);
		return -EINVAL;
	}
	return delta_mv;
}

static int nfg8011b_auth_write_chg_delta(struct chip_bq27541 *chip, u16 addr, int delta_mv)
{
	int i, ret;
	u8 extend_data[4];
	u8 checksum = 0;

	extend_data[0] = addr & NFG8011B_DEEP_DISCHG_CHECK;
	extend_data[1] = (addr >> NFG8011B_DEEP_SHIFT) & NFG8011B_DEEP_DISCHG_CHECK;
	extend_data[2] = delta_mv & NFG8011B_DEEP_DISCHG_CHECK;
	extend_data[3] = (delta_mv >> NFG8011B_DEEP_SHIFT) & NFG8011B_DEEP_DISCHG_CHECK;

	ret = bq27541_i2c_txsubcmd(chip, NFG8011B_DATAFLASHBLOCK, addr);
	if (ret < 0)
		return ret;
	ret = bq27541_write_i2c_block(chip, NFG8011B_AUTHENDATA_1ST, 2, extend_data + 2);
	if (ret < 0)
		return ret;
	for (i = 0; i < 4; i++)
		checksum = checksum + extend_data[i];
	checksum = 0xff - (checksum & 0xff);
	ret = bq27541_i2c_txsubcmd_onebyte(chip, NFG8011B_AUTHENCHECKSUM, checksum);
	if (ret < 0)
		return ret;
	return bq27541_i2c_txsubcmd_onebyte(chip, NFG8011B_AUTHENLEN, 0x6);
}

static int nfg8011b_readback_chg_delta(struct chip_bq27541 *chip, u16 addr, int delta_mv)
{
	int ret;
	int try_count = NFG8011B_SUBCMD_TRY_COUNT;
	u8 extend_data[4] = {0};

	while (try_count-- > 0) {
		usleep_range(5000, 5000);
		ret = bq27541_i2c_txsubcmd(chip, NFG8011B_DATAFLASHBLOCK, addr);
		if (ret < 0)
			return ret;
		usleep_range(1000, 1000);
		ret = bq27541_read_i2c_block(chip, NFG8011B_DATAFLASHBLOCK, 4, extend_data);
		if (ret < 0)
			return ret;
		if (((extend_data[3] << 8) | extend_data[2]) == delta_mv) {
			chg_info("ChgDeltaV %d mV set success\n", delta_mv);
			return 0;
		}
		chg_info("%s readback retry, count=%d rb=%d %d\n", __func__, try_count,
			 extend_data[2], extend_data[3]);
	}

	chg_err("ChgDeltaV set fail, expect %d mV readback %d\n", delta_mv,
		(extend_data[3] << 8) | extend_data[2]);
	return -EIO;
}

/*
 * ChgDeltaV write body. Caller must hold @chip->bq28z610_alt_manufacturer_access
 * (see nfg8011b_set_chg_delta_mv).
 */
static int nfg8011b_set_chg_delta_mv_locked(struct chip_bq27541 *chip, u16 addr,
					    int delta_mv)
{
	int ret, cur_mv = 0;

	lockdep_assert_held(&chip->bq28z610_alt_manufacturer_access);
	ret = nfg8011b_read_chg_delta_mv_i2c(chip, &cur_mv);
	if (ret < 0) {
		chg_err("ChgDeltaV read failed, rc=%d\n", ret);
		return ret;
	}
	if (cur_mv == delta_mv) {
		chg_info("ChgDeltaV already %d mV, skip write\n", delta_mv);
		return 0;
	}

	ret = nfg8011b_auth_write_chg_delta(chip, addr, delta_mv);
	if (ret < 0)
		return ret;

	return nfg8011b_readback_chg_delta(chip, addr, delta_mv);
}

int nfg8011b_set_chg_delta_mv(struct chip_bq27541 *chip, int delta_mv)
{
	int ret;
	const u16 addr = NFG8011B_SUBCMD_CHG_DELTA_V_ADDR;

	if (!chip)
		return -EINVAL;

	if (!bq27541_check_fw_version(chip, (const char *)FW_VERSION_1_3_0_P2T1)) {
		chg_info("fw < 1.3.0P2t1, ChgDeltaV write not supported\n");
		return -EOPNOTSUPP;
	}

	if (is_return_pre_value(chip) || atomic_read(&chip->locked))
		return -EINVAL;

	delta_mv = nfg8011b_norm_chg_delta_mv(delta_mv);
	if (delta_mv < 0)
		return delta_mv;

	mutex_lock(&chip->bq28z610_alt_manufacturer_access);
	ret = nfg8011b_set_chg_delta_mv_locked(chip, addr, delta_mv);
	mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
	return ret;
}

static int nfg8011b_force_to_0_xfer_read(struct chip_bq27541 *chip, u8 *read_cmd,
					 int cmd_len, u8 *response, int resp_len)
{
	int ret;

	ret = bq27541_write_i2c_block(chip, NFG8011B_DATAFLASHBLOCK, cmd_len, read_cmd);
	if (ret < 0)
		return ret;

	return bq27541_read_i2c_block(chip, NFG8011B_DATAFLASHBLOCK, resp_len, response);
}

static bool nfg8011b_force_to_0_read_valid(const u8 *response)
{
	return response[0] == 0xC3 && response[1] == 0x00;
}

static int nfg8011b_force_to_0_write_checksum(struct chip_bq27541 *chip,
						u8 *write_data, int len)
{
	u8 checksum = 0;
	int ret;
	int i;

	ret = bq27541_write_i2c_block(chip, NFG8011B_DATAFLASHBLOCK, len, write_data);
	if (ret < 0)
		return ret;

	for (i = 0; i < len; i++)
		checksum += write_data[i];
	checksum = 0xFF - checksum;

	ret = bq27541_i2c_txsubcmd_onebyte(chip, NFG8011B_AUTHENCHECKSUM, checksum);
	if (ret < 0)
		return ret;

	return bq27541_i2c_txsubcmd_onebyte(chip, NFG8011B_AUTHENLEN, 0x08);
}

int nfg8011b_set_soc_froce_to_0_threshold(struct chip_bq27541 *chip, u16 voltage_mv, u16 time_sec)
{
	u8 read_cmd[2] = {NFG8011B_FORCE_TO_0, 0x00};
	u8 write_data[6] = {NFG8011B_FORCE_TO_0, 0x00,
				(u8)voltage_mv, (u8)(voltage_mv >> 8),
				(u8)time_sec, (u8)(time_sec >> 8)};
	u8 response[6];
	int ret;

	if (chip == NULL) {
		chg_info("chip is NULL\n");
		return -EINVAL;
	}

	mutex_lock(&chip->bq28z610_alt_manufacturer_access);
	if (bq27541_check_fw_version(chip, FW_VERSION_1_3_0_P1T4) == false) {
		chg_info("firmware version too old, need >=1.3.0P1T4\n");
		ret = -EOPNOTSUPP;
		goto error;
	}

	ret = nfg8011b_force_to_0_xfer_read(chip, read_cmd, sizeof(read_cmd),
					    response, sizeof(response));
	if (ret < 0 || !nfg8011b_force_to_0_read_valid(response)) {
		chg_info("read verification failed\n");
		goto error;
	}

	ret = nfg8011b_force_to_0_write_checksum(chip, write_data, sizeof(write_data));
	if (ret < 0)
		goto error;

	ret = nfg8011b_force_to_0_xfer_read(chip, read_cmd, sizeof(read_cmd),
					    response, sizeof(response));
	if (ret < 0 || memcmp(write_data, response, sizeof(write_data)) != 0) {
		chg_info("write verification failed\n");
		goto error;
	}

	chg_info("RAM froce_to_0 threshold updated success: %dmV %ds\n", voltage_mv, time_sec);
	mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
	return 0;

error:
	chg_info("RAM froce_to_0 threshold update failed\n");
	mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
	return (ret < 0) ? ret : -EINVAL;
}

int nfg8011b_set_battery_full(struct chip_bq27541 *chip, bool full)
{
	u8 mac_data[4] = {0x31, 0x00, 0xAA, 0x55};
	u8 checksum = 0;
	int ret;
	int i;

	if (chip == NULL) {
		chg_info("chip is NULL\n");
		return -EINVAL;
	}

	if (full == false) {
		return 0;
	}

	mutex_lock(&chip->bq28z610_alt_manufacturer_access);
	/* Version check */
	if (bq27541_check_fw_version(chip, FW_VERSION_1_3_0_P1T4) == false) {
		chg_info("firmware version too old, need >=1.3.0P1T4\n");
		ret = -EOPNOTSUPP;
		goto error;
	}

	/* Execute battery full report command */
	ret = bq27541_write_i2c_block(chip, NFG8011B_DATAFLASHBLOCK, ARRAY_SIZE(mac_data), mac_data);
	if (ret < 0)
		goto error;

	for (i = 0; i < ARRAY_SIZE(mac_data); i++)
		checksum = checksum + mac_data[i];
	checksum = 0xff - (checksum & 0xff);
	ret = bq27541_i2c_txsubcmd_onebyte(chip, NFG8011B_AUTHENCHECKSUM, checksum);
	if (ret < 0)
		goto error;
	ret = bq27541_i2c_txsubcmd_onebyte(chip, NFG8011B_AUTHENLEN, 0x06);
	if (ret < 0)
		goto error;
	chg_info("force set battery full success\n");
	mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
	return 0;

error:
	chg_info("force set battery full fail\n");
	mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
	return (ret < 0) ? ret : -EINVAL;
}

static int nfg8011b_code_crc_read_result(struct chip_bq27541 *chip, u8 *extend_data, int read_len)
{
	int ret;
	int try_count = NFG8011B_SUBCMD_TRY_COUNT;
	int data_check;

	while (try_count-- > 0) {
		ret = bq27541_i2c_txsubcmd(chip, NFG8011B_DATAFLASHBLOCK,
					   NFG8011B_SUBCMD_CODE_CRC_READ);
		if (ret < 0)
			return ret;

		usleep_range(1000, 1000);
		ret = bq27541_read_i2c_block(chip, NFG8011B_DATAFLASHBLOCK, read_len, extend_data);
		if (ret < 0)
			return ret;

		data_check = (extend_data[1] << 0x8) | extend_data[0];
		if (data_check == NFG8011B_SUBCMD_CODE_CRC_READ)
			return 0;
		usleep_range(2000, 2000);
	}

	return -EINVAL;
}

static int nfg8011b_lifetime_code_crc_read(struct chip_bq27541 *chip,
					   const struct gauge_track_info_reg *reg,
					   u8 *extend_data, int extend_data_len)
{
	int ret;

	if (extend_data_len < reg->len + 2)
		return -EINVAL;

	if (is_return_pre_value(chip) || atomic_read(&chip->locked))
		return -EINVAL;

	mutex_lock(&chip->bq28z610_alt_manufacturer_access);
	ret = bq27541_i2c_txsubcmd(chip, NFG8011B_DATAFLASHBLOCK,
				   NFG8011B_SUBCMD_CODE_CRC_TRIGGER);
	if (ret < 0)
		goto error;

	usleep_range(5000, 5000);
	ret = nfg8011b_code_crc_read_result(chip, extend_data, reg->len + 2);
	if (ret < 0)
		goto error;

	mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
	return 0;

error:
	mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
	return ret;
}

static const struct gauge_track_info_reg nfg8011b_lifetime_extend[] = {
	{ NFG8011B_SUBCMD_CODE_CRC_READ, 3, 0, 2 },
	{ NFG8011B_SUBCMD_DEEP_TERM_VOLT_ADDR, 2, 0, 1 },
	{ NFG8011B_SUBCMD_DA_STATUS1, 10, 8, 9 },
	{ NFG8011B_SUBCMD_DEEP_INFO_ADDR, 6, 0, 5 },
	{ NFG8011B_SUBCMD_ALG_ADDR_0, 10, 0, 9 },
	{ NFG8011B_SUBCMD_HT_HP_DURATION_ADDR, 2, 0, 1 },
	{ NFG8011B_SUBCMD_RMA_FORCE_FULL_VOLT_ADDR, 2, 0, 1 },
	{ NFG8011B_SUBCMD_IPM_ADDR, 32, 0, 31},
	{ NFG8011B_SUBCMD_LIFETIME_1_ADDR, 8, 0, 7},
	{ NFG8011B_SUBCMD_LIFETIME_2_ADDR, 24, 16, 23},
	{ NFG8011B_SUBCMD_ISC_INFO_ADDR, 32, 22, 31},
	{ NFG8011B_SUBCMD_ISC_LAST_TEN_ADDR, 20, 0, 19},
	{ NFG8011B_REG_ENABLE_STATE, 1, 0, 0},
};

static int nfg8011b_lifetime_extend_read_one(struct chip_bq27541 *chip,
					     const struct gauge_track_info_reg *reg,
					     u8 *extend_data, int extend_data_len)
{
	int ret;
	int data_check;
	int try_count = NFG8011B_SUBCMD_TRY_COUNT;

	if (extend_data_len < reg->len + 2)
		return -EINVAL;

	if (reg->addr == NFG8011B_SUBCMD_CODE_CRC_READ)
		return nfg8011b_lifetime_code_crc_read(chip, reg, extend_data, extend_data_len);

try:
	mutex_lock(&chip->bq28z610_alt_manufacturer_access);
	ret = bq27541_i2c_txsubcmd(chip, NFG8011B_DATAFLASHBLOCK, reg->addr);
	if (ret < 0) {
		mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
		return ret;
	}

	usleep_range(1000, 1000);
	ret = bq27541_read_i2c_block(chip, NFG8011B_DATAFLASHBLOCK, reg->len + 2, extend_data);
	mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
	if (ret < 0)
		return ret;

	data_check = (extend_data[1] << 0x8) | extend_data[0];
	if (try_count-- > 0 && data_check != reg->addr) {
		chg_info("0x%4x not match. try_count=%d, extend_data[0]=0x%2x, extend_data[1]=0x%2x\n",
			 reg->addr, try_count, extend_data[0], extend_data[1]);
		usleep_range(2000, 2000);
		goto try;
	}
	if (try_count < 0)
		return -EINVAL;

	return 0;
}

static int nfg8011b_lifetime_extend_format_one(u8 *info, int len, int index,
					       const struct gauge_track_info_reg *reg,
					       const u8 *extend_data)
{
	int j;

	index += snprintf(info + index, len - index, "0x%04x=", reg->addr);
	for (j = reg->start_index; j < reg->end_index; j++)
		index += snprintf(info + index, len - index, "%02x,", extend_data[j + 2]);
	index += snprintf(info + index, len - index, "%02x", extend_data[j + 2]);

	return index;
}

static int nfg8011b_append_lifetime_extend(struct chip_bq27541 *chip, u8 *info, int len,
					   int index)
{
	int i;
	int ret;
	u8 extend_data[34] = { 0 };

	for (i = 0; i < ARRAY_SIZE(nfg8011b_lifetime_extend); i++) {
		const struct gauge_track_info_reg *reg = &nfg8011b_lifetime_extend[i];

		ret = nfg8011b_lifetime_extend_read_one(chip, reg, extend_data,
							sizeof(extend_data));
		if (ret < 0)
			continue;

		index = nfg8011b_lifetime_extend_format_one(info, len, index, reg, extend_data);
		if (i < ARRAY_SIZE(nfg8011b_lifetime_extend) - 1) {
			usleep_range(2000, 2000);
			index += snprintf(info + index, len - index, "|");
		}
	}

	return index;
}

int nfg8011b_get_sili_lifetime_info(struct chip_bq27541 *chip, u8 *info, int len)
{
	int i;
	int ret;
	int data = 0;
	int index = 0;
	struct gauge_track_info_reg standard[] = {
		{ NFG8011B_REG_CIS_ALERT_LEVEL, 2},
		{ chip->cmd_addr.reg_cc, 2 },
		{ chip->cmd_addr.reg_soh, 2 },
	};

	for (i = 0; i < ARRAY_SIZE(standard); i++) {
		if (chip->fpga_support && is_return_pre_value(chip))
			return index;
		ret = bq27541_read_i2c(chip, standard[i].addr, &data);
		if (ret < 0)
			continue;
		index += snprintf(info + index, len - index,
			"0x%02x=%02x,%02x|", standard[i].addr, (data & 0xff), ((data >> 8) & 0xff));
	}

	return nfg8011b_append_lifetime_extend(chip, info, len, index);
}

int nfg8011b_get_sili_alg_application_info(struct chip_bq27541 *chip, u8 *info, int len)
{
	int i;
	int j;
	int ret;
	int size;
	int index = 0;
	int data_check;
	int try_count = NFG8011B_SUBCMD_TRY_COUNT;
	u8 extend_data[34] = {0};
	struct gauge_track_info_reg *extend;
	struct gauge_track_info_reg nfg8011b_extend[] = {
		{ 0x00F0, 32, 0, 31 },
		{ 0x00F1, 32, 0, 31 },
		{ 0x00F2, 32, 0, 31 },
		{ 0x00F3, 32, 0, 31 },
		{ 0x00F4, 32, 0, 31 },
		{ 0x00F5, 32, 0, 31 },
		{ 0x00F6, 32, 0, 31 },
	};

	extend = nfg8011b_extend;
	size = ARRAY_SIZE(nfg8011b_extend);

	for (i = 0; i < size; i++) {
		try_count = NFG8011B_SUBCMD_TRY_COUNT;
try:
		mutex_lock(&chip->bq28z610_alt_manufacturer_access);
		ret = bq27541_i2c_txsubcmd(chip, NFG8011B_DATAFLASHBLOCK, extend[i].addr);
		if (ret < 0) {
			mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
			continue;
		}

		if (sizeof(extend_data) >= extend[i].len + 2) {
			usleep_range(1000, 1000);
			ret = bq27541_read_i2c_block(chip, NFG8011B_DATAFLASHBLOCK, (extend[i].len + 2), extend_data);
			mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
			if (ret < 0)
				continue;
			data_check = (extend_data[1] << 0x8) | extend_data[0];
			if (try_count-- > 0 && data_check != extend[i].addr) {
				chg_info("0x%4x not match. try_count=%d, extend_data[0]=0x%2x, extend_data[1]=0x%2x\n",
					extend[i].addr, try_count, extend_data[0], extend_data[1]);
				usleep_range(2000, 2000);
				goto try;
			}
			if (try_count < 0)
				continue;
			for (j = extend[i].start_index; j <= extend[i].end_index; j++)
				index += snprintf(info + index, len - index, "%02x", extend_data[j + 2]);
			if (i < size - 1)
				usleep_range(2000, 2000);
		} else {
			mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
		}
	}

	return index;
}

int nfg8011b_get_sili_chemistry_info(struct chip_bq27541 *chip, u8 *info, int len)
{
	u8 data[CHEM_ID_LENGTH] = {0};
	int ret = 0;

	if (!chip)
		return -EINVAL;

	if (is_return_pre_value(chip) == 1)
		return -EINVAL;

	if (len < CHEM_ID_LENGTH)
		return -EINVAL;

	if (atomic_read(&chip->locked) == 0) {
		mutex_lock(&chip->bq28z610_alt_manufacturer_access);
		ret = bq27541_i2c_txsubcmd(chip, NFG8011B_CHEMISTRY_ID_EN_ADDR,
					   NFG8011B_CHEMISTRY_ID_CMD);
		if (ret < 0)
			goto error;
		usleep_range(1000, 1000);
		ret = bq27541_read_i2c_block(chip,
			NFG8011B_CHEMISTRY_ID_ADDR,
			NFG8011B_CHEMISTRY_ID_SIZE, data);
		if (ret)
			goto error;
		mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
		chg_info("chemistry id: [0x%x 0x%x 0x%x 0x%x 0x%x 0x%x 0x%x 0x%x]\n",
			 data[0], data[1], data[2], data[3], data[4], data[5], data[6], data[7]);
		memcpy(info, data, CHEM_ID_LENGTH);
	}

	return ret;
error:
	chg_err("fail to get chemistry info\n");
	mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
	return -EINVAL;
}

int nfg8011b_get_last_cc(struct chip_bq27541 *chip, int *cc)
{
	int ret;
	int data_check;
	int try_count = NFG8011B_SUBCMD_TRY_COUNT;
	u8 extend_data[14] = {0};
	struct gauge_track_info_reg extend = { NFG8011B_SUBCMD_DEEP_INFO_ADDR , 12 };

	if (!chip || !cc)
		return -EINVAL;

	if (is_return_pre_value(chip) || atomic_read(&chip->locked))
		return chip->last_cc_pre;

try:
	mutex_lock(&chip->bq28z610_alt_manufacturer_access);
	ret = bq27541_i2c_txsubcmd(chip, NFG8011B_DATAFLASHBLOCK, extend.addr);
	if (ret < 0)
		goto error;
	usleep_range(1000, 1000);
	ret = bq27541_read_i2c_block(chip, NFG8011B_DATAFLASHBLOCK, (extend.len + 2), extend_data);
	if (ret < 0)
		goto error;

	data_check = (extend_data[1] << 0x8) | extend_data[0];
	if (try_count-- > 0 && data_check != extend.addr) {
		chg_err("0x%4x not match. try_count=%d, extend_data[0]=0x%2x, extend_data[1]=0x%2x\n",
		extend.addr, try_count, extend_data[0], extend_data[1]);
		mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
		usleep_range(2000, 2000);
		goto try;
	}
	if (try_count < 0)
		goto error;

	if (extend_data[13] != (NFG8011B_DEEP_DISCHG_CHECK - (extend_data[11] + extend_data[12]) & NFG8011B_DEEP_DISCHG_CHECK)) {
		chg_err("check sum not match. extend_data[0x%2x, 0x%2x, 0x%2x]\n", extend_data[11], extend_data[12], extend_data[13]);
		goto error;
	}

	*cc = (extend_data[12] << 0x08) | extend_data[11];
	chg_info("cc:%d\n", *cc);
	chip->last_cc_pre = *cc;
	mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
	return 0;

error:
	*cc = 0;
	mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
	return -EINVAL;
}

int nfg8011b_set_last_cc(struct chip_bq27541 *chip, int cc)
{
	int i;
	int ret;
	int data_check;
	int try_count = NFG8011B_SUBCMD_TRY_COUNT;
	u8 extend_data[36] = {0};
	u8 checksum = 0;
	struct gauge_track_info_reg extend = { NFG8011B_SUBCMD_DEEP_INFO_ADDR , 32 };

	if (is_return_pre_value(chip) || atomic_read(&chip->locked))
		return -EINVAL;

try:
	mutex_lock(&chip->bq28z610_alt_manufacturer_access);
	ret = bq27541_i2c_txsubcmd(chip, NFG8011B_DATAFLASHBLOCK, extend.addr);
	if (ret < 0)
		goto error;
	usleep_range(1000, 1000);
	ret = bq27541_read_i2c_block(chip, NFG8011B_DATAFLASHBLOCK, (extend.len + 2), extend_data);
	if (ret < 0)
		goto error;

	data_check = (extend_data[1] << 0x8) | extend_data[0];
	if (try_count-- > 0 && data_check != extend.addr) {
		chg_err("0x%4x not match. try_count=%d, extend_data[0]=0x%2x, extend_data[1]=0x%2x\n",
		extend.addr, try_count, extend_data[0], extend_data[1]);
		mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
		usleep_range(2000, 2000);
		goto try;
	}
	if (try_count < 0)
		goto error;

	extend_data[11] = cc & NFG8011B_DEEP_DISCHG_CHECK;
	extend_data[12] = (cc  >> NFG8011B_DEEP_SHIFT) & NFG8011B_DEEP_DISCHG_CHECK;
	extend_data[13] = (NFG8011B_DEEP_DISCHG_CHECK - (extend_data[11] + extend_data[12]) & NFG8011B_DEEP_DISCHG_CHECK);
	ret = bq27541_i2c_txsubcmd(chip, NFG8011B_DATAFLASHBLOCK, extend.addr);
	if (ret < 0)
		goto error;
	ret = bq27541_write_i2c_block(chip, NFG8011B_AUTHENDATA_1ST, extend.len, extend_data + 2);
	if (ret < 0)
		goto error;

	extend_data[0] = extend.addr & NFG8011B_DEEP_DISCHG_CHECK;
	extend_data[1] =  (extend.addr  >> NFG8011B_DEEP_SHIFT) & NFG8011B_DEEP_DISCHG_CHECK;
	for (i = 0; i < extend.len + 2; i++)
		checksum = checksum + extend_data[i];
	checksum = 0xff - (checksum & 0xff);
	ret = bq27541_i2c_txsubcmd_onebyte(chip, NFG8011B_AUTHENCHECKSUM, checksum);
	if (ret < 0)
		goto error;
	ret = bq27541_i2c_txsubcmd_onebyte(chip, NFG8011B_AUTHENLEN, 0x24);
	if (ret < 0)
		goto error;

	try_count = NFG8011B_SUBCMD_TRY_COUNT;
	do {
		data_check = true;
		usleep_range(15000, 15000);
		ret = bq27541_i2c_txsubcmd(chip, NFG8011B_DATAFLASHBLOCK, extend.addr);
		if (ret < 0)
			goto error;
		usleep_range(1000, 1000);
		ret = bq27541_read_i2c_block(chip, NFG8011B_DATAFLASHBLOCK, 5, extend_data);
		if (extend_data[13] != (NFG8011B_DEEP_DISCHG_CHECK - (extend_data[11] + extend_data[12]) & NFG8011B_DEEP_DISCHG_CHECK) ||
			cc != ((extend_data[12] << 0x08) | extend_data[11])) {
			chg_err("count not match. extend_data[0x%2x, 0x%2x, 0x%2x]\n", extend_data[11], extend_data[12], extend_data[13]);
			data_check = false;
		}
	} while (!data_check && try_count--);
	if (!data_check)
		goto error;
	mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
	chg_info("set last cc %d success\n", cc);
	return 0;

error:
	chg_info("set last cc fail\n");
	mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
	return -EINVAL;
}

static u8 nfg8011b_calc_checksum(u8 *buf, int len)
{
	u8 checksum = 0;
	while (len--)
		checksum += buf[len];
	return 0xff - checksum;
}

static int nfg8011b_block_check_conditions(struct chip_bq27541 *chip, u8 *buf, int len, int offset, bool do_checksum)
{
	if (!chip || !buf || offset < 0 || offset >= NFG8011B_BLOCK_SIZE || len <= 0 ||
	    (len + do_checksum > NFG8011B_BLOCK_SIZE) || (offset + len + do_checksum > NFG8011B_BLOCK_SIZE)) {
		chg_err("%soffset %d or len %d invalid\n", buf ? "buf is null or " : "", offset, len);
		return -EINVAL;
	}

	if (is_return_pre_value(chip) || atomic_read(&chip->locked))
		return -EINVAL;

	return 0;
}

int nfg8011b_read_block(struct chip_bq27541 *chip, int addr, u8 *buf, int len, int offset, bool do_checksum)
{
	int ret;
	int data_check;
	int try_count = NFG8011B_SUBCMD_TRY_COUNT;
	u8 extend_data[NFG8011B_BLOCK_SIZE + 2] = { 0 };
	u8 checksum = 0;

	ret = nfg8011b_block_check_conditions(chip, buf, len, offset, do_checksum);
	if (ret < 0)
		return ret;

try:
	mutex_lock(&chip->bq28z610_alt_manufacturer_access);
	ret = bq27541_i2c_txsubcmd(chip, NFG8011B_DATAFLASHBLOCK, addr);
	if (ret < 0)
		goto error;
	usleep_range(1000, 1000);
	ret = bq27541_read_i2c_block(chip, NFG8011B_DATAFLASHBLOCK, (offset + len + do_checksum + 2), extend_data);
	if (ret < 0)
		goto error;

	data_check = (extend_data[1] << 0x8) | extend_data[0];
	if (try_count-- > 0 && data_check != addr) {
		chg_err("0x%04x not match. try_count=%d extend_data[0]=0x%2x, extend_data[1]=0x%2x\n", addr, try_count,
			extend_data[0], extend_data[1]);
		mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
		usleep_range(2000, 2000);
		goto try;
	}
	if (try_count < 0)
		goto error;

	if (do_checksum) {
		checksum = nfg8011b_calc_checksum(&extend_data[offset + 2], len);
		if (checksum != extend_data[offset + len + 2]) {
			chg_err("[%*ph]checksum not match. expect=0x%02x actual=0x%02x\n",
				offset + len + do_checksum + 2, extend_data, checksum, extend_data[offset + len + 2]);
			goto error;
		}
	}

	memcpy(buf, &extend_data[offset + 2], len);
	chg_info("addr=0x%04x offset=%d buf=[%*ph] do_checksum=%d read success\n", addr, offset, len, buf, do_checksum);
	mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
	return 0;

error:
	chg_info("addr=0x%04x offset=%d buf=[%*ph] do_checksum=%d read fail\n", addr, offset, len, buf, do_checksum);
	mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
	return -EINVAL;
}

#define NFG8011B_DF_READ_MAX_LEN	32
#define NFG8011B_DF_READ_MIN_OUT_LEN	96

static int nfg8011b_df_format_err(char *out, int out_len, u16 addr, int err)
{
	int pos;

	if (!out || out_len <= 0)
		return -EINVAL;
	pos = scnprintf(out, out_len, "DF,addr=0x%04x,len=0,ret=%d,data=\n", addr, err);
	return pos > 0 ? pos : -EINVAL;
}

static int nfg8011b_df_append_hex(char *out, int out_len, int *pos, const u8 *data, int len)
{
	int i;

	for (i = 0; i < len; i++) {
		if (*pos + 2 >= out_len)
			return -ENOSPC;
		*pos += scnprintf(out + *pos, out_len - *pos, "%02x", data[i]);
	}
	return 0;
}

static int nfg8011b_df_read_fetch(struct chip_bq27541 *chip, u16 addr, int read_len,
				  u8 *raw, bool need_unseal)
{
	int rc;

	if (need_unseal) {
		rc = nfg8011b_df_unseal(chip);
		if (rc < 0)
			return rc;
	}

	mutex_lock(&chip->bq28z610_alt_manufacturer_access);
	rc = nfg8011b_df_write_addr_read(chip, addr, raw, read_len + 2);
	mutex_unlock(&chip->bq28z610_alt_manufacturer_access);

	if (need_unseal)
		nfg8011b_df_seal(chip);

	return rc;
}

static int nfg8011b_df_read_format_ok(char *out, int out_len, u16 addr, int read_len,
				      const u8 *payload)
{
	int pos;
	int rc;

	if (48 + read_len * 2 >= out_len)
		return nfg8011b_df_format_err(out, out_len, addr, -ENOSPC);

	pos = scnprintf(out, out_len, "DF,addr=0x%04x,len=%d,ret=0,data=", addr, read_len);
	rc = nfg8011b_df_append_hex(out, out_len, &pos, payload, read_len);
	if (rc < 0)
		return nfg8011b_df_format_err(out, out_len, addr, rc);
	pos += scnprintf(out + pos, out_len - pos, "\n");
	return pos;
}

static int nfg8011b_read_df_config_validate(struct chip_bq27541 *chip, int addr,
					    char *out, int out_len)
{
	if (!chip || !out || out_len < NFG8011B_DF_READ_MIN_OUT_LEN)
		return -EINVAL;
	if (addr <= 0 || addr > 0xffff)
		return -EINVAL;
	if (is_return_pre_value(chip) || atomic_read(&chip->locked))
		return -EINVAL;

	return 0;
}

static int nfg8011b_read_df_config_normalize_len(int read_len)
{
	if (read_len <= 0 || read_len > NFG8011B_DF_READ_MAX_LEN)
		return NFG8011B_DF_READ_MAX_LEN;

	return read_len;
}

int nfg8011b_read_df_config(struct chip_bq27541 *chip, int addr, int read_len,
			    char *out, int out_len)
{
	u8 raw[NFG8011B_DF_READ_MAX_LEN + 2] = { 0 };
	int rc;
	bool need_unseal;
	int len;

	rc = nfg8011b_read_df_config_validate(chip, addr, out, out_len);
	if (rc < 0)
		return nfg8011b_df_format_err(out, out_len, (u16)addr, rc);

	len = nfg8011b_read_df_config_normalize_len(read_len);
	out[0] = 0;
	need_unseal = addr >= 0x4400;

	rc = nfg8011b_df_read_fetch(chip, (u16)addr, len, raw, need_unseal);
	if (rc < 0)
		return nfg8011b_df_format_err(out, out_len, (u16)addr, rc);

	return nfg8011b_df_read_format_ok(out, out_len, (u16)addr, len, &raw[2]);
}

int nfg8011b_write_block(struct chip_bq27541 *chip,
	int addr, u8 *buf, int len, int offset, bool do_checksum, bool read_back)
{
	int ret;
	int data_check;
	int try_count = NFG8011B_SUBCMD_TRY_COUNT;
	u8 extend_read_data[NFG8011B_BLOCK_SIZE + 2] = { 0 };
	u8 extend_write_data[NFG8011B_BLOCK_SIZE + 2] = { 0 };
	u8 checksum = 0;

	ret = nfg8011b_block_check_conditions(chip, buf, len, offset, do_checksum);
	if (ret < 0)
		return ret;

try:
	mutex_lock(&chip->bq28z610_alt_manufacturer_access);
	ret = bq27541_i2c_txsubcmd(chip, NFG8011B_DATAFLASHBLOCK, addr);
	if (ret < 0)
		goto error;
	usleep_range(1000, 1000);
	ret = bq27541_read_i2c_block(chip, NFG8011B_DATAFLASHBLOCK, (NFG8011B_BLOCK_SIZE + 2), extend_read_data);
	if (ret < 0)
		goto error;

	data_check = (extend_read_data[1] << 0x8) | extend_read_data[0];
	if (try_count-- > 0 && data_check != addr) {
		chg_err("0x%04x not match. try_count=%d offset=%d extend_data[0]=0x%2x, extend_data[1]=0x%2x\n", addr,
			try_count, offset, extend_read_data[0], extend_read_data[1]);
		mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
		usleep_range(2000, 2000);
		goto try;
	}
	if (try_count < 0)
		goto error;

	memcpy(extend_write_data, extend_read_data, NFG8011B_BLOCK_SIZE + 2);
	memcpy(&extend_write_data[offset + 2], buf, len);
	if (do_checksum)
		extend_write_data[offset + len + 2] = nfg8011b_calc_checksum(buf, len);

	ret = bq27541_i2c_txsubcmd(chip, NFG8011B_DATAFLASHBLOCK, addr);
	if (ret < 0)
		goto error;
	ret = bq27541_write_i2c_block(chip, NFG8011B_AUTHENDATA_1ST, NFG8011B_BLOCK_SIZE, extend_write_data + 2);
	if (ret < 0)
		goto error;
	checksum = nfg8011b_calc_checksum(extend_write_data, NFG8011B_BLOCK_SIZE + 2);
	ret = bq27541_i2c_txsubcmd_onebyte(chip, NFG8011B_AUTHENCHECKSUM, checksum);
	if (ret < 0)
		goto error;
	ret = bq27541_i2c_txsubcmd_onebyte(chip, NFG8011B_AUTHENLEN, 0x24);
	if (ret < 0)
		goto error;

	if (read_back) {
		try_count = NFG8011B_SUBCMD_TRY_COUNT;
		do {
			data_check = true;
			memset(extend_read_data, 0, NFG8011B_BLOCK_SIZE + 2);
			usleep_range(15000, 15000);
			ret = bq27541_i2c_txsubcmd(chip, NFG8011B_DATAFLASHBLOCK, addr);
			if (ret < 0)
				goto error;
			usleep_range(1000, 1000);
			ret = bq27541_read_i2c_block(chip,
				NFG8011B_DATAFLASHBLOCK, NFG8011B_BLOCK_SIZE + 2, extend_read_data);
			if (memcmp(extend_read_data, extend_write_data, NFG8011B_BLOCK_SIZE + 2)) {
				chg_err("reg not match.extend_read_data =[%*ph]\n",
					NFG8011B_BLOCK_SIZE + 2, extend_read_data);
				chg_err("reg not match.extend_write_data=[%*ph]\n",
					NFG8011B_BLOCK_SIZE + 2, extend_write_data);
				data_check = false;
			}
		} while (!data_check && try_count--);
		if (!data_check)
			goto error;
	}

	mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
	chg_info("addr=0x%04x offset=%d buf=[%*ph] write success\n", addr, offset, len, buf);
	return 0;

error:
	chg_info("addr=0x%04x offset=%d buf=[%*ph] write fail\n", addr, offset, len, buf);
	mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
	return -EINVAL;
}

static bool nfg8011b_firmware_support_cis50(struct chip_bq27541 *chip)
{
	bool support = false;

	if (!chip)
		return false;

	mutex_lock(&chip->bq28z610_alt_manufacturer_access);
	support = bq27541_check_fw_version(chip, FW_VERSION_1_3_0_P2T0);
	mutex_unlock(&chip->bq28z610_alt_manufacturer_access);

	if (!support)
		chg_info("firmware version too old, need >= 1.3.0P2T0\n");

	return support;
}

int nfg8011b_get_cis_trigger(struct chip_bq27541 *chip, int *trigger)
{
	int ret;
	int isc_current;
	u8 buf[2] = { 0 };

	if (!trigger)
		return -EINVAL;

	if (!nfg8011b_firmware_support_cis50(chip))
		return -EOPNOTSUPP;

	if (is_return_pre_value(chip) || atomic_read(&chip->locked))
		return -EINVAL;

	ret = nfg8011b_read_block(chip, NFG8011B_SUBCMD_CIS5_DATA2_ADDR, buf, 2,
				  NFG8011B_ISCCURRENT_OFFSET, false);
	if (ret < 0)
		return ret;

	isc_current = (short)(buf[0] | (buf[1] << 8));
	*trigger = 0;
	if (abs(isc_current) > chip->cis_curr_thr &&
	    abs(isc_current) != chip->cis_last_isc_abs)
		*trigger = 1;
	chip->cis_last_isc_abs = abs(isc_current);

	return 0;
}

int nfg8011b_get_cis_info(struct chip_bq27541 *chip, u8 *info, int len)
{
	int i;
	int j;
	int ret;
	int index = 0;
	u8 buf[NFG8011B_BLOCK_SIZE] = { 0 };
	struct gauge_track_info_reg extend[] = {
		{ NFG8011B_SUBCMD_CIS5_DVK_ADDR, 22, 0, 21 },
		{ NFG8011B_SUBCMD_CIS5_SVK_ADDR, 25, 0, 24 },
		{ NFG8011B_SUBCMD_CIS5_DATA1_ADDR, 26, 14, 25 },
		{ NFG8011B_SUBCMD_CIS5_DATA2_ADDR, 32, 25, 31 },
	};

	if (!info || len <= 0)
		return -EINVAL;

	if (!nfg8011b_firmware_support_cis50(chip))
		return -EOPNOTSUPP;

	if (is_return_pre_value(chip) || atomic_read(&chip->locked))
		return -EINVAL;

	for (i = 0; i < ARRAY_SIZE(extend); i++) {
		ret = nfg8011b_read_block(chip, extend[i].addr, buf, extend[i].len,
					  0, false);
		if (ret < 0)
			continue;

		index += scnprintf(info + index, len - index, "0x%04x=", extend[i].addr);
		for (j = extend[i].start_index; j < extend[i].end_index; j++)
			index += scnprintf(info + index, len - index, "%02x,", buf[j]);
		index += scnprintf(info + index, len - index, "%02x", buf[j]);
		if (i < ARRAY_SIZE(extend) - 1)
			index += scnprintf(info + index, len - index, "|");
	}

	return index;
}

#define FW_VERSION_1_3_0_P1T2 (u8[]) {0x01, 0x03, 0x00, 'P', '1', 't', '2'}
int nfg8011b_soc_centi_init(struct chip_bq27541 *chip)
{
	int rc = 0;

	mutex_lock(&chip->bq28z610_alt_manufacturer_access);
	if (bq27541_check_fw_version(chip, FW_VERSION_1_3_0_P1T2) == false) {
		chg_info("firmware version too old, need >= 1.3.0P1T2\n");
		rc = -ENOTSUPP;
		goto error;
	}
	mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
	chip->cmd_addr.reg_soc_centi = NFG801B_REG_RSOC_CENTI;

	return 0;
error:
	mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
	return rc;
}

static bool nfg8011b_firmware_support_fast_sampling(struct chip_bq27541 *chip)
{
	mutex_lock(&chip->bq28z610_alt_manufacturer_access);
	if (bq27541_check_fw_version(chip, FW_VERSION_1_3_0_P1T4) == false) {
		chg_info("firmware version too old, need >= 1.3.0P1T4\n");
		mutex_unlock(&chip->bq28z610_alt_manufacturer_access);
		return false;
	}
	mutex_unlock(&chip->bq28z610_alt_manufacturer_access);

	return true;
}

int nfg8011b_set_fast_sampling(struct chip_bq27541 *chip, bool enable)
{
	int ret;
	bool firmware_support;
	u8 enable_buf[] = {0xa1, 0xa2, 0xa3, 0xa4};
	u8 disable_buf[] = {0x01, 0x02, 0x03, 0x04};

	firmware_support = nfg8011b_firmware_support_fast_sampling(chip);
	if (!firmware_support)
		return -ENOTSUPP;

	if (enable)
		ret = nfg8011b_write_block(chip, NFG8011B_REG_ENABLE_FAST_SAMP,
			enable_buf, sizeof(enable_buf), 0, false, false);
	else
		ret = nfg8011b_write_block(chip, NFG8011B_REG_DISABLE_FAST_SAMP,
			disable_buf, sizeof(disable_buf), 0, false, false);

	if (!ret)
		chip->fast_sampling_enable = enable;

	return ret;
}

