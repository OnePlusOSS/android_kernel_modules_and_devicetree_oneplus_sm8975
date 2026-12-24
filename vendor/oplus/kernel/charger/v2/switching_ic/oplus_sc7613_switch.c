// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2026 Oplus. All rights reserved.
 * SC7613 branch current controller for parallel charging (OPLUS IC framework).
 */

#define pr_fmt(fmt) "[OPLUS_SC7613_SW]([%s][%d]): " fmt, __func__, __LINE__

#include <linux/bitops.h>
#include <linux/delay.h>
#include <linux/gpio.h>
#include <linux/i2c.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/of_gpio.h>
#include <linux/pinctrl/consumer.h>
#include <linux/device.h>
#include <linux/mutex.h>
#include <linux/atomic.h>
#include <linux/pm.h>
#include <oplus_chg_module.h>
#include <oplus_chg_ic.h>
#include <oplus_parallel.h>

#define SC7613_DEVICE_ID		0x0A
#define SC7613_REGNUM			0x1A
#define SC7613_DEFAULT_CHG_MA		4500
#define SC7613_DEFAULT_DSG_MA		2000
#define SC7613_DEFAULT_CHG_OCP_MA	9000
#define SC7613_CHG_OCP_BASE_MA		5000
#define SC7613_CHG_OCP_STEP_MA		1000
#define SC7613_I2C_DETECT_RETRY		5
#define SC7613_I2C_DETECT_RETRY_MS	20
#define SC7613_EN_SETTLE_MS		50

/* CTRL1 @0x0D: STB_EN[2:0] 101b=standby, 010b=exit standby */
#define SC7613_STB_EN_STANDBY		0x5
#define SC7613_STB_EN_EXIT		0x2

enum sc7613_reg_range {
	SC7613_ICHG_LIM,
	SC7613_IDSG_LIM1,
};

enum sc7613_fields {
	DEVICE_ID,
	ICHG_LIM,
	IDSG_LIM1,
	ICHG_LIM_DIS,
	IDSG_LIM1_DIS,
	VBAT_REG,
	CHG_OCP,
	STB_EN,
	F_MAX_FIELDS,
};

enum sc7613_reg {
	SC7613_REG_DEVICE_ID = 0x00,
	SC7613_REG_ICHG_LIM = 0x03,
	SC7613_REG_IDSG_LIM1 = 0x04,
	SC7613_REG_VBAT_REG = 0x06,
	SC7613_REG_CHG_OCP = 0x09,
	SC7613_REG_CTRL1 = 0x0D,
	SC7613_REG_CTRL3 = 0x0E,
};

struct sc_reg_field {
	u32 reg;
	u32 lsb;
	u32 msb;
};

#define SC_REG_FIELD(_reg, _lsb, _msb) { .reg = _reg, .lsb = _lsb, .msb = _msb }

static const struct sc_reg_field sc7613_reg_fields[] = {
	[DEVICE_ID] = SC_REG_FIELD(SC7613_REG_DEVICE_ID, 0, 3),
	[ICHG_LIM] = SC_REG_FIELD(SC7613_REG_ICHG_LIM, 0, 7),
	[IDSG_LIM1] = SC_REG_FIELD(SC7613_REG_IDSG_LIM1, 0, 7),
	[ICHG_LIM_DIS] = SC_REG_FIELD(SC7613_REG_CTRL3, 4, 4),
	[IDSG_LIM1_DIS] = SC_REG_FIELD(SC7613_REG_CTRL3, 3, 3),
	[VBAT_REG] = SC_REG_FIELD(SC7613_REG_VBAT_REG, 0, 7),
	[CHG_OCP] = SC_REG_FIELD(SC7613_REG_CHG_OCP, 3, 6),
	[STB_EN] = SC_REG_FIELD(SC7613_REG_CTRL1, 0, 2),
};

struct reg_range {
	u32 min;
	u32 max;
	u32 step;
	u32 offset;
};

static struct reg_range sc7613_reg_range[] = {
	[SC7613_ICHG_LIM] = { 0, 16000, 100, 0 },
	[SC7613_IDSG_LIM1] = { 50, 10000, 50, 0 },
};

