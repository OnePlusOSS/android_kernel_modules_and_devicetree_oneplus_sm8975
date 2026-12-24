// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2018-2025 Oplus. All rights reserved.
 *
 * reg_map engine: refresh store entries by slice addr, format dump strings.
 */

#define pr_fmt(fmt) "[GAUGE_REG_MAP]([%s][%d]): " fmt, __func__, __LINE__

#include <linux/kernel.h>
#include <linux/string.h>

#include <oplus_chg.h>
#include "oplus_gauge_reg_map.h"

#define OPLUS_GAUGE_REG_SBS_READ_LEN	2
#define OPLUS_GAUGE_REG_SLICE_SEEN_MAX	32

static u16 oplus_gauge_reg_map_sbs_write_size(enum oplus_gauge_reg_sbs_word_type type)
{
	switch (type) {
	case OPLUS_GAUGE_REG_SBS_I2:
	case OPLUS_GAUGE_REG_SBS_U2:
		return sizeof(s16);
	case OPLUS_GAUGE_REG_SBS_U1:
		return sizeof(u8);
	case OPLUS_GAUGE_REG_SBS_S32:
		return sizeof(s32);
	case OPLUS_GAUGE_REG_SBS_U32:
		return sizeof(u32);
	default:
		return 0;
	}
}

static int oplus_gauge_reg_map_store_sbs(void *dst, u16 dst_size, s32 raw,
					 enum oplus_gauge_reg_sbs_word_type type)
{
	u16 write_size = oplus_gauge_reg_map_sbs_write_size(type);

	if (!dst || !write_size) {
		chg_err("SBS store invalid type=%u\n", type);
		return -EINVAL;
	}
	if (write_size > dst_size) {
		chg_err("SBS store size mismatch: write=%u slot=%u type=%u\n",
			write_size, dst_size, type);
		return -EINVAL;
	}

	switch (type) {
	case OPLUS_GAUGE_REG_SBS_I2:
		*(s16 *)dst = (s16)raw;
		break;
	case OPLUS_GAUGE_REG_SBS_U2:
		*(u16 *)dst = (u16)raw;
		break;
	case OPLUS_GAUGE_REG_SBS_U1:
		*(u8 *)dst = (u8)(raw & 0xff);
		break;
	case OPLUS_GAUGE_REG_SBS_S32:
		*(s32 *)dst = (s16)raw;
		break;
	case OPLUS_GAUGE_REG_SBS_U32:
		*(u32 *)dst = (u16)raw;
		break;
	default:
		return -EINVAL;
	}

	return 0;
}

static bool oplus_gauge_reg_map_match_fw_cb(oplus_gauge_reg_match_fw_fn match_fw,
					    void *ctx, const void *min_fw, const void *max_fw)
{
	if (!min_fw && !max_fw)
		return true;
	if (!match_fw)
		return false;

	return match_fw(ctx, min_fw, max_fw);
}

static bool oplus_gauge_reg_map_match_fw(struct oplus_gauge_reg_map *map, const void *min_fw, const void *max_fw)
{
	if (!min_fw && !max_fw)
		return true;
	if (!map->ops || !map->ops->match_fw)
		return false;

	return map->ops->match_fw(map->ctx, min_fw, max_fw);
}

static bool oplus_gauge_reg_map_addr_equal(u8 access, const union oplus_gauge_reg_addr *a,
					   const union oplus_gauge_reg_addr *b)
{
	if (access == OPLUS_GAUGE_REG_ACCESS_SBS)
		return a->sbs == b->sbs;

	return a->block == b->block;
}

static bool oplus_gauge_reg_slice_addr_seen(const struct oplus_gauge_reg_slice *seen, u16 seen_cnt,
					    u8 access, const union oplus_gauge_reg_addr *addr)
{
	int i;

	for (i = 0; i < seen_cnt; i++) {
		if (seen[i].access == access &&
		    oplus_gauge_reg_map_addr_equal(access, &seen[i].addr, addr))
			return true;
	}

	return false;
}

static int oplus_gauge_reg_map_refresh_sbs(struct oplus_gauge_reg_map *map,
					   const struct oplus_gauge_reg_store_desc *e, u8 *dst)
{
	s32 raw;
	int ret;

	if (!map->ops->read_sbs)
		return -EOPNOTSUPP;

	ret = map->ops->read_sbs(map->ctx, e->addr.sbs, &raw);
	if (ret < 0)
		return ret;

	if (!e->read_len)
		return -EINVAL;

	return oplus_gauge_reg_map_store_sbs(dst, e->read_len, raw, e->word_type);
}

