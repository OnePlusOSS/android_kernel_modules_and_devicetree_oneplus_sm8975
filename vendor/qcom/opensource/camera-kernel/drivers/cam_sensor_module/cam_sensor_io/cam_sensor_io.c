// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (c) 2017-2019, The Linux Foundation. All rights reserved.
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 */

#include "cam_sensor_io.h"
#include "cam_sensor_i2c.h"
#include "cam_sensor_i3c.h"
#include "cam_common_util.h"
#include <linux/completion.h>
#include <linux/pm_runtime.h>
#ifdef OPLUS_FEATURE_CAMERA_COMMON
#include "cam_trace.h"
#endif

static int32_t camera_qup_i3c_activate(struct camera_io_master *io_master_info)
{
	struct cam_sensor_qup_client *qup = io_master_info->qup_client;
	int rc = 0;

	if (!qup->i3c_client) {
		long time_left;

		if (!io_master_info->i3c_probe_completion) {
			CAM_ERR(CAM_SENSOR_IO, "%s: I3C probe completion not set",
				io_master_info->sensor_name);
			return -EINVAL;
		}
		time_left = cam_common_wait_for_completion_timeout(
			io_master_info->i3c_probe_completion,
			msecs_to_jiffies(CAM_I3C_DEV_PROBE_TIMEOUT_MS));
		if (!time_left) {
			CAM_ERR(CAM_SENSOR_IO, "%s: I3C probe timed out",
				io_master_info->sensor_name);
			return -ETIMEDOUT;
		}
		if (!qup->i3c_client) {
			CAM_ERR(CAM_SENSOR_IO,
				"%s: i3c_client still NULL after probe completion — expected cam_sensor_i3c_driver_probe() in another thread to populate it",
				io_master_info->sensor_name);
			return -EINVAL;
		}
	}
	if (qup->pm_ctrl_client_enable) {
		struct device *parent_dev = qup->i3c_client->dev.parent;

		if (parent_dev) {
			if (qup->i3c_wait_for_hotjoin &&
				parent_dev->of_node &&
				parent_dev->of_node->data)
				*(uint32_t *)(parent_dev->of_node->data) = 1;
			CAM_DBG(CAM_SENSOR_IO, "%s: I3C_MASTER: Calling get_sync",
				io_master_info->sensor_name);
			rc = pm_runtime_get_sync(parent_dev);
			if (rc < 0)
				CAM_WARN(CAM_SENSOR_IO,
					"Fail I3C get_sync rc: %d for parent: %s",
					rc, dev_name(parent_dev));
			if (qup->i3c_wait_for_hotjoin &&
				parent_dev->of_node &&
				parent_dev->of_node->data)
				*(uint32_t *)(parent_dev->of_node->data) = 0;
			qup->i3c_wait_for_hotjoin = false;
		}
	}
	qup->qup_io_active = true;
	return 0;
}

static int camera_cci_io_init(struct camera_io_master *io)
{
	io->cci_client->cci_subdev = cam_cci_get_subdev(io->cci_client->cci_device);
	return cam_sensor_cci_i2c_util(io->cci_client, MSM_CCI_INIT);
}

static int camera_i2c_io_init(struct camera_io_master *io)
{
	struct cam_sensor_qup_client *qup = io->qup_client;
	int rc = 0;

	if (!qup) {
		CAM_ERR(CAM_SENSOR_IO, "%s: I2C qup_client not set", io->sensor_name);
		return -EINVAL;
	}
	if (qup->i2c_client && qup->i2c_client->adapter && qup->pm_ctrl_client_enable) {
		CAM_DBG(CAM_SENSOR_IO, "%s: I2C_MASTER: Calling get_sync", io->sensor_name);
		rc = pm_runtime_get_sync(qup->i2c_client->adapter->dev.parent);
		if (rc < 0) {
			CAM_ERR(CAM_SENSOR_IO, "Failed to get sync rc: %d", rc);
			return -EINVAL;
		}
	}
	qup->qup_io_active = true;
	return 0;
}

static int camera_i3c_io_init(struct camera_io_master *io)
{
	struct cam_sensor_qup_client *qup = io->qup_client;

	if (!qup || !qup->i3c_client) {
		CAM_DBG(CAM_SENSOR_IO,
			"%s: I3C probe not done (qup:%s i3c:%s), deferring to first transfer",
			io->sensor_name,
			qup ? "set" : "NULL",
			(qup && qup->i3c_client) ? "set" : "NULL");
		return 0;
	}
	if (qup->i3c_wait_for_hotjoin) {
		/*
		 * Sensor not yet powered; Hot Join wait must happen after
		 * cam_sensor_core_power_up. Defer to first transfer.
		 */
		CAM_DBG(CAM_SENSOR_IO,
			"%s: I3C Hot Join pending, deferring get_sync to first transfer",
			io->sensor_name);
		return 0;
	}
	return camera_qup_i3c_activate(io);
}

