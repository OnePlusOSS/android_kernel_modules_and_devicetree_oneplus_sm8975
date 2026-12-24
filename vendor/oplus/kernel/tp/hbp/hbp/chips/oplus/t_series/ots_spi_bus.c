// SPDX-License-Identifier: GPL-2.0-only
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/string.h>

#include "ots_tp.h"
#include "../../../hbp_core.h"
#include "../../../hbp_spi.h"
#include "../../../utils/debug.h"
#include "../../chips_healthinfo_report.h"

u16 ots_bus_checksum_le(u8 *data, u32 size, enum ots_csum_mode mode)
{
	u16 cal_checksum = 0;
	u16 checksum;
	u32 i;

	if (size < sizeof(u16)) {
		hbp_err("invalid checksum size %u\n", size);
		return 1;
	}

	for (i = 0; i < size - sizeof(u16); i++)
		cal_checksum += data[i];

	if (mode == CSUM_BE)
		checksum = (data[size - 2] << SHIFT_8) + data[size - 1];
	else
		checksum = data[size - 2] + (data[size - 1] << SHIFT_8);

	return cal_checksum == checksum ? 0 : 1;
}

int ots_bus_reg_read(struct ots_core *ts, u32 addr, u8 *data, u32 len)
{
	u8 *tx_buf = ts->bus_rx_buf;
	u8 *rx_buf = ts->bus_tx_buf;
	int ret;

	if (len > BUS_PAGE_SIZE - SPI_READ_HDR_LEN) {
		hbp_err("spi read len %u exceeds limit\n", len);
		return -EINVAL;
	}

	mutex_lock(&ts->bus_mutex);

	/* SPI_DIR_READ + 4-byte addr + read padding */
	tx_buf[0] = SPI_DIR_READ;
	tx_buf[1] = (addr >> 24) & 0xFF;
	tx_buf[2] = (addr >> 16) & 0xFF;
	tx_buf[3] = (addr >> 8) & 0xFF;
	tx_buf[4] = addr & 0xFF;
	tx_buf[5] = 0xFF;
	tx_buf[6] = 0xFF;
	tx_buf[7] = 0xFF;

	ret = ts->bus_ops->spi_sync(ts->bus_ops, tx_buf, SPI_READ_HDR_LEN + len,
				    rx_buf, SPI_READ_HDR_LEN + len);
	if (ret < 0) {
		hbp_err("spi read failed: %d\n", ret);
		hbp_dev_healthinfo_report(ts, CHIPS_REPORT_SPI_READ_FAIL);
		goto out;
	}

	memcpy(data, &rx_buf[SPI_READ_HDR_LEN - 1], len);
out:
	mutex_unlock(&ts->bus_mutex);
	return ret;
}

int ots_bus_reg_write(struct ots_core *ts, u32 addr, u8 *data, u32 len)
{
	u8 *tx_buf = ts->bus_tx_buf;
	int ret;

	if (len > BUS_PAGE_SIZE - SPI_WRITE_HDR_LEN) {
		hbp_err("spi write len %u exceeds limit\n", len);
		return -EINVAL;
	}

	mutex_lock(&ts->bus_mutex);

	tx_buf[0] = SPI_DIR_WRITE;
	tx_buf[1] = (addr >> 24) & 0xFF;
	tx_buf[2] = (addr >> 16) & 0xFF;
	tx_buf[3] = (addr >> 8) & 0xFF;
	tx_buf[4] = addr & 0xFF;
	memcpy(&tx_buf[SPI_WRITE_HDR_LEN], data, len);

	ret = ts->bus_ops->write_block(ts->bus_ops, tx_buf,
				       len + SPI_WRITE_HDR_LEN);
	if (ret < 0) {
		hbp_err("spi write failed: %d\n", ret);
		hbp_dev_healthinfo_report(ts, CHIPS_REPORT_SPI_WRITE_FAIL);
	}

	mutex_unlock(&ts->bus_mutex);
	return ret;
}