struct oplus_sc7613_switch {
	struct device *dev;
	struct i2c_client *client;
	struct oplus_chg_ic_dev *ic_dev;
	struct mutex io_lock;
	atomic_t suspended;
	bool hw_enable;
	bool in_standby;
	int en_gpio;
	int chg_curr_ma;
	int dsg_curr_ma;
	int vbat_reg;
};

static void sc7613_en_gpio_set(struct oplus_sc7613_switch *chip, int level)
{
	if (!gpio_is_valid(chip->en_gpio))
		return;
	gpio_direction_output(chip->en_gpio, !!level);
}

static int sc7613_en_gpio_setup(struct oplus_sc7613_switch *chip)
{
	struct pinctrl *pinctrl;
	int rc;

	if (!gpio_is_valid(chip->en_gpio))
		return 0;

	pinctrl = devm_pinctrl_get_select_default(chip->dev);
	if (IS_ERR(pinctrl))
		chg_debug("pinctrl default not applied, rc=%ld\n", PTR_ERR(pinctrl));

	rc = devm_gpio_request_one(chip->dev, chip->en_gpio, GPIOF_OUT_INIT_HIGH,
				   "sc7613_en");
	if (rc < 0) {
		chg_err("request en gpio failed, gpio=%d rc=%d\n", chip->en_gpio, rc);
		return rc;
	}

	sc7613_en_gpio_set(chip, 1);
	chg_info("en-gpio(%d) output high\n", chip->en_gpio);
	return 0;
}

static bool sc7613_i2c_err_need_retry(int ret)
{
	return ret == -EAGAIN || ret == -ENXIO || ret == -ETIMEDOUT ||
	       ret == -EIO;
}

static bool sc7613_is_suspended(struct oplus_sc7613_switch *chip)
{
	return chip && atomic_read(&chip->suspended) != 0;
}

static bool sc7613_sysfs_io_blocked(struct oplus_sc7613_switch *chip)
{
	if (!chip || !chip->ic_dev || !chip->ic_dev->online)
		return true;
	return sc7613_is_suspended(chip);
}

static int sc7613_i2c_xfer_read_byte(struct oplus_sc7613_switch *chip, u8 reg, u8 *val)
{
	struct i2c_client *client = chip->client;
	struct i2c_msg xfer[2];
	int ret;

	xfer[0].addr = client->addr;
	xfer[0].flags = 0;
	xfer[0].len = 1;
	xfer[0].buf = &reg;

	xfer[1].addr = client->addr;
	xfer[1].flags = I2C_M_RD;
	xfer[1].len = 1;
	xfer[1].buf = val;

	ret = i2c_transfer(client->adapter, xfer, 2);
	if (ret != 2)
		return ret < 0 ? ret : -EIO;

	return 0;
}

static int sc7613_i2c_read_byte(struct oplus_sc7613_switch *chip, u8 reg, u8 *val)
{
	int ret;

	if (sc7613_is_suspended(chip))
		return -EAGAIN;

	ret = i2c_smbus_read_byte_data(chip->client, reg);
	if (ret < 0) {
		ret = sc7613_i2c_xfer_read_byte(chip, reg, val);
		if (ret < 0) {
			chg_err("reg 0x%02x read failed, ret=%d\n", reg, ret);
			return ret;
		}
		chg_info("reg 0x%02x read ok (i2c_xfer): val=0x%02x\n", reg, *val);
		return 0;
	}
	*val = (u8)ret;
	chg_info("reg 0x%02x read ok: val=0x%02x\n", reg, *val);
	return 0;
}

static int sc7613_i2c_write_byte(struct oplus_sc7613_switch *chip, u8 reg, u8 val)
{
	if (sc7613_is_suspended(chip))
		return -EAGAIN;

	return i2c_smbus_write_byte_data(chip->client, reg, val);
}

static int sc7613_field_read(struct oplus_sc7613_switch *chip,
			     enum sc7613_fields field, int *val)
{
	const struct sc_reg_field *f = &sc7613_reg_fields[field];
	u8 reg_val;
	u8 mask = GENMASK(f->msb, f->lsb);
	int ret;

	ret = sc7613_i2c_read_byte(chip, f->reg, &reg_val);
	if (ret < 0)
		return ret;

	*val = (reg_val & mask) >> f->lsb;
	return 0;
}