static int camera_cci_io_release(struct camera_io_master *io)
{
	return cam_sensor_cci_i2c_util(io->cci_client, MSM_CCI_RELEASE);
}

static int camera_i2c_io_release(struct camera_io_master *io)
{
	struct cam_sensor_qup_client *qup = io->qup_client;

	if (!qup)
		return 0;

	if (qup->qup_io_active && qup->i2c_client && qup->i2c_client->adapter &&
		qup->pm_ctrl_client_enable) {
		CAM_DBG(CAM_SENSOR_IO, "%s: I2C_MASTER: Calling put_sync", io->sensor_name);
		pm_runtime_put_sync(qup->i2c_client->adapter->dev.parent);
	}
	qup->qup_io_active = false;
	return 0;
}

static int camera_i3c_io_release(struct camera_io_master *io)
{
	struct cam_sensor_qup_client *qup = io->qup_client;
	int rc = 0;

	if (!qup)
		return 0;

	if (qup->qup_io_active && qup->i3c_client && qup->pm_ctrl_client_enable) {
		CAM_DBG(CAM_SENSOR_IO, "%s: I3C_MASTER: Calling put_sync", io->sensor_name);
		rc = pm_runtime_put_sync(qup->i3c_client->dev.parent);
		if (rc < 0)
			CAM_WARN(CAM_SENSOR_IO, "Failed I3C put_sync rc: %d parent: %s",
				rc, dev_name(qup->i3c_client->dev.parent));
	}
	qup->qup_io_active = false;
	return 0;
}

/*
 * Ensures I3C QUP IO is ready for a transfer. If qup_client is NULL
 * (cam_sensor_i3c_driver_probe() has not yet run), waits on
 * i3c_probe_completion. Then activates the QUP if not already done
 * for this session.
 */
static int32_t camera_qup_ensure_ready(struct camera_io_master *io)
{
	/*
	 * qup_client is NULL only for I3C masters where cam_sensor_i3c_driver_probe()
	 * has not yet run in its thread — i.e. the I3C bus has not enumerated the
	 * device yet.  For I2C masters qup_client is always populated at device init
	 * time, so this branch is never taken for I2C.
	 */
	if (!io->qup_client) {
		long time_left;

		if (!io->i3c_probe_completion) {
			CAM_ERR(CAM_SENSOR_IO, "%s: qup_client NULL, no I3C probe completion",
				io->sensor_name);
			return -EINVAL;
		}
		time_left = cam_common_wait_for_completion_timeout(io->i3c_probe_completion,
			msecs_to_jiffies(CAM_I3C_DEV_PROBE_TIMEOUT_MS));
		/*
		 * After the completion fires, cam_sensor_i3c_driver_probe() must have
		 * populated io->qup_client.  If time_left is zero the wait timed out;
		 * if qup_client is still NULL despite the completion signalling, the
		 * probe ran but failed to set it — both are unrecoverable.
		 */
		if (!time_left || !io->qup_client) {
			CAM_ERR(CAM_SENSOR_IO,
				"%s: I3C probe did not complete in time or qup_client not populated after completion (time_left=%ld qup_client=%s)",
				io->sensor_name, time_left, io->qup_client ? "set" : "NULL");
			return -ETIMEDOUT;
		}
	}
	/*
	 * Power management APIs (pm_runtime_get/put_sync) are invoked only at
	 * session boundaries — slave power_up() and power_down(). qup_io_active
	 * guards against redundant PM calls on every transfer.
	 */
	if (!io->qup_client->qup_io_active)
		return camera_qup_i3c_activate(io);
	return 0;
}

int32_t camera_io_dev_poll(struct camera_io_master *io_master_info,
	uint32_t addr, uint16_t data, uint32_t data_mask,
	enum camera_sensor_i2c_type addr_type,
	enum camera_sensor_i2c_type data_type,
	uint32_t delay_ms)
{
	int16_t mask = data_mask & 0xFF;
	int rc = 0;

	if (!io_master_info) {
		CAM_ERR(CAM_SENSOR_IO, "Invalid Args");
		return -EINVAL;
	}

	switch (io_master_info->master_type) {
	case CCI_MASTER:
		return cam_cci_i2c_poll(io_master_info->cci_client,
			addr, data, mask, data_type, addr_type, delay_ms);
	case I2C_MASTER:
		if (!io_master_info->qup_client) {
			CAM_ERR(CAM_SENSOR_IO, "Invalid I2C qup_client");
			return -EINVAL;
		}
		return cam_qup_i2c_poll(io_master_info->qup_client->i2c_client,
			addr, data, data_mask, addr_type, data_type, delay_ms);
	case I3C_MASTER:
		rc = camera_qup_ensure_ready(io_master_info);
		if (rc < 0)
			return rc;
		return cam_qup_i3c_poll(io_master_info->qup_client->i3c_client,
			addr, data, data_mask, addr_type, data_type, delay_ms);
	default:
		CAM_ERR(CAM_SENSOR_IO, "Invalid Master Type: %d", io_master_info->master_type);
	}

	return -EINVAL;
}

