// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2018-2025 Oplus. All rights reserved.
 */

#define pr_fmt(fmt) "[MPC7022]([%s][%d]): " fmt, __func__, __LINE__

#include <linux/atomic.h>
#include <linux/bitops.h>
#include <linux/delay.h>
#include <linux/i2c.h>
#include <linux/list.h>
#include <linux/minmax.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/slab.h>
#include <linux/time.h>
#include <linux/string.h>
#include <linux/workqueue.h>

#include <linux/soc/qcom/smem.h>
#ifndef CONFIG_DISABLE_OPLUS_FUNCTION
#include <soc/oplus/device_info.h>
#endif
#include <oplus_chg_ic.h>
#include <oplus_chg_module.h>
#include <oplus_chg_monitor.h>
#include <oplus_chg_voter.h>
#include <oplus_mms_gauge.h>
#include "oplus_gauge_reg_config.h"
#include "oplus_gauge_reg_map.h"
#include "test-kit.h"
#include "oplus_hal_mpc7022.h"
#include "mpc7022/mpc7022_reg_tables.h"

#define GAUGE_ERROR				(-1)
#define GAUGE_OK				0
#define BATT_FULL_ERROR				2
#define VOLT_MIN				1000
#define VOLT_MAX				5000
#define CURR_MAX				20000
#define CURR_MIN				-25000
#define TEMP_MAX				(1000 - ZERO_DEGREE_CELSIUS_IN_TENTH_KELVIN)
#define TEMP_MIN				(-400 - ZERO_DEGREE_CELSIUS_IN_TENTH_KELVIN)
#define SOH_MIN					0
#define SOH_MAX					100
#define FCC_MIN					10
#define FCC_MAX					12000
#define CC_MIN					0
#define CC_MAX					5000
#define QMAX_MIN				10
#define QMAX_MAX				12000
#define SOC_MIN					0
#define SOC_MAX					100
#define SOC_CENTI_MIN				0
#define SOC_CENTI_MAX				10000
#define RETRY_CNT				3
#define I2C_ERR_MAX				2
#define CALIB_TIME_CHECK_ARGS			6
#define CHECK_IIC_RECOVER_TIME			5000
#define MPC7022_BALANCE_TRACK_MSG_LEN		1024
#define MPC7022_BALANCE_TRACK_UPLOAD_MAX	4
#define MPC7022_BALANCE_TRACK_UPLOAD_PERIOD	(24 * 3600)
#define MPC7022_BALANCE_TRACK_CHECK_INTERVAL_S	(30 * 60)
#define GAUGE_SHA256_AUTH_MSG_LEN		32
#define SMEM_RESERVED_BOOT_INFO_FOR_APPS	418
#define EXTEND_CMD_TRY_COUNT			3
#define MPC7022_RMW_READBACK_RETRY_COUNT	1
#define MPC7022_RMW_READBACK_RETRY_DELAY_MS	100
#define MPC7022_READBACK_CHECK_TRY_COUNT	3
#define MPC7022_READBACK_CHECK_RETRY_DELAY_US	5000
#define SEAL_POLLING_RETRY_LIMIT		100


#define GAUGE_AUTH_MSG_LEN			20
#define WLS_AUTH_RANDOM_LEN			8
#define WLS_AUTH_ENCODE_LEN			8
#define UFCS_AUTH_MSG_LEN			16
#define GET_BATTERY_AUTH_RETRY_COUNT 		5

enum mpc7022_volt_type {
	MPC7022_CELL_MAX_VOLT,
	MPC7022_CELL_MIN_VOLT,
	MPC7022_CELL_1_VOLT,
	MPC7022_CELL_2_VOLT,
};

enum mpc7022_dod_parameter_type {
	MPC7022_CELL_DOD_PASSED_Q,
	MPC7022_CELL_1_DOD0,
	MPC7022_CELL_2_DOD0,
};

enum mpc7022_qmax_parameter_type {
	MPC7022_CELL_QMAX_PASSED_Q,
	MPC7022_CELL_1_QMAX,
	MPC7022_CELL_2_QMAX,
};

enum mpc7022_security_mode {
	MPC7022_MODE_RESERVED,
	MPC7022_MODE_FULL_ACCESS,
	MPC7022_MODE_UNSEALED,
	MPC7022_MODE_SEALED
};

struct oplus_gauge_auth_result {
	int result;
	unsigned char msg[GAUGE_AUTH_MSG_LEN];
	unsigned char rcv_msg[GAUGE_AUTH_MSG_LEN];
};

struct wls_chg_auth_result {
	unsigned char random_num[WLS_AUTH_RANDOM_LEN];
	unsigned char encode_num[WLS_AUTH_ENCODE_LEN];
};

struct oplus_ufcs_auth_result {
	unsigned char msg[UFCS_AUTH_MSG_LEN];
};

struct mpc7022_hmac_result{
	u8 msg[GAUGE_SHA256_AUTH_MSG_LEN];
	u8 rcv_msg[GAUGE_SHA256_AUTH_MSG_LEN];
};

struct mpc7022_hmac_mapping{
	struct oplus_gauge_auth_result rst_k0;
	struct oplus_gauge_auth_result rst_k1;
	struct wls_chg_auth_result wls_auth_data;
	struct oplus_gauge_auth_result rst_k2;
	struct oplus_ufcs_auth_result ufcs_k0;
	struct mpc7022_hmac_result sha256_rst_k0;
};

struct mpc7022_block_access {
	int addr;
	int len;
	int start_index;
	int end_index;
};

struct mpc7022_cmd_address {
	u8 reg_temp;
	u8 reg_volt;
	u8 reg_flags;
	u8 reg_ti;
	u8 reg_rm;
	u8 reg_fcc;
	u8 reg_ai;
	u8 reg_soc;
	u8 reg_soh;
	u8 reg_cc;
	u8 reg_soc_centi;
};

struct mpc7022_balance {
	struct mutex mode_lock;
	struct work_struct track_work;
	u16 switch_cnt;
	int track_upload_cnt;
	int track_upload_time;
	int track_check_time;

	int mode_init;
	int mode_target;
	enum mpc7022_bal_mode_src mode_src;
	int mode_vfy_target;
	enum mpc7022_bal_mode_src mode_vfy_src;
	bool mode_set_seen;
	struct work_struct mode_work;
	struct delayed_work mode_init_work;
	struct delayed_work mode_verify_work;
};

struct chip_mpc7022 {
	struct i2c_client *client;
	struct device *dev;
	struct oplus_chg_ic_dev *ic_dev;

	atomic_t locked;
	atomic_t suspended;
	atomic_t i2c_err_count;

	struct mutex chip_mutex;
	struct mutex calib_time_mutex;
	/* lock order: seal_lock -> block_access -> extended_cmd_access -> chip_mutex */
	struct mutex extended_cmd_access;
	struct mutex block_access;
	struct mutex seal_lock;

	struct votable *unseal_votable;

	int batt_num;
	int gauge_num;
	enum oplus_chg_ic_type ic_type;
	int ic_index;

	bool i2c_err;
	bool rf_ftm_mode;

	int soc_pre;
	int soc_centi_pre;
	int temp_pre;
	int current_pre;
	int cc_pre;
	int soh_pre;
	int fcc_pre;
	int rm_pre;
	int batt_max_volt_pre;
	int batt_min_volt_pre;
	int batt_cell_1_volt_pre;
	int batt_cell_2_volt_pre;

	int batt_cell_1_dod0_pre;
	int batt_cell_2_dod0_pre;
	int batt_cell_dod_passed_q_pre;

	int batt_cell_1_qmax_pre;
	int batt_cell_2_qmax_pre;
	int batt_cell_qmax_passed_q_pre;

	int deep_count_pre;
	int deep_term_volt_pre;
	int deep_last_cc_pre;

	int car_c_pre;

	struct mpc7022_cmd_address cmd_addr;

	bool calib_info_init;
	int dod_time;
	int qmax_time;
	int dod_time_pre;
	int qmax_time_pre;
	int calib_check_args[CALIB_TIME_CHECK_ARGS];
	int calib_check_args_pre[CALIB_TIME_CHECK_ARGS];

	struct delayed_work check_iic_recover;
	struct oplus_gauge_reg_cfg reg_cfg;
	struct mpc7022_mac_firmware_version fw_version;
	char device_name[sizeof(struct mpc7022_mac_device_name) + 1];
	struct mpc7022_mac_chemical_id chem_id;
	bool chem_id_valid;
	u16 param_stage_version;
	bool param_stage_version_valid;
#if IS_ENABLED(CONFIG_OPLUS_CHG_TEST_KIT)
	struct test_feature *gauge_info_test;
#endif
	/* workaround for I2C pull SDA can't trigger error issue 230504153935012779 */
	bool i2c_rst_ext;
	bool err_status;

	struct battery_manufacture_info battinfo;
	struct delayed_work get_manu_battinfo_work;
	int get_temp;
	int temp_err_count;

	int cis_curr_thr;
	int cis_last_isc_abs;

	struct oplus_mms *gauge_topic;
	struct mms_subscribe *gauge_subs;
	struct mpc7022_balance balance;
	struct oplus_gauge_reg_map reg_map;
};

static int oplus_mpc7022_init(struct oplus_chg_ic_dev *ic_dev);
static int oplus_mpc7022_exit(struct oplus_chg_ic_dev *ic_dev);
static int mpc7022_shutdown_set_cuv_state(struct chip_mpc7022 *chip);
static void mpc7022_shutdown_force_seal(struct chip_mpc7022 *chip);

static inline bool is_chip_suspended_or_locked(struct chip_mpc7022 *chip)
{
	return atomic_read(&chip->suspended) || atomic_read(&chip->locked);
}

static inline bool mpc7022_skip_i2c(struct chip_mpc7022 *chip)
{
	return chip->rf_ftm_mode;
}

static inline bool mpc7022_use_pre_value(struct chip_mpc7022 *chip)
{
	return is_chip_suspended_or_locked(chip) || mpc7022_skip_i2c(chip);
}

static __inline__ void mpc7022_push_i2c_err(struct chip_mpc7022 *chip, bool read, int rc)
{
	if (unlikely(!chip->ic_dev))
		return;

	if (unlikely(!chip->ic_dev->online))
		return;

	if (rc == -ESHUTDOWN || is_chip_suspended_or_locked(chip))
		return;

	chip->i2c_err = true;

	if (atomic_read(&chip->i2c_err_count) > I2C_ERR_MAX)
		return;

	atomic_inc(&chip->i2c_err_count);
	if (atomic_read(&chip->i2c_err_count) > I2C_ERR_MAX) {
		oplus_mpc7022_exit(chip->ic_dev);
		oplus_chg_ic_virq_trigger(chip->ic_dev, OPLUS_IC_VIRQ_OFFLINE);
		schedule_delayed_work(&chip->check_iic_recover, msecs_to_jiffies(CHECK_IIC_RECOVER_TIME));
	} else {
		oplus_chg_ic_creat_err_msg(chip->ic_dev, OPLUS_IC_ERR_I2C, 0,
					   read ? "read error" : "write error");
		oplus_chg_ic_virq_trigger(chip->ic_dev, OPLUS_IC_VIRQ_ERR);
	}
}

static __inline__ void mpc7022_i2c_err_clr(struct chip_mpc7022 *chip)
{
	if (unlikely(chip->i2c_err)) {
		/* workaround for I2C pull SDA can't trigger error issue 230504153935012779 */
		if (chip->i2c_rst_ext && chip->err_status)
			return;
		/* end workaround 230504153935012779 */

		chip->i2c_err = false;
		atomic_set(&chip->i2c_err_count, 0);
		oplus_mpc7022_init(chip->ic_dev);
		oplus_chg_ic_virq_trigger(chip->ic_dev, OPLUS_IC_VIRQ_ONLINE);
	}
}

__maybe_unused static int mpc7022_read_i2c(
	struct chip_mpc7022 *chip, int cmd, int *returnData)
{
	int retry = RETRY_CNT;

	if (!chip->client) {
		chg_err("gauge client is null\n");
		return -EINVAL;
	}
	if (mpc7022_skip_i2c(chip))
		return 0;

	mutex_lock(&chip->chip_mutex);
	do {
		*returnData = i2c_smbus_read_word_data(chip->client, cmd);
		if (*returnData < 0 && retry > 0)
			usleep_range(5000, 5000);
	} while (*returnData < 0 && retry-- > 0);
	mutex_unlock(&chip->chip_mutex);

	if (*returnData < 0) {
		chg_err("read err, rc = %d\n", *returnData);
		mpc7022_push_i2c_err(chip, true, *returnData);
		return 1;
	}

	mpc7022_i2c_err_clr(chip);
	return 0;
}

static int __mpc7022_i2c_txsubcmd(
	struct chip_mpc7022 *chip, int cmd, int writeData)
{
	int rc;
	int retry = RETRY_CNT;

	if (!chip->client) {
		chg_err("gauge client is null\n");
		return -EINVAL;
	}

	if (mpc7022_skip_i2c(chip))
		return 0;

	do {
		rc = i2c_smbus_write_word_data(chip->client, cmd, writeData);
		if (rc < 0 && retry > 0)
			usleep_range(5000, 5000);
	} while (rc < 0 && retry-- > 0);

	if (rc < 0) {
		chg_err("write err, rc = %d\n", rc);
		mpc7022_push_i2c_err(chip, false, rc);
		return -EINVAL;
	}

	mpc7022_i2c_err_clr(chip);

	return 0;
}

static int mpc7022_i2c_txsubcmd(
	struct chip_mpc7022 *chip, int cmd, int writeData)
{
	int rc;

	mutex_lock(&chip->chip_mutex);
	rc = __mpc7022_i2c_txsubcmd(chip, cmd, writeData);
	mutex_unlock(&chip->chip_mutex);

	return rc;
}

static int mpc7022_i2c_transfer_read(
	struct chip_mpc7022 *chip, u8 reg, u8 length, u8 *data)
{
	struct i2c_msg msg[2];
	int ret;

	if (is_chip_suspended_or_locked(chip))
		return -EBUSY;

	if (!chip->client || !chip->client->adapter)
		return -ENODEV;

	if (!data || !length)
		return -EINVAL;

	msg[0].addr = chip->client->addr;
	msg[0].flags = 0;
	msg[0].buf = &reg;
	msg[0].len = 1;
	msg[1].addr = chip->client->addr;
	msg[1].flags = I2C_M_RD;
	msg[1].buf = data;
	msg[1].len = length;

	ret = i2c_transfer(chip->client->adapter, msg, ARRAY_SIZE(msg));
	if (ret == ARRAY_SIZE(msg))
		return 0;

	if (ret >= 0)
		return -EIO;

	return ret;
}

static int mpc7022_i2c_transfer_write(
	struct chip_mpc7022 *chip, u8 reg, u8 *data, u8 length)
{
	struct i2c_msg msg;
	u8 buf[MPC7022_EXTEND_FRAME_SIZE + 1];
	int ret;

	if (is_chip_suspended_or_locked(chip))
		return -EBUSY;

	if (!chip->client || !chip->client->adapter)
		return -ENODEV;

	if (!data || !length)
		return -EINVAL;

	if (length > MPC7022_EXTEND_FRAME_SIZE)
		return -EINVAL;

	buf[0] = reg;
	memmove(buf + 1, data, length);

	msg.addr = chip->client->addr;
	msg.flags = 0;
	msg.buf = buf;
	msg.len = length + 1;

	ret = i2c_transfer(chip->client->adapter, &msg, 1);

	if (ret == 1)
		return 0;

	if (ret >= 0)
		return -EIO;

	return ret;
}

__maybe_unused static int mpc7022_read_i2c_block(
	struct chip_mpc7022 *chip, u8 cmd, u8 length, u8 *returnData)
{
	int rc;
	int retry = RETRY_CNT;

	if (!chip->client) {
		chg_err("gauge client is null\n");
		return -EINVAL;
	}

	if (mpc7022_skip_i2c(chip))
		return 0;

	mutex_lock(&chip->chip_mutex);
	do {
		rc = mpc7022_i2c_transfer_read(chip, cmd, length, returnData);
		if (rc < 0 && retry > 0)
			usleep_range(5000, 5000);
	} while (rc < 0 && retry-- > 0);
	mutex_unlock(&chip->chip_mutex);

	if (rc < 0) {
		chg_err("read err, rc = %d\n", rc);
		mpc7022_push_i2c_err(chip, true, rc);
		return -EINVAL;
	}

	mpc7022_i2c_err_clr(chip);

	return 0;
}

__maybe_unused static int mpc7022_write_i2c_block(
	struct chip_mpc7022 *chip, u8 cmd, u8 length, u8 *writeData)
{
	int rc;
	int retry = RETRY_CNT;

	if (!chip->client) {
		chg_err("gauge client is null\n");
		return -EINVAL;
	}

	if (mpc7022_skip_i2c(chip))
		return 0;

	mutex_lock(&chip->chip_mutex);
	do {
		rc = mpc7022_i2c_transfer_write(chip, cmd, writeData, length);
		if (rc < 0 && retry > 0)
			usleep_range(5000, 5000);
	} while (rc < 0 && retry-- > 0);
	mutex_unlock(&chip->chip_mutex);

	if (rc < 0) {
		chg_err("write err, rc = %d\n", rc);
		mpc7022_push_i2c_err(chip, false, rc);
		return -EINVAL;
	}

	mpc7022_i2c_err_clr(chip);

	return 0;
}

static u8 mpc7022_calc_checksum(const u8 *buf, int len)
{
	u8 checksum = 0;

	while (len--)
		checksum += buf[len];

	return 0xff - checksum;
}

static int mpc7022_block_check_conditions(
	struct chip_mpc7022 *chip, u8 *buf, int len, int offset, bool field_checksum, int block_size)
{
	if (!chip || !buf || block_size > MPC7022_BLOCK_SIZE || offset < 0 || offset >= block_size || len <= 0 ||
	    (len + field_checksum > block_size) || (offset + len + field_checksum > block_size)) {
		chg_err("%soffset %d or len %d invalid\n", buf ? "buf is null or " : "", offset, len);
		return -EINVAL;
	}

	return 0;
}

static int __mpc7022_read_back_check(
	struct chip_mpc7022 *chip, int addr, u8 *extend_write_data,
	u8 *extend_read_data, int block_size, bool access_lock, bool read_back);

static enum extend_frame_err mpc7022_extend_frame_check(int addr, u8 *extend_data, int min_data_len)
{
	u8 frame_len;
	u8 data_len;
	int read_addr;

	read_addr = (extend_data[1] << 8) | extend_data[0];
	if (read_addr != addr)
		return EXTEND_ADDR_MISMATCH;

	frame_len = extend_data[MPC7022_EXTEND_LEN_OFF];
	if (frame_len < MPC7022_EXTEND_ADDR_SIZE + MPC7022_EXTEND_META_SIZE ||
	    frame_len > MPC7022_EXTEND_FRAME_SIZE)
		return EXTEND_FRAME_LEN_INVALID;

	data_len = frame_len - MPC7022_EXTEND_ADDR_SIZE - MPC7022_EXTEND_META_SIZE;
	if (data_len < min_data_len)
		return EXTEND_DATA_LEN_INVALID;

	if (mpc7022_calc_checksum(&extend_data[MPC7022_EXTEND_CMD_OFF],
	    frame_len - MPC7022_EXTEND_META_SIZE) != extend_data[MPC7022_EXTEND_CHECKSUM_OFF])
		return EXTEND_CHECKSUM_ERR;

	return EXTEND_OK;
}

static void mpc7022_extend_log_fail(int addr, int min_data_len, u8 *extend_data,
				    enum extend_frame_err err, int try, int try_max)
{
	const char *reason = extend_frame_err_str(err);

	if (try > 0 && try_max > 0)
		chg_err("0x%04x extend fail try %d/%d reason=%s, min_data_len=%d frame_len=%d frame=[%*ph]\n",
			addr, try, try_max, reason, min_data_len,
			extend_data[MPC7022_EXTEND_LEN_OFF],
			MPC7022_EXTEND_FRAME_SIZE, extend_data);
	else
		chg_err("0x%04x extend fail reason=%s, min_data_len=%d frame_len=%d frame=[%*ph]\n",
			addr, reason, min_data_len, extend_data[MPC7022_EXTEND_LEN_OFF],
			MPC7022_EXTEND_FRAME_SIZE, extend_data);
}

static int __mpc7022_read_block(struct chip_mpc7022 *chip, int addr, u8 *extend_data,
				int min_data_len, bool access_lock)
{
	int ret;
	int try;
	int attempt = 0;
	enum extend_frame_err frame_err;

	if (min_data_len < 0 || min_data_len > MPC7022_BLOCK_SIZE)
		return -EINVAL;

	if (access_lock)
		mutex_lock(&chip->extended_cmd_access);

	for (try = EXTEND_CMD_TRY_COUNT; try > 0; try--) {
		attempt++;
		ret = mpc7022_i2c_txsubcmd(chip, MPC7022_DATA_FLASH_BLOCK, addr);
		if (ret)
			goto out;
		usleep_range(1000, 1000);
		ret = mpc7022_read_i2c_block(chip, MPC7022_DATA_FLASH_BLOCK,
					     MPC7022_EXTEND_FRAME_SIZE,
					     extend_data);
		if (ret)
			goto out;

		frame_err = mpc7022_extend_frame_check(addr, extend_data, min_data_len);
		if (frame_err == EXTEND_OK) {
			ret = 0;
			goto out;
		}

		mpc7022_extend_log_fail(addr, min_data_len, extend_data, frame_err, attempt,
					EXTEND_CMD_TRY_COUNT);
		usleep_range(2000, 2000);
	}

	ret = -EINVAL;

out:
	if (access_lock)
		mutex_unlock(&chip->extended_cmd_access);
	return ret;
}

static int mpc7022_read_block(
	struct chip_mpc7022 *chip, int addr, u8 *buf, int len, int offset, bool field_checksum, bool access_lock)
{
	int ret;
	int min_data_len;
	u8 checksum;
	u8 extend_data[MPC7022_EXTEND_FRAME_SIZE] = { 0 };

	if (is_chip_suspended_or_locked(chip))
		return -EINVAL;

