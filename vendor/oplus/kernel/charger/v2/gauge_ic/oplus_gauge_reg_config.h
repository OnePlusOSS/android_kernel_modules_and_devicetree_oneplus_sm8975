/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (C) 2018-2025 Oplus. All rights reserved.
 */

#ifndef __OPLUS_GAUGE_REG_CONFIG_H__
#define __OPLUS_GAUGE_REG_CONFIG_H__

#include <linux/device.h>
#include <linux/types.h>

#define OPLUS_GAUGE_REG_CFG_MAX_DATA_LEN	32
#define OPLUS_GAUGE_REG_CFG_MAX_BLOB_LEN	1024
#define OPLUS_GAUGE_REG_CFG_MAX_DELAY_MS	3000
#define OPLUS_GAUGE_REG_CFG_MAX_GROUPS		16
#define OPLUS_GAUGE_REG_CFG_MIN_FW_LEN		32
#define OPLUS_GAUGE_REG_CFG_PROP		"oplus,gauge-reg-cfg"
#define OPLUS_GAUGE_REG_CFG_MIN_FW_PROP		"oplus,min-fw-version"
#define OPLUS_GAUGE_REG_CFG_CONFIGS_PROP	"oplus,reg-configs"
#define OPLUS_GAUGE_REG_CFG_VOTER_SYNC		"REG_CFG_SYNC_VOTER"
#define OPLUS_GAUGE_REG_CFG_VOTER_ASYNC		"REG_CFG_ASYNC_VOTER"
#define OPLUS_GAUGE_REG_CFG_VOTER_VERIFY	"REG_VERIFY_VOTER"

/*
 * DTS reg_config blob: records back-to-back, no separator.
 *
 *   +------+--------+-----------+------+-----+-----------+
 *   |  0   |   1    |  2 .. 3   |  4   |  5  | 6 .. 5+len|
 *   +------+--------+-----------+------+-----+-----------+
 *   |flags |wr_mode | addr le16 |offset| len | data[len] |
 *   +------+--------+-----------+------+-----+-----------+
 *
 * WR_RMW_MASK:
 *   +------------------+
 *   | wr_mask[0..len-1]|
 *   +------------------+
 *
 * WR_RMW_VFY_OTHER:
 *   +------+------+------+-----+-------------+--------------+
 *   | 0  1 |  2   |  3   | 4 ..| 4+cmp_len-1 | 4+cmp_len .. |
 *   +------+------+------+-----+-------------+--------------+
 *   | addr |offset|cmp_len| mask[cmp_len]  | value[cmp_len]|
 *   +------+------+------+-----+-------------+--------------+
 *
 * F_POST_DELAY:
 *   +-----+-----+
 *   |  0  |  1  |
 *   +-----+-----+
 *
 * F_ASYNC_VFY:
 *   +-----+------+------+-----+-----+-------------+--------------+
 *   | 0 1 | 2  3 |  4   |  5  | 6 ..| 6+cmp_len-1 | 6+cmp_len .. |
 *   +-----+------+------+-----+-----+-------------+--------------+
 *   |delay| addr |offset|cmp_len| mask[cmp_len] | value[cmp_len]|
 *   +-----+------+------+-----+-----+-------------+--------------+
 *   Before write: read verify reg once per (addr,offset,len) batch; skip write
 *   if mask/value already matched. After write: delayed verify; same verify reg
 *   is read once per batch when multiple tasks expire together.
 *
 * record trailer (mandatory, every record):
 *   +-----+
 *   |  0  |  checksum u8 = 0xFF - sum(all preceding bytes), u8 wrap
 *   +-----+
 */
#define OPLUS_GAUGE_REG_CFG_REC_OFF_FLAGS	0
#define OPLUS_GAUGE_REG_CFG_REC_OFF_WR_MODE	1
#define OPLUS_GAUGE_REG_CFG_REC_OFF_ADDR	2
#define OPLUS_GAUGE_REG_CFG_REC_OFF_OFFSET	4
#define OPLUS_GAUGE_REG_CFG_REC_OFF_LEN		5
#define OPLUS_GAUGE_REG_CFG_REC_OFF_DATA	6
#define OPLUS_GAUGE_REG_CFG_REC_HDR_LEN		6
#define OPLUS_GAUGE_REG_CFG_REC_CHECKSUM_LEN	1