static int sc7613_field_write(struct oplus_sc7613_switch *chip,
				enum sc7613_fields field, int val)
{
	const struct sc_reg_field *f = &sc7613_reg_fields[field];
	u8 reg_val, tmp;
	u8 mask = GENMASK(f->msb, f->lsb);
	int ret;

	ret = sc7613_i2c_read_byte(chip, f->reg, &reg_val);
	if (ret < 0)
		return ret;

	tmp = (reg_val & ~mask) | ((val << f->lsb) & mask);
	if (tmp != reg_val)
		ret = sc7613_i2c_write_byte(chip, f->reg, tmp);
	return ret;
}

static u8 sc7613_val2reg(enum sc7613_reg_range id, u32 val)
{
	const struct reg_range *range = &sc7613_reg_range[id];

	if (val <= range->min)
		return 0;
	if (val >= range->max)
		return (range->max - range->offset) / range->step;
	return (val - range->offset) / range->step;
}

static int sc7613_reg2val(enum sc7613_reg_range id, u8 reg)
{
	const struct reg_range *range = &sc7613_reg_range[id];
	u32 val = reg * range->step + range->offset;

	if (val > range->max)
		val = range->max;
	return (int)val;
}

static int sc7613_hw_enable(struct oplus_sc7613_switch *chip)
{
	chg_info("auto enable hw for ic access\n");
	chip->hw_enable = true;
	if (gpio_is_valid(chip->en_gpio)) {
		sc7613_en_gpio_set(chip, 1);
		msleep(SC7613_EN_SETTLE_MS);
	}
	return 0;
}

static int sc7613_exit_standby_blind(struct oplus_sc7613_switch *chip)
{
	int ret;

	ret = sc7613_i2c_write_byte(chip, SC7613_REG_CTRL1, SC7613_STB_EN_EXIT);
	if (ret < 0)
		return ret;

	chip->in_standby = false;
	msleep(SC7613_I2C_DETECT_RETRY_MS);
	return 0;
}

static int sc7613_enter_standby(struct oplus_sc7613_switch *chip)
{
	int ret;

	if (chip->in_standby)
		return 0;

	ret = sc7613_field_write(chip, STB_EN, SC7613_STB_EN_STANDBY);
	if (ret < 0)
		return ret;

	chip->in_standby = true;
	chg_info("enter standby (CTRL1 STB_EN=101b)\n");
	return 0;
}

static int sc7613_exit_standby(struct oplus_sc7613_switch *chip)
{
	int ret;

	if (!chip->in_standby)
		return 0;

	ret = sc7613_field_write(chip, STB_EN, SC7613_STB_EN_EXIT);
	if (ret < 0)
		return ret;

	chip->in_standby = false;
	chg_info("exit standby (CTRL1 STB_EN=010b)\n");
	return 0;
}

static int sc7613_prepare_for_i2c(struct oplus_sc7613_switch *chip)
{
	if (gpio_is_valid(chip->en_gpio)) {
		sc7613_en_gpio_set(chip, 1);
		msleep(SC7613_EN_SETTLE_MS);
	}
	return sc7613_exit_standby_blind(chip);
}

static int sc7613_detect_device(struct oplus_sc7613_switch *chip)
{
	const struct sc_reg_field *f = &sc7613_reg_fields[DEVICE_ID];
	u8 reg_val = 0;
	u8 mask = GENMASK(f->msb, f->lsb);
	int dev_id, ret;
	int i;

	ret = sc7613_prepare_for_i2c(chip);
	if (ret < 0)
		chg_err("prepare i2c failed, ret=%d\n", ret);

	for (i = 0; i < SC7613_I2C_DETECT_RETRY; i++) {
		ret = sc7613_i2c_read_byte(chip, SC7613_REG_DEVICE_ID, &reg_val);
		if (ret >= 0)
			break;
		chg_err("reg 0x%02x read failed, ret=%d (try %d/%d), addr=0x%02x\n",
			SC7613_REG_DEVICE_ID, ret, i + 1, SC7613_I2C_DETECT_RETRY,
			chip->client->addr);
		if (!sc7613_i2c_err_need_retry(ret))
			return ret;
		if (i == 1)
			sc7613_exit_standby_blind(chip);
		if (i < SC7613_I2C_DETECT_RETRY - 1)
			msleep(SC7613_I2C_DETECT_RETRY_MS);
	}
	if (ret < 0) {
		chg_err("read device id failed, ret=%d\n", ret);
		return sc7613_i2c_err_need_retry(ret) ? -EAGAIN : ret;
	}
	dev_id = (reg_val & mask) >> f->lsb;
	if (dev_id != SC7613_DEVICE_ID) {
		chg_err("device id 0x%x expect 0x%x (reg 0x%02x raw=0x%02x)\n",
			dev_id, SC7613_DEVICE_ID, SC7613_REG_DEVICE_ID, reg_val);
		return -ENODEV;
	}
	chg_info("device_id 0x%x verified (expect 0x%x)\n", dev_id, SC7613_DEVICE_ID);
	return 0;
}