	if (mpc7022_skip_i2c(chip))
		return 0;

	ret = mpc7022_block_check_conditions(chip, buf, len, offset, field_checksum, MPC7022_BLOCK_SIZE);
	if (ret < 0)
		return ret;

	min_data_len = offset + len + (field_checksum ? 1 : 0);
	mutex_lock(&chip->block_access);
	ret = __mpc7022_read_block(chip, addr, extend_data, min_data_len, access_lock);
	if (ret < 0)
		goto out;

	if (field_checksum) {
		checksum = mpc7022_calc_checksum(&extend_data[offset + MPC7022_EXTEND_DATA_OFF], len);
		if (checksum != extend_data[offset + len + MPC7022_EXTEND_DATA_OFF]) {
			mpc7022_extend_log_fail(addr, min_data_len, extend_data,
						EXTEND_FIELD_CHECKSUM_ERR, 0, 0);
			ret = -EINVAL;
			goto out;
		}
	}

	memmove(buf, &extend_data[offset + MPC7022_EXTEND_DATA_OFF], len);
	chg_debug("addr=0x%04x offset=%d buf=[%*ph] frame=[%*ph] field_checksum=%d read success\n",
		 addr, offset, len, buf, MPC7022_EXTEND_FRAME_SIZE, extend_data, field_checksum);

out:
	mutex_unlock(&chip->block_access);
	return ret;
}

static int mpc7022_extend_write_frame(
	struct chip_mpc7022 *chip, int addr, u8 *extend_write_data, int write_len,
	const u8 *data, int data_len, int data_offset, const u8 *base_frame,
	bool field_checksum, bool access_lock)
{
	u8 checksum;
	int ret;
	bool has_data = data && data_len > 0;
	int data_off = MPC7022_EXTEND_DATA_OFF + data_offset;

	if (!extend_write_data || write_len <= 0 || write_len > MPC7022_BLOCK_SIZE)
		return -EINVAL;

	memset(extend_write_data, 0, MPC7022_EXTEND_FRAME_SIZE);
	if (base_frame)
		memmove(extend_write_data, base_frame, MPC7022_EXTEND_FRAME_SIZE);

	extend_write_data[MPC7022_EXTEND_CMD_OFF] = addr & 0xff;
	extend_write_data[MPC7022_EXTEND_CMD_OFF + 1] = (addr >> 8) & 0xff;

	if (has_data) {
		memmove(&extend_write_data[data_off], data, data_len);
		if (field_checksum)
			extend_write_data[data_off + data_len] =
				mpc7022_calc_checksum(data, data_len);
	}

	checksum = mpc7022_calc_checksum(&extend_write_data[MPC7022_EXTEND_CMD_OFF],
					 write_len + MPC7022_EXTEND_ADDR_SIZE);
	extend_write_data[MPC7022_EXTEND_CHECKSUM_OFF] = checksum;
	extend_write_data[MPC7022_EXTEND_LEN_OFF] = write_len + MPC7022_EXTEND_ADDR_SIZE +
						    MPC7022_EXTEND_META_SIZE;

	if (access_lock) {
		mutex_lock(&chip->extended_cmd_access);
		ret = mpc7022_write_i2c_block(chip, MPC7022_DATA_FLASH_BLOCK,
					      MPC7022_EXTEND_FRAME_SIZE, extend_write_data);
		mutex_unlock(&chip->extended_cmd_access);
	} else {
		ret = mpc7022_write_i2c_block(chip, MPC7022_DATA_FLASH_BLOCK,
					      MPC7022_EXTEND_FRAME_SIZE, extend_write_data);
	}

	return ret;
}

static int mpc7022_write_extend_direct(
	struct chip_mpc7022 *chip, int addr, u8 *buf, int len, int offset,
	bool field_checksum, int write_len, bool access_lock)
{
	int ret;
	u8 extend_write_data[MPC7022_EXTEND_FRAME_SIZE] = { 0 };

	if (is_chip_suspended_or_locked(chip))
		return -EINVAL;

	ret = mpc7022_block_check_conditions(chip, buf, len, offset, field_checksum, write_len);
	if (ret < 0)
		return ret;

	mutex_lock(&chip->block_access);
	ret = mpc7022_extend_write_frame(chip, addr, extend_write_data, write_len,
					 buf, len, offset, NULL, field_checksum, access_lock);
	if (ret < 0)
		chg_err("addr=0x%04x offset=%d buf=[%*ph] frame=[%*ph] direct write fail\n",
			addr, offset, len, buf, MPC7022_EXTEND_FRAME_SIZE, extend_write_data);
	else
		chg_info("addr=0x%04x offset=%d buf=[%*ph] write success\n",
			 addr, offset, len, buf);
	mutex_unlock(&chip->block_access);
	return ret;
}

static int mpc7022_extend_rmw_once(
	struct chip_mpc7022 *chip, int addr, u8 *buf, int len, int offset,
	bool field_checksum, u8 *extend_read_data, u8 *extend_write_data,
	bool access_lock, bool read_back, bool *read_back_fail, bool *already_match)
{
	int ret;
	int min_data_len;
	int valid_len;

	*read_back_fail = false;
	*already_match = false;
	min_data_len = offset + len + (int)field_checksum;
	ret = __mpc7022_read_block(chip, addr, extend_read_data, min_data_len, access_lock);
	if (ret < 0)
		return ret;

	valid_len = extend_read_data[MPC7022_EXTEND_LEN_OFF] -
		    MPC7022_EXTEND_ADDR_SIZE - MPC7022_EXTEND_META_SIZE;
	if (valid_len < min_data_len || valid_len > MPC7022_BLOCK_SIZE) {
		chg_err("addr=0x%04x invalid valid_len=%d min_data_len=%d\n",
			addr, valid_len, min_data_len);
		return -EINVAL;
	}

	if (!memcmp(&extend_read_data[MPC7022_EXTEND_DATA_OFF + offset], buf, len)) {
		chg_info("addr=0x%04x offset=%d buf=[%*ph] already match\n",
			 addr, offset, len, buf);
		*already_match = true;
		return 0;
	}

	ret = mpc7022_extend_write_frame(chip, addr, extend_write_data, valid_len,
					 buf, len, offset, extend_read_data, field_checksum,
					 access_lock);
	if (ret < 0)
		return ret;

	usleep_range(15000, 15000);
	ret = __mpc7022_read_back_check(chip, addr, extend_write_data, extend_read_data,
					valid_len, access_lock, read_back);
	if (ret < 0) {
		*read_back_fail = true;
		return ret;
	}

	return 0;
}

static int mpc7022_write_extend_rmw(
	struct chip_mpc7022 *chip, int addr, u8 *buf, int len, int offset,
	bool field_checksum, int block_size, bool access_lock, bool read_back)
{
	int ret;
	int try;
	bool read_back_fail;
	bool already_match;
	u8 extend_read_data[MPC7022_EXTEND_FRAME_SIZE] = { 0 };
	u8 extend_write_data[MPC7022_EXTEND_FRAME_SIZE] = { 0 };

	if (is_chip_suspended_or_locked(chip))
		return -EINVAL;

	ret = mpc7022_block_check_conditions(chip, buf, len, offset, field_checksum, block_size);
	if (ret < 0)
		return ret;

	mutex_lock(&chip->block_access);

	for (try = 0; try <= MPC7022_RMW_READBACK_RETRY_COUNT; try++) {
		read_back_fail = false;
		already_match = false;
		ret = mpc7022_extend_rmw_once(chip, addr, buf, len, offset, field_checksum,
					      extend_read_data, extend_write_data,
					      access_lock, read_back, &read_back_fail,
					      &already_match);
		if (ret >= 0)
			break;
		if (!read_back_fail)
			break;
		chg_err("addr=0x%04x offset=%d read_back fail, rmw retry once\n",
			 addr, offset);
		msleep(MPC7022_RMW_READBACK_RETRY_DELAY_MS);
	}

	if (ret < 0)
		chg_err("addr=0x%04x offset=%d buf=[%*ph] rmw write fail\n",
			addr, offset, len, buf);
	else if (!already_match)
		chg_info("addr=0x%04x offset=%d buf=[%*ph] rmw extend=[%*ph] write success\n",
			 addr, offset, len, buf, MPC7022_EXTEND_FRAME_SIZE, extend_write_data);

	mutex_unlock(&chip->block_access);
	return ret;
}

static int __mpc7022_read_back_check(
	struct chip_mpc7022 *chip, int addr, u8 *extend_write_data,
	u8 *extend_read_data, int block_size, bool access_lock, bool read_back)
{
	int ret;
	int try;
	int attempt = 0;

	if (!read_back)
		return 0;

	for (try = MPC7022_READBACK_CHECK_TRY_COUNT; try > 0; try--) {
		attempt++;
		usleep_range(1000, 1000);
		ret = __mpc7022_read_block(chip, addr, extend_read_data, block_size, access_lock);
		if (ret >= 0) {
			if (!memcmp(&extend_read_data[MPC7022_EXTEND_DATA_OFF],
				    &extend_write_data[MPC7022_EXTEND_DATA_OFF], block_size))
				return 0;

			mpc7022_extend_log_fail(addr, block_size, extend_read_data,
						EXTEND_READBACK_MISMATCH, attempt,
						MPC7022_READBACK_CHECK_TRY_COUNT);
			ret = -EINVAL;
		}

		if (try > 1)
			usleep_range(MPC7022_READBACK_CHECK_RETRY_DELAY_US,
				     MPC7022_READBACK_CHECK_RETRY_DELAY_US);
	}

	return ret;
}

static int mpc7022_write_block(
	struct chip_mpc7022 *chip, int addr, u8 *buf, int len, int offset,
	bool field_checksum, int block_size, bool access_lock, u8 wr_flags)
{
	if (is_chip_suspended_or_locked(chip))
		return -EINVAL;

	if (mpc7022_skip_i2c(chip))
		return 0;

	if (wr_flags & MPC7022_EXT_WR_DIRECT)
		return mpc7022_write_extend_direct(chip, addr, buf, len, offset,
						   field_checksum, block_size, access_lock);

	return mpc7022_write_extend_rmw(chip, addr, buf, len, offset, field_checksum,
					block_size, access_lock,
					!!(wr_flags & MPC7022_EXT_WR_READBACK));
}

static bool normal_range_judge(int max, int min, int data)
{
	if (data > max || data < min)
		return false;

	return true;
}

static int mpc7022_get_battery_cc(struct chip_mpc7022 *chip)
{
	int ret;
	int cc = 0;
	int retry = RETRY_CNT;

	if (!chip)
		return 0;

	if (mpc7022_use_pre_value(chip))
		return chip->cc_pre;

	do {
		ret = mpc7022_read_i2c(chip, chip->cmd_addr.reg_cc, &cc);
		if (ret) {
			dev_err(chip->dev, "error reading cc.\n");
			return chip->cc_pre;
		}
		if (normal_range_judge(CC_MAX, CC_MIN, cc))
			break;
		else
			usleep_range(10000, 10000);
		chg_err("cc abnormal, retry:%d, cc:%d\n", retry, cc);
	} while (retry-- > 0);

	if (retry < 0)
		return chip->cc_pre;

	chip->cc_pre = cc;
	return cc;
}

static int mpc7022_get_battery_fcc(struct chip_mpc7022 *chip)
{
	int ret;
	int fcc = 0;
	int retry = RETRY_CNT;

	if (!chip)
		return 0;

	if (mpc7022_use_pre_value(chip))
		return chip->fcc_pre;

	do {
		ret = mpc7022_read_i2c(chip, chip->cmd_addr.reg_fcc, &fcc);
		if (ret) {
			dev_err(chip->dev, "error reading fcc.\n");
			return chip->fcc_pre;
		}
		if (normal_range_judge(FCC_MAX, FCC_MIN, fcc))
			break;
		else
			usleep_range(10000, 10000);
		chg_err("fcc abnormal, retry:%d, fcc:%d\n", retry, fcc);
	} while (retry--> 0);

	if (retry < 0)
		return chip->fcc_pre;

	chip->fcc_pre = fcc;
	return fcc;
}

static int mpc7022_get_battery_soh(struct chip_mpc7022 *chip)
{
	int ret;
	int soh = 0;
	int retry = RETRY_CNT;

	if (!chip)
		return 0;

	if (mpc7022_use_pre_value(chip))
		return chip->soh_pre;

	do {
		ret = mpc7022_read_i2c(chip, chip->cmd_addr.reg_soh, &soh);
		if (ret) {
			dev_err(chip->dev, "error reading soh.\n");
			return chip->soh_pre;
		}
		if (normal_range_judge(SOH_MAX, SOH_MIN, soh))
			break;
		else
			usleep_range(10000, 10000);
		chg_err("soh abnormal, retry:%d, soh:%d\n", retry, soh);
	} while (retry-- > 0);

	if (retry < 0)
		return chip->soh_pre;

	chip->soh_pre = soh;
	return soh;
}

static int mpc7022_get_pre_batt_volt(
	struct chip_mpc7022 *chip, enum mpc7022_volt_type type)
{
	int volt = 0;

	switch (type) {
	case MPC7022_CELL_MAX_VOLT:
		volt = chip->batt_max_volt_pre;
		break;
	case MPC7022_CELL_MIN_VOLT:
		volt = chip->batt_min_volt_pre;
		break;
	case MPC7022_CELL_1_VOLT:
		volt = chip->batt_cell_1_volt_pre;
		break;
	case MPC7022_CELL_2_VOLT:
		volt = chip->batt_cell_2_volt_pre;
		break;
	default:
		break;
	}

	return volt;
}

static int mpc7022_update_pre_batt_volt(
	struct chip_mpc7022 *chip, enum mpc7022_volt_type type, int batt_cell_1_volt, int batt_cell_2_volt)
{
	int volt = 0;
	int batt_max_volt;
	int batt_min_volt;

	batt_max_volt = batt_cell_1_volt > batt_cell_2_volt ? batt_cell_1_volt : batt_cell_2_volt;
	batt_min_volt = batt_cell_1_volt > batt_cell_2_volt ? batt_cell_2_volt : batt_cell_1_volt;

	switch (type) {
	case MPC7022_CELL_MAX_VOLT:
		chip->batt_max_volt_pre = batt_max_volt;
		volt = batt_max_volt;
		break;
	case MPC7022_CELL_MIN_VOLT:
		chip->batt_min_volt_pre = batt_min_volt;
		volt = batt_min_volt;
		break;
	case MPC7022_CELL_1_VOLT:
		chip->batt_cell_1_volt_pre = batt_cell_1_volt;
		volt = batt_cell_1_volt;
		break;
	case MPC7022_CELL_2_VOLT:
		chip->batt_cell_2_volt_pre = batt_cell_2_volt;
		volt = batt_cell_2_volt;
		break;
	default:
		chg_err("volt type err\n");
		break;
	}

	return volt;
}

static int mpc7022_get_batt_volt(struct chip_mpc7022 *chip, enum mpc7022_volt_type type)
{
	int ret;
	int volt = 0;
	int batt_cell_1_volt = 0;
	int batt_cell_2_volt = 0;
	int retry = RETRY_CNT;
	struct mpc7022_mac_da_status1 da_status1;

	if (!chip)
		return 0;

	if (mpc7022_use_pre_value(chip)) {
		volt = mpc7022_get_pre_batt_volt(chip, type);
		return volt;
	}

	do {
		ret = mpc7022_read_block(chip, MPC7022_REG_DA_STATUS1,
			(u8 *)&da_status1, sizeof(da_status1), 0, false, true);
		if (ret) {
			dev_err(chip->dev, "error reading volt.\n");
			return mpc7022_get_pre_batt_volt(chip, type);
		}
		batt_cell_1_volt = da_status1.cell_voltage_1;
		batt_cell_2_volt = da_status1.cell_voltage_2;
		if (normal_range_judge(VOLT_MAX, VOLT_MIN, batt_cell_1_volt) &&
		    normal_range_judge(VOLT_MAX, VOLT_MIN, batt_cell_2_volt))
			break;
		else
			usleep_range(10000, 10000);
		chg_err("volt abnormal, retry:%d, volt:%d\n", retry, volt);
	} while (retry--);

	if (retry < 0)
		return mpc7022_get_pre_batt_volt(chip, type);

	volt = mpc7022_update_pre_batt_volt(chip, type, batt_cell_1_volt, batt_cell_2_volt);

	return volt;
}

static int mpc7022_handle_batt_temp_err(struct chip_mpc7022 *chip)
{
	chip->temp_err_count++;

	if (chip->temp_err_count > 1) { /* the second time still failed */
		chip->temp_err_count = 0;
		chip->temp_pre = -400 - ZERO_DEGREE_CELSIUS_IN_TENTH_KELVIN;
		return -400; /* default -40 c */
	}

	return chip->temp_pre + ZERO_DEGREE_CELSIUS_IN_TENTH_KELVIN;
}

static int mpc7022_get_battery_temperature(struct chip_mpc7022 *chip)
{
	int ret;
	int temp = 0;
	int retry = RETRY_CNT;

	if (mpc7022_use_pre_value(chip))
		return chip->temp_pre + ZERO_DEGREE_CELSIUS_IN_TENTH_KELVIN;

	do {
		ret = mpc7022_read_i2c(chip, chip->cmd_addr.reg_temp, &temp);
		if (ret) {
			dev_err(chip->dev, "error reading temp.\n");
			return mpc7022_handle_batt_temp_err(chip);
		}
		chip->temp_err_count = 0;
		if (normal_range_judge(TEMP_MAX, TEMP_MIN, temp))
			break;
		else
			usleep_range(10000, 10000);
		chg_err("temp abnormal, retry:%d, temp:%d\n", retry, (temp + ZERO_DEGREE_CELSIUS_IN_TENTH_KELVIN));
	} while (retry--);

	if (temp > TEMP_MAX)
		temp = chip->temp_pre;
	chip->temp_pre = temp;

	return temp + ZERO_DEGREE_CELSIUS_IN_TENTH_KELVIN;
}

static int mpc7022_get_batt_remaining_capacity(struct chip_mpc7022 *chip)
{
	int ret;
	int cap = 0;
	int retry = RETRY_CNT;

	if (!chip)
		return -1;

	if (mpc7022_use_pre_value(chip))
		return chip->rm_pre;

	do {
		ret = mpc7022_read_i2c(chip, chip->cmd_addr.reg_rm, &cap);
		if (ret) {
			dev_err(chip->dev, "error reading cap.\n");
			return chip->rm_pre;
		}
		if (normal_range_judge(FCC_MAX, 0, cap))
			break;
		else
			usleep_range(10000, 10000);
		chg_err("rm abnormal, retry:%d, cap:%d\n", retry, cap);
	} while (retry--);

	if (retry < 0)
		return chip->rm_pre;

	chip->rm_pre = cap;

	return cap;
}

static int mpc7022_get_pre_dod0(
	struct chip_mpc7022 *chip, enum mpc7022_dod_parameter_type type)
{
	int dod_parameters = 0;

	switch (type) {
	case MPC7022_CELL_1_DOD0:
		dod_parameters = chip->batt_cell_1_dod0_pre;
		break;
	case MPC7022_CELL_2_DOD0:
		dod_parameters = chip->batt_cell_2_dod0_pre;
		break;
	default:
		break;
	}

	return dod_parameters;
}

static int mpc7022_update_pre_dod0(
	struct chip_mpc7022 *chip, enum mpc7022_dod_parameter_type type,
	int batt_cell_1_dod0, int batt_cell_2_dod0)
{
	int dod_parameters = 0;

	switch (type) {
	case MPC7022_CELL_1_DOD0:
		chip->batt_cell_1_dod0_pre = batt_cell_1_dod0;
		dod_parameters = batt_cell_1_dod0;
		break;
	case MPC7022_CELL_2_DOD0:
		chip->batt_cell_2_dod0_pre = batt_cell_2_dod0;
		dod_parameters = batt_cell_2_dod0;
		break;
	default:
		chg_err("dod_parameters type err\n");
		break;
	}

	return dod_parameters;
}

static int mpc7022_get_dod0(
	struct chip_mpc7022 *chip, enum mpc7022_dod_parameter_type type)
{
	int ret;
	int dod_parameters;
	int batt_cell_1_dod0;
	int batt_cell_2_dod0;
	struct mpc7022_mac_qmax_block block = { 0 };

	if (!chip)
		return 0;

	if (mpc7022_use_pre_value(chip)) {
		dod_parameters = mpc7022_get_pre_dod0(chip, type);
		return dod_parameters;
	}

	ret = mpc7022_read_block(chip, MPC7022_REG_QMAX_BLOCK, (u8 *)&block, sizeof(block), 0, false, true);
	if (ret) {
		chg_err("error reading Qmax block\n");
		return mpc7022_get_pre_dod0(chip, type);
	}
	batt_cell_1_dod0 = block.cell1_absoc;
	batt_cell_2_dod0 = block.cell2_absoc;

	dod_parameters = mpc7022_update_pre_dod0(chip, type, batt_cell_1_dod0, batt_cell_2_dod0);

	return dod_parameters;
}

static int mpc7022_get_dod_passed_q(struct chip_mpc7022 *chip)
{
	int ret;
	struct mpc7022_mac_it_status2 it2 = { };

	if (!chip)
		return 0;

	if (mpc7022_use_pre_value(chip))
		return chip->batt_cell_dod_passed_q_pre;

	ret = mpc7022_read_block(chip, MPC7022_REG_IT_STATUS2, (u8 *)&it2, sizeof(it2), 0, false, true);
	if (ret) {
		chg_err("error reading dod_passed_q\n");
		return chip->batt_cell_dod_passed_q_pre;
	}

	chip->batt_cell_dod_passed_q_pre = it2.dod0_passed_q;

	return chip->batt_cell_dod_passed_q_pre;
}

static int mpc7022_get_pre_qmax_parameters(
	struct chip_mpc7022 *chip, enum mpc7022_qmax_parameter_type type)
{
	int qmax_parameters = 0;

	switch (type) {
	case MPC7022_CELL_1_QMAX:
		qmax_parameters = chip->batt_cell_1_qmax_pre;
		break;
	case MPC7022_CELL_2_QMAX:
		qmax_parameters = chip->batt_cell_2_qmax_pre;
		break;
	case MPC7022_CELL_QMAX_PASSED_Q:
		qmax_parameters = chip->batt_cell_qmax_passed_q_pre;
		break;
	default:
		break;
	}

