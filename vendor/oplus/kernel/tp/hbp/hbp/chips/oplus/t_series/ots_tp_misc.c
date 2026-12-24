// SPDX-License-Identifier: GPL-2.0-only
/*
 * Oplus Touchscreen Driver
 * Copyright (C) 2020 - 2021 Oplus, Inc.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be a reference
 * to you, when you are integrating the Oplus touch platform touch IC into your system,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 */

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/slab.h>
#include <linux/vmalloc.h>
#include <linux/uaccess.h>
#include <linux/fs.h>
#include <linux/list.h>
#include <linux/ioctl.h>
#ifdef CONFIG_COMPAT
#include <linux/compat.h>
#endif

#include "ots_tp.h"

#include "../../../utils/debug.h"


#define OTS_MISC_DEV_NAME "ots_tp_tool"

#define OTS_IOC_MAGIC 'G'
#define NEGLECT_SIZE_MASK (~(_IOC_SIZEMASK << _IOC_SIZESHIFT))

#define OTS_IOC_IRQ_EN _IO(OTS_IOC_MAGIC, 0)
#define OTS_IOC_DEV_RST _IO(OTS_IOC_MAGIC, 1)
#define OTS_IOC_SEND_CMD (_IOW(OTS_IOC_MAGIC, 2, u8) & NEGLECT_SIZE_MASK)
#define OTS_IOC_SEND_CFG (_IOW(OTS_IOC_MAGIC, 3, u8) & NEGLECT_SIZE_MASK)
#define OTS_IOC_ASYNC_RD (_IOR(OTS_IOC_MAGIC, 4, u8) & NEGLECT_SIZE_MASK)
#define OTS_IOC_SYNC_RD (_IOR(OTS_IOC_MAGIC, 5, u8) & NEGLECT_SIZE_MASK)
#define OTS_IOC_ASYNC_WR (_IOW(OTS_IOC_MAGIC, 6, u8) & NEGLECT_SIZE_MASK)
#define OTS_IOC_READ_CFG (_IOW(OTS_IOC_MAGIC, 7, u8) & NEGLECT_SIZE_MASK)
#define OTS_IOC_ESD_EN _IO(OTS_IOC_MAGIC, 8)
#define OTS_IOC_TOOLS_VER (_IOR(OTS_IOC_MAGIC, 9, u8) & NEGLECT_SIZE_MASK)
#define OTS_IOC_CTRL_SYNC \
	(_IOW(OTS_IOC_MAGIC, 10, u8) & NEGLECT_SIZE_MASK)

#define MAX_BUF_LENGTH (16 * 1024)

#define TOOL_MSG_HEAD_LEN	20

/* read data asynchronous,
 * success return data length, otherwise return < 0
 */
static int async_read(struct ots_core *ts, void __user *arg)
{
	u8 *databuf = NULL;
	int ret = 0;
	u32 reg_addr, length;
	u8 msg_head[TOOL_MSG_HEAD_LEN];
	const struct ots_hw_bus_ops *hw_ops = ts->hw_ops;

	ret = copy_from_user(msg_head, arg, TOOL_MSG_HEAD_LEN);
	if (ret)
		return -EFAULT;

	reg_addr = msg_head[0] + (msg_head[1] << 8) +
		   (msg_head[2] << 16) + (msg_head[3] << 24);
	length = msg_head[4] + (msg_head[5] << 8) +
		 (msg_head[6] << 16) + (msg_head[7] << 24);
	if (length > MAX_BUF_LENGTH) {
		hbp_err("buffer too long:%d > %d\n", length, MAX_BUF_LENGTH);
		return -EINVAL;
	}
	databuf = vzalloc(length);
	if (!databuf)
		return -ENOMEM;

	if (hw_ops->read(ts, reg_addr, databuf, length)) {
		ret = -EBUSY;
		hbp_err("tool async read failed\n");
		goto err_out;
	}
	ret = copy_to_user((u8 *)arg + TOOL_MSG_HEAD_LEN, databuf, length);
	if (ret) {
		ret = -EFAULT;
		hbp_err("Copy_to_user failed\n");
		goto err_out;
	}
	ret = length;
err_out:
	vfree(databuf);
	return ret;
}

/* write data to i2c asynchronous,
 * success return bytes write, else return <= 0
 */
static int async_write(struct ots_core *ts, void __user *arg)
{
	u8 *databuf;
	int ret = 0;
	u32 reg_addr, length;
	u8 msg_head[TOOL_MSG_HEAD_LEN];
	const struct ots_hw_bus_ops *hw_ops = ts->hw_ops;

	ret = copy_from_user(msg_head, arg, TOOL_MSG_HEAD_LEN);
	if (ret) {
		hbp_err("copy_from_user failed\n");
		return -EFAULT;
	}
	reg_addr = msg_head[0] + (msg_head[1] << 8) +
		   (msg_head[2] << 16) + (msg_head[3] << 24);
	length = msg_head[4] + (msg_head[5] << 8) +
		 (msg_head[6] << 16) + (msg_head[7] << 24);
	if (length > MAX_BUF_LENGTH) {
		hbp_err("buffer too long:%d > %d\n", length, MAX_BUF_LENGTH);
		return -EINVAL;
	}

	databuf = vzalloc(length);
	if (!databuf)
		return -ENOMEM;

	ret = copy_from_user(databuf, (u8 *)arg + TOOL_MSG_HEAD_LEN, length);
	if (ret) {
		ret = -EFAULT;
		hbp_err("Copy data from user failed\n");
		goto err_out;
	}

	if (hw_ops->write(ts, reg_addr, databuf, length) < 0) {
		ret = -EBUSY;
		hbp_err("Write data to device failed\n");
	} else {
		ret = length;
	}

err_out:
	vfree(databuf);
	return ret;
}