static int sc7613_apply_currents(struct oplus_sc7613_switch *chip)
{
	int ret;

	if (!chip->hw_enable)
		return 0;

	ret = sc7613_exit_standby(chip);
	if (ret < 0)
		return ret;

	ret = sc7613_field_write(chip, ICHG_LIM_DIS, 0);
	if (ret < 0)
		return ret;
	ret = sc7613_field_write(chip, IDSG_LIM1_DIS, 0);
	if (ret < 0)
		return ret;
	ret = sc7613_field_write(chip, ICHG_LIM, sc7613_val2reg(SC7613_ICHG_LIM, chip->chg_curr_ma));
	if (ret < 0)
		return ret;
	return sc7613_field_write(chip, IDSG_LIM1,
				  sc7613_val2reg(SC7613_IDSG_LIM1, chip->dsg_curr_ma));
}

static int oplus_sc7613_set_enable(struct oplus_chg_ic_dev *ic_dev, bool enable)
{
	struct oplus_sc7613_switch *chip = oplus_chg_ic_get_drvdata(ic_dev);
	int ret;

	if (!chip)
		return -EINVAL;

	mutex_lock(&chip->io_lock);

	chg_info("enable=%d\n", enable);
	chip->hw_enable = enable;
	if (gpio_is_valid(chip->en_gpio))
		sc7613_en_gpio_set(chip, !!enable);

	if (enable) {
		ret = sc7613_apply_currents(chip);
	} else {
		ret = sc7613_field_write(chip, ICHG_LIM, 0);
		if (ret < 0)
			goto out;
		ret = sc7613_field_write(chip, IDSG_LIM1, 0);
	}

out:
	mutex_unlock(&chip->io_lock);
	return ret;
}

static int oplus_sc7613_get_enable(struct oplus_chg_ic_dev *ic_dev, bool *enable)
{
	struct oplus_sc7613_switch *chip = oplus_chg_ic_get_drvdata(ic_dev);

	if (!chip || !enable)
		return -EINVAL;

	*enable = chip->hw_enable;
	return 0;
}

static int sc7613_set_chgfast_curr_locked(struct oplus_sc7613_switch *chip, int curr_ma)
{
	int ret;

	ret = sc7613_hw_enable(chip);
	if (ret < 0)
		return ret;

	chip->chg_curr_ma = curr_ma;
	chg_info("chg_curr_ma=%d\n", curr_ma);
	ret = sc7613_exit_standby(chip);
	if (ret < 0)
		return ret;
	ret = sc7613_field_write(chip, ICHG_LIM_DIS, 0);
	if (ret < 0)
		return ret;
	return sc7613_field_write(chip, ICHG_LIM,
				  sc7613_val2reg(SC7613_ICHG_LIM, curr_ma));
}

static int sc7613_disable_charge_locked(struct oplus_sc7613_switch *chip)
{
	int ret;

	ret = sc7613_hw_enable(chip);
	if (ret < 0)
		return ret;
	chip->chg_curr_ma = 0;
	ret = sc7613_exit_standby(chip);
	if (ret < 0)
		return ret;
	ret = sc7613_field_write(chip, ICHG_LIM, 0);
	if (ret < 0)
		return ret;
	return sc7613_enter_standby(chip);
}