int32_t camera_io_dev_erase(struct camera_io_master *io_master_info,
	uint32_t addr, uint32_t size)
{
	if (!io_master_info) {
		CAM_ERR(CAM_SENSOR_IO, "Invalid Args");
		return -EINVAL;
	}

	if (size == 0)
		return 0;

	switch (io_master_info->master_type) {
	case SPI_MASTER:
		CAM_DBG(CAM_SENSOR_IO, "Calling SPI Erase");
		return cam_spi_erase(io_master_info, addr, CAMERA_SENSOR_I2C_TYPE_WORD, size);
	case I2C_MASTER:
	case CCI_MASTER:
	case I3C_MASTER:
		CAM_ERR(CAM_SENSOR_IO, "Erase not supported on Master Type: %d",
			io_master_info->master_type);
		return -EINVAL;
	default:
		CAM_ERR(CAM_SENSOR_IO, "Invalid Master Type: %d", io_master_info->master_type);
	}

	return -EINVAL;
}

int32_t camera_io_dev_read(struct camera_io_master *io_master_info,
	uint32_t addr, uint32_t *data,
	enum camera_sensor_i2c_type addr_type,
	enum camera_sensor_i2c_type data_type,
	bool is_probing)
{
	int rc = 0;

	if (!io_master_info) {
		CAM_ERR(CAM_SENSOR_IO, "Invalid Args");
		return -EINVAL;
	}

	switch (io_master_info->master_type) {
	case SPI_MASTER:
		return cam_spi_read(io_master_info, addr, data, addr_type, data_type);
	case I2C_MASTER:
		if (!io_master_info->qup_client) {
			CAM_ERR(CAM_SENSOR_IO, "Invalid I2C qup_client");
			return -EINVAL;
		}
		return cam_qup_i2c_read(io_master_info->qup_client->i2c_client,
			addr, data, addr_type, data_type);
	case CCI_MASTER:
		return cam_cci_i2c_read(io_master_info->cci_client,
			addr, data, addr_type, data_type, is_probing);
	case I3C_MASTER:
		rc = camera_qup_ensure_ready(io_master_info);
		if (rc < 0)
			return rc;
		return cam_qup_i3c_read(io_master_info->qup_client->i3c_client,
			addr, data, addr_type, data_type);
	default:
		CAM_ERR(CAM_SENSOR_IO, "Invalid Master Type: %d", io_master_info->master_type);
	}

	return -EINVAL;
}
#ifdef OPLUS_FEATURE_CAMERA_COMMON
EXPORT_SYMBOL(camera_io_dev_read);
#endif

int32_t camera_io_dev_read_seq(struct camera_io_master *io_master_info,
	uint32_t addr, uint8_t *data,
	enum camera_sensor_i2c_type addr_type,
	enum camera_sensor_i2c_type data_type, int32_t num_bytes)
{
	int rc = 0;

	switch (io_master_info->master_type) {
	case CCI_MASTER:
		return cam_camera_cci_i2c_read_seq(io_master_info->cci_client,
			addr, data, addr_type, data_type, num_bytes);
	case I2C_MASTER:
		if (!io_master_info->qup_client) {
			CAM_ERR(CAM_SENSOR_IO, "Invalid I2C qup_client");
			return -EINVAL;
		}
		return cam_qup_i2c_read_seq(io_master_info->qup_client->i2c_client,
			addr, data, addr_type, num_bytes);
	case SPI_MASTER:
		return cam_spi_read_seq(io_master_info, addr, data, addr_type, num_bytes);
	case I3C_MASTER:
		rc = camera_qup_ensure_ready(io_master_info);
		if (rc < 0)
			return rc;
		return cam_qup_i3c_read_seq(io_master_info->qup_client->i3c_client,
			addr, data, addr_type, num_bytes);
	default:
		CAM_ERR(CAM_SENSOR_IO, "Invalid Master Type: %d", io_master_info->master_type);
	}

	return -EINVAL;
}
#ifdef OPLUS_FEATURE_CAMERA_COMMON
EXPORT_SYMBOL(camera_io_dev_read_seq);
#endif

int32_t camera_io_dev_write(struct camera_io_master *io_master_info,
	struct cam_sensor_i2c_reg_setting *write_setting)
{
	int rc = 0;

