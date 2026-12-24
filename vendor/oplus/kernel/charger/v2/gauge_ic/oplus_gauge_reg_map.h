/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (C) 2018-2025 Oplus. All rights reserved.
 *
 * Chip-agnostic reg_map: store catalog, getter slices, I2C refresh and dump.
 */

#ifndef __OPLUS_GAUGE_REG_MAP_H__
#define __OPLUS_GAUGE_REG_MAP_H__

#include <linux/build_bug.h>
#include <linux/stddef.h>
#include <linux/types.h>

enum oplus_gauge_reg_access {
	OPLUS_GAUGE_REG_ACCESS_SBS = 0,
	OPLUS_GAUGE_REG_ACCESS_BLOCK,
};

enum oplus_gauge_reg_sbs_word_type {
	OPLUS_GAUGE_REG_SBS_I2 = 0,	/* s16 */
	OPLUS_GAUGE_REG_SBS_U2,		/* u16 */
	OPLUS_GAUGE_REG_SBS_U1,		/* u8, low byte of word */
	OPLUS_GAUGE_REG_SBS_S32,	/* s32, sign-extended from I2 */
	OPLUS_GAUGE_REG_SBS_U32,	/* u32, zero-extended from U2 */
};

union oplus_gauge_reg_addr {
	u8 sbs;
	u16 block;
};

struct oplus_gauge_reg_store_desc {
	u8 access;
	u8 word_type;
	u16 cache_off;
	u16 read_len;
	const void *min_fw;
	const void *max_fw;
	union oplus_gauge_reg_addr addr;
};

struct oplus_gauge_reg_slice {
	u8 access;
	u16 cache_off;
	u16 dump_off;
	u16 dump_len;
	const void *min_fw;
	const void *max_fw;
	union oplus_gauge_reg_addr addr;
};

struct oplus_gauge_reg_map_ops {
	int (*read_sbs)(void *ctx, u8 cmd, s32 *raw);
	int (*read_block)(void *ctx, u16 addr, u8 *buf, u16 len);
	bool (*match_fw)(void *ctx, const void *min_fw, const void *max_fw);
};

struct oplus_gauge_reg_map {
	u16 layout_size;
	const struct oplus_gauge_reg_store_desc *store;
	u16 store_cnt;
	const struct oplus_gauge_reg_map_ops *ops;
	void *ctx;
};

typedef bool (*oplus_gauge_reg_match_fw_fn)(void *ctx, const void *min_fw, const void *max_fw);

#define OPLUS_GAUGE_REG_STORE_SBS(_cache, _reg, _member, _word_type, _size_mismatch) \
	{ \
		.access = OPLUS_GAUGE_REG_ACCESS_SBS, \
		.word_type = (_word_type), \
		.cache_off = offsetof(_cache, _member), \
		.read_len = (u16)(sizeof(((_cache *)0)->_member) + \
				  BUILD_BUG_ON_ZERO(_size_mismatch)), \
		.min_fw = NULL, \
		.max_fw = NULL, \
		.addr = { .sbs = (_reg), }, \
	}

#define OPLUS_GAUGE_REG_STORE_SBS_I2(_cache, _reg, _member) \
	OPLUS_GAUGE_REG_STORE_SBS(_cache, _reg, _member, OPLUS_GAUGE_REG_SBS_I2, \
				  sizeof(((_cache *)0)->_member) != sizeof(s16))

#define OPLUS_GAUGE_REG_STORE_SBS_U2(_cache, _reg, _member) \
	OPLUS_GAUGE_REG_STORE_SBS(_cache, _reg, _member, OPLUS_GAUGE_REG_SBS_U2, \
				  sizeof(((_cache *)0)->_member) != sizeof(u16))

#define OPLUS_GAUGE_REG_STORE_SBS_U1(_cache, _reg, _member) \
	OPLUS_GAUGE_REG_STORE_SBS(_cache, _reg, _member, OPLUS_GAUGE_REG_SBS_U1, \
				  sizeof(((_cache *)0)->_member) != sizeof(u8))

#define OPLUS_GAUGE_REG_STORE_SBS_S32(_cache, _reg, _member) \
	OPLUS_GAUGE_REG_STORE_SBS(_cache, _reg, _member, OPLUS_GAUGE_REG_SBS_S32, \
				  sizeof(((_cache *)0)->_member) != sizeof(s32))

#define OPLUS_GAUGE_REG_STORE_SBS_U32(_cache, _reg, _member) \
	OPLUS_GAUGE_REG_STORE_SBS(_cache, _reg, _member, OPLUS_GAUGE_REG_SBS_U32, \
				  sizeof(((_cache *)0)->_member) != sizeof(u32))

#define OPLUS_GAUGE_REG_STORE_BLOCK(_cache, _reg, _member, _min_fw, _max_fw) \
	{ \
		.access = OPLUS_GAUGE_REG_ACCESS_BLOCK, \
		.word_type = 0, \
		.cache_off = offsetof(_cache, _member), \
		.read_len = (u16)sizeof(((_cache *)0)->_member), \
		.min_fw = (_min_fw), \
		.max_fw = (_max_fw), \
		.addr = { .block = (_reg), }, \
	}

#define OPLUS_GAUGE_REG_SLICE_BLOCK(_cache, _reg, _member, _dump_off, _dump_len, \
				    _min_fw, _max_fw) \
	{ \
		.access = OPLUS_GAUGE_REG_ACCESS_BLOCK, \
		.cache_off = offsetof(_cache, _member), \
		.dump_off = (_dump_off), \
		.dump_len = (_dump_len), \
		.min_fw = (_min_fw), \
		.max_fw = (_max_fw), \
		.addr = { .block = (_reg), }, \
	}

#define OPLUS_GAUGE_REG_SLICE_SBS(_cache, _reg, _member, _dump_off, _dump_len, \
				  _min_fw, _max_fw) \
	{ \
		.access = OPLUS_GAUGE_REG_ACCESS_SBS, \
		.cache_off = offsetof(_cache, _member), \
		.dump_off = (_dump_off), \
		.dump_len = (_dump_len), \
		.min_fw = (_min_fw), \
		.max_fw = (_max_fw), \
		.addr = { .sbs = (_reg), }, \
	}

void oplus_gauge_reg_map_init(struct oplus_gauge_reg_map *map, u16 layout_size,
			      const struct oplus_gauge_reg_store_desc *store,
			      u16 store_cnt,
			      const struct oplus_gauge_reg_map_ops *ops, void *ctx);

int oplus_gauge_reg_map_refresh_slices(struct oplus_gauge_reg_map *map, void *buf, u16 buf_size,
				       const struct oplus_gauge_reg_slice *slices, u16 slice_cnt,
				       oplus_gauge_reg_match_fw_fn match_fw, void *ctx);

int oplus_gauge_reg_dump_append(void *buf, u16 buf_size,
				const struct oplus_gauge_reg_slice *slice,
				u8 *out, int out_len, int index, bool append_sep);

int oplus_gauge_reg_dump_append_slices(void *buf, u16 buf_size,
				       const struct oplus_gauge_reg_slice *slices, u16 slice_cnt,
				       oplus_gauge_reg_match_fw_fn match_fw, void *ctx,
				       u8 *out, int out_len, int index);

#endif /* __OPLUS_GAUGE_REG_MAP_H__ */