static int oplus_sc7613_set_chgfast_curr(struct oplus_chg_ic_dev *ic_dev, int curr_ma)
{
	struct oplus_sc7613_switch *chip = oplus_chg_ic_get_drvdata(ic_dev);
	int ret;

	if (!chip)
		return -EINVAL;

	mutex_lock(&chip->io_lock);
	ret = sc7613_set_chgfast_curr_locked(chip, curr_ma);
	mutex_unlock(&chip->io_lock);
	return ret;
}

static int oplus_sc7613_set_dsg_curr(struct oplus_chg_ic_dev *ic_dev, int curr_ma)
{
	struct oplus_sc7613_switch *chip = oplus_chg_ic_get_drvdata(ic_dev);
	int ret;

	if (!chip)
		return -EINVAL;

	mutex_lock(&chip->io_lock);

	ret = sc7613_hw_enable(chip);
	if (ret < 0)
		goto out;

	chip->dsg_curr_ma = curr_ma;
	chg_info("dsg_curr_ma=%d\n", curr_ma);
	ret = sc7613_exit_standby(chip);
	if (ret < 0)
		goto out;
	ret = sc7613_field_write(chip, IDSG_LIM1_DIS, 0);
	if (ret < 0)
		goto out;
	ret = sc7613_field_write(chip, IDSG_LIM1,
				 sc7613_val2reg(SC7613_IDSG_LIM1, curr_ma));

out:
	mutex_unlock(&chip->io_lock);
	return ret;
}

static int oplus_sc7613_get_chgfast_curr(struct oplus_chg_ic_dev *ic_dev, int *curr_ma)
{
	struct oplus_sc7613_switch *chip = oplus_chg_ic_get_drvdata(ic_dev);
	int reg_val, ret;

	if (!chip || !curr_ma)
		return -EINVAL;

	mutex_lock(&chip->io_lock);

	ret = sc7613_hw_enable(chip);
	if (ret < 0)
		goto out;

	ret = sc7613_field_read(chip, ICHG_LIM, &reg_val);
	if (ret < 0)
		goto out;

	chip->chg_curr_ma = sc7613_reg2val(SC7613_ICHG_LIM, (u8)reg_val);
	*curr_ma = chip->chg_curr_ma;
	chg_info("get chg_curr_ma=%d (reg=0x%02x)\n", *curr_ma, reg_val);

out:
	mutex_unlock(&chip->io_lock);
	return ret;
}

static int oplus_sc7613_get_dsg_curr(struct oplus_chg_ic_dev *ic_dev, int *curr_ma)
{
	struct oplus_sc7613_switch *chip = oplus_chg_ic_get_drvdata(ic_dev);
	int reg_val, ret;

	if (!chip || !curr_ma)
		return -EINVAL;

	mutex_lock(&chip->io_lock);

	ret = sc7613_hw_enable(chip);
	if (ret < 0)
		goto out;

	ret = sc7613_field_read(chip, IDSG_LIM1, &reg_val);
	if (ret < 0)
		goto out;

	chip->dsg_curr_ma = sc7613_reg2val(SC7613_IDSG_LIM1, (u8)reg_val);
	*curr_ma = chip->dsg_curr_ma;
	chg_info("get dsg_curr_ma=%d (reg=0x%02x)\n", *curr_ma, reg_val);

out:
	mutex_unlock(&chip->io_lock);
	return ret;
}

static int oplus_sc7613_enable_charge(struct oplus_chg_ic_dev *ic_dev, bool enable)
{
	struct oplus_sc7613_switch *chip = oplus_chg_ic_get_drvdata(ic_dev);
	int ret;

	if (!chip)
		return -EINVAL;

	chg_info("charge_enable=%d\n", enable);

	mutex_lock(&chip->io_lock);
	if (enable)
		ret = sc7613_set_chgfast_curr_locked(chip, chip->chg_curr_ma);
	else
		ret = sc7613_disable_charge_locked(chip);
	mutex_unlock(&chip->io_lock);
	return ret;
}

static int oplus_sc7613_get_charge_enable(struct oplus_chg_ic_dev *ic_dev, bool *enable)
{
	struct oplus_sc7613_switch *chip = oplus_chg_ic_get_drvdata(ic_dev);

	if (!chip || !enable)
		return -EINVAL;

	*enable = chip->chg_curr_ma > 0;
	return 0;
}