/**
 * ots_misc_ioctl - ioctl implementation
 *
 * @filp: Pointer to file opened
 * @cmd: Ioctl opertion command
 * @arg: Command data
 * Returns >=0 - succeed, else failed
 */
static long ots_misc_ioctl(struct file *filp, unsigned int cmd, unsigned long arg)
{
	struct ots_core *ts = container_of(filp->private_data,
					     struct ots_core, tool_misc_dev);
	const struct ots_hw_bus_ops *hw_ops = ts->hw_ops;
	u8 val = 0;
	int ret = 0;

	if (_IOC_TYPE(cmd) != OTS_IOC_MAGIC) {
		hbp_err("bad ioctl magic: %c\n", _IOC_TYPE(cmd));
		return -ENOTTY;
	}

	switch (cmd & NEGLECT_SIZE_MASK) {
	case OTS_IOC_IRQ_EN:
		hbp_info("irq enable arg %ld\n", arg);
		break;
	case OTS_IOC_ESD_EN:
		hbp_err("esd control not supported\n");
		ret = -EINVAL;
		break;
	case OTS_IOC_DEV_RST:
		hw_ops->write(ts, ts->board_data.dev_rst_addr, &val, 1);
		break;
	case OTS_IOC_SEND_CMD:
		hbp_err("send_cmd ioctl removed\n");
		ret = -EINVAL;
		break;
	case OTS_IOC_SEND_CFG:
		hbp_err("send_cfg ioctl removed\n");
		ret = -EINVAL;
		break;
	case OTS_IOC_READ_CFG:
		hbp_err("read_cfg ioctl removed\n");
		ret = -EINVAL;
		break;
	case OTS_IOC_ASYNC_RD:
		ret = async_read(ts, (void __user *)arg);
		if (ret < 0)
			hbp_err("async read failed\n");
		break;
	case OTS_IOC_SYNC_RD:
		hbp_info("sync read not supported\n");
		break;
	case OTS_IOC_ASYNC_WR:
		ret = async_write(ts, (void __user *)arg);
		if (ret < 0)
			hbp_err("async write failed\n");
		break;
	case OTS_IOC_TOOLS_VER:
		break;
	case OTS_IOC_CTRL_SYNC:
		hbp_info("ctrl sync not supported\n");
		break;
	default:
		hbp_err("invalid ioctl cmd\n");
		ret = -ENOTTY;
		break;
	}

	return ret;
}

#ifdef CONFIG_COMPAT
static long ots_misc_compat_ioctl(struct file *file, unsigned int cmd,
				      unsigned long arg)
{
	void __user *arg32 = compat_ptr(arg);

	if (!file->f_op || !file->f_op->unlocked_ioctl)
		return -ENOTTY;
	return file->f_op->unlocked_ioctl(file, cmd, (unsigned long)arg32);
}
#endif

static int ots_misc_open(struct inode *inode, struct file *filp)
{
	hbp_info("success open tools\n");
	return 0;
}

static int ots_misc_release(struct inode *inode, struct file *filp)
{
	hbp_info("release tools\n");
	return 0;
}

static const struct file_operations ots_misc_fops = {
	.open = ots_misc_open,
	.release = ots_misc_release,
	.unlocked_ioctl = ots_misc_ioctl,
#ifdef CONFIG_COMPAT
	.compat_ioctl = ots_misc_compat_ioctl,
#endif
};

/**
 * ots_misc_init - init oplus tools device and register a miscdevice
 *
 * return: 0 success, else failed
 */
int ots_misc_dev_register(struct ots_core *ts)
{
	struct miscdevice *miscdev = &ts->tool_misc_dev;
	int ret;

	scnprintf(ts->tool_misc_dev_name, sizeof(ts->tool_misc_dev_name),
		  "%s", OTS_MISC_DEV_NAME);

	miscdev->minor = MISC_DYNAMIC_MINOR;
	miscdev->name = ts->tool_misc_dev_name;
	miscdev->fops = &ots_misc_fops;
	ret = misc_register(miscdev);
	if (ret)
		hbp_err("Debug tools miscdev register failed\n");
	else
		hbp_info("Debug tools miscdev register success\n");

	return ret;
}

void ots_misc_dev_unregister(struct ots_core *ts)
{
	struct miscdevice *miscdev = &ts->tool_misc_dev;

	misc_deregister(miscdev);
	hbp_info("Debug tools miscdev exit\n");
}