#define OPLUS_GAUGE_REG_CFG_SYNC_VFY_HDR_LEN		4
#define OPLUS_GAUGE_REG_CFG_SYNC_VFY_OFF_ADDR		0
#define OPLUS_GAUGE_REG_CFG_SYNC_VFY_OFF_OFFSET		2
#define OPLUS_GAUGE_REG_CFG_SYNC_VFY_OFF_CMP_LEN	3
#define OPLUS_GAUGE_REG_CFG_SYNC_VFY_OFF_MASK		4

#define OPLUS_GAUGE_REG_CFG_ASYNC_VFY_HDR_LEN		6
#define OPLUS_GAUGE_REG_CFG_ASYNC_VFY_OFF_DELAY		0
#define OPLUS_GAUGE_REG_CFG_ASYNC_VFY_OFF_ADDR		2
#define OPLUS_GAUGE_REG_CFG_ASYNC_VFY_OFF_OFFSET	4
#define OPLUS_GAUGE_REG_CFG_ASYNC_VFY_OFF_CMP_LEN	5
#define OPLUS_GAUGE_REG_CFG_ASYNC_VFY_OFF_MASK		6

enum oplus_gauge_reg_cfg_wr_mode {
	OPLUS_GAUGE_REG_CFG_WR_RMW = 1,
	OPLUS_GAUGE_REG_CFG_WR_DIRECT = 2,
	OPLUS_GAUGE_REG_CFG_WR_RMW_MASK = 3,
	OPLUS_GAUGE_REG_CFG_WR_RMW_VFY_OTHER = 4,
	OPLUS_GAUGE_REG_CFG_WR_SUBCMD = 5,
	OPLUS_GAUGE_REG_CFG_WR_MAX,
};

#define OPLUS_GAUGE_REG_CFG_F_NEED_UNSEAL	BIT(0)
#define OPLUS_GAUGE_REG_CFG_F_SYNC		BIT(1)
#define OPLUS_GAUGE_REG_CFG_F_POST_DELAY	BIT(2)
#define OPLUS_GAUGE_REG_CFG_F_ASYNC_VFY		BIT(3)

#define OPLUS_GAUGE_REG_CFG_MAKE_FLAGS(need_unseal, sync, post_delay, async_vfy) \
	(((need_unseal) ? OPLUS_GAUGE_REG_CFG_F_NEED_UNSEAL : 0) | \
	 ((sync) ? OPLUS_GAUGE_REG_CFG_F_SYNC : 0) | \
	 ((post_delay) ? OPLUS_GAUGE_REG_CFG_F_POST_DELAY : 0) | \
	 ((async_vfy) ? OPLUS_GAUGE_REG_CFG_F_ASYNC_VFY : 0))

struct oplus_gauge_reg_cfg_verify_task {
	struct list_head list;
	unsigned long due_jiffies;
	u8 flags;
	int record_pos;
	u16 addr;
	u8 offset;
	u8 len;
	u8 mask[OPLUS_GAUGE_REG_CFG_MAX_DATA_LEN];
	u8 value[OPLUS_GAUGE_REG_CFG_MAX_DATA_LEN];
};

struct oplus_gauge_reg_cfg {
	struct device *dev;
	struct delayed_work work;
	struct delayed_work verify_work;
	struct mutex verify_lock;
	struct list_head verify_queue;
	const char *name;
	u8 *configs;
	int configs_len;
	bool parse_ok;
	bool has_async_rec;
	bool sync_need_unseal;
	bool async_need_unseal;
	const struct oplus_gauge_reg_cfg_ops *ops;
	void *ctx;
	bool registered;
};

struct oplus_gauge_reg_cfg_ops {
	int (*read_block)(void *ctx, u16 addr, u8 *buf, u8 len, u8 offset);
	int (*write_block)(void *ctx, u16 addr, u8 *buf, u8 len, u8 offset, bool direct);
	int (*tx_subcmd)(void *ctx, u8 cmd, u16 subcmd);
	int (*unseal_get)(void *ctx, const char *voter);
	void (*unseal_put)(void *ctx, const char *voter);
	int (*ensure_unsealed)(void *ctx);
	bool (*check_fw_version)(void *ctx,
				 const u8 min_fw[OPLUS_GAUGE_REG_CFG_MIN_FW_LEN]);
};

int oplus_gauge_reg_cfg_init(struct oplus_gauge_reg_cfg *cfg,
			     struct device *dev,
			     const struct oplus_gauge_reg_cfg_ops *ops,
			     void *ctx);
void oplus_gauge_reg_cfg_deinit(struct oplus_gauge_reg_cfg *cfg);

#endif /* __OPLUS_GAUGE_REG_CONFIG_H__ */