	return qmax_parameters;
}

static int mpc7022_update_pre_qmax_parameters(
	struct chip_mpc7022 *chip, enum mpc7022_qmax_parameter_type type,
	int batt_cell_1_qmax, int batt_cell_2_qmax, int batt_cell_qmax_passed_q)
{
	int qmax_parameters = 0;

	switch (type) {
	case MPC7022_CELL_1_QMAX:
		chip->batt_cell_1_qmax_pre = batt_cell_1_qmax;
		qmax_parameters = batt_cell_1_qmax;
		break;
	case MPC7022_CELL_2_QMAX:
		chip->batt_cell_2_qmax_pre = batt_cell_2_qmax;
		qmax_parameters = batt_cell_2_qmax;
		break;
	case MPC7022_CELL_QMAX_PASSED_Q:
		chip->batt_cell_qmax_passed_q_pre = batt_cell_qmax_passed_q;
		qmax_parameters = batt_cell_qmax_passed_q;
		break;
	default:
		chg_err("qmax_parameters type err\n");
		break;
	}

	return qmax_parameters;
}

static int mpc7022_get_qmax_parameters(
	struct chip_mpc7022 *chip, enum mpc7022_qmax_parameter_type type)
{
	int ret;
	int qmax_parameters;
	int batt_cell_1_qmax;
	int batt_cell_2_qmax;
	int batt_cell_qmax_passed_q;
	int retry = RETRY_CNT;
	struct mpc7022_mac_it_status3 it3 = { 0 };

	if (!chip)
		return 0;

	if (mpc7022_use_pre_value(chip)) {
		qmax_parameters = mpc7022_get_pre_qmax_parameters(chip, type);
		return qmax_parameters;
	}

	do {
		ret = mpc7022_read_block(chip, MPC7022_REG_IT_STATUS3, (u8 *)&it3, sizeof(it3), 0, false, true);
		if (ret) {
			dev_err(chip->dev, "error reading qmax parameters\n");
			return mpc7022_get_pre_qmax_parameters(chip, type);
		}

		batt_cell_1_qmax = it3.qmax_1;
		batt_cell_2_qmax = it3.qmax_2;
		batt_cell_qmax_passed_q = it3.qmax_passed_q;

		if (normal_range_judge(QMAX_MAX, QMAX_MIN, batt_cell_1_qmax) &&
		    normal_range_judge(QMAX_MAX, QMAX_MIN, batt_cell_2_qmax))
			break;
		else
			usleep_range(10000, 10000);
		chg_err("qmax abnormal, retry:%d, qmax:%d, %d\n", retry, batt_cell_1_qmax, batt_cell_2_qmax);
	} while (retry--);

	if (retry < 0)
		return mpc7022_get_pre_qmax_parameters(chip, type);

	qmax_parameters = mpc7022_update_pre_qmax_parameters(
		chip, type, batt_cell_1_qmax, batt_cell_2_qmax, batt_cell_qmax_passed_q);

	return qmax_parameters;
}

static int mpc7022_get_battery_soc(struct chip_mpc7022 *chip)
{
	int ret;
	int soc = 0;
	int retry = RETRY_CNT;

	if (!chip)
		return 50;

	if (mpc7022_use_pre_value(chip))
		return chip->soc_pre;

	do {
		ret = mpc7022_read_i2c(chip, chip->cmd_addr.reg_soc, &soc);
		if (ret) {
			dev_err(chip->dev, "error reading soc.\n");
			return chip->soc_pre;
		}
		if (normal_range_judge(SOC_MAX, SOC_MIN, soc))
			break;
		else
			usleep_range(10000, 10000);
		chg_err("soc abnormal, retry:%d, soc:%d\n", retry, soc);
	} while (retry-- > 0);

	if (retry < 0)
		return chip->soc_pre;

	chip->soc_pre = soc;
	return soc;
}

static int mpc7022_get_battery_soc_centi(struct chip_mpc7022 *chip)
{
	int ret;
	int soc_centi = 0;
	int retry = RETRY_CNT;

	if (mpc7022_use_pre_value(chip))
		return chip->soc_centi_pre;

	do {
		ret = mpc7022_read_i2c(chip, chip->cmd_addr.reg_soc_centi, &soc_centi);
		if (ret) {
			dev_err(chip->dev, "error reading soc_centi.\n");
			return chip->soc_centi_pre;
		}
		if (normal_range_judge(SOC_CENTI_MAX, SOC_CENTI_MIN, soc_centi))
			break;
		else
			usleep_range(10000, 10000);
		chg_err("soc_centi abnormal, retry:%d, soc_centi:%d\n", retry, soc_centi);
	} while (retry-- > 0);

	if (retry < 0)
		return chip->soc_centi_pre;

	chip->soc_centi_pre = soc_centi;
	return soc_centi;
}

static int mpc7022_get_real_current(struct chip_mpc7022 *chip)
{
	int ret;
	int curr = 0;
	int retry = RETRY_CNT;

	if (!chip)
		return 0;

	if (mpc7022_use_pre_value(chip))
		return chip->current_pre;

	do {
		ret = mpc7022_read_i2c(chip, chip->cmd_addr.reg_ti, &curr);
		if (ret) {
			dev_err(chip->dev, "error reading current.\n");
			return chip->current_pre;
		}

		if (curr & 0x8000)
			curr = ((~(curr - 1)) & 0xFFFF);
		else
			curr = -curr;

		if (normal_range_judge(CURR_MAX, CURR_MIN, curr))
			break;
		else
			usleep_range(10000, 10000);
		chg_err("current abnormal, retry:%d, current:%d\n", retry, curr);
	} while (retry-- > 0);

	if (retry < 0)
		return chip->current_pre;

	chip->current_pre = curr;
	return curr;
}

static bool mpc7022_get_uefi_hmac_info(struct mpc7022_hmac_result *ap_result)
{
	size_t smem_size;
	void *smem_addr;
	struct mpc7022_hmac_mapping *smem_data;
	int len = ARRAY_SIZE(ap_result->msg);
	u8 *ap_temp = ap_result->msg;

	smem_addr = qcom_smem_get(QCOM_SMEM_HOST_ANY,
				SMEM_RESERVED_BOOT_INFO_FOR_APPS, &smem_size);
	if (IS_ERR(smem_addr)) {
		chg_err("unable to acquire smem SMEM_RESERVED_BOOT_INFO_FOR_APPS entry\n");
		return false;
	}

	smem_data = (struct mpc7022_hmac_mapping *)smem_addr;
	if (smem_data == ERR_PTR(-EPROBE_DEFER)) {
		chg_err("fail to get smem_data\n");
		return false;
	}

	memmove(ap_result, &smem_data->sha256_rst_k0, sizeof(struct mpc7022_hmac_result));

	chg_info("ap_random =[%*ph]\n", len, ap_temp);

	return true;
}

static bool mpc7022_get_bootloader_hmac_info(
	struct mpc7022_hmac_result *ap_result)
{
	int ret;

	ret = mpc7022_get_uefi_hmac_info(ap_result);

	return ret;
}

static bool mpc7022_get_ic_hmac_info(struct chip_mpc7022 *chip,
	struct mpc7022_hmac_result *ap_result, struct mpc7022_hmac_result *ic_result)
{
	int count = MPC7022_I2C_TRY_COUNT;
	int ret;
	u8 extend_write[MPC7022_EXTEND_FRAME_SIZE] = { 0 };
	u8 extend_read[MPC7022_EXTEND_FRAME_SIZE] = { 0 };
	int len = ARRAY_SIZE(ap_result->msg);

	mutex_lock(&chip->extended_cmd_access);
	ret = mpc7022_extend_write_frame(chip, MPC7022_REG_HMAC_CTRL, extend_write, len,
					 ap_result->msg, len, 0, NULL, false, false);
	if (ret < 0)
		goto err;

	msleep(5);

	do {
		msleep(20);
		ret = mpc7022_i2c_txsubcmd(chip, MPC7022_DATA_FLASH_BLOCK, MPC7022_REG_HMAC_CTRL);
		if (!ret) {
			usleep_range(1000, 1000);
			ret = mpc7022_read_i2c_block(chip, MPC7022_DATA_FLASH_BLOCK,
						     MPC7022_EXTEND_FRAME_SIZE, extend_read);
		}
	} while (ret < 0 && count-- > 0);

	if (ret < 0)
		goto err;

	memmove(ic_result->rcv_msg, &extend_read[MPC7022_EXTEND_DATA_OFF], len);

	mutex_unlock(&chip->extended_cmd_access);
	return true;

err:
	chg_err("fail\n");
	mutex_unlock(&chip->extended_cmd_access);
	return false;
}

static bool mpc7022_hmac_result_check(
	struct mpc7022_hmac_result *ap_result, struct mpc7022_hmac_result *ic_result)
{
	int len = ARRAY_SIZE(ap_result->rcv_msg);
	u8 *ap_temp = ap_result->rcv_msg;
	u8 *ic_temp = ic_result->rcv_msg;

	chg_info("ap_encode   =[%*ph]\n", len, ap_temp);
	chg_info("gauge_encode=[%*ph]\n", len, ic_temp);

	if (memcmp(ap_temp, ic_temp, len)) {
		chg_err("gauge hmac compare failed\n");
		return false;
	}

	chg_info("gauge hmac succeed\n");

	return true;
}

static bool mpc7022_hmac_interaction(struct chip_mpc7022 *chip)
{
	bool ret;
	struct mpc7022_hmac_result hmac_ap_result = {0};
	struct mpc7022_hmac_result hmac_ic_result = {0};

	ret = mpc7022_get_bootloader_hmac_info(&hmac_ap_result);
	if (!ret) {
		chg_err("get bootloader hmac info failed\n");
		return ret;
	}

	ret = mpc7022_get_ic_hmac_info(chip, &hmac_ap_result, &hmac_ic_result);
	if (!ret) {
		chg_err("get ic hmac info failed\n");
		return ret;
	}

	ret = mpc7022_hmac_result_check(&hmac_ap_result, &hmac_ic_result);

	return ret;
}

static bool mpc7022_get_battery_hmac(struct chip_mpc7022 *chip)
{
	int ret = false;

	if (!chip)
		return true;

	if (mpc7022_skip_i2c(chip))
		return true;

	ret = mpc7022_hmac_interaction(chip);

	return ret;
}

static bool mpc7022_get_battery_authenticate(struct chip_mpc7022 *chip)
{
	if (!chip)
		return true;

	if (mpc7022_skip_i2c(chip))
		return true;

	if (!chip->temp_pre || chip->get_temp < GET_BATTERY_AUTH_RETRY_COUNT) {
		chip->get_temp++;
		mpc7022_get_battery_temperature(chip);
		msleep(10);
		mpc7022_get_battery_temperature(chip);
	}

	if (chip->temp_pre ==TEMP_MIN)
		return false;
	else
		return true;
}

static int mpc7022_get_sealed_status(struct chip_mpc7022 *chip, bool *sealed)
{
	int ret;
	struct mpc7022_mac_operation_status opst = { 0 };

	ret = mpc7022_read_block(chip, MPC7022_REG_OPERATION_STATUS, (u8 *)&opst, sizeof(opst), 0, false, true);
	if (ret < 0)
		return ret;

	*sealed = (opst.sec == MPC7022_MODE_SEALED);
	chg_info("operation status sec=%u is %s\n", opst.sec,
		 *sealed ? "sealed" : "unsealed");

	return 0;
}

static bool __mpc7022_set_sealed_status(struct chip_mpc7022 *chip, bool sealed)
{
	int i;
	int ret;
	bool ic_sealed = false;

	ret = mpc7022_get_sealed_status(chip, &ic_sealed);
	if (!ret && (ic_sealed == sealed)) {
		chg_info("sealed status not need set, return\n");
		return true;
	}

	mutex_lock(&chip->extended_cmd_access);
	if (sealed) {
		ret = mpc7022_i2c_txsubcmd(chip, MPC7022_DATA_FLASH_BLOCK, MPC7022_SEALED_SUBCMD);
	} else {
		mutex_lock(&chip->chip_mutex);
		ret = __mpc7022_i2c_txsubcmd(chip, MPC7022_DATA_FLASH_BLOCK,
					     MPC7022_UNSEALED_SUBCMD1);
		usleep_range(10000, 10000);
		ret |= __mpc7022_i2c_txsubcmd(chip, MPC7022_DATA_FLASH_BLOCK,
					      MPC7022_UNSEALED_SUBCMD2);
		mutex_unlock(&chip->chip_mutex);
	}
	mutex_unlock(&chip->extended_cmd_access);
	usleep_range(100000, 100000);

	if (ret) {
		chg_err("sealed status set err, return\n");
		return false;
	}

	for (i = 0; i < SEAL_POLLING_RETRY_LIMIT; i++) {
		ret = mpc7022_get_sealed_status(chip, &ic_sealed);
		if (!ret && (ic_sealed == sealed)) {
			chg_info("sealed status set success\n");
			return true;
		}
		usleep_range(10000, 10000);
	}

	chg_err("sealed status set timeout\n");
	return false;
}

static bool mpc7022_set_sealed_status(struct chip_mpc7022 *chip, bool sealed)
{
	bool ok;

	mutex_lock(&chip->seal_lock);
	ok = __mpc7022_set_sealed_status(chip, sealed);
	mutex_unlock(&chip->seal_lock);

	return ok;
}

static int mpc7022_unseal_vote_cb(struct votable *votable, void *data,
				  int effective_result, const char *client, bool step)
{
	struct chip_mpc7022 *chip = data;
	bool want_sealed = !effective_result;
	bool ok;

	if (!chip)
		return -EINVAL;

	chg_info("unseal vote cb client=%s effective_result=%d want_sealed=%d\n",
		 client ? client : "none", effective_result, want_sealed);

	ok = mpc7022_set_sealed_status(chip, want_sealed);
	if (!ok)
		chg_err("sealed status vote failed, client=%s want_sealed=%d\n",
			client ? client : "none", want_sealed);

	return ok ? 0 : -EINVAL;
}

static int mpc7022_ensure_unsealed(struct chip_mpc7022 *chip)
{
	bool sealed;
	int ret;

	if (!chip->unseal_votable)
		return -ENODEV;

	if (!get_effective_result(chip->unseal_votable))
		return 0;

	mutex_lock(&chip->seal_lock);
	ret = mpc7022_get_sealed_status(chip, &sealed);
	if (ret < 0) {
		mutex_unlock(&chip->seal_lock);
		return ret;
	}

	if (!sealed) {
		mutex_unlock(&chip->seal_lock);
		return 0;
	}

	chg_info("ic auto sealed while unseal vote active, re-unseal\n");
	if (!__mpc7022_set_sealed_status(chip, false)) {
		mutex_unlock(&chip->seal_lock);
		return -EINVAL;
	}
	mutex_unlock(&chip->seal_lock);

	return 0;
}

static int mpc7022_unseal_votable_init(struct chip_mpc7022 *chip, int ic_index)
{
	char name[32];
	int ret;

	scnprintf(name, sizeof(name), "MPC7022_UNSEAL_%d", ic_index);
	chip->unseal_votable = create_votable(name, VOTE_SET_ANY,
					      mpc7022_unseal_vote_cb, chip);
	if (IS_ERR(chip->unseal_votable)) {
		ret = PTR_ERR(chip->unseal_votable);
		chip->unseal_votable = NULL;
		chg_err("create unseal_votable error, rc=%d\n", ret);
		return ret;
	}

	return 0;
}

static void mpc7022_unseal_votable_destroy(struct chip_mpc7022 *chip)
{
	if (chip->unseal_votable) {
		destroy_votable(chip->unseal_votable);
		chip->unseal_votable = NULL;
	}
}

static int mpc7022_reg_cfg_read_block(void *ctx, u16 addr, u8 *buf, u8 len, u8 offset)
{
	struct chip_mpc7022 *chip = ctx;

	return mpc7022_read_block(chip, addr, buf, len, offset, false, true);
}

static int mpc7022_reg_cfg_write_block(void *ctx, u16 addr, u8 *buf, u8 len,
				       u8 offset, bool direct)
{
	struct chip_mpc7022 *chip = ctx;
	u8 wr_flags = direct ? MPC7022_EXT_WR_DIRECT : MPC7022_EXT_WR_READBACK;

	return mpc7022_write_block(chip, addr, buf, len, offset, false,
				   offset + len, true, wr_flags);
}

static int mpc7022_reg_cfg_tx_subcmd(void *ctx, u8 cmd, u16 subcmd)
{
	struct chip_mpc7022 *chip = ctx;
	int rc;

	mutex_lock(&chip->extended_cmd_access);
	rc = mpc7022_i2c_txsubcmd(chip, cmd, subcmd);
	mutex_unlock(&chip->extended_cmd_access);

	return rc;
}

static int mpc7022_reg_cfg_unseal_get(void *ctx, const char *voter)
{
	struct chip_mpc7022 *chip = ctx;

	return vote(chip->unseal_votable, voter, true, 0, false);
}

static void mpc7022_reg_cfg_unseal_put(void *ctx, const char *voter)
{
	struct chip_mpc7022 *chip = ctx;

	vote(chip->unseal_votable, voter, false, 0, false);
}

static int mpc7022_reg_cfg_ensure_unsealed(void *ctx)
{
	return mpc7022_ensure_unsealed(ctx);
}

static bool mpc7022_reg_cfg_check_fw_version(void *ctx,
			const u8 min_fw[OPLUS_GAUGE_REG_CFG_MIN_FW_LEN]);

static const struct oplus_gauge_reg_cfg_ops mpc7022_reg_cfg_ops = {
	.read_block = mpc7022_reg_cfg_read_block,
	.write_block = mpc7022_reg_cfg_write_block,
	.tx_subcmd = mpc7022_reg_cfg_tx_subcmd,
	.unseal_get = mpc7022_reg_cfg_unseal_get,
	.unseal_put = mpc7022_reg_cfg_unseal_put,
	.ensure_unsealed = mpc7022_reg_cfg_ensure_unsealed,
	.check_fw_version = mpc7022_reg_cfg_check_fw_version,
};

static void mpc7022_set_cmd_addr(struct chip_mpc7022 *chip)
{
	chip->cmd_addr.reg_temp = MPC7022_REG_TEMP;
	chip->cmd_addr.reg_volt = MPC7022_REG_VOLT;
	chip->cmd_addr.reg_flags = MPC7022_REG_FLAGS;
	chip->cmd_addr.reg_ti = MPC7022_REG_TI;
	chip->cmd_addr.reg_rm = MPC7022_REG_RM;
	chip->cmd_addr.reg_fcc = MPC7022_REG_FCC;
	chip->cmd_addr.reg_ai = MPC7022_REG_AI;
	chip->cmd_addr.reg_soc = MPC7022_REG_SOC;
	chip->cmd_addr.reg_soh = MPC7022_REG_SOH;
	chip->cmd_addr.reg_cc = MPC7022_REG_CC;
	chip->cmd_addr.reg_soc_centi = MPC7022_REG_SOC_CENTI;
}

static int mpc7022_get_fw_version(struct chip_mpc7022 *chip)
{
	int ret;

	if (mpc7022_use_pre_value(chip))
		return 0;

	if (chip->fw_version.major)
		return 0;

	ret = mpc7022_read_block(chip, MPC7022_REG_FIRMWARE_VERSION, (u8 *)&chip->fw_version,
		sizeof(chip->fw_version), 0, false, true);
	if (ret < 0 || !chip->fw_version.major) {
		chg_err("read fw version failed\n");
		return -EINVAL;
	}

	return 0;
}

static bool mpc7022_check_fw_version(struct chip_mpc7022 *chip, const struct mpc7022_mac_firmware_version *min_version)
{
	if (!chip->fw_version.major) {
		if (mpc7022_get_fw_version(chip) < 0)
			return false;
	}

	return memcmp(&chip->fw_version, min_version, sizeof(struct mpc7022_mac_firmware_version)) >= 0;
}

static bool mpc7022_match_fw_version(struct chip_mpc7022 *chip,
	const struct mpc7022_mac_firmware_version *min_fw,
	const struct mpc7022_mac_firmware_version *max_fw)
{
	if (!chip->fw_version.major) {
		if (mpc7022_get_fw_version(chip) < 0)
			return false;
	}

	if (min_fw && memcmp(&chip->fw_version, min_fw, sizeof(struct mpc7022_mac_firmware_version)) < 0)
		return false;
	if (max_fw && memcmp(&chip->fw_version, max_fw, sizeof(struct mpc7022_mac_firmware_version)) > 0)
		return false;

	return true;
}

static int mpc7022_reg_map_read_sbs(void *ctx, u8 cmd, s32 *raw)
{
	struct chip_mpc7022 *chip = ctx;
	int val;
	int ret;

	if (!raw)
		return -EINVAL;

	ret = mpc7022_read_i2c(chip, cmd, &val);
	if (ret < 0)
		return ret;

	*raw = val;
	return 0;
}

static int mpc7022_reg_map_read_block(void *ctx, u16 addr, u8 *buf, u16 len)
{
	struct chip_mpc7022 *chip = ctx;

	return mpc7022_read_block(chip, addr, buf, len, 0, false, true);
}

static bool mpc7022_reg_map_match_fw(void *ctx, const void *min_fw, const void *max_fw)
{
	return mpc7022_match_fw_version(ctx,
		(const struct mpc7022_mac_firmware_version *)min_fw,
		(const struct mpc7022_mac_firmware_version *)max_fw);
}

static const struct oplus_gauge_reg_map_ops mpc7022_reg_map_ops = {
	.read_sbs = mpc7022_reg_map_read_sbs,
	.read_block = mpc7022_reg_map_read_block,
	.match_fw = mpc7022_reg_map_match_fw,
};

static int mpc7022_regs_fetch(struct chip_mpc7022 *chip,
			      const struct mpc7022_reg_slice_table *tbl,
			      struct mpc7022_regs *regs)
{
	if (!chip || !tbl || !regs)
		return -EINVAL;