static int oplus_sc7613_get_device_type(struct oplus_chg_ic_dev *ic_dev, int *type)
{
	if (!type)
		return -EINVAL;

	*type = PARALLEL_SWITCH_IC;
	return 0;
}

static int oplus_sc7613_init(struct oplus_chg_ic_dev *ic_dev)
{
	struct oplus_sc7613_switch *chip = oplus_chg_ic_get_drvdata(ic_dev);
	int ret;

	if (!chip)
		return -EINVAL;

	mutex_lock(&chip->io_lock);

	ret = sc7613_detect_device(chip);
	if (ret < 0)
		goto out;

	ret = sc7613_exit_standby(chip);
	if (ret < 0)
		goto out;

	ret = sc7613_field_write(chip, CHG_OCP,
		(SC7613_DEFAULT_CHG_OCP_MA - SC7613_CHG_OCP_BASE_MA) /
		SC7613_CHG_OCP_STEP_MA);
	if (ret < 0)
		goto out;

	if (chip->vbat_reg > 0) {
		ret = sc7613_field_write(chip, VBAT_REG, chip->vbat_reg);
		if (ret < 0)
			goto out;
	}

	chip->hw_enable = true;
	chip->in_standby = false;
	chip->chg_curr_ma = SC7613_DEFAULT_CHG_MA;
	chip->dsg_curr_ma = SC7613_DEFAULT_DSG_MA;

	ret = sc7613_apply_currents(chip);
	if (ret < 0)
		goto out;

	ic_dev->online = true;
	chg_info("init ok, PARALLEL_SWITCH_IC, chg %dmA dsg %dmA chg_ocp %dmA\n",
		 chip->chg_curr_ma, chip->dsg_curr_ma, SC7613_DEFAULT_CHG_OCP_MA);
	ret = PARALLEL_SWITCH_IC;

out:
	mutex_unlock(&chip->io_lock);
	return ret;
}

static ssize_t sc7613_show_registers(struct device *dev,
				     struct device_attribute *attr, char *buf)
{
	struct oplus_sc7613_switch *chip = dev_get_drvdata(dev);
	u8 addr, val;
	int len, idx = 0;
	int ret;

	if (!chip)
		return -EINVAL;

	mutex_lock(&chip->io_lock);

	idx = snprintf(buf, PAGE_SIZE, "%s:\n", "oplus_sc7613_switch");
	if (sc7613_sysfs_io_blocked(chip)) {
		idx += snprintf(buf + idx, PAGE_SIZE - idx,
				"IO blocked (offline or suspend)\n");
		goto out;
	}

	ret = sc7613_prepare_for_i2c(chip);
	if (ret < 0)
		chg_err("prepare i2c for register dump failed, ret=%d\n", ret);

	for (addr = 0x0; addr <= SC7613_REGNUM; addr++) {
		if (sc7613_sysfs_io_blocked(chip))
			break;
		ret = sc7613_i2c_read_byte(chip, addr, &val);
		if (ret == 0) {
			if (idx >= PAGE_SIZE)
				break;
			len = snprintf(buf + idx, PAGE_SIZE - idx,
				       "Reg[%x] = 0x%x\n", addr, val);
			if (len <= 0)
				break;
			idx += len;
		}
	}

out:
	mutex_unlock(&chip->io_lock);
	return idx;
}

static ssize_t sc7613_store_register(struct device *dev,
				     struct device_attribute *attr,
				     const char *buf, size_t count)
{
	struct oplus_sc7613_switch *chip = dev_get_drvdata(dev);
	unsigned int reg, val;
	int ret;

	if (!chip)
		return -EINVAL;

	if (sscanf(buf, "%x %x", &reg, &val) != 2 || reg > SC7613_REGNUM)
		return -EINVAL;

	mutex_lock(&chip->io_lock);

	if (sc7613_sysfs_io_blocked(chip)) {
		ret = -EAGAIN;
		goto out;
	}

	ret = sc7613_prepare_for_i2c(chip);
	if (ret < 0)
		goto out;

	ret = sc7613_i2c_write_byte(chip, (u8)reg, (u8)val);
	if (ret < 0)
		goto out;

	ret = (int)count;

out:
	mutex_unlock(&chip->io_lock);
	return ret;
}

static DEVICE_ATTR(registers, 0660, sc7613_show_registers, sc7613_store_register);