static int oplus_gauge_reg_map_refresh_block(struct oplus_gauge_reg_map *map,
					     const struct oplus_gauge_reg_store_desc *e,
					     u8 *dst, u16 buf_size)
{
	if (!map->ops->read_block)
		return -EOPNOTSUPP;

	if (!e->read_len || (u16)(e->cache_off + e->read_len) > buf_size)
		return -EINVAL;

	return map->ops->read_block(map->ctx, e->addr.block, dst, e->read_len);
}

static int oplus_gauge_reg_map_refresh_store_entry(struct oplus_gauge_reg_map *map,
						   const struct oplus_gauge_reg_store_desc *e,
						   u8 *base, u16 buf_size)
{
	u8 *dst;

	if (!oplus_gauge_reg_map_match_fw(map, e->min_fw, e->max_fw))
		return 0;
	if (!e->read_len || e->cache_off >= buf_size || (u16)(e->cache_off + e->read_len) > buf_size)
		return -EINVAL;

	dst = base + e->cache_off;
	if (e->access == OPLUS_GAUGE_REG_ACCESS_SBS)
		return oplus_gauge_reg_map_refresh_sbs(map, e, dst);

	return oplus_gauge_reg_map_refresh_block(map, e, dst, buf_size);
}

static int oplus_gauge_reg_map_refresh_addr(struct oplus_gauge_reg_map *map, u8 *base,
					    u16 buf_size, u8 access,
					    const union oplus_gauge_reg_addr *addr)
{
	int i;
	int ret;
	const struct oplus_gauge_reg_store_desc *e;

	if (!map || !base || !map->ops || !addr)
		return -EINVAL;

	for (i = 0; i < map->store_cnt; i++) {
		e = &map->store[i];
		if (e->access != access)
			continue;
		if (!oplus_gauge_reg_map_addr_equal(access, &e->addr, addr))
			continue;

		ret = oplus_gauge_reg_map_refresh_store_entry(map, e, base, buf_size);
		if (ret)
			return ret;
	}

	return 0;
}

void oplus_gauge_reg_map_init(struct oplus_gauge_reg_map *map, u16 layout_size,
			      const struct oplus_gauge_reg_store_desc *store, u16 store_cnt,
			      const struct oplus_gauge_reg_map_ops *ops, void *ctx)
{
	if (!map)
		return;

	map->layout_size = layout_size;
	map->store = store;
	map->store_cnt = store_cnt;
	map->ops = ops;
	map->ctx = ctx;
}

static int oplus_gauge_reg_map_refresh_one_slice(struct oplus_gauge_reg_map *map,
						 void *buf, u16 buf_size,
						 struct oplus_gauge_reg_slice *seen, u16 *seen_cnt,
						 const struct oplus_gauge_reg_slice *e,
						 oplus_gauge_reg_match_fw_fn match_fw, void *ctx)
{
	if (!oplus_gauge_reg_map_match_fw_cb(match_fw, ctx, e->min_fw, e->max_fw))
		return 0;
	if (oplus_gauge_reg_slice_addr_seen(seen, *seen_cnt, e->access, &e->addr))
		return 0;
	if (*seen_cnt >= OPLUS_GAUGE_REG_SLICE_SEEN_MAX)
		return -ENOMEM;

	seen[*seen_cnt] = *e;
	(*seen_cnt)++;

	return oplus_gauge_reg_map_refresh_addr(map, buf, buf_size, e->access, &e->addr);
}

int oplus_gauge_reg_map_refresh_slices(struct oplus_gauge_reg_map *map, void *buf, u16 buf_size,
				       const struct oplus_gauge_reg_slice *slices, u16 slice_cnt,
				       oplus_gauge_reg_match_fw_fn match_fw, void *ctx)
{
	struct oplus_gauge_reg_slice seen[OPLUS_GAUGE_REG_SLICE_SEEN_MAX];
	u16 seen_cnt = 0;
	int i;
	int ret;

	if (!map || !buf || !map->ops || !slices || !buf_size)
		return -EINVAL;

	for (i = 0; i < slice_cnt; i++) {
		ret = oplus_gauge_reg_map_refresh_one_slice(map, buf, buf_size, seen, &seen_cnt,
							    &slices[i], match_fw, ctx);
		if (ret)
			return ret;
	}

	return 0;
}

static int oplus_gauge_reg_dump_append_addr(int index, int buf_len, u8 *buf,
					    const struct oplus_gauge_reg_slice *slice)
{
	if (slice->access == OPLUS_GAUGE_REG_ACCESS_SBS)
		return index + scnprintf(buf + index, buf_len - index, "0x%02x=",
					 slice->addr.sbs);

	return index + scnprintf(buf + index, buf_len - index, "0x%04x=",
				 slice->addr.block);
}