	return oplus_gauge_reg_map_refresh_slices(&chip->reg_map, regs, sizeof(*regs),
		tbl->slices, tbl->cnt, mpc7022_reg_map_match_fw, chip);
}

static int mpc7022_regs_dump(struct chip_mpc7022 *chip,
			     const struct mpc7022_reg_slice_table *tbl,
			     u8 *info, int len)
{
	struct mpc7022_regs regs;
	int ret;

	ret = mpc7022_regs_fetch(chip, tbl, &regs);
	if (ret < 0)
		return ret;

	return oplus_gauge_reg_dump_append_slices(&regs, sizeof(regs), tbl->slices,
		tbl->cnt, mpc7022_reg_map_match_fw, chip, info, len, 0);
}

static bool mpc7022_reg_cfg_check_fw_version(void *ctx,
			const u8 min_fw[OPLUS_GAUGE_REG_CFG_MIN_FW_LEN])
{
	return mpc7022_check_fw_version((struct chip_mpc7022 *)ctx,
		(const struct mpc7022_mac_firmware_version *)min_fw);
}

static bool mpc7022_in_range(int val, int min, int max)
{
	return val >= min && val <= max;
}

static int mpc7022_get_vct(struct chip_mpc7022 *chip, int *vct)
{
	struct mpc7022_mac_chg_delta_v delta_v = { 0 };
	int ret;
	int val;

	if (!vct)
		return -EINVAL;

	if (!mpc7022_check_fw_version(chip, MPC7022_FW_1_0_2_P0t3)) {
		chg_err("vct not support, fw below P0t3\n");
		return -EOPNOTSUPP;
	}

	if (is_chip_suspended_or_locked(chip))
		return -EINVAL;

	ret = mpc7022_read_block(chip, MPC7022_REG_CHG_DELTA_V, (u8 *)&delta_v, sizeof(delta_v), 0, false, true);
	if (ret < 0)
		return ret;

	val = delta_v.delta_v_mv;
	if (!mpc7022_in_range(val, MPC7022_CHG_DELTA_V_MIN, MPC7022_CHG_DELTA_V_MAX)) {
		chg_err("vct out of range val=%d\n", val);
		return -EINVAL;
	}

	*vct = val;

	return 0;
}

static int mpc7022_set_vct(struct chip_mpc7022 *chip, int vct)
{
	struct mpc7022_mac_chg_delta_v delta_v = { 0 };
	int ret;

	if (!mpc7022_check_fw_version(chip, MPC7022_FW_1_0_2_P0t3)) {
		chg_err("vct not support, fw below P0t3\n");
		return -EOPNOTSUPP;
	}

	if (!mpc7022_in_range(vct, MPC7022_CHG_DELTA_V_MIN, MPC7022_CHG_DELTA_V_MAX)) {
		chg_err("vct invalid val=%d\n", vct);
		return -EINVAL;
	}

	if (is_chip_suspended_or_locked(chip))
		return -EINVAL;

	delta_v.delta_v_mv = (u16)vct;

	ret = mpc7022_write_block(chip, MPC7022_REG_CHG_DELTA_V, (u8 *)&delta_v, sizeof(delta_v),
		0, false, sizeof(delta_v), true, MPC7022_EXT_WR_READBACK);
	if (ret < 0) {
		chg_err("set vct failed val=%d ret=%d\n", vct, ret);
		return ret;
	}

	chg_info("set vct=%d success\n", vct);

	return 0;
}

static int mpc7022_get_device_type(struct chip_mpc7022 *chip, int *device_type)
{
	int ret;
	struct mpc7022_mac_device_type dev_type = { 0 };

	ret = mpc7022_read_block(chip, MPC7022_REG_DEVICE_TYPE, (u8 *)&dev_type, sizeof(dev_type), 0, false, true);
	if (ret < 0)
		return ret;

	*device_type = dev_type.type;

	return 0;
}

static void mpc7022_hw_config(struct chip_mpc7022 *chip)
{
	int device_type = 0;

	mpc7022_set_cmd_addr(chip);
	mpc7022_get_device_type(chip, &device_type);

	chg_info("device type is 0x%02x\n", device_type);
}

static int mpc7022_parse_dt(struct chip_mpc7022 *chip)
{
	int rc = 0;
	u32 val;
	struct device_node *node = chip->dev->of_node;

	rc = of_property_read_u32(node, "oplus,ic_type", &val);
	if (rc < 0) {
		chg_err("can't get ic type, rc=%d\n", rc);
		return rc;
	}
	chip->ic_type = val;

	rc = of_property_read_u32(node, "oplus,ic_index", &chip->ic_index);
	if (rc < 0) {
		chg_err("can't get ic index, rc=%d\n", rc);
		return rc;
	}

	rc = of_property_read_u32(node, "oplus,batt_num", &chip->batt_num);
	if (rc < 0) {
		chg_err("can't get oplus,batt_num, rc=%d\n", rc);
		chip->batt_num = 2;
	}

	rc = of_property_read_u32(node, "qcom,gauge_num", &chip->gauge_num);
	if (rc) {
		chip->gauge_num = 0;
	}

	chip->i2c_rst_ext = of_property_read_bool(node, "oplus,i2c_rst_ext");

	rc = of_property_read_u32(node, "oplus,cis_curr_thr", &chip->cis_curr_thr);
	if (rc < 0)
		chip->cis_curr_thr = MPC7022_DEFAULT_CIS_CURR_THR;

	rc = of_property_read_u32(node, "oplus,balance-mode", &val);
	chip->balance.mode_init = MPC7022_BAL_MODE_INIT_NONE;
	if (!rc) {
		chip->balance.mode_init = val & MPC7022_BAL_MODE_MASK;
		chg_info("init balance mode=0x%x\n", chip->balance.mode_init);
	}

	return 0;
}

static int mpc7022_set_term_volt(struct chip_mpc7022 *chip, int volt_mv)
{
	int ret;
	struct mpc7022_mac_terminal_voltage term_volt = { 0 };
	struct mpc7022_mac_store_data store_data = { 0 };

	if (is_chip_suspended_or_locked(chip))
		return -EINVAL;

	term_volt.terminal_voltage = (u16)volt_mv;
	store_data.deep_term_volt = (u16)volt_mv;

	ret = mpc7022_write_block(chip, MPC7022_REG_TERMINAL_VOLTAGE, (u8 *)&term_volt, sizeof(term_volt),
		0, false, sizeof(term_volt), true, MPC7022_EXT_WR_READBACK);
	if (ret < 0)
		return ret;

	ret = mpc7022_write_block(chip, MPC7022_REG_STORE_DATA, (u8 *)&store_data.deep_term_volt,
		sizeof(store_data.deep_term_volt),
		offsetof(struct mpc7022_mac_store_data, deep_term_volt), true,
		MPC7022_BLOCK_SIZE, true, MPC7022_EXT_WR_READBACK);
	if (ret < 0)
		return ret;

	return 0;
}

static int mpc7022_get_deep_term_volt(struct chip_mpc7022 *chip, int *volt)
{
	int ret = -EINVAL;
	struct mpc7022_mac_store_data store_data = { 0 };

	if (mpc7022_use_pre_value(chip)) {
		*volt = chip->deep_term_volt_pre;
		return ret;
	}

	ret = mpc7022_read_block(chip, MPC7022_REG_STORE_DATA, (u8 *)&store_data, sizeof(store_data), 0, false, true);
	if (ret < 0) {
		*volt = chip->deep_term_volt_pre;
		return ret;
	}

	*volt = store_data.deep_term_volt;
	chip->deep_term_volt_pre = *volt;

	return ret;
}

static int mpc7022_get_deep_count(struct chip_mpc7022 *chip)
{
	int ret;
	int count;
	struct mpc7022_mac_store_data store_data = { 0 };

	if (mpc7022_use_pre_value(chip))
		return chip->deep_count_pre;

	ret = mpc7022_read_block(chip, MPC7022_REG_STORE_DATA, (u8 *)&store_data, sizeof(store_data), 0, false, true);
	if (ret < 0)
		return chip->deep_count_pre;

	count = store_data.deep_count;
	chip->deep_count_pre = count;

	return count;
}

static int mpc7022_set_deep_count(struct chip_mpc7022 *chip, int count)
{
	int ret;
	struct mpc7022_mac_store_data store_data = { 0 };

	if (is_chip_suspended_or_locked(chip))
		return -EINVAL;

	store_data.deep_count = (u16)count;

	ret = mpc7022_write_block(chip, MPC7022_REG_STORE_DATA, (u8 *)&store_data.deep_count,
		sizeof(store_data.deep_count), offsetof(struct mpc7022_mac_store_data, deep_count), true,
		MPC7022_BLOCK_SIZE, true, MPC7022_EXT_WR_READBACK);
	if (ret < 0)
		return ret;

	return 0;
}

static int mpc7022_set_deep_last_cc(struct chip_mpc7022 *chip, int cc)
{
	int ret;
	struct mpc7022_mac_store_data store_data = { 0 };

	if (is_chip_suspended_or_locked(chip))
		return -EINVAL;

	store_data.deep_last_cc = (u16)cc;

	ret = mpc7022_write_block(chip, MPC7022_REG_STORE_DATA, (u8 *)&store_data.deep_last_cc,
		sizeof(store_data.deep_last_cc), offsetof(struct mpc7022_mac_store_data, deep_last_cc), true,
		MPC7022_BLOCK_SIZE, true, MPC7022_EXT_WR_READBACK);
	if (ret < 0)
		return ret;

	return 0;
}

static int mpc7022_get_deep_last_cc(struct chip_mpc7022 *chip)
{
	int ret;
	int cc;
	struct mpc7022_mac_store_data store_data = { 0 };

	if (mpc7022_use_pre_value(chip))
		return chip->deep_last_cc_pre;

	ret = mpc7022_read_block(chip, MPC7022_REG_STORE_DATA, (u8 *)&store_data, sizeof(store_data), 0, false, true);
	if (ret < 0)
		return chip->deep_last_cc_pre;

	cc = store_data.deep_last_cc;
	chip->deep_last_cc_pre = cc;

	return cc;
}

static int oplus_mpc7022_get_deep_count(
	struct oplus_chg_ic_dev *ic_dev, int *count)
{
	struct chip_mpc7022 *chip;

	if (ic_dev == NULL || count == NULL) {
		chg_err("oplus_chg_ic_dev or count is NULL\n");
		return -ENODEV;
	}

	chip = oplus_chg_ic_get_drvdata(ic_dev);
	*count = mpc7022_get_deep_count(chip);

	return 0;
}

static int oplus_mpc7022_set_deep_count(
	struct oplus_chg_ic_dev *ic_dev, int count)
{
	struct chip_mpc7022 *chip;

	if (ic_dev == NULL) {
		chg_err("oplus_chg_ic_dev is NULL\n");
		return -ENODEV;
	}

	chip = oplus_chg_ic_get_drvdata(ic_dev);
	mpc7022_set_deep_count(chip, count);

	return 0;
}

static int oplus_mpc7022_set_deep_term_volt(
	struct oplus_chg_ic_dev *ic_dev, int volt_mv)
{
	struct chip_mpc7022 *chip;

	if (ic_dev == NULL) {
		chg_err("oplus_chg_ic_dev is NULL\n");
		return -ENODEV;
	}

	chip = oplus_chg_ic_get_drvdata(ic_dev);
	mpc7022_set_term_volt(chip, volt_mv);

	return 0;
}

static int oplus_mpc7022_get_deep_term_volt(
	struct oplus_chg_ic_dev *ic_dev, int *volt)
{
	int ret;
	struct chip_mpc7022 *chip;

	if (ic_dev == NULL || volt == NULL) {
		chg_err("oplus_chg_ic_dev is NULL\n");
		return -ENODEV;
	}

	chip = oplus_chg_ic_get_drvdata(ic_dev);
	ret = mpc7022_get_deep_term_volt(chip, volt);

	return ret;
}

static int oplus_mpc7022_set_deep_last_cc(
	struct oplus_chg_ic_dev *ic_dev, int cc)
{
	struct chip_mpc7022 *chip;

	if (ic_dev == NULL) {
		chg_err("oplus_chg_ic_dev is NULL\n");
		return -ENODEV;
	}

	chip = oplus_chg_ic_get_drvdata(ic_dev);
	mpc7022_set_deep_last_cc(chip, cc);

	return 0;
}

static int oplus_mpc7022_get_deep_last_cc(
	struct oplus_chg_ic_dev *ic_dev, int *cc)
{
	struct chip_mpc7022 *chip;

	if (ic_dev == NULL || cc == NULL) {
		chg_err("oplus_chg_ic_dev is NULL\n");
		return -ENODEV;
	}

	chip = oplus_chg_ic_get_drvdata(ic_dev);
	*cc = mpc7022_get_deep_last_cc(chip);

	return 0;
}

static int oplus_mpc7022_get_reg_info(
	struct oplus_chg_ic_dev *ic_dev, u8 *info, int len)
{
	struct chip_mpc7022 *chip;

	if (ic_dev == NULL || !info) {
		chg_err("oplus_chg_ic_dev or info is NULL\n");
		return -ENODEV;
	}

	chip = oplus_chg_ic_get_drvdata(ic_dev);
	if (is_chip_suspended_or_locked(chip))
		return -EINVAL;

	return mpc7022_regs_dump(chip, mpc7022_reg_info_slice_table(), info, len);
}

static void mpc7022_update_dod_qmax_time(struct chip_mpc7022 *chip, const int *check_args)
{
	if (check_args[0] != chip->calib_check_args_pre[0] || check_args[3] != chip->calib_check_args_pre[3])
		chip->dod_time = 1; /* init as one day */
	else
		chip->dod_time++;

	if (check_args[1] != chip->calib_check_args_pre[1] || check_args[4] != chip->calib_check_args_pre[4])
		chip->qmax_time = 1; /* init as one day */
	else
		chip->qmax_time++;
}

static int mpc7022_get_calib_time(
	struct chip_mpc7022 *chip, int *dod_calib_time, int *qmax_calib_time)
{
	int i;
	int ret;
	u8 buf[MPC7022_BLOCK_SIZE] = {0};
	int check_args[CALIB_TIME_CHECK_ARGS] = {0};
	struct mpc7022_block_access extend[] = {
		{ MPC7022_REG_IT_STATUS2, 14 },
		{ MPC7022_REG_IT_STATUS3, 8 },
	};

	for (i = 0; i < ARRAY_SIZE(extend); i++) {
		ret = mpc7022_read_block(chip, extend[i].addr, buf, extend[i].len, 0, false, true);
		if (ret < 0)
			return ret;

		if (extend[i].addr == MPC7022_REG_IT_STATUS2) {
			check_args[0] = (buf[11] << 0x08) | buf[10];
			check_args[3] = (buf[13] << 0x08) | buf[12];
		} else {
			check_args[1] = (buf[1] << 0x08) | buf[0];
			check_args[2] = (buf[5] << 0x08) | buf[4];
			check_args[4] = (buf[3] << 0x08) | buf[2];
			check_args[5] = (buf[7] << 0x08) | buf[6];
		}
		if (i < ARRAY_SIZE(extend) - 1)
			usleep_range(500, 500);
	}

	mpc7022_update_dod_qmax_time(chip, check_args);
	memmove(chip->calib_check_args_pre, check_args, sizeof(check_args));
	*dod_calib_time = chip->dod_time;
	*qmax_calib_time = chip->qmax_time;

	return ret;
}

static void oplus_mpc7022_calib_args_to_check_args(
	struct chip_mpc7022 *chip, char *calib_args, int len)
{
	int i;
	int j;

	if (len != (CALIB_TIME_CHECK_ARGS * 2)) {
		chg_err("len not match\n");
		return;
	}

	for (i = 0, j = 0; i < CALIB_TIME_CHECK_ARGS; i++, j += 2) {
		chip->calib_check_args_pre[i] = (calib_args[j + 1] << 0x8) + calib_args[j];
		chg_debug("calib_check_args_pre[%d]=0x%04x\n", i, chip->calib_check_args_pre[i]);
	}
}

static void oplus_mpc7022_check_args_to_calib_args(
	struct chip_mpc7022 *chip, char *calib_args, int len)
{
	int i;
	int j;

	if (len != (CALIB_TIME_CHECK_ARGS * 2)) {
		chg_err("len not match\n");
		return;
	}

	for (i = 0, j = 0; i < CALIB_TIME_CHECK_ARGS; i++, j += 2) {
		calib_args[j] = chip->calib_check_args_pre[i] & 0xff;
		calib_args[j + 1] = (chip->calib_check_args_pre[i] >> 0x8) & 0xff;
		chg_debug("calib_args[%d]=0x%02x, 0x%02x\n", i, calib_args[j], calib_args[j + 1]);
	}
}

static int oplus_mpc7022_get_calib_time(struct oplus_chg_ic_dev *ic_dev,
	int *dod_calib_time, int *qmax_calib_time, char *calib_args, int len)
{
	int ret;
	struct chip_mpc7022 *chip;

	if (ic_dev == NULL) {
		chg_err("oplus_chg_ic_dev is NULL\n");
		return -ENODEV;
	}

	if (calib_args == NULL || dod_calib_time== NULL || qmax_calib_time == NULL || !len)
		return -EINVAL;

	chip = oplus_chg_ic_get_drvdata(ic_dev);

	if (!chip->calib_info_init) {
		*dod_calib_time = -1;
		*qmax_calib_time = -1;
		return 0;
	}

	if (mpc7022_use_pre_value(chip)) {
		*dod_calib_time = chip->dod_time_pre;
		*qmax_calib_time = chip->qmax_time_pre;
		return 0;
	}

	mutex_lock(&chip->calib_time_mutex);
	ret = mpc7022_get_calib_time(chip, dod_calib_time, qmax_calib_time);
	if (ret < 0) {
		*dod_calib_time = chip->dod_time_pre;
		*qmax_calib_time = chip->qmax_time_pre;
		mutex_unlock(&chip->calib_time_mutex);
		return 0;
	}

	oplus_mpc7022_check_args_to_calib_args(chip, calib_args, len);
	chip->dod_time_pre = *dod_calib_time;
	chip->qmax_time_pre = *qmax_calib_time;
	mutex_unlock(&chip->calib_time_mutex);

	return 0;
}

static int oplus_mpc7022_set_calib_time(struct oplus_chg_ic_dev *ic_dev,
	int dod_calib_time, int qmax_calib_time, char *calib_args, int len)
{
	struct chip_mpc7022 *chip;

	if (ic_dev == NULL)
		return -ENODEV;

	if (calib_args == NULL || !len)
		return -EINVAL;

	chip = oplus_chg_ic_get_drvdata(ic_dev);
	if (len != (CALIB_TIME_CHECK_ARGS * 2)) {
		chg_err("len not match\n");
		return -EINVAL;
	}

	if (dod_calib_time) {
		chip->dod_time_pre = dod_calib_time;
		chip->qmax_time_pre = qmax_calib_time;
	} else {
		chip->dod_time_pre = 1;
		chip->qmax_time_pre = 1;
	}

	chip->dod_time = dod_calib_time;
	chip->qmax_time = qmax_calib_time;
	oplus_mpc7022_calib_args_to_check_args(chip, calib_args, len);
	chip->calib_info_init = true;

	return 0;
}

static void mpc7022_shutdown_force_seal(struct chip_mpc7022 *chip)
{
	int effective_result;
	const char *effective_client;
	bool ic_sealed = true;
	int ret;

	if (!chip)
		return;

	effective_result = get_effective_result(chip->unseal_votable);
	effective_client = get_effective_client(chip->unseal_votable);
	chg_info("shutdown unseal vote effective=%d client=%s sync=%d async=%d verify=%d override=%d\n",
		 effective_result,
		 effective_client ? effective_client : "none",
		 is_client_vote_enabled(chip->unseal_votable, OPLUS_GAUGE_REG_CFG_VOTER_SYNC),
		 is_client_vote_enabled(chip->unseal_votable, OPLUS_GAUGE_REG_CFG_VOTER_ASYNC),
		 is_client_vote_enabled(chip->unseal_votable, OPLUS_GAUGE_REG_CFG_VOTER_VERIFY),
		 is_override_vote_enabled(chip->unseal_votable));

	mutex_lock(&chip->seal_lock);
	ret = mpc7022_get_sealed_status(chip, &ic_sealed);
	if (ret < 0) {
		mutex_unlock(&chip->seal_lock);
		chg_err("shutdown read sealed status failed ret=%d\n", ret);
		return;
	}

	if (ic_sealed) {
		mutex_unlock(&chip->seal_lock);
		chg_info("shutdown ic already sealed\n");
		return;
	}

	if (!__mpc7022_set_sealed_status(chip, true))
		chg_err("shutdown force seal failed\n");
	else
		chg_info("shutdown force seal success\n");
	mutex_unlock(&chip->seal_lock);
}

static void mpc7022_reset(struct i2c_client *client)
{
	struct chip_mpc7022 *chip;

	chip = dev_get_drvdata(&client->dev);

	if (!chip)
		return;

	mpc7022_shutdown_set_cuv_state(chip);
	mpc7022_shutdown_force_seal(chip);
}

static int mpc7022_pm_resume(struct device *dev)
{
	struct chip_mpc7022 *chip;

	chip = dev_get_drvdata(dev);
	if (!chip)
		return 0;

	atomic_set(&chip->suspended, 0);
	oplus_chg_ic_virq_trigger(chip->ic_dev, OPLUS_IC_VIRQ_RESUME);
	return 0;
}

static int mpc7022_pm_suspend(struct device *dev)
{
	struct chip_mpc7022 *chip;

	chip = dev_get_drvdata(dev);
	if (!chip)
		return 0;

	atomic_set(&chip->suspended, 1);
	return 0;
}

static const struct dev_pm_ops mpc7022_pm_ops = {
	.resume = mpc7022_pm_resume,
	.suspend = mpc7022_pm_suspend,
};

static int oplus_mpc7022_init(struct oplus_chg_ic_dev *ic_dev)
{
	if (ic_dev == NULL) {
		chg_err("ic_dev is NULL\n");
		return -ENODEV;
	}

	ic_dev->online = true;

	return 0;
}