	if (!write_setting || !io_master_info) {
		CAM_ERR(CAM_SENSOR_IO,
			"Input parameters not valid ws: %pK ioinfo: %pK",
			write_setting, io_master_info);
		return -EINVAL;
	}

	if (!write_setting->reg_setting) {
		CAM_ERR(CAM_SENSOR_IO, "Invalid Register Settings");
		return -EINVAL;
	}

	switch (io_master_info->master_type) {
	case CCI_MASTER:
		return cam_cci_i2c_write_table(io_master_info, write_setting);
	case I2C_MASTER:
		if (!io_master_info->qup_client) {
			CAM_ERR(CAM_SENSOR_IO, "Invalid I2C qup_client");
			return -EINVAL;
		}
		return cam_qup_i2c_write_table(io_master_info, write_setting);
	case SPI_MASTER:
		return cam_spi_write_table(io_master_info, write_setting);
	case I3C_MASTER:
		rc = camera_qup_ensure_ready(io_master_info);
		if (rc < 0)
			return rc;
		return cam_qup_i3c_write_table(io_master_info, write_setting);
	default:
		CAM_ERR(CAM_SENSOR_IO, "Invalid Master Type:%d", io_master_info->master_type);
	}

	return -EINVAL;
}
#ifdef OPLUS_FEATURE_CAMERA_COMMON
EXPORT_SYMBOL(camera_io_dev_write);
#endif

int32_t camera_io_dev_write_continuous(struct camera_io_master *io_master_info,
	struct cam_sensor_i2c_reg_setting *write_setting,
	uint8_t cam_sensor_i2c_write_flag)
{
	int rc = 0;

	if (!write_setting || !io_master_info) {
		CAM_ERR(CAM_SENSOR_IO,
			"Input parameters not valid ws: %pK ioinfo: %pK",
			write_setting, io_master_info);
		return -EINVAL;
	}

	if (!write_setting->reg_setting) {
		CAM_ERR(CAM_SENSOR_IO, "Invalid Register Settings");
		return -EINVAL;
	}

	switch (io_master_info->master_type) {
	case CCI_MASTER:
		return cam_cci_i2c_write_continuous_table(io_master_info,
			write_setting, cam_sensor_i2c_write_flag);
	case I2C_MASTER:
		if (!io_master_info->qup_client) {
			CAM_ERR(CAM_SENSOR_IO, "Invalid I2C qup_client");
			return -EINVAL;
		}
		return cam_qup_i2c_write_continuous_table(io_master_info,
			write_setting, cam_sensor_i2c_write_flag);
	case SPI_MASTER:
		return cam_spi_write_table(io_master_info, write_setting);
	case I3C_MASTER:
		rc = camera_qup_ensure_ready(io_master_info);
		if (rc < 0)
			return rc;
		return cam_qup_i3c_write_continuous_table(io_master_info,
			write_setting, cam_sensor_i2c_write_flag);
	default:
		CAM_ERR(CAM_SENSOR_IO, "Invalid Master Type:%d", io_master_info->master_type);
	}

	return -EINVAL;
}
#ifdef OPLUS_FEATURE_CAMERA_COMMON
EXPORT_SYMBOL(camera_io_dev_write_continuous);
#endif

/* Must only be called at session boundaries (slave power_up / power_down). */
int camera_io_init(struct camera_io_master *io_master_info)
{
	if (!io_master_info) {
		CAM_ERR(CAM_SENSOR_IO, "Invalid Args");
		return -EINVAL;
	}

	switch (io_master_info->master_type) {
	case CCI_MASTER:
		return camera_cci_io_init(io_master_info);
	case I2C_MASTER:
		return camera_i2c_io_init(io_master_info);
	case I3C_MASTER:
		return camera_i3c_io_init(io_master_info);
	default:
		return 0;
	}
}
#ifdef OPLUS_FEATURE_CAMERA_COMMON
EXPORT_SYMBOL(camera_io_init);
#endif

/* Must only be called at session boundaries (slave power_up / power_down). */
int camera_io_release(struct camera_io_master *io_master_info)
{
	if (!io_master_info) {
		CAM_ERR(CAM_SENSOR_IO, "Invalid Args");
		return -EINVAL;
	}

	switch (io_master_info->master_type) {
	case CCI_MASTER:
		return camera_cci_io_release(io_master_info);
	case I2C_MASTER:
		return camera_i2c_io_release(io_master_info);
	case I3C_MASTER:
		return camera_i3c_io_release(io_master_info);
	default:
		return 0;
	}
}
#ifdef OPLUS_FEATURE_CAMERA_COMMON
EXPORT_SYMBOL(camera_io_release);
#endif