static int oplus_gauge_reg_dump_append_data(int index, int buf_len, u8 *buf,
					    const struct oplus_gauge_reg_slice *slice,
					    const u8 *data)
{
	int j;

	for (j = 0; j < slice->dump_len; j++) {
		index += scnprintf(buf + index, buf_len - index, "%02x",
				   data[slice->dump_off + j]);
		if (j < slice->dump_len - 1)
			index += scnprintf(buf + index, buf_len - index, ",");
	}

	return index;
}

static int oplus_gauge_reg_dump_format_bytes(const struct oplus_gauge_reg_slice *slice,
					     const u8 *data, u8 *buf, int buf_len, int index,
					     bool append_sep)
{
	if (!slice || !data || !buf || buf_len <= 0 || index >= buf_len || !slice->dump_len)
		return index;

	index = oplus_gauge_reg_dump_append_addr(index, buf_len, buf, slice);
	index = oplus_gauge_reg_dump_append_data(index, buf_len, buf, slice, data);
	if (append_sep)
		index += scnprintf(buf + index, buf_len - index, "|");

	return index;
}

static bool oplus_gauge_reg_slice_valid(void *buf, u16 buf_size,
					const struct oplus_gauge_reg_slice *e, u16 *end)
{
	if (!e->dump_len)
		return false;
	if (e->cache_off >= buf_size)
		return false;

	*end = e->cache_off + e->dump_off + e->dump_len;
	return *end <= buf_size;
}

static void oplus_gauge_reg_slice_log_invalid(const struct oplus_gauge_reg_slice *slice,
					      u16 buf_size)
{
	if (!slice)
		return;

	if (slice->access == OPLUS_GAUGE_REG_ACCESS_SBS)
		chg_err("invalid slice sbs 0x%02x cache_off=%u dump_off=%u dump_len=%u buf_size=%u\n",
			slice->addr.sbs, slice->cache_off, slice->dump_off,
			slice->dump_len, buf_size);
	else
		chg_err("invalid slice mac 0x%04x cache_off=%u dump_off=%u dump_len=%u buf_size=%u\n",
			slice->addr.block, slice->cache_off, slice->dump_off,
			slice->dump_len, buf_size);
}

int oplus_gauge_reg_dump_append(void *buf, u16 buf_size, const struct oplus_gauge_reg_slice *slice,
				u8 *out, int out_len, int index, bool append_sep)
{
	u8 *base;
	u16 end;

	if (!buf || !slice || !out || out_len <= 0 || index >= out_len)
		return index;

	if (!oplus_gauge_reg_slice_valid(buf, buf_size, slice, &end)) {
		oplus_gauge_reg_slice_log_invalid(slice, buf_size);
		return index;
	}

	base = (u8 *)buf;
	return oplus_gauge_reg_dump_format_bytes(slice, base + slice->cache_off,
						 out, out_len, index, append_sep);
}

static bool oplus_gauge_reg_dump_slice_active(const struct oplus_gauge_reg_slice *e,
					      oplus_gauge_reg_match_fw_fn match_fw, void *ctx)
{
	if (!e)
		return false;
	if (!oplus_gauge_reg_map_match_fw_cb(match_fw, ctx, e->min_fw, e->max_fw))
		return false;

	return e->dump_len > 0;
}

static bool oplus_gauge_reg_dump_has_next_active(const struct oplus_gauge_reg_slice *slices,
						 u16 slice_cnt, u16 after,
						 oplus_gauge_reg_match_fw_fn match_fw, void *ctx)
{
	int j;

	for (j = after + 1; j < slice_cnt; j++) {
		if (oplus_gauge_reg_dump_slice_active(&slices[j], match_fw, ctx))
			return true;
	}

	return false;
}

int oplus_gauge_reg_dump_append_slices(void *buf, u16 buf_size,
				       const struct oplus_gauge_reg_slice *slices, u16 slice_cnt,
				       oplus_gauge_reg_match_fw_fn match_fw, void *ctx,
				       u8 *out, int out_len, int index)
{
	int i;
	int out_idx;
	bool sep;
	const struct oplus_gauge_reg_slice *e;

	if (!slices || !out || out_len <= 0)
		return index;

	out_idx = index;
	for (i = 0; i < slice_cnt; i++) {
		e = &slices[i];
		if (!oplus_gauge_reg_dump_slice_active(e, match_fw, ctx))
			continue;

		sep = oplus_gauge_reg_dump_has_next_active(slices, slice_cnt, i, match_fw, ctx);
		out_idx = oplus_gauge_reg_dump_append(buf, buf_size, e, out, out_len, out_idx, sep);
	}

	return out_idx;
}