static int oplus_mpc7022_exit(struct oplus_chg_ic_dev *ic_dev)
{
	if (!ic_dev->online)
		return 0;

	ic_dev->online = false;

	return 0;
}

static int oplus_mpc7022_get_batt_vol(
	struct oplus_chg_ic_dev *ic_dev, int index, int *volt)
{
	struct chip_mpc7022 *chip;

	if (ic_dev == NULL || volt == NULL) {
		chg_err("oplus_chg_ic_dev or volt is NULL\n");
		return -ENODEV;
	}
	chip = oplus_chg_ic_get_drvdata(ic_dev);

	switch (index) {
	case 0:
		*volt = mpc7022_get_batt_volt(chip, MPC7022_CELL_1_VOLT);
		break;
	case 1:
		*volt = mpc7022_get_batt_volt(chip, MPC7022_CELL_2_VOLT);
		break;
	default:
		chg_err("index(=%d) over size\n", index);
		return -EINVAL;
	}

	return 0;
}

static int oplus_mpc7022_get_batt_max(
	struct oplus_chg_ic_dev *ic_dev, int *volt)
{
	struct chip_mpc7022 *chip;

	if (ic_dev == NULL || volt == NULL) {
		chg_err("oplus_chg_ic_dev or volt is NULL\n");
		return -ENODEV;
	}

	chip = oplus_chg_ic_get_drvdata(ic_dev);
	*volt = mpc7022_get_batt_volt(chip, MPC7022_CELL_MAX_VOLT);

	return 0;
}

static int oplus_mpc7022_get_batt_min(
	struct oplus_chg_ic_dev *ic_dev, int *volt)
{
	struct chip_mpc7022 *chip;

	if (ic_dev == NULL || volt == NULL) {
		chg_err("oplus_chg_ic_dev or volt is NULL\n");
		return -ENODEV;
	}

	chip = oplus_chg_ic_get_drvdata(ic_dev);
	*volt = mpc7022_get_batt_volt(chip, MPC7022_CELL_MIN_VOLT);

	return 0;
}

static int oplus_mpc7022_get_batt_curr(
	struct oplus_chg_ic_dev *ic_dev, int *curr_ma)
{
	struct chip_mpc7022 *chip;

	if (ic_dev == NULL || curr_ma == NULL) {
		chg_err("oplus_chg_ic_dev or curr_ma is NULL\n");
		return -ENODEV;
	}

	chip = oplus_chg_ic_get_drvdata(ic_dev);
	*curr_ma = mpc7022_get_real_current(chip);

	return 0;
}

static int oplus_mpc7022_get_batt_temp(
	struct oplus_chg_ic_dev *ic_dev, int *temp)
{
	struct chip_mpc7022 *chip;

	if (ic_dev == NULL || temp == NULL) {
		chg_err("oplus_chg_ic_dev or temp is NULL\n");
		return -ENODEV;
	}

	chip = oplus_chg_ic_get_drvdata(ic_dev);
	if (chip)
		*temp = mpc7022_get_battery_temperature(chip);

	return 0;
}

static int oplus_mpc7022_get_batt_soc(
	struct oplus_chg_ic_dev *ic_dev, int *soc)
{
	struct chip_mpc7022 *chip;

	if (ic_dev == NULL || soc == NULL) {
		chg_err("oplus_chg_ic_dev or soc is NULL\n");
		return -ENODEV;
	}

	chip = oplus_chg_ic_get_drvdata(ic_dev);
	*soc = mpc7022_get_battery_soc(chip);

	return 0;
}

static int oplus_mpc7022_get_batt_soc_centi(struct oplus_chg_ic_dev *ic_dev, int *soc_centi)
{
	struct chip_mpc7022 *chip;

	if (ic_dev == NULL || soc_centi == NULL) {
		chg_err("oplus_chg_ic_dev or soc_centi is NULL\n");
		return -ENODEV;
	}

	chip = oplus_chg_ic_get_drvdata(ic_dev);
	*soc_centi = mpc7022_get_battery_soc_centi(chip);

	return 0;
}

static int oplus_mpc7022_get_batt_fcc(
	struct oplus_chg_ic_dev *ic_dev, int *fcc)
{
	struct chip_mpc7022 *chip;

	if (ic_dev == NULL || fcc == NULL) {
		chg_err("oplus_chg_ic_dev or fcc is NULL\n");
		return -ENODEV;
	}

	chip = oplus_chg_ic_get_drvdata(ic_dev);
	*fcc = mpc7022_get_battery_fcc(chip);

	return 0;
}

static int oplus_mpc7022_get_batt_cc(
	struct oplus_chg_ic_dev *ic_dev, int *cc)
{
	struct chip_mpc7022 *chip;

	if (ic_dev == NULL || cc == NULL) {
		chg_err("oplus_chg_ic_dev or cc is NULL\n");
		return -ENODEV;
	}
	chip = oplus_chg_ic_get_drvdata(ic_dev);
	*cc = mpc7022_get_battery_cc(chip);

	return 0;
}

static int oplus_mpc7022_get_batt_rm(
	struct oplus_chg_ic_dev *ic_dev, int *rm)
{
	struct chip_mpc7022 *chip;

	if (ic_dev == NULL || rm == NULL) {
		chg_err("oplus_chg_ic_dev or rm is NULL\n");
		return -ENODEV;
	}

	chip = oplus_chg_ic_get_drvdata(ic_dev);
	*rm = mpc7022_get_batt_remaining_capacity(chip);

	return 0;
}

static int oplus_mpc7022_get_batt_soh(
	struct oplus_chg_ic_dev *ic_dev, int *soh)
{
	struct chip_mpc7022 *chip;

	if (ic_dev == NULL || soh == NULL) {
		chg_err("oplus_chg_ic_dev or soh is NULL\n");
		return -ENODEV;
	}

	chip = oplus_chg_ic_get_drvdata(ic_dev);
	*soh = mpc7022_get_battery_soh(chip);

	return 0;
}

static int oplus_mpc7022_get_batt_auth(
	struct oplus_chg_ic_dev *ic_dev, bool *pass)
{
	struct chip_mpc7022 *chip;

	if (ic_dev == NULL || pass == NULL) {
		chg_err("oplus_chg_ic_dev or pass is NULL\n");
		return -ENODEV;
	}

	chip = oplus_chg_ic_get_drvdata(ic_dev);
	*pass = mpc7022_get_battery_authenticate(chip);

	return 0;
}

static int oplus_mpc7022_get_batt_hmac(
	struct oplus_chg_ic_dev *ic_dev, bool *pass)
{
	struct chip_mpc7022 *chip;

	if (ic_dev == NULL || pass == NULL) {
		chg_err("oplus_chg_ic_dev or pass is NULL\n");
		return -ENODEV;
	}

	chip = oplus_chg_ic_get_drvdata(ic_dev);
	*pass = mpc7022_get_battery_hmac(chip);

	return 0;
}

static int oplus_mpc7022_get_device_type(struct oplus_chg_ic_dev *ic_dev, int *type)
{
	if (ic_dev == NULL || type == NULL) {
		chg_err("oplus_chg_ic_dev or type is NULL\n");
		return -ENODEV;
	}

	*type = DEVICE_MPC7022;

	return 0;
}

static int oplus_mpc7022_get_gauge_type(struct oplus_chg_ic_dev *ic_dev, int *gauge_type)
{
	if (ic_dev == NULL || gauge_type == NULL) {
		chg_err("oplus_chg_ic_dev or gauge_type is NULL\n");
		return -ENODEV;
	}

	*gauge_type = GAUGE_TYPE_PACK;

	return 0;
}

static int oplus_mpc7022_set_lock(
	struct oplus_chg_ic_dev *ic_dev, bool lock)
{
	struct chip_mpc7022 *chip;

	if (ic_dev == NULL) {
		chg_err("oplus_chg_ic_dev is NULL\n");
		return -ENODEV;
	}
	chip = oplus_chg_ic_get_drvdata(ic_dev);

	atomic_set(&chip->locked, lock ? 1 : 0);

	return 0;
}

static int oplus_mpc7022_is_locked(
	struct oplus_chg_ic_dev *ic_dev, bool *locked)
{
	struct chip_mpc7022 *chip;

	if (ic_dev == NULL) {
		chg_err("oplus_chg_ic_dev is NULL\n");
		return -ENODEV;
	}
	chip = oplus_chg_ic_get_drvdata(ic_dev);

	*locked = !!atomic_read(&chip->locked);

	return 0;
}

static int oplus_mpc7022_get_batt_num(
	struct oplus_chg_ic_dev *ic_dev, int *num)
{
	struct chip_mpc7022 *chip;

	if (ic_dev == NULL || num == NULL) {
		chg_err("oplus_chg_ic_dev or num is NULL\n");
		return -ENODEV;
	}
	chip = oplus_chg_ic_get_drvdata(ic_dev);

	*num = chip->batt_num;

	return 0;
}

static int oplus_mpc7022_get_battery_gauge_type_for_bcc(
	struct oplus_chg_ic_dev *ic_dev, int *type)
{
	struct chip_mpc7022 *chip;

	if (ic_dev == NULL || type == NULL) {
		chg_err("oplus_chg_ic_dev or type is NULL\n");
		return -ENODEV;
	}

	chip = oplus_chg_ic_get_drvdata(ic_dev);
	if (chip == NULL) {
		chg_err("chip is null\n");
		return -ENODEV;
	}

	*type = DEVICE_MPC7022;

	return 0;
}

static int oplus_mpc7022_get_battery_dod0(
	struct oplus_chg_ic_dev *ic_dev, int index, int *dod0)
{
	struct chip_mpc7022 *chip;

	if (ic_dev == NULL || dod0 == NULL) {
		chg_err("oplus_chg_ic_dev or dod0 is NULL\n");
		return -ENODEV;
	}
	chip = oplus_chg_ic_get_drvdata(ic_dev);

	switch (index) {
	case 0:
		*dod0 = mpc7022_get_dod0(chip, MPC7022_CELL_1_DOD0);
		break;
	case 1:
		*dod0 = mpc7022_get_dod0(chip, MPC7022_CELL_2_DOD0);
		break;
	default:
		chg_err("index(=%d), over size\n", index);
		return -EINVAL;
	}

	return 0;
}

static int oplus_mpc7022_get_battery_dod0_passed_q(
	struct oplus_chg_ic_dev *ic_dev, int *dod_passed_q)
{
	struct chip_mpc7022 *chip;

	if (ic_dev == NULL || dod_passed_q == NULL) {
		chg_err("oplus_chg_ic_dev or dod_passed_q is NULL\n");
		return -ENODEV;
	}

	chip = oplus_chg_ic_get_drvdata(ic_dev);
	*dod_passed_q = mpc7022_get_dod_passed_q(chip);

	return 0;
}

static int oplus_mpc7022_get_battery_qmax(
	struct oplus_chg_ic_dev *ic_dev, int index, int *qmax)
{
	struct chip_mpc7022 *chip;

	if (ic_dev == NULL || qmax == NULL) {
		chg_err("oplus_chg_ic_dev or qmax is NULL\n");
		return -ENODEV;
	}
	chip = oplus_chg_ic_get_drvdata(ic_dev);

	switch (index) {
	case 0:
		*qmax = mpc7022_get_qmax_parameters(chip, MPC7022_CELL_1_QMAX);
		break;
	case 1:
		*qmax = mpc7022_get_qmax_parameters(chip, MPC7022_CELL_2_QMAX);
		break;
	default:
		chg_err("index(=%d), over size\n", index);
		return -EINVAL;
	}

	return 0;
}

static int oplus_mpc7022_get_battery_qmax_passed_q(
	struct oplus_chg_ic_dev *ic_dev, int *qmax_passed_q)
{
	struct chip_mpc7022 *chip;

	if (ic_dev == NULL || qmax_passed_q == NULL) {
		chg_err("oplus_chg_ic_dev is NULL\n");
		return -ENODEV;
	}

	chip = oplus_chg_ic_get_drvdata(ic_dev);
	*qmax_passed_q = mpc7022_get_qmax_parameters(chip, MPC7022_CELL_QMAX_PASSED_Q);

	return 0;
}

static int oplus_mpc7022_is_suspend(
	struct oplus_chg_ic_dev *ic_dev, bool *suspend)
{
	struct chip_mpc7022 *chip;

	if (ic_dev == NULL || suspend == NULL) {
		chg_err("oplus_chg_ic_dev or suspend is NULL\n");
		return -ENODEV;
	}

	chip = oplus_chg_ic_get_drvdata(ic_dev);
	*suspend = atomic_read(&chip->suspended);

	return 0;
}

static int oplus_mpc7022_get_batt_exist(
	struct oplus_chg_ic_dev *ic_dev, bool *exist)
{
	struct chip_mpc7022 *chip;

	if (ic_dev == NULL || exist == NULL) {
		chg_err("oplus_chg_ic_dev or exist is NULL\n");
		return -ENODEV;
	}

	chip = oplus_chg_ic_get_drvdata(ic_dev);
	if (atomic_read(&chip->i2c_err_count) > I2C_ERR_MAX)
		*exist = false;
	else
		*exist = true;

	return 0;
}

static int mpc7022_get_param_stage_version(struct chip_mpc7022 *chip)
{
	int ret;
	struct mpc7022_mac_serial_number serial = { 0 };

	if (is_chip_suspended_or_locked(chip))
		return -EINVAL;

	if (chip->param_stage_version_valid)
		return 0;

	ret = mpc7022_read_block(chip, MPC7022_REG_SERIAL_NUMBER, (u8 *)&serial, sizeof(serial), 0, false, true);
	if (ret < 0) {
		chg_err("get param stage version failed\n");
		return ret;
	}

	chip->param_stage_version = serial.serial;
	chip->param_stage_version_valid = true;
	return 0;
}

static int mpc7022_get_chem_id(struct chip_mpc7022 *chip)
{
	int ret;

	if (is_chip_suspended_or_locked(chip))
		return -EINVAL;

	if (chip->chem_id_valid)
		return 0;

	ret = mpc7022_read_block(chip, MPC7022_REG_CHEMICAL_ID, (u8 *)&chip->chem_id,
		sizeof(chip->chem_id), 0, false, true);
	if (ret < 0) {
		chg_err("get chem id failed\n");
		return ret;
	}

	chip->chem_id_valid = true;
	return 0;
}

static void mpc7022_gauge_param_stage_version_str(struct chip_mpc7022 *chip,
						   char *buf, size_t len)
{
	if (chip->param_stage_version_valid)
		scnprintf(buf, len, "0x%04x", chip->param_stage_version);
	else
		scnprintf(buf, len, "unknown");
}

static void mpc7022_gauge_manu_date_str(struct chip_mpc7022 *chip, char *buf, size_t len)
{
	scnprintf(buf, len, "%d-%02d-%02d",
		  (((chip->battinfo.manu_date >> 9) & 0x7f) + 1980),
		  (chip->battinfo.manu_date >> 5) & 0xf,
		  chip->battinfo.manu_date & 0x1f);
}

static void mpc7022_gauge_fw_version_str(struct chip_mpc7022 *chip, char *buf, size_t len)
{
	int stage_len;

	if (!chip->fw_version.major) {
		scnprintf(buf, len, "unknown");
		return;
	}

	stage_len = strnlen((char *)chip->fw_version.stage, sizeof(chip->fw_version.stage));
	scnprintf(buf, len, "%d.%d.%d%.*s", chip->fw_version.major, chip->fw_version.minor,
		  chip->fw_version.patch, stage_len, chip->fw_version.stage);
}

static void mpc7022_gauge_chem_id_str(struct chip_mpc7022 *chip, char *buf, size_t len)
{
	int chem_len;

	if (!chip->chem_id_valid) {
		scnprintf(buf, len, "unknown");
		return;
	}

	chem_len = strnlen((const char *)chip->chem_id.id, sizeof(chip->chem_id.id));
	scnprintf(buf, len, "%.*s", chem_len, chip->chem_id.id);
}

#define MPC7022_GAUGE_INFO_BUF_SIZE	512

static int mpc7022_gauge_info_append_kv(char *buf, size_t len, int index,
					const char *key, const char *value)
{
	if (index >= len)
		return index;

	return index + scnprintf(buf + index, len - index, "%s:%s\n", key, value);
}

static void mpc7022_gauge_serial_num_str(struct chip_mpc7022 *chip, char *buf, size_t len)
{
	if (chip->battinfo.batt_serial_num[0])
		scnprintf(buf, len, "%s", chip->battinfo.batt_serial_num);
	else
		scnprintf(buf, len, "unknown");
}

static void mpc7022_gauge_device_name_str(struct chip_mpc7022 *chip, char *buf, size_t len)
{
	int name_len;

	if (!chip->device_name[0]) {
		scnprintf(buf, len, "unknown");
		return;
	}

	name_len = strnlen(chip->device_name, sizeof(struct mpc7022_mac_device_name));
	scnprintf(buf, len, "%.*s", name_len, chip->device_name);
}

static int mpc7022_gauge_info_dump(struct chip_mpc7022 *chip, char *buf, size_t len)
{
	char val_buf[64];
	int index = 0;

	mpc7022_gauge_serial_num_str(chip, val_buf, sizeof(val_buf));
	index = mpc7022_gauge_info_append_kv(buf, len, index, "SerialNumber", val_buf);

	mpc7022_gauge_device_name_str(chip, val_buf, sizeof(val_buf));
	index = mpc7022_gauge_info_append_kv(buf, len, index, "DeviceName", val_buf);

	mpc7022_gauge_param_stage_version_str(chip, val_buf, sizeof(val_buf));
	index = mpc7022_gauge_info_append_kv(buf, len, index, "ParamStageVersion", val_buf);

	mpc7022_gauge_manu_date_str(chip, val_buf, sizeof(val_buf));
	index = mpc7022_gauge_info_append_kv(buf, len, index, "ManufacturerDate", val_buf);

	mpc7022_gauge_fw_version_str(chip, val_buf, sizeof(val_buf));
	index = mpc7022_gauge_info_append_kv(buf, len, index, "FirmwareVersion", val_buf);

	mpc7022_gauge_chem_id_str(chip, val_buf, sizeof(val_buf));
	index = mpc7022_gauge_info_append_kv(buf, len, index, "ChemID", val_buf);

	return index;
}

static void mpc7022_log_boot_gauge_info(struct chip_mpc7022 *chip)
{
	char buf[MPC7022_GAUGE_INFO_BUF_SIZE];

	if (!chip)
		return;

	mpc7022_gauge_info_dump(chip, buf, sizeof(buf));
	chg_info("%s", buf);
}

static int mpc7022_get_device_name(struct chip_mpc7022 *chip)
{
	int ret;
	struct mpc7022_mac_device_name name = { 0 };

	if (is_chip_suspended_or_locked(chip))
		return -EINVAL;

	if (chip->device_name[0])
		return 0;

	ret = mpc7022_read_block(chip, MPC7022_REG_DEVICE_NAME, (u8 *)&name, sizeof(name), 0, false, true);
	if (ret < 0) {
		chg_err("get device name failed\n");
		return ret;
	}

	memmove(chip->device_name, name.name, sizeof(name.name));
	chip->device_name[sizeof(name.name)] = 0;

	return 0;
}

static int mpc7022_get_batt_sn(struct chip_mpc7022 *chip)
{
	int ret;
	struct mpc7022_mac_manufacturer_info info = { 0 };

	if (is_chip_suspended_or_locked(chip))
		return 0;

	if (OPLUS_BATT_SERIAL_NUM_SIZE <= MPC7022_BATT_SERIAL_NUM_SIZE) {
		chg_err("sn insufficient container storage length\n");
		return ret;
	}

	ret = mpc7022_read_block(chip, MPC7022_REG_MANUFACTURER_INFO, (u8 *)&info,
		sizeof(info.batt_serial), 0, false, true);
	if (ret < 0) {
		chg_err("get sn failed\n");
		return ret;
	}

	memmove(chip->battinfo.batt_serial_num, info.batt_serial, sizeof(info.batt_serial));

	return 0;
}

static int oplus_mpc7022_get_batt_sn(
	struct oplus_chg_ic_dev *ic_dev, char buf[], int len)
{
	int bsnlen;
	struct chip_mpc7022 *chip;

	if (ic_dev == NULL) {
		chg_err("oplus_chg_ic_dev is NULL\n");
		return -ENODEV;
	}

	chip = oplus_chg_ic_get_drvdata(ic_dev);
	if (!chip || !buf || len < OPLUS_BATT_SERIAL_NUM_SIZE)
		return -EINVAL;

	if (!strlen(chip->battinfo.batt_serial_num))
		mpc7022_get_batt_sn(chip);

#if (LINUX_VERSION_CODE >= KERNEL_VERSION(6, 18, 0))
	bsnlen = strscpy(buf, chip->battinfo.batt_serial_num, OPLUS_BATT_SERIAL_NUM_SIZE);
#else
	bsnlen = strlcpy(buf, chip->battinfo.batt_serial_num, OPLUS_BATT_SERIAL_NUM_SIZE);
#endif

	return bsnlen;
}

static int mpc7022_set_first_usage_date(struct chip_mpc7022 *chip, u32 data)
{
	int ret;
	u16 first_usage_date = (data >> 8) & 0xffff;
	u8 check_sum = data & 0xff;
	u8 calc_check_sum;
	struct mpc7022_mac_store_data store_data = { 0 };

	if (is_chip_suspended_or_locked(chip))
		return -EINVAL;

	store_data.first_usage_date = first_usage_date;
	calc_check_sum = (0xff - (store_data.first_usage_date & 0xff) -
			  ((store_data.first_usage_date >> 8) & 0xff)) & 0xff;

	if (calc_check_sum != check_sum) {
		chg_err("check_sum err\n");
		return -EINVAL;
	}

	ret = mpc7022_write_block(chip, MPC7022_REG_STORE_DATA, (u8 *)&store_data.first_usage_date,
		sizeof(store_data.first_usage_date),
		offsetof(struct mpc7022_mac_store_data, first_usage_date), true,
		MPC7022_BLOCK_SIZE, true, MPC7022_EXT_WR_READBACK);

	return ret;
}