static void sc7613_create_device_node(struct device *dev)
{
	device_create_file(dev, &dev_attr_registers);
}

static int oplus_sc7613_exit(struct oplus_chg_ic_dev *ic_dev)
{
	if (!ic_dev->online)
		return 0;

	oplus_sc7613_set_enable(ic_dev, false);
	ic_dev->online = false;
	return 0;
}

static struct oplus_chg_ic_virq sc7613_virq_table[] = {
	{.virq_id = OPLUS_IC_VIRQ_ERR},
};

static void *oplus_sc7613_get_func(struct oplus_chg_ic_dev *ic_dev,
				   enum oplus_chg_ic_func func_id)
{
	if (!ic_dev->online && func_id != OPLUS_IC_FUNC_INIT &&
	    func_id != OPLUS_IC_FUNC_EXIT) {
		chg_err("%s offline\n", ic_dev->name);
		return NULL;
	}

	switch (func_id) {
	case OPLUS_IC_FUNC_INIT:
		return OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_INIT, oplus_sc7613_init);
	case OPLUS_IC_FUNC_EXIT:
		return OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_EXIT, oplus_sc7613_exit);
	case OPLUS_IC_FUNC_SET_HW_ENABLE:
		return OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_SET_HW_ENABLE,
					       oplus_sc7613_set_enable);
	case OPLUS_IC_FUNC_GET_HW_ENABLE:
		return OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GET_HW_ENABLE,
					       oplus_sc7613_get_enable);
	case OPLUS_IC_FUNC_GET_DEVICE_TYPE:
		return OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GET_DEVICE_TYPE,
					       oplus_sc7613_get_device_type);
	case OPLUS_IC_FUNC_SWITCH_SET_CHGFAST_CURR:
		return OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_SWITCH_SET_CHGFAST_CURR,
					       oplus_sc7613_set_chgfast_curr);
	case OPLUS_IC_FUNC_SWITCH_SET_DSG_CURR:
		return OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_SWITCH_SET_DSG_CURR,
					       oplus_sc7613_set_dsg_curr);
	case OPLUS_IC_FUNC_SWITCH_ENABLE_CHARGE:
		return OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_SWITCH_ENABLE_CHARGE,
					       oplus_sc7613_enable_charge);
	case OPLUS_IC_FUNC_SWITCH_GET_CHGFAST_CURR:
		return OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_SWITCH_GET_CHGFAST_CURR,
					       oplus_sc7613_get_chgfast_curr);
	case OPLUS_IC_FUNC_SWITCH_GET_DSG_CURR:
		return OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_SWITCH_GET_DSG_CURR,
					       oplus_sc7613_get_dsg_curr);
	case OPLUS_IC_FUNC_SWITCH_GET_CHARGE_ENABLE:
		return OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_SWITCH_GET_CHARGE_ENABLE,
					       oplus_sc7613_get_charge_enable);
	default:
		chg_err("func %d not supported\n", func_id);
		return NULL;
	}
}

static int oplus_sc7613_parse_dt(struct oplus_sc7613_switch *chip)
{
	struct device_node *np = chip->dev->of_node;
	u32 val;
	int ret;

	ret = of_property_read_u32(np, "sc7613,vbat_reg", &val);
	if (ret == 0)
		chip->vbat_reg = (int)val;

	chip->en_gpio = of_get_named_gpio(np, "oplus,en-gpio", 0);
	return 0;
}

#if (LINUX_VERSION_CODE >= KERNEL_VERSION(6, 3, 0))
static int oplus_sc7613_probe(struct i2c_client *client)
#else
static int oplus_sc7613_probe(struct i2c_client *client,
			      const struct i2c_device_id *id)