static int oplus_mpc7022_set_first_usage_date(struct oplus_chg_ic_dev *ic_dev, const char *buf)
{
	u32 data;
	u16 date;
	u8 check_sum;
	int year = 0;
	int month = 0;
	int day = 0;
	int rc;
	struct chip_mpc7022 *chip;

	if (ic_dev == NULL) {
		chg_err("oplus_chg_ic_dev is NULL\n");
		return -ENODEV;
	}

	chip = oplus_chg_ic_get_drvdata(ic_dev);
	if (!chip || !buf)
		return -EINVAL;

	sscanf(buf, "%d-%d-%d", &year, &month, &day);
	date = (((year - 1980) & 0x7f) << 9) | ((month & 0xf) << 5) | (day & 0x1f);
	check_sum = 0xff - ((date >> 8) & 0xff) - (date & 0xff);
	data = date << 8 | check_sum;
	chg_info("%d-%d-%d, date=0x%04x, data=0x%08x\n", year, month, day, date, data);

	rc = mpc7022_set_first_usage_date(chip, data);
	if (rc < 0) {
		chg_err("set firset usage date fail rc = %d\n", rc);
		return rc;
	}
	chip->battinfo.first_usage_date = date;

	return 0;
}

static int oplus_mpc7022_get_first_usage_date(struct oplus_chg_ic_dev *ic_dev, char *buf, int len)
{
	struct chip_mpc7022 *chip;
	int date_len;

	if (ic_dev == NULL) {
		chg_err("oplus_chg_ic_dev is NULL\n");
		return -ENODEV;
	}

	chip = oplus_chg_ic_get_drvdata(ic_dev);
	if (!chip || !buf || len < OPLUS_BATTINFO_DATE_SIZE)
		return -EINVAL;

	date_len = scnprintf(buf, len, "%d-%02d-%02d", (((chip->battinfo.first_usage_date >> 9) & 0x7f) + 1980),
		(chip->battinfo.first_usage_date >> 5) & 0xf, chip->battinfo.first_usage_date & 0x1f);

	return date_len;
}

static int mpc7022_set_ui_cycle_count(struct chip_mpc7022 *chip, u32 data)
{
	int ret;
	u16 cycle_count = (data >> 8) & 0xffff;
	u8 check_sum = data & 0xff;
	u8 calc_check_sum = 0x00;
	struct mpc7022_mac_store_data store_data = { 0 };

	if (is_chip_suspended_or_locked(chip))
		return -EINVAL;

	store_data.ui_cc = cycle_count;
	calc_check_sum = (0xff - (store_data.ui_cc & 0xff) -
			  ((store_data.ui_cc >> 8) & 0xff)) & 0xff;

	if (calc_check_sum != check_sum) {
		chg_err("check_sum err\n");
		return -EINVAL;
	}

	ret = mpc7022_write_block(chip, MPC7022_REG_STORE_DATA, (u8 *)&store_data.ui_cc,
		sizeof(store_data.ui_cc), offsetof(struct mpc7022_mac_store_data, ui_cc), true,
		MPC7022_BLOCK_SIZE, true, MPC7022_EXT_WR_READBACK);

	return ret;
}

static int oplus_mpc7022_set_ui_cycle_count(struct oplus_chg_ic_dev *ic_dev, u16 ui_cycle_count)
{
	struct chip_mpc7022 *chip;
	u8 check_sum;
	u32 data;
	int ret;

	if (ic_dev == NULL) {
		chg_err("oplus_chg_ic_dev is NULL\n");
		return -ENODEV;
	}

	chip = oplus_chg_ic_get_drvdata(ic_dev);
	if (!chip)
		return -EINVAL;

	check_sum = 0xff - ((ui_cycle_count >> 8) & 0xff) - (ui_cycle_count & 0xff);
	data = ui_cycle_count << 8 | check_sum;
	ret = mpc7022_set_ui_cycle_count(chip, data);
	if (ret < 0) {
		chg_err("set ui cycle count %u failed\n", ui_cycle_count);
		return ret;
	}
	chip->battinfo.ui_cycle_count = ui_cycle_count;
	chg_info("set ui cycle count %u success\n", ui_cycle_count);

	return 0;
}

static int oplus_mpc7022_get_ui_cycle_count(
	struct oplus_chg_ic_dev *ic_dev, u16 *ui_cycle_count)
{
	struct chip_mpc7022 *chip;

	if (ic_dev == NULL) {
		chg_err("oplus_chg_ic_dev is NULL\n");
		return -ENODEV;
	}

	chip = oplus_chg_ic_get_drvdata(ic_dev);
	if (!chip || !ui_cycle_count)
		return -EINVAL;

	*ui_cycle_count = chip->battinfo.ui_cycle_count;

	return 0;
}

static int mpc7022_set_ui_soh(struct chip_mpc7022 *chip, u32 data)
{
	int ret;
	u8 soh = (data >> 8) & 0xff;
	u8 check_sum = data & 0xff;
	u8 calc_check_sum;
	struct mpc7022_mac_store_data store_data = { 0 };

	if (is_chip_suspended_or_locked(chip))
		return -EINVAL;

	store_data.ui_soh = soh;
	calc_check_sum = (0xff - store_data.ui_soh) & 0xff;

	if (calc_check_sum != check_sum) {
		chg_err("check_sum err\n");
		return -EINVAL;
	}

	ret = mpc7022_write_block(chip, MPC7022_REG_STORE_DATA, (u8 *)&store_data.ui_soh,
		sizeof(store_data.ui_soh), offsetof(struct mpc7022_mac_store_data, ui_soh), true,
		MPC7022_BLOCK_SIZE, true, MPC7022_EXT_WR_READBACK);

	return ret;
}

static int oplus_mpc7022_set_ui_soh(struct oplus_chg_ic_dev *ic_dev, u8 ui_soh)
{
	struct chip_mpc7022 *chip;
	u8 check_sum;
	u32 data;
	int ret;

	if (ic_dev == NULL) {
		chg_err("oplus_chg_ic_dev is NULL\n");
		return -ENODEV;
	}

	chip = oplus_chg_ic_get_drvdata(ic_dev);
	if (!chip)
		return -EINVAL;

	check_sum = 0xff - (ui_soh & 0xff);
	data = ui_soh << 8 | check_sum;
	ret = mpc7022_set_ui_soh(chip, data);
	if (ret < 0) {
		chg_err("set batt ui soh %u failed\n", ui_soh);
		return ret;
	}
	chip->battinfo.ui_soh = ui_soh;
	chg_info("set batt ui soh %u success\n", ui_soh);

	return 0;
}

static int oplus_mpc7022_get_ui_soh(struct oplus_chg_ic_dev *ic_dev, u8 *ui_soh)
{
	struct chip_mpc7022 *chip;

	if (ic_dev == NULL) {
		chg_err("oplus_chg_ic_dev is NULL\n");
		return -ENODEV;
	}

	chip = oplus_chg_ic_get_drvdata(ic_dev);
	if (!chip || !ui_soh)
		return -EINVAL;

	*ui_soh = chip->battinfo.ui_soh;

	return 0;
}

static int oplus_mpc7022_get_used_flag(struct oplus_chg_ic_dev *ic_dev, u8 *used_flag)
{
	struct chip_mpc7022 *chip;

	if (ic_dev == NULL) {
		chg_err("oplus_chg_ic_dev is NULL\n");
		return -ENODEV;
	}

	chip = oplus_chg_ic_get_drvdata(ic_dev);
	if (!chip || !used_flag)
		return -EINVAL;

	*used_flag = chip->battinfo.used_flag;

	return 0;
}

static int mpc7022_set_used_flag(struct chip_mpc7022 *chip, u32 data)
{
	int ret;
	u8 flag = (data >> 8) & 0xff;
	u8 check_sum = data & 0xff;
	u8 calc_check_sum;
	struct mpc7022_mac_store_data store_data = { 0 };

	if (is_chip_suspended_or_locked(chip))
		return -EINVAL;

	store_data.used_flag = flag;
	calc_check_sum = (0xff - store_data.used_flag) & 0xff;

	if (calc_check_sum != check_sum) {
		chg_err("check_sum err\n");
		return -EINVAL;
	}

	ret = mpc7022_write_block(chip, MPC7022_REG_STORE_DATA, (u8 *)&store_data.used_flag,
		sizeof(store_data.used_flag), offsetof(struct mpc7022_mac_store_data, used_flag), true,
		MPC7022_BLOCK_SIZE, true, MPC7022_EXT_WR_READBACK);

	return ret;
}

static int oplus_mpc7022_set_used_flag(struct oplus_chg_ic_dev *ic_dev, u8 used_flag)
{
	struct chip_mpc7022 *chip;
	u8 check_sum;
	u32 data;
	int rc;

	if (ic_dev == NULL) {
		chg_err("oplus_chg_ic_dev is NULL\n");
		return -ENODEV;
	}

	chip = oplus_chg_ic_get_drvdata(ic_dev);
	if (!chip)
		return -EINVAL;

	check_sum = 0xff - (used_flag & 0xff);
	data = used_flag << 8 | check_sum;
	rc = mpc7022_set_used_flag(chip, data);
	if (rc < 0) {
		chg_err("set batt used flag failed\n");
		return rc;
	}
	chip->battinfo.used_flag = used_flag;
	chg_info("set batt used flag %u success\n", used_flag);

	return 0;
}

static int mpc7022_get_manu_date(struct chip_mpc7022 *chip)
{
	int ret;
	struct mpc7022_mac_manufacture_date manu = { 0 };

	ret = mpc7022_read_block(chip, MPC7022_REG_MANUFACTURE_DATE, (u8 *)&manu, sizeof(manu), 0, false, true);
	if (ret < 0) {
		chg_err("get manu date failed\n");
		return ret;
	}

	chip->battinfo.manu_date = manu.date;
	return ret;
}

static int oplus_mpc7022_get_manu_date(struct oplus_chg_ic_dev *ic_dev, char *buf, int len)
{
	struct chip_mpc7022 *chip;
	int date_len;

	if (ic_dev == NULL) {
		chg_err("oplus_chg_ic_dev is NULL\n");
		return -ENODEV;
	}
	chip = oplus_chg_ic_get_drvdata(ic_dev);

	if (!chip || !buf || len <  OPLUS_BATTINFO_DATE_SIZE)
		return -EINVAL;

	date_len = scnprintf(buf, len, "%d-%02d-%02d", (((chip->battinfo.manu_date >> 9) & 0x7F) + 1980),
		(chip->battinfo.manu_date >> 5) & 0xF, chip->battinfo.manu_date & 0x1F);

	return date_len;
}

static bool mpc7022_vdm_field_valid(const u8 *buf, int field_offset, int data_len,
				    const char *name)
{
	u8 expect = mpc7022_calc_checksum(&buf[field_offset], data_len);
	u8 actual = buf[field_offset + data_len];

	if (expect == actual)
		return true;

	chg_err("%s offset=%d field_checksum err, expect=0x%02x actual=0x%02x\n",
		name, field_offset, expect, actual);
	return false;
}

static int mpc7022_get_vdm_data(struct chip_mpc7022 *chip)
{
	int ret;
	struct mpc7022_mac_store_data store_data = { 0 };

	if (!chip)
		return -EINVAL;

	if (is_chip_suspended_or_locked(chip))
		return -EINVAL;

	ret = mpc7022_read_block(chip, MPC7022_REG_STORE_DATA, (u8 *)&store_data, sizeof(store_data), 0, false, true);
	if (ret < 0)
		return ret;

	if (mpc7022_vdm_field_valid((u8 *)&store_data,
				    offsetof(struct mpc7022_mac_store_data, first_usage_date),
				    sizeof(store_data.first_usage_date),
				    "first_usage_date"))
		chip->battinfo.first_usage_date = store_data.first_usage_date;

	if (mpc7022_vdm_field_valid((u8 *)&store_data,
				    offsetof(struct mpc7022_mac_store_data, ui_soh),
				    sizeof(store_data.ui_soh),
				    "ui_soh"))
		chip->battinfo.ui_soh = store_data.ui_soh;

	if (mpc7022_vdm_field_valid((u8 *)&store_data,
				    offsetof(struct mpc7022_mac_store_data, ui_cc),
				    sizeof(store_data.ui_cc),
				    "ui_cc"))
		chip->battinfo.ui_cycle_count = store_data.ui_cc;

	if (mpc7022_vdm_field_valid((u8 *)&store_data,
				    offsetof(struct mpc7022_mac_store_data, used_flag),
				    sizeof(store_data.used_flag),
				    "used_flag"))
		chip->battinfo.used_flag = store_data.used_flag;

	return 0;
}

static void mpc7022_get_manu_battinfo_work(struct work_struct *work)
{
	struct chip_mpc7022 *chip =
		container_of(work, struct chip_mpc7022, get_manu_battinfo_work.work);

	mpc7022_get_fw_version(chip);
	mpc7022_get_device_name(chip);
	mpc7022_get_batt_sn(chip);
	mpc7022_get_manu_date(chip);
	mpc7022_get_param_stage_version(chip);
	mpc7022_get_chem_id(chip);
	mpc7022_get_vdm_data(chip);
	mpc7022_log_boot_gauge_info(chip);
}

#if IS_ENABLED(CONFIG_OPLUS_CHG_TEST_KIT)
static struct chip_mpc7022 *mpc7022_test_kit_gauge_info_check(
	struct test_feature *feature, char *buf, size_t len)
{
	struct chip_mpc7022 *chip;

	if (buf == NULL) {
		chg_err("buf is NULL\n");
		return NULL;
	}
	if (feature == NULL) {
		scnprintf(buf, len, "feature is NULL\n");
		return NULL;
	}

	chip = feature->private_data;
	if (!chip) {
		scnprintf(buf, len, "chip is NULL\n");
		return NULL;
	}
	if (is_chip_suspended_or_locked(chip)) {
		scnprintf(buf, len, "gauge suspended or locked\n");
		return NULL;
	}

	return chip;
}

static bool test_kit_mpc7022_gauge_info_test(struct test_feature *feature, char *buf, size_t len)
{
	struct chip_mpc7022 *chip;

	chip = mpc7022_test_kit_gauge_info_check(feature, buf, len);
	if (!chip)
		return false;

	mpc7022_gauge_info_dump(chip, buf, len);

	return true;
}

static const struct test_feature_cfg mpc7022_gauge_info_test_cfg = {
	.name = "mpc7022_gauge_info_test",
	.test_func = test_kit_mpc7022_gauge_info_test,
};

static void mpc7022_test_kit_register(struct chip_mpc7022 *chip)
{
	if (!chip || !IS_ERR_OR_NULL(chip->gauge_info_test))
		return;

	chip->gauge_info_test = test_feature_register(&mpc7022_gauge_info_test_cfg, chip);
	if (IS_ERR_OR_NULL(chip->gauge_info_test))
		chg_err("mpc7022_gauge_info_test register error\n");
}

static void mpc7022_test_kit_unregister(struct chip_mpc7022 *chip)
{
	if (!chip || IS_ERR_OR_NULL(chip->gauge_info_test))
		return;

	test_feature_unregister(chip->gauge_info_test);
	chip->gauge_info_test = NULL;
}
#endif

static int mpc7022_get_lifetime_status(
	struct chip_mpc7022 *chip, struct oplus_gauge_lifetime *lifetime)
{
	int ret;
	struct mpc7022_mac_lifetime_data_block_1 block = { 0 };
	struct mpc7022_mac_lifetime_data_block_1_p0t2 block_p0t2 = { 0 };

	if (!chip || !lifetime)
		return -EINVAL;

	if (is_chip_suspended_or_locked(chip))
		return -EINVAL;

	if (mpc7022_check_fw_version(chip, MPC7022_FW_1_0_2_P0t4)) {
		ret = mpc7022_read_block(chip, MPC7022_REG_LIFETIME_DATA_BLOCK_1, (u8 *)&block,
			sizeof(block), 0, false, true);
		if (ret) {
			chg_err("error reading lifetime.\n");
			return -EINVAL;
		}

		lifetime->max_cell_vol = max(block.cell1_max_voltage, block.cell2_max_voltage);
		lifetime->max_charge_curr = block.max_charge_current;
		lifetime->max_dischg_curr = block.max_discharge_current;
		lifetime->max_cell_temp = block.max_cell_temperature;
		lifetime->min_cell_temp = block.min_cell_temperature;
	} else {
		ret = mpc7022_read_block(chip, MPC7022_REG_LIFETIME_DATA_BLOCK_1, (u8 *)&block_p0t2,
			sizeof(block_p0t2), 0, false, true);
		if (ret) {
			chg_err("error reading lifetime.\n");
			return -EINVAL;
		}

		lifetime->max_cell_vol = max(block_p0t2.cell1_max_voltage, block_p0t2.cell2_max_voltage);
		lifetime->max_charge_curr = block_p0t2.max_charge_current;
		lifetime->max_dischg_curr = block_p0t2.max_discharge_current;
		lifetime->max_cell_temp = block_p0t2.max_cell_temperature;
		lifetime->min_cell_temp = block_p0t2.min_cell_temperature;
	}

	return 0;
}

static int oplus_mpc7022_get_lifetime_status(
	struct oplus_chg_ic_dev *ic_dev, struct oplus_gauge_lifetime *lifetime_status)
{
	struct chip_mpc7022 *chip;
	int ret = -EINVAL;

	if (ic_dev == NULL || lifetime_status == NULL) {
		chg_err("oplus_chg_ic_dev or lifetime_status is NULL\n");
		return -ENODEV;
	}
	chip = oplus_chg_ic_get_drvdata(ic_dev);
	ret = mpc7022_get_lifetime_status(chip, lifetime_status);

	return ret;
}

static int mpc7022_get_cis_trigger(struct chip_mpc7022 *chip, int *trigger)
{
	int ret;
	int isc_current;
	struct mpc7022_mac_cis_data2 cis_data2 = { 0 };

	if (!trigger)
		return -EINVAL;

	if (!mpc7022_check_fw_version(chip, MPC7022_FW_1_0_2_P0t3))
		return -EOPNOTSUPP;

	if (is_chip_suspended_or_locked(chip))
		return -EINVAL;

	ret = mpc7022_read_block(chip, MPC7022_REG_CIS_DATA2, (u8 *)&cis_data2, sizeof(cis_data2), 0, false, true);
	if (ret < 0)
		return ret;

	isc_current = cis_data2.isc_current;
	*trigger = 0;
	if (abs(isc_current) > chip->cis_curr_thr &&
	    abs(isc_current) != chip->cis_last_isc_abs)
		*trigger = 1;
	chip->cis_last_isc_abs = abs(isc_current);

	return 0;
}

static int oplus_mpc7022_get_cis_trigger(struct oplus_chg_ic_dev *ic_dev, int *trigger)
{
	struct chip_mpc7022 *chip;

	if (ic_dev == NULL || trigger == NULL) {
		chg_err("oplus_chg_ic_dev or trigger is NULL\n");
		return -ENODEV;
	}

	chip = oplus_chg_ic_get_drvdata(ic_dev);

	return mpc7022_get_cis_trigger(chip, trigger);
}

static int oplus_mpc7022_get_cis_info(
	struct oplus_chg_ic_dev *ic_dev, u8 *buf, int len)
{
	struct chip_mpc7022 *chip;

	if (ic_dev == NULL || buf == NULL) {
		chg_err("oplus_chg_ic_dev or buf is NULL\n");
		return -ENODEV;
	}

	chip = oplus_chg_ic_get_drvdata(ic_dev);
	if (!mpc7022_check_fw_version(chip, MPC7022_FW_1_0_2_P0t3))
		return -EOPNOTSUPP;

	if (is_chip_suspended_or_locked(chip))
		return -EINVAL;

	return mpc7022_regs_dump(chip, mpc7022_cis_slice_table(), buf, len);
}

static int mpc7022_get_balance_info(struct chip_mpc7022 *chip, u8 *info, int len)
{
	if (is_chip_suspended_or_locked(chip))
		return -EINVAL;

	return mpc7022_regs_dump(chip, mpc7022_balance_slice_table(), info, len);
}

static int mpc7022_track_get_local_time_s(void)
{
	struct timespec ts;

	getnstimeofday(&ts);
	return ts.tv_sec;
}

struct mpc7022_bal_mode_item {
	u16 cmd_addr;
	u8 mode;
	u8 mask;
	u8 on_value;
};

static const struct mpc7022_bal_mode_item mpc7022_bal_mode_table[] = {
	{ MPC7022_REG_CMD_DSG_BAL, MPC7022_BAL_MODE_DSG_BAL,
	  MPC7022_BAL_STATUS_DSG_BAL_MASK, MPC7022_BAL_STATUS_DSG_BAL_ON },
	{ MPC7022_REG_CMD_BAL_PROT, MPC7022_BAL_MODE_BAL_PROT,
	  MPC7022_BAL_STATUS_BAL_PROT_MASK, MPC7022_BAL_STATUS_BAL_PROT_ON },
	{ MPC7022_REG_CMD_FCC_BAL, MPC7022_BAL_MODE_FCC_BAL,
	  MPC7022_BAL_STATUS_FCC_BAL_MASK, MPC7022_BAL_STATUS_FCC_BAL_ON },
};

static int mpc7022_balance_mode_read_status(struct chip_mpc7022 *chip, int *mode)
{
	u8 buf[MPC7022_BAL_STATUS_READ_LEN];
	int i;
	int rc;
	const struct mpc7022_bal_mode_item *item;

	if (!mode)
		return -EINVAL;

	*mode = 0;
	rc = mpc7022_read_block(chip, MPC7022_BAL_STATUS_REG, buf,
		MPC7022_BAL_STATUS_READ_LEN, MPC7022_BAL_STATUS_BYTE_OFF, false, true);
	if (rc < 0)
		return rc;

	for (i = 0; i < ARRAY_SIZE(mpc7022_bal_mode_table); i++) {
		item = &mpc7022_bal_mode_table[i];
		if ((buf[0] & item->mask) == item->on_value)
			*mode |= item->mode;
	}

	return 0;
}

static int mpc7022_balance_mode_write_cmd(struct chip_mpc7022 *chip,
					  u16 cmd_addr, bool enable)
{
	const u8 *magic;

	magic = enable ? MPC7022_CMD_BAL_ACTIVATE->payload
		       : MPC7022_CMD_BAL_DEACTIVATE->payload;
	return mpc7022_write_block(chip, cmd_addr, (u8 *)magic, MPC7022_CMD_BAL_SIZE,
		0, false, MPC7022_CMD_BAL_SIZE, true, MPC7022_EXT_WR_DIRECT);
}

static int mpc7022_balance_mode_check_ready(struct chip_mpc7022 *chip)
{
	if (!chip->ic_dev || !chip->ic_dev->online)
		return -ENODEV;
	if (!mpc7022_check_fw_version(chip, MPC7022_FW_1_0_2_P0t4))
		return -EOPNOTSUPP;
	if (is_chip_suspended_or_locked(chip))
		return -EBUSY;

	return 0;
}

static void mpc7022_balance_mode_request(struct chip_mpc7022 *chip, int mode,
					 enum mpc7022_bal_mode_src src)
{
	bool cancel_init = false;

	if (mpc7022_skip_i2c(chip))
		return;

	mutex_lock(&chip->balance.mode_lock);
	if (src == MPC7022_BAL_MODE_SRC_INIT && chip->balance.mode_set_seen) {
		mutex_unlock(&chip->balance.mode_lock);
		return;
	}
	chip->balance.mode_target = mode & MPC7022_BAL_MODE_MASK;
	chip->balance.mode_src = src;
	if (src == MPC7022_BAL_MODE_SRC_SET) {
		chip->balance.mode_set_seen = true;
		cancel_init = true;
	}
	mutex_unlock(&chip->balance.mode_lock);

	if (cancel_init)
		cancel_delayed_work_sync(&chip->balance.mode_init_work);

	schedule_work(&chip->balance.mode_work);
}

static int mpc7022_upload_balance_mode_fail_track(struct chip_mpc7022 *chip,
						  int target,
						  enum mpc7022_bal_mode_src src,
						  int actual, int fail_rc)
{
	char track_buf[256] = { 0 };
	struct mms_msg *topic_msg;
	struct oplus_mms *err_topic;
	int rc;

	if (!chip->ic_dev)
		return -ENODEV;

	scnprintf(track_buf, sizeof(track_buf),
		  "$$err_scene@@balance_mode$$err_reason@@balance_mode_set_fail"
		  "$$target@@%#x$$actual@@%#x$$diff@@%#x$$src@@%s$$rc@@%d",
		  target, actual, target ^ actual,
		  mpc7022_bal_mode_src_str(src), fail_rc);

	err_topic = oplus_mms_get_by_name("error");
	if (!err_topic)
		return -ENODEV;

	topic_msg = oplus_mms_alloc_str_msg(MSG_TYPE_ITEM, MSG_PRIO_HIGH, ERR_ITEM_IC,
					    "[%s]-[%d]-[%d]:%s", "mpc7022",
					    OPLUS_IC_ERR_GAUGE,
					    TRACK_GAGUE_CELL_BALANCE_MODE_FAIL,
					    track_buf);
	if (!topic_msg) {
		chg_err("alloc balance mode fail track msg error\n");
		return -ENOMEM;
	}

	rc = oplus_mms_publish_msg_sync(err_topic, topic_msg);
	if (rc < 0) {
		chg_err("publish balance mode fail track msg error, rc=%d\n", rc);
		kfree(topic_msg);
	}

	return rc;
}

static void mpc7022_balance_mode_verify_work(struct work_struct *work)
{
	struct mpc7022_balance *bal =
		container_of(to_delayed_work(work), struct mpc7022_balance,
			     mode_verify_work);
	struct chip_mpc7022 *chip =
		container_of(bal, struct chip_mpc7022, balance);
	int target;
	int latest_target;
	enum mpc7022_bal_mode_src src;
	int actual = 0;
	int rc;

	mutex_lock(&chip->balance.mode_lock);
	target = chip->balance.mode_vfy_target;
	src = chip->balance.mode_vfy_src;
	latest_target = chip->balance.mode_target;
	mutex_unlock(&chip->balance.mode_lock);

	if (target != latest_target) {
		chg_info("skip stale balance verify target=0x%x latest=0x%x\n",
			 target, latest_target);
		return;
	}

	rc = mpc7022_balance_mode_read_status(chip, &actual);
	if (rc < 0)
		goto fail;

	if (target != actual) {
		rc = -EIO;
		goto fail;
	}

	chg_info("balance mode verify ok target=0x%x actual=0x%x src=%s\n",
		 target, actual, mpc7022_bal_mode_src_str(src));
	return;

fail:
	mpc7022_upload_balance_mode_fail_track(chip, target, src, actual, rc);
	chg_err("balance mode verify failed target=0x%x actual=0x%x diff=0x%x rc=%d\n",
		target, actual, target ^ actual, rc);
}

static int mpc7022_balance_mode_apply_diff(struct chip_mpc7022 *chip,
					    int apply_target, int actual)
{
	int pending = 0;
	int i;
	int rc;
	bool want;
	bool have;
	const struct mpc7022_bal_mode_item *item;

	for (i = 0; i < ARRAY_SIZE(mpc7022_bal_mode_table); i++) {
		item = &mpc7022_bal_mode_table[i];
		want = !!(apply_target & item->mode);
		have = !!(actual & item->mode);

		if (want == have)
			continue;

		rc = mpc7022_balance_mode_write_cmd(chip, item->cmd_addr, want);
		if (rc < 0) {
			chg_err("write balance cmd 0x%04x failed, rc=%d\n",
				item->cmd_addr, rc);
			return rc;
		}
		pending |= item->mode;
		chg_info("write balance cmd 0x%04x %s\n", item->cmd_addr,
			 want ? "enable" : "disable");
	}

	return pending;
}

static void mpc7022_balance_mode_work(struct work_struct *work)
{
	struct mpc7022_balance *bal =
		container_of(work, struct mpc7022_balance, mode_work);
	struct chip_mpc7022 *chip =
		container_of(bal, struct chip_mpc7022, balance);
	int apply_target;
	enum mpc7022_bal_mode_src apply_src;
	int actual;
	int pending;
	int rc;

	cancel_delayed_work_sync(&chip->balance.mode_verify_work);

	mutex_lock(&chip->balance.mode_lock);
	apply_target = chip->balance.mode_target;
	apply_src = chip->balance.mode_src;
	mutex_unlock(&chip->balance.mode_lock);

	rc = mpc7022_balance_mode_check_ready(chip);
	if (rc < 0) {
		chg_err("balance mode not ready, rc=%d\n", rc);
		return;
	}

	rc = mpc7022_balance_mode_read_status(chip, &actual);
	if (rc < 0) {
		chg_err("read balance mode status failed, rc=%d\n", rc);
		return;
	}

	if (apply_target == actual) {
		chg_info("balance mode already matched target=0x%x actual=0x%x src=%s\n",
			 apply_target, actual, mpc7022_bal_mode_src_str(apply_src));
		return;
	}

	pending = mpc7022_balance_mode_apply_diff(chip, apply_target, actual);
	if (pending <= 0)
		return;

	mutex_lock(&chip->balance.mode_lock);
	chip->balance.mode_vfy_target = apply_target;
	chip->balance.mode_vfy_src = apply_src;
	mutex_unlock(&chip->balance.mode_lock);
	schedule_delayed_work(&chip->balance.mode_verify_work,
			      msecs_to_jiffies(MPC7022_BAL_MODE_VFY_DELAY_MS));
}

static void mpc7022_balance_mode_init_work(struct work_struct *work)
{
	struct mpc7022_balance *bal =
		container_of(to_delayed_work(work), struct mpc7022_balance,
			     mode_init_work);
	struct chip_mpc7022 *chip =
		container_of(bal, struct chip_mpc7022, balance);
	int mode_init;

	mutex_lock(&chip->balance.mode_lock);
	mode_init = chip->balance.mode_init;
	if (mode_init == MPC7022_BAL_MODE_INIT_NONE || chip->balance.mode_set_seen) {
		if (mode_init != MPC7022_BAL_MODE_INIT_NONE && chip->balance.mode_set_seen)
			chg_info("skip init balance mode 0x%x, already set\n", mode_init);
		mutex_unlock(&chip->balance.mode_lock);
		return;
	}
	mutex_unlock(&chip->balance.mode_lock);

	mpc7022_balance_mode_request(chip, mode_init, MPC7022_BAL_MODE_SRC_INIT);
}

static int oplus_mpc7022_set_balance_mode(struct oplus_chg_ic_dev *ic_dev, int mode)
{
	struct chip_mpc7022 *chip;

	if (!ic_dev)
		return -ENODEV;
	if (mode < 0 || (mode & ~MPC7022_BAL_MODE_MASK))
		return -EINVAL;

	chip = oplus_chg_ic_get_drvdata(ic_dev);
	mpc7022_balance_mode_request(chip, mode, MPC7022_BAL_MODE_SRC_SET);
	return 0;
}

static int oplus_mpc7022_get_balance_mode(struct oplus_chg_ic_dev *ic_dev, int *mode)
{
	struct chip_mpc7022 *chip;

	if (!ic_dev)
		return -ENODEV;
	if (!mode)
		return -EINVAL;

	chip = oplus_chg_ic_get_drvdata(ic_dev);
	return mpc7022_balance_mode_read_status(chip, mode);
}

static int mpc7022_upload_balance_track(struct chip_mpc7022 *chip)
{
	char track_buf[MPC7022_BALANCE_TRACK_MSG_LEN] = { 0 };
	struct mms_msg *topic_msg;
	struct oplus_mms *err_topic;
	int ret;
	int index = 0;

	if (!chip->ic_dev)
		return -ENODEV;

	index += scnprintf(track_buf + index, sizeof(track_buf) - index,
			   "$$err_scene@@balance_data$$err_reason@@balance_data_info$$reg_info@@");
	ret = mpc7022_get_balance_info(chip, track_buf + index,
				       sizeof(track_buf) - index);
	if (ret < 0) {
		chg_err("get balance info failed, rc=%d\n", ret);
		return ret;
	}

	err_topic = oplus_mms_get_by_name("error");
	if (!err_topic)
		return -ENODEV;

	topic_msg = oplus_mms_alloc_str_msg(MSG_TYPE_ITEM, MSG_PRIO_HIGH, ERR_ITEM_IC,
					    "[%s]-[%d]-[%d]:%s", "mpc7022",
					    OPLUS_IC_ERR_GAUGE, TRACK_GAGUE_CELL_BALANCE_INFO,
					    track_buf);
	if (!topic_msg) {
		chg_err("alloc balance track msg error\n");
		return -ENOMEM;
	}

	ret = oplus_mms_publish_msg_sync(err_topic, topic_msg);
	if (ret < 0) {
		chg_err("publish balance track msg error, rc=%d\n", ret);
		kfree(topic_msg);
	}

	return ret;
}

static bool mpc7022_balance_track_skip(struct chip_mpc7022 *chip)
{
	if (!chip->ic_dev || !chip->ic_dev->online)
		return true;
	if (mpc7022_skip_i2c(chip))
		return true;
	if (!mpc7022_check_fw_version(chip, MPC7022_FW_1_0_2_P0t4))
		return true;
	if (is_chip_suspended_or_locked(chip))
		return true;

	return false;
}

static int mpc7022_dbg_balance_switch_cnt = -1;
module_param(mpc7022_dbg_balance_switch_cnt, int, 0644);
MODULE_PARM_DESC(mpc7022_dbg_balance_switch_cnt,
		 "simulate balance switch counter, -1 for real hardware value");

static void mpc7022_balance_track_work(struct work_struct *work)
{
	struct mpc7022_balance *bal =
		container_of(work, struct mpc7022_balance, track_work);
	struct chip_mpc7022 *chip =
		container_of(bal, struct chip_mpc7022, balance);
	struct mpc7022_mac_balance_data1 bal_data = { 0 };
	u16 switch_cnt;
	int ret;
	int curr_time;

	if (mpc7022_balance_track_skip(chip))
		return;

	curr_time = mpc7022_track_get_local_time_s();
	if (chip->balance.track_check_time &&
	    curr_time - chip->balance.track_check_time < MPC7022_BALANCE_TRACK_CHECK_INTERVAL_S)
		return;
	chip->balance.track_check_time = curr_time;

	ret = mpc7022_read_block(chip, MPC7022_REG_BALANCE_DATA1, (u8 *)&bal_data.switch_counter,
		sizeof(bal_data.switch_counter), 0, false, true);
	if (ret < 0) {
		chg_err("read balance switch counter failed, rc=%d\n", ret);
		return;
	}

	switch_cnt = bal_data.switch_counter;
	if (mpc7022_dbg_balance_switch_cnt >= 0) {
		chg_info("debug balance switch cnt %d\n", mpc7022_dbg_balance_switch_cnt);
		switch_cnt = (u16)mpc7022_dbg_balance_switch_cnt;
	}
	if (switch_cnt == chip->balance.switch_cnt)
		return;

	chg_info("balance switch counter %d -> %d\n", chip->balance.switch_cnt, switch_cnt);
	chip->balance.switch_cnt = switch_cnt;

	if (curr_time - chip->balance.track_upload_time > MPC7022_BALANCE_TRACK_UPLOAD_PERIOD)
		chip->balance.track_upload_cnt = 0;
	if (chip->balance.track_upload_cnt >= MPC7022_BALANCE_TRACK_UPLOAD_MAX) {
		chg_info("balance track upload limit %d/day, skip\n",
			 MPC7022_BALANCE_TRACK_UPLOAD_MAX);
		return;
	}

	ret = mpc7022_upload_balance_track(chip);
	if (ret < 0)
		return;

	chip->balance.track_upload_cnt++;
	chip->balance.track_upload_time = curr_time;
}

static void mpc7022_gauge_subs_callback(struct mms_subscribe *subs,
					enum mms_msg_type type, u32 id, bool sync)
{
	struct chip_mpc7022 *chip = subs->priv_data;

	switch (type) {
	case MSG_TYPE_TIMER:
		schedule_work(&chip->balance.track_work);
		break;
	default:
		break;
	}
}

static void mpc7022_subscribe_gauge_topic(struct oplus_mms *topic, void *priv_data)
{
	struct chip_mpc7022 *chip = priv_data;

	chip->gauge_topic = topic;
	chip->balance.track_check_time = mpc7022_track_get_local_time_s();
	chip->gauge_subs = oplus_mms_subscribe(chip->gauge_topic, chip,
					       mpc7022_gauge_subs_callback, "mpc7022");
	if (IS_ERR_OR_NULL(chip->gauge_subs)) {
		chg_err("subscribe gauge topic error, rc=%ld\n",
			PTR_ERR(chip->gauge_subs));
		chip->gauge_subs = NULL;
		return;
	}
}

static int oplus_mpc7022_get_lifetime_info(
	struct oplus_chg_ic_dev *ic_dev, u8 *buf, int len)
{
	struct chip_mpc7022 *chip;

	if (ic_dev == NULL || buf == NULL) {
		chg_err("oplus_chg_ic_dev or buf is NULL\n");
		return -ENODEV;
	}

	chip = oplus_chg_ic_get_drvdata(ic_dev);
	return mpc7022_regs_dump(chip, mpc7022_lifetime_slice_table(), buf, len);
}

static int mpc7022_get_battery_car_c(struct chip_mpc7022 *chip)
{
	int ret;
	struct mpc7022_mac_ocv_calib_reason calib;

	if (mpc7022_use_pre_value(chip))
		return chip->car_c_pre;

	ret = mpc7022_read_block(chip, MPC7022_REG_OCV_CALIB_REASON, (u8 *)&calib, sizeof(calib), 0, false, true);
	if (ret < 0)
		return chip->car_c_pre;

	chip->car_c_pre = calib.acc_current_mah;

	return chip->car_c_pre;
}

static int oplus_mpc7022_get_battery_car_c(
	struct oplus_chg_ic_dev *ic_dev, int *car_c_ptr)
{
	struct chip_mpc7022 *chip;

	if (ic_dev == NULL) {
		chg_err("oplus_chg_ic_dev is NULL\n");
		return -ENODEV;
	}

	chip = oplus_chg_ic_get_drvdata(ic_dev);
	if (car_c_ptr)
		*car_c_ptr = mpc7022_get_battery_car_c(chip);

	return 0;
}

static int mpc7022_set_batt_full(struct chip_mpc7022 *chip)
{
	int ret;
	struct mpc7022_mac_set_full set_full = { 0 };

	if (is_chip_suspended_or_locked(chip))
		return -EINVAL;

	set_full.command = MPC7022_SET_FULL_DATA;

	ret = mpc7022_write_block(chip, MPC7022_REG_SET_FULL, (u8 *)&set_full, sizeof(set_full),
		0, false, sizeof(set_full), true, MPC7022_EXT_WR_DIRECT);
	if (ret < 0)
		return ret;

	return 0;
}

static int oplus_mpc7022_set_batt_full(struct oplus_chg_ic_dev *ic_dev, bool full)
{
	struct chip_mpc7022 *chip;

	if (ic_dev == NULL) {
		chg_err("oplus_chg_ic_dev is NULL\n");
		return -ENODEV;
	}

	chip = oplus_chg_ic_get_drvdata(ic_dev);
	if (full)
		mpc7022_set_batt_full(chip);

	return 0;
}

static int mpc7022_set_cuv_state(struct chip_mpc7022 *chip, int cuv_state)
{
	int ret;

	if (is_chip_suspended_or_locked(chip))
		return -EINVAL;

	switch (cuv_state) {
	case OPLUS_GAUGE_CUV_STATE_1:
		ret = mpc7022_write_block(chip, MPC7022_REG_CUV_CMD_DEACTIVE, (u8 *)MPC7022_CUV_CMD_DEACTIVE,
			MPC7022_CUV_CMD_SIZE, 0, false, MPC7022_CUV_CMD_SIZE, true, MPC7022_EXT_WR_DIRECT);
		break;
	case OPLUS_GAUGE_CUV_STATE_2:
		ret = mpc7022_write_block(chip, MPC7022_REG_CUV_CMD_ACTIVE, (u8 *)MPC7022_CUV_CMD_ACTIVE,
			MPC7022_CUV_CMD_SIZE, 0, false, MPC7022_CUV_CMD_SIZE, true, MPC7022_EXT_WR_DIRECT);
		break;
	default:
		chg_err("state set error\n");
		ret = -EINVAL;
		break;
	}

	if (ret < 0)
		return ret;

	return 0;
}

static int mpc7022_shutdown_set_cuv_state(struct chip_mpc7022 *chip)
{
	int ret;
	int try_count = 1; /* try one time when i2c fail */

	do {
		ret = mpc7022_set_cuv_state(chip, OPLUS_GAUGE_CUV_STATE_1);
		if (!ret)
			break;
		msleep(600);
	} while (ret < 0 && try_count-- > 0);

	return ret;
}

static int oplus_mpc7022_set_cuv_state(struct oplus_chg_ic_dev *ic_dev, int cuv_state)
{
	int ret;
	struct chip_mpc7022 *chip;

	if (ic_dev == NULL) {
		chg_err("oplus_chg_ic_dev is NULL\n");
		return -ENODEV;
	}

	chip = oplus_chg_ic_get_drvdata(ic_dev);
	ret = mpc7022_set_cuv_state(chip, cuv_state);

	return ret;
}

static int mpc7022_get_cuv_state(struct chip_mpc7022 *chip, int *cuv_state)
{
	int ret = -EINVAL;
	u8 buf[MPC7022_CUV_STATE_NUM_SIZE] = { 0 };

	if (is_chip_suspended_or_locked(chip)) {
		*cuv_state = -EINVAL;
		return ret;
	}

	ret = mpc7022_read_block(chip, MPC7022_REG_OPERATION_STATUS, buf, MPC7022_CUV_STATE_NUM_SIZE, 0, false, true);
	if (ret < 0) {
		*cuv_state = -EINVAL;
		return ret;
	}

	if (buf[0] & MPC7022_OP_STATUS_CUVSEL_MASK)
		*cuv_state = OPLUS_GAUGE_CUV_STATE_2;
	else
		*cuv_state = OPLUS_GAUGE_CUV_STATE_1;
	chg_info("cuv_state=%d\n", *cuv_state);

	return 0;
}

static int oplus_mpc7022_get_cuv_state(
	struct oplus_chg_ic_dev *ic_dev, int *cuv_state)
{
	int ret;
	struct chip_mpc7022 *chip;

	if (ic_dev == NULL || cuv_state == NULL) {
		chg_err("oplus_chg_ic_dev or cuv_state is NULL\n");
		return -ENODEV;
	}

	chip = oplus_chg_ic_get_drvdata(ic_dev);
	ret = mpc7022_get_cuv_state(chip, cuv_state);

	return ret;
}

static int oplus_mpc7022_get_vct(struct oplus_chg_ic_dev *ic_dev, int *vct)
{
	struct chip_mpc7022 *chip;

	if (ic_dev == NULL || vct == NULL) {
		chg_err("ic_dev or vct is NULL\n");
		return -ENODEV;
	}

	chip = oplus_chg_ic_get_drvdata(ic_dev);

	return mpc7022_get_vct(chip, vct);
}

static int oplus_mpc7022_set_vct(struct oplus_chg_ic_dev *ic_dev, int vct)
{
	struct chip_mpc7022 *chip;

	if (ic_dev == NULL) {
		chg_err("ic_dev is NULL\n");
		return -ENODEV;
	}

	chip = oplus_chg_ic_get_drvdata(ic_dev);

	return mpc7022_set_vct(chip, vct);
}

static int oplus_mpc7022_get_dec_fg_type(struct oplus_chg_ic_dev *ic_dev, int *fg_type)
{
	struct chip_mpc7022 *chip;

	if (ic_dev == NULL) {
		chg_err("oplus_chg_ic_dev is NULL\n");
		return -ENODEV;
	}
	chip = oplus_chg_ic_get_drvdata(ic_dev);

	if (!chip || !fg_type)
		return -EINVAL;

	*fg_type = DEC_CV_PACK_DOUBLE_SERIES;
	return 0;
}