#endif
{
	struct oplus_sc7613_switch *chip;
	struct oplus_chg_ic_cfg ic_cfg = { 0 };
	enum oplus_chg_ic_type ic_type;
	int ic_index;
	int rc;

	chip = devm_kzalloc(&client->dev, sizeof(*chip), GFP_KERNEL);
	if (!chip)
		return -ENOMEM;

	chip->dev = &client->dev;
	chip->client = client;
	mutex_init(&chip->io_lock);
	atomic_set(&chip->suspended, 0);
	i2c_set_clientdata(client, chip);

	oplus_sc7613_parse_dt(chip);
	rc = sc7613_en_gpio_setup(chip);
	if (rc < 0)
		return rc;

	chg_info("i2c client addr=0x%02x (7-bit), bus=%s\n",
		 client->addr, client->adapter->name);

	rc = of_property_read_u32(chip->dev->of_node, "oplus,ic_type", &ic_type);
	if (rc < 0) {
		chg_err("no oplus,ic_type, rc=%d\n", rc);
		return rc;
	}
	rc = of_property_read_u32(chip->dev->of_node, "oplus,ic_index", &ic_index);
	if (rc < 0) {
		chg_err("no oplus,ic_index, rc=%d\n", rc);
		return rc;
	}

	ic_cfg.name = client->dev.of_node->name;
	ic_cfg.index = ic_index;
	snprintf(ic_cfg.manu_name, OPLUS_CHG_IC_MANU_NAME_MAX - 1, "parallel-sc7613");
	snprintf(ic_cfg.fw_id, OPLUS_CHG_IC_FW_ID_MAX - 1, "0x00");
	ic_cfg.type = ic_type;
	ic_cfg.get_func = oplus_sc7613_get_func;
	ic_cfg.virq_data = sc7613_virq_table;
	ic_cfg.virq_num = ARRAY_SIZE(sc7613_virq_table);
	ic_cfg.of_node = chip->dev->of_node;
	chip->ic_dev = devm_oplus_chg_ic_register(chip->dev, &ic_cfg);
	if (!chip->ic_dev)
		return -ENODEV;

	sc7613_create_device_node(chip->dev);

	/* Defer I2C detect to OPLUS_IC_FUNC_INIT (virtual_switching / parallel). */
	chg_info("probe %s ok, wait ic init\n", ic_cfg.name);
	return 0;
}

#if (LINUX_VERSION_CODE >= KERNEL_VERSION(6, 12, 0))
static void oplus_sc7613_remove(struct i2c_client *client)
#else
static int oplus_sc7613_remove(struct i2c_client *client)
#endif
{
	struct oplus_sc7613_switch *chip = i2c_get_clientdata(client);

	if (chip && chip->dev)
		device_remove_file(chip->dev, &dev_attr_registers);

	if (chip && chip->ic_dev && chip->ic_dev->online)
		oplus_sc7613_exit(chip->ic_dev);
#if (LINUX_VERSION_CODE < KERNEL_VERSION(6, 12, 0))
	return 0;
#endif
}

#ifdef CONFIG_PM_SLEEP
static int oplus_sc7613_suspend(struct device *dev)
{
	struct oplus_sc7613_switch *chip = dev_get_drvdata(dev);

	if (chip)
		atomic_set(&chip->suspended, 1);
	return 0;
}

static int oplus_sc7613_resume(struct device *dev)
{
	struct oplus_sc7613_switch *chip = dev_get_drvdata(dev);

	if (chip)
		atomic_set(&chip->suspended, 0);
	return 0;
}

static const struct dev_pm_ops oplus_sc7613_pm_ops = {
	SET_SYSTEM_SLEEP_PM_OPS(oplus_sc7613_suspend, oplus_sc7613_resume)
};
#endif

static const struct of_device_id oplus_sc7613_match[] = {
	{.compatible = "oplus,sc7613-switch"},
	{.compatible = "southchip,sc7613"},
	{},
};
MODULE_DEVICE_TABLE(of, oplus_sc7613_match);

static struct i2c_driver oplus_sc7613_driver = {
	.driver = {
		.name = "oplus_sc7613_switch",
		.of_match_table = oplus_sc7613_match,
#ifdef CONFIG_PM_SLEEP
		.pm = &oplus_sc7613_pm_ops,
#endif
	},
	.probe = oplus_sc7613_probe,
	.remove = oplus_sc7613_remove,
};

static __init int oplus_sc7613_switch_init(void)
{
	return i2c_add_driver(&oplus_sc7613_driver);
}

static __exit void oplus_sc7613_switch_exit(void)
{
	i2c_del_driver(&oplus_sc7613_driver);
}

oplus_chg_module_early_register(oplus_sc7613_switch);

MODULE_DESCRIPTION("Oplus SC7613 parallel branch switch driver");
MODULE_LICENSE("GPL v2");