static int oplus_mpc7022_get_dec_cv_soh(struct oplus_chg_ic_dev *ic_dev, int *dec_soh)
{
	struct chip_mpc7022 *chip;

	if (ic_dev == NULL) {
		chg_err("oplus_chg_ic_dev is NULL\n");
		return -ENODEV;
	}
	chip = oplus_chg_ic_get_drvdata(ic_dev);
	if (!chip || !dec_soh)
		return -EINVAL;

	*dec_soh = chip->cc_pre;
	return 0;
}

static void *oplus_chg_get_func(
	struct oplus_chg_ic_dev *ic_dev, enum oplus_chg_ic_func func_id)
{
	void *func = NULL;

	if (!ic_dev->online && (func_id != OPLUS_IC_FUNC_INIT) &&
	    (func_id != OPLUS_IC_FUNC_EXIT)) {
		chg_err("%s is offline\n", ic_dev->name);
		return NULL;
	}

	switch (func_id) {
	case OPLUS_IC_FUNC_INIT:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_INIT,
			oplus_mpc7022_init);
		break;
	case OPLUS_IC_FUNC_EXIT:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_EXIT,
			oplus_mpc7022_exit);
		break;
	case OPLUS_IC_FUNC_GAUGE_GET_BATT_VOL:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_GET_BATT_VOL,
			oplus_mpc7022_get_batt_vol);
		break;
	case OPLUS_IC_FUNC_GAUGE_GET_BATT_MAX:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_GET_BATT_MAX,
			oplus_mpc7022_get_batt_max);
		break;
	case OPLUS_IC_FUNC_GAUGE_GET_BATT_MIN:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_GET_BATT_MIN,
			oplus_mpc7022_get_batt_min);
		break;
	case OPLUS_IC_FUNC_GAUGE_GET_BATT_CURR:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_GET_BATT_CURR,
			oplus_mpc7022_get_batt_curr);
		break;
	case OPLUS_IC_FUNC_GAUGE_GET_BATT_TEMP:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_GET_BATT_TEMP,
			oplus_mpc7022_get_batt_temp);
		break;
	case OPLUS_IC_FUNC_GAUGE_GET_BATT_SOC:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_GET_BATT_SOC,
			oplus_mpc7022_get_batt_soc);
		break;
	case OPLUS_IC_FUNC_GAUGE_GET_BATT_SOC_CENTI:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_GET_BATT_SOC_CENTI,
			oplus_mpc7022_get_batt_soc_centi);
		break;
	case OPLUS_IC_FUNC_GAUGE_GET_BATT_FCC:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_GET_BATT_FCC,
			oplus_mpc7022_get_batt_fcc);
		break;
	case OPLUS_IC_FUNC_GAUGE_GET_BATT_CC:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_GET_BATT_CC,
			oplus_mpc7022_get_batt_cc);
		break;
	case OPLUS_IC_FUNC_GAUGE_GET_BATT_RM:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_GET_BATT_RM,
			oplus_mpc7022_get_batt_rm);
		break;
	case OPLUS_IC_FUNC_GAUGE_GET_BATT_SOH:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_GET_BATT_SOH,
			oplus_mpc7022_get_batt_soh);
		break;
	case OPLUS_IC_FUNC_GAUGE_GET_BATT_AUTH:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_GET_BATT_AUTH,
			oplus_mpc7022_get_batt_auth);
		break;
	case OPLUS_IC_FUNC_GAUGE_GET_BATT_HMAC:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_GET_BATT_HMAC,
			oplus_mpc7022_get_batt_hmac);
		break;
	case OPLUS_IC_FUNC_GAUGE_GET_DEVICE_TYPE:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_GET_DEVICE_TYPE,
			oplus_mpc7022_get_device_type);
		break;
	case OPLUS_IC_FUNC_GAUGE_SET_LOCK:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_SET_LOCK,
			oplus_mpc7022_set_lock);
		break;
	case OPLUS_IC_FUNC_GAUGE_IS_LOCKED:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_IS_LOCKED,
			oplus_mpc7022_is_locked);
		break;
	case OPLUS_IC_FUNC_GAUGE_GET_BATT_NUM:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_GET_BATT_NUM,
			oplus_mpc7022_get_batt_num);
		break;
	case OPLUS_IC_FUNC_GAUGE_GET_GAUGE_TYPE:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_GET_GAUGE_TYPE,
			oplus_mpc7022_get_gauge_type);
		break;
	case OPLUS_IC_FUNC_GAUGE_IS_SUSPEND:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_IS_SUSPEND,
			oplus_mpc7022_is_suspend);
		break;
	case OPLUS_IC_FUNC_GAUGE_GET_DOD0:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_GET_DOD0,
			oplus_mpc7022_get_battery_dod0);
		break;
	case OPLUS_IC_FUNC_GAUGE_GET_DOD0_PASSED_Q:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_GET_DOD0_PASSED_Q,
			oplus_mpc7022_get_battery_dod0_passed_q);
		break;
	case OPLUS_IC_FUNC_GAUGE_GET_QMAX:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_GET_QMAX,
			oplus_mpc7022_get_battery_qmax);
		break;
	case OPLUS_IC_FUNC_GAUGE_GET_QMAX_PASSED_Q:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_GET_QMAX_PASSED_Q,
			oplus_mpc7022_get_battery_qmax_passed_q);
		break;
	case OPLUS_IC_FUNC_GAUGE_GET_DEVICE_TYPE_FOR_BCC:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_GET_DEVICE_TYPE_FOR_BCC,
			oplus_mpc7022_get_battery_gauge_type_for_bcc);
		break;
	case OPLUS_IC_FUNC_GAUGE_GET_SILI_LIFETIME_STATUS:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_GET_SILI_LIFETIME_STATUS,
			oplus_mpc7022_get_lifetime_status);
		break;
	case OPLUS_IC_FUNC_GAUGE_GET_SILI_LIFETIME_INFO:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_GET_SILI_LIFETIME_INFO,
			oplus_mpc7022_get_lifetime_info);
		break;
	case OPLUS_IC_FUNC_GAUGE_GET_CIS_TRIGGER:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_GET_CIS_TRIGGER,
			oplus_mpc7022_get_cis_trigger);
		break;
	case OPLUS_IC_FUNC_GAUGE_GET_CIS_INFO:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_GET_CIS_INFO,
			oplus_mpc7022_get_cis_info);
		break;
	case OPLUS_IC_FUNC_GAUGE_GET_BATT_EXIST:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_GET_BATT_EXIST,
			oplus_mpc7022_get_batt_exist);
		break;
	case OPLUS_IC_FUNC_GAUGE_GET_DEEP_DISCHG_COUNT:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_GET_DEEP_DISCHG_COUNT,
			oplus_mpc7022_get_deep_count);
		break;
	case OPLUS_IC_FUNC_GAUGE_SET_DEEP_DISCHG_COUNT:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_SET_DEEP_DISCHG_COUNT,
			oplus_mpc7022_set_deep_count);
		break;
	case OPLUS_IC_FUNC_GAUGE_SET_DEEP_TERM_VOLT:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_SET_DEEP_TERM_VOLT,
			oplus_mpc7022_set_deep_term_volt);
		break;
	case OPLUS_IC_FUNC_GAUGE_SET_LAST_CC:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_SET_LAST_CC,
			oplus_mpc7022_set_deep_last_cc);
		break;
	case OPLUS_IC_FUNC_GAUGE_GET_REG_INFO:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_GET_REG_INFO,
			oplus_mpc7022_get_reg_info);
		break;
	case OPLUS_IC_FUNC_GAUGE_GET_CALIB_TIME:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_GET_CALIB_TIME,
			oplus_mpc7022_get_calib_time);
		break;
	case OPLUS_IC_FUNC_GAUGE_SET_CALIB_TIME:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_SET_CALIB_TIME,
			oplus_mpc7022_set_calib_time);
		break;
	case OPLUS_IC_FUNC_GAUGE_GET_BATT_SN:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_GET_BATT_SN,
			oplus_mpc7022_get_batt_sn);
		break;
	case OPLUS_IC_FUNC_GAUGE_GET_BATT_IC_SN:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_GET_BATT_IC_SN,
			oplus_mpc7022_get_batt_sn);
		break;
	case OPLUS_IC_FUNC_GAUGE_GET_FIRST_USAGE_DATE:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_GET_FIRST_USAGE_DATE,
			oplus_mpc7022_get_first_usage_date);
		break;
	case OPLUS_IC_FUNC_GAUGE_SET_FIRST_USAGE_DATE:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_SET_FIRST_USAGE_DATE,
			oplus_mpc7022_set_first_usage_date);
		break;
	case OPLUS_IC_FUNC_GAUGE_GET_UI_CC:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_GET_UI_CC,
			oplus_mpc7022_get_ui_cycle_count);
		break;
	case OPLUS_IC_FUNC_GAUGE_SET_UI_CC:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_SET_UI_CC,
			oplus_mpc7022_set_ui_cycle_count);
		break;
	case OPLUS_IC_FUNC_GAUGE_GET_UI_SOH:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_GET_UI_SOH,
			oplus_mpc7022_get_ui_soh);
		break;
	case OPLUS_IC_FUNC_GAUGE_SET_UI_SOH:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_SET_UI_SOH,
			oplus_mpc7022_set_ui_soh);
		break;
	case OPLUS_IC_FUNC_GAUGE_GET_USED_FLAG:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_GET_USED_FLAG,
			oplus_mpc7022_get_used_flag);
		break;
	case OPLUS_IC_FUNC_GAUGE_SET_USED_FLAG:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_SET_USED_FLAG,
			oplus_mpc7022_set_used_flag);
		break;
	case OPLUS_IC_FUNC_GAUGE_GET_MANU_DATE:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_GET_MANU_DATE,
			oplus_mpc7022_get_manu_date);
		break;
	case OPLUS_IC_FUNC_GAUGE_GET_DEEP_TERM_VOLT:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_GET_DEEP_TERM_VOLT,
			oplus_mpc7022_get_deep_term_volt);
		break;
	case OPLUS_IC_FUNC_GAUGE_GET_VCT:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_GET_VCT,
			oplus_mpc7022_get_vct);
		break;
	case OPLUS_IC_FUNC_GAUGE_SET_VCT:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_SET_VCT,
			oplus_mpc7022_set_vct);
		break;
	case OPLUS_IC_FUNC_GAUGE_GET_LAST_CC:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_GET_LAST_CC,
			oplus_mpc7022_get_deep_last_cc);
		break;
	case OPLUS_IC_FUNC_GAUGE_GET_DEC_FG_TYPE:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_GET_DEC_FG_TYPE,
			oplus_mpc7022_get_dec_fg_type);
		break;
	case OPLUS_IC_FUNC_GAUGE_GET_DEC_CV_SOH:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_GET_DEC_CV_SOH,
			oplus_mpc7022_get_dec_cv_soh);
		break;
	case OPLUS_IC_FUNC_GAUGE_GET_GAUGE_CAR_C:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_GET_GAUGE_CAR_C,
			oplus_mpc7022_get_battery_car_c);
		break;
	case OPLUS_IC_FUNC_GAUGE_SET_BATT_FULL:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_SET_BATT_FULL,
			oplus_mpc7022_set_batt_full);
		break;
	case OPLUS_IC_FUNC_GAUGE_SET_CUV_STATE:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_SET_CUV_STATE,
			oplus_mpc7022_set_cuv_state);
		break;
	case OPLUS_IC_FUNC_GAUGE_GET_CUV_STATE:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_GET_CUV_STATE,
			oplus_mpc7022_get_cuv_state);
		break;
	case OPLUS_IC_FUNC_GAUGE_GET_C_SOC:
		func = NULL;
		break;
	case OPLUS_IC_FUNC_GAUGE_SET_BALANCE_MODE:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_SET_BALANCE_MODE,
			oplus_mpc7022_set_balance_mode);
		break;
	case OPLUS_IC_FUNC_GAUGE_GET_BALANCE_MODE:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_GET_BALANCE_MODE,
			oplus_mpc7022_get_balance_mode);
		break;
	default:
		chg_err("this func(=%d) is not supported\n", func_id);
		func = NULL;
		break;
	}

	return func;
}

struct oplus_chg_ic_virq mpc7022_virq_table[] = {
	{ .virq_id = OPLUS_IC_VIRQ_ERR },
	{ .virq_id = OPLUS_IC_VIRQ_ONLINE },
	{ .virq_id = OPLUS_IC_VIRQ_OFFLINE },
	{ .virq_id = OPLUS_IC_VIRQ_RESUME },
};

static void mpc7022_check_iic_recover(struct work_struct *work)
{
	struct chip_mpc7022 *chip = container_of(
		work, struct chip_mpc7022, check_iic_recover.work);

	/* workaround for I2C pull SDA can't trigger error issue 230504153935012779 */
	if (chip->i2c_rst_ext)
		mpc7022_get_battery_temperature(chip);
	else
		mpc7022_get_battery_soc(chip);

	chg_info("gauge online state:%d\n", chip->ic_dev->online);
	if (!chip->ic_dev->online) {
		schedule_delayed_work(&chip->check_iic_recover, msecs_to_jiffies(CHECK_IIC_RECOVER_TIME));
	} else {
	 	oplus_chg_ic_virq_trigger(chip->ic_dev, OPLUS_IC_VIRQ_ONLINE);
	}
}

static int mpc7022_vars_init(struct chip_mpc7022 *chip)
{
	atomic_set(&chip->suspended, 0);
	atomic_set(&chip->locked, 0);
	mutex_init(&chip->chip_mutex);
	mutex_init(&chip->calib_time_mutex);
	mutex_init(&chip->extended_cmd_access);
	mutex_init(&chip->block_access);
	mutex_init(&chip->seal_lock);
	mutex_init(&chip->balance.mode_lock);

	/* workaround for I2C pull SDA can't trigger error issue 230504153935012779 */
	chip->err_status = false;
	chip->rf_ftm_mode = oplus_is_rf_ftm_mode();

	 /* soc default set 50% */
	chip->soc_pre = 50;
	chip->soc_centi_pre = 5000;
	/* current default set 999ma */
	chip->current_pre = 999;
	/* temp default set 25C (0.1K SBS unit) */
	chip->temp_pre = 250 - ZERO_DEGREE_CELSIUS_IN_TENTH_KELVIN;

	 /* volt default set 3800mv */
	chip->batt_max_volt_pre = 3800;
	chip->batt_min_volt_pre = 3800;
	chip->batt_cell_1_volt_pre = 3800;
	chip->batt_cell_2_volt_pre = 3800;

	INIT_DELAYED_WORK(&chip->check_iic_recover, mpc7022_check_iic_recover);
	INIT_DELAYED_WORK(&chip->get_manu_battinfo_work, mpc7022_get_manu_battinfo_work);
	INIT_WORK(&chip->balance.track_work, mpc7022_balance_track_work);
	INIT_WORK(&chip->balance.mode_work, mpc7022_balance_mode_work);
	INIT_DELAYED_WORK(&chip->balance.mode_init_work,
			    mpc7022_balance_mode_init_work);
	INIT_DELAYED_WORK(&chip->balance.mode_verify_work,
			    mpc7022_balance_mode_verify_work);

	return 0;
}

static void mpc7022_effect_term_volt_init(struct chip_mpc7022 *chip)
{
	int rc;
	int deep_term_volt;

	rc = mpc7022_get_deep_term_volt(chip, &deep_term_volt);
	if (!rc)
		mpc7022_set_term_volt(chip, deep_term_volt);
}

static void mpc7022_register_devinfo(struct chip_mpc7022 *chip)
{
#ifndef CONFIG_DISABLE_OPLUS_FUNCTION
	int rc = 0;

	rc = register_device_proc("gauge", "mpc7022", "MicroPowerChip");
	if (rc)
		chg_err("register_devinfo fail\n");
#endif
}

static int mpc7022_register_chg_ic(struct chip_mpc7022 *chip,
				   enum oplus_chg_ic_type ic_type, int ic_index)
{
	struct oplus_chg_ic_cfg ic_cfg = { 0 };

	ic_cfg.name = chip->dev->of_node->name;
	ic_cfg.index = ic_index;
	scnprintf(ic_cfg.manu_name, OPLUS_CHG_IC_MANU_NAME_MAX - 1,
		  "gauge-mpc7022:%d", ic_index);
	ic_cfg.type = ic_type;
	ic_cfg.get_func = oplus_chg_get_func;
	ic_cfg.virq_data = mpc7022_virq_table;
	ic_cfg.virq_num = ARRAY_SIZE(mpc7022_virq_table);
	ic_cfg.of_node = chip->dev->of_node;
	chip->ic_dev = devm_oplus_chg_ic_register(chip->dev, &ic_cfg);
	if (!chip->ic_dev) {
		chg_err("register %s error\n", chip->dev->of_node->name);
		return -ENODEV;
	}

	chg_info("register %s\n", chip->dev->of_node->name);
	return 0;
}

#if (LINUX_VERSION_CODE >= KERNEL_VERSION(6, 3, 0))
static int mpc7022_driver_probe(struct i2c_client *client)
#else
static int mpc7022_driver_probe(struct i2c_client *client, const struct i2c_device_id *id)
#endif
{
	int rc = 0;
	struct chip_mpc7022 *chip;

	chip = devm_kzalloc(&client->dev, sizeof(struct chip_mpc7022), GFP_KERNEL);
	if (!chip) {
		dev_err(&client->dev, "failed to allocate device info data\n");
		return -ENOMEM;
	}

	i2c_set_clientdata(client, chip);
	chip->dev = &client->dev;
	chip->client = client;

	mpc7022_vars_init(chip);
	rc = mpc7022_parse_dt(chip);
	if (rc < 0)
		goto error;
	mpc7022_hw_config(chip);
	mpc7022_register_devinfo(chip);

	rc = mpc7022_unseal_votable_init(chip, chip->ic_index);
	if (rc < 0)
		goto error;

	oplus_gauge_reg_cfg_init(&chip->reg_cfg, chip->dev, &mpc7022_reg_cfg_ops, chip);
	mpc7022_reg_map_tables_init(&chip->reg_map, &mpc7022_reg_map_ops, chip);

	rc = mpc7022_register_chg_ic(chip, chip->ic_type, chip->ic_index);
	if (rc < 0)
		goto error;

	mpc7022_effect_term_volt_init(chip);
	oplus_mpc7022_init(chip->ic_dev);
#if IS_ENABLED(CONFIG_OPLUS_CHG_TEST_KIT)
	mpc7022_test_kit_register(chip);
#endif
	schedule_delayed_work(&chip->get_manu_battinfo_work, 0);
	schedule_delayed_work(&chip->balance.mode_init_work, msecs_to_jiffies(MPC7022_BAL_MODE_INIT_DELAY_MS));
	oplus_mms_wait_topic("gauge", mpc7022_subscribe_gauge_topic, chip);

	return 0;

error:
	mpc7022_unseal_votable_destroy(chip);
	oplus_gauge_reg_cfg_deinit(&chip->reg_cfg);
	mutex_destroy(&chip->chip_mutex);
	mutex_destroy(&chip->calib_time_mutex);
	mutex_destroy(&chip->extended_cmd_access);
	mutex_destroy(&chip->block_access);
	mutex_destroy(&chip->seal_lock);
	mutex_destroy(&chip->balance.mode_lock);
	devm_kfree(&client->dev, chip);
	return rc;
}

#if (LINUX_VERSION_CODE < KERNEL_VERSION(6, 0, 0))
static int mpc7022_driver_remove(struct i2c_client *client)
#else
static void mpc7022_driver_remove(struct i2c_client *client)
#endif
{
	struct chip_mpc7022 *chip = i2c_get_clientdata(client);

#if (LINUX_VERSION_CODE < KERNEL_VERSION(6, 0, 0))
	if (chip == NULL)
		return -ENODEV;
#else
	if (chip == NULL)
		return;
#endif

	cancel_work_sync(&chip->balance.track_work);
	cancel_delayed_work_sync(&chip->balance.mode_init_work);
	cancel_work_sync(&chip->balance.mode_work);
	cancel_delayed_work_sync(&chip->balance.mode_verify_work);
	if (chip->gauge_subs) {
		oplus_mms_unsubscribe(chip->gauge_subs);
		chip->gauge_subs = NULL;
	}
	oplus_gauge_reg_cfg_deinit(&chip->reg_cfg);
	mpc7022_unseal_votable_destroy(chip);

#if IS_ENABLED(CONFIG_OPLUS_CHG_TEST_KIT)
	mpc7022_test_kit_unregister(chip);
#endif

	if (chip->ic_dev)
		devm_oplus_chg_ic_unregister(chip->dev, chip->ic_dev);
	chip->ic_dev = NULL;

	mutex_destroy(&chip->chip_mutex);
	mutex_destroy(&chip->calib_time_mutex);
	mutex_destroy(&chip->extended_cmd_access);
	mutex_destroy(&chip->block_access);
	mutex_destroy(&chip->seal_lock);
	mutex_destroy(&chip->balance.mode_lock);

	devm_kfree(&client->dev, chip);

#if (LINUX_VERSION_CODE < KERNEL_VERSION(6, 0, 0))
	return 0;
#else
	return;
#endif
}

static const struct of_device_id mpc7022_match[] = {
	{ .compatible = "oplus,mpc7022-battery" },
	{},
};

static const struct i2c_device_id mpc7022_id[] = {
	{ "mpc7022-battery", 0 },
	{},
};
MODULE_DEVICE_TABLE(i2c, mpc7022_id);

static struct i2c_driver mpc7022_i2c_driver = {
	.driver = {
		.name = "mpc7022-battery",
		.owner = THIS_MODULE,
		.of_match_table = mpc7022_match,
		.pm = &mpc7022_pm_ops,
	},
	.probe = mpc7022_driver_probe,
	.remove = mpc7022_driver_remove,
	.shutdown = mpc7022_reset,
	.id_table = mpc7022_id,
};

static __init int mpc7022_driver_init(void)
{
	return i2c_add_driver(&mpc7022_i2c_driver);
}

static __exit void mpc7022_driver_exit(void)
{
	i2c_del_driver(&mpc7022_i2c_driver);
}

oplus_chg_module_register(mpc7022_driver);

MODULE_DESCRIPTION("Driver for mpc7022 charger chip");
MODULE_LICENSE("GPL v2");
