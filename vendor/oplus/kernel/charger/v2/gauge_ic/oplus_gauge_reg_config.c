// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2018-2025 Oplus. All rights reserved.
 */

#define pr_fmt(fmt) "[GAUGE_REG_CFG]([%s][%d]): " fmt, __func__, __LINE__

#include <linux/delay.h>
#include <linux/list.h>
#include <linux/minmax.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/slab.h>
#include <linux/sort.h>
#include <linux/string.h>
#include <linux/workqueue.h>

#include <oplus_chg_ic.h>
#include <oplus_chg.h>
#include <oplus_chg_module.h>
#include "oplus_gauge_reg_config.h"

struct oplus_gauge_reg_cfg_rec_view {
	u8 wr_mode;
	u8 flags;
	u16 addr;
	u8 offset;
	u8 data_len;
	const u8 *data;
	const u8 *wr_mask;
	const u8 *sync_vfy;
	const u8 *post_delay;
	const u8 *async_vfy;
};

struct oplus_gauge_reg_cfg_vfy_cache {
	bool valid;
	u16 addr;
	u8 offset;
	u8 len;
	u8 buf[OPLUS_GAUGE_REG_CFG_MAX_DATA_LEN];
};

static u16 oplus_gauge_reg_cfg_le16(const u8 *p)
{
	return (u16)p[0] | ((u16)p[1] << 8);
}

static void oplus_gauge_reg_cfg_log_record(int pos,
					   const struct oplus_gauge_reg_cfg_rec_view *view,
					   const char *step, int rc)
{
	if (rc < 0) {
		chg_err("record@%d write 0x%04x offset=%u len=%u %s failed rc=%d\n",
			pos, view->addr, view->offset, view->data_len, step, rc);
		return;
	}

	if (view->data && view->data_len > 0 && view->data_len <= 4)
		chg_info("record@%d write 0x%04x offset=%u data=[%*ph] %s success\n",
			 pos, view->addr, view->offset, view->data_len, view->data,
			 step);
	else
		chg_info("record@%d write 0x%04x offset=%u len=%u %s success\n",
			 pos, view->addr, view->offset, view->data_len, step);
}

static void oplus_gauge_reg_cfg_log_sync_vfy(int pos,
					     const struct oplus_gauge_reg_cfg_rec_view *view,
					     u16 verify_addr, u8 verify_off, u8 verify_len,
					     int rc)
{
	if (rc < 0)
		chg_err("record@%d sync verify failed rc=%d write_addr=0x%04x verify_addr=0x%04x offset=%u len=%u\n",
			pos, rc, view->addr, verify_addr, verify_off, verify_len);
	else
		chg_info("record@%d sync verify success write_addr=0x%04x verify_addr=0x%04x offset=%u len=%u\n",
			 pos, view->addr, verify_addr, verify_off, verify_len);
}

static void oplus_gauge_reg_cfg_log_async_vfy_enqueue(int pos,
						      const struct oplus_gauge_reg_cfg_rec_view *view,
						      u16 verify_addr, u8 verify_off, u8 verify_len,
						      u16 delay_ms, int rc)
{
	if (rc < 0)
		chg_err("record@%d async verify enqueue failed rc=%d write_addr=0x%04x verify_addr=0x%04x offset=%u len=%u delay=%ums\n",
			pos, rc, view->addr, verify_addr, verify_off, verify_len, delay_ms);
	else
		chg_info("record@%d async verify enqueue success write_addr=0x%04x verify_addr=0x%04x offset=%u len=%u delay=%ums\n",
			 pos, view->addr, verify_addr, verify_off, verify_len, delay_ms);
}

static u8 oplus_gauge_reg_cfg_checksum(const u8 *data, int len)
{
	u8 checksum = 0;

	while (len--)
		checksum += data[len];

	return 0xff - checksum;
}

static int oplus_gauge_reg_cfg_rec_verify_checksum(const u8 *rec, int body_len,
						   int blob_pos)
{
	u8 expect = rec[body_len];
	u8 actual = oplus_gauge_reg_cfg_checksum(rec, body_len);

	if (expect == actual)
		return 0;

	chg_err("record@%d checksum mismatch expect=0x%02x actual=0x%02x body_len=%d\n",
		blob_pos, expect, actual, body_len);
	return -EINVAL;
}

static bool oplus_gauge_reg_cfg_wr_mode_valid(u8 mode)
{
	return mode >= OPLUS_GAUGE_REG_CFG_WR_RMW &&
	       mode < OPLUS_GAUGE_REG_CFG_WR_MAX;
}

static bool oplus_gauge_reg_cfg_wr_subcmd(u8 wr_mode)
{
	return wr_mode == OPLUS_GAUGE_REG_CFG_WR_SUBCMD;
}

static bool oplus_gauge_reg_cfg_wr_use_mask(u8 wr_mode)
{
	return wr_mode == OPLUS_GAUGE_REG_CFG_WR_RMW_MASK;
}

static bool oplus_gauge_reg_cfg_wr_direct(u8 wr_mode)
{
	return wr_mode == OPLUS_GAUGE_REG_CFG_WR_DIRECT;
}

static bool oplus_gauge_reg_cfg_wr_sync_verify(u8 wr_mode)
{
	return wr_mode == OPLUS_GAUGE_REG_CFG_WR_RMW_VFY_OTHER;
}

static u8 oplus_gauge_reg_cfg_rec_flags(const u8 *cfg, int pos)
{
	return cfg[pos + OPLUS_GAUGE_REG_CFG_REC_OFF_FLAGS];
}

static bool oplus_gauge_reg_cfg_compare(const u8 *actual, const u8 *mask,
					const u8 *value, int len)
{
	int i;

	for (i = 0; i < len; i++) {
		if ((actual[i] & mask[i]) != (value[i] & mask[i]))
			return false;
	}

	return true;
}

static int oplus_gauge_reg_cfg_verify_reg(struct oplus_gauge_reg_cfg *cfg,
					  u16 addr, u8 offset, u8 len,
					  const u8 *mask, const u8 *value)
{
	u8 buf[OPLUS_GAUGE_REG_CFG_MAX_DATA_LEN] = { 0 };
	int rc;

	if (!len || len > OPLUS_GAUGE_REG_CFG_MAX_DATA_LEN)
		return -EINVAL;

	rc = cfg->ops->read_block(cfg->ctx, addr, buf, len, offset);
	if (rc < 0)
		return rc;

	if (!oplus_gauge_reg_cfg_compare(buf, mask, value, len)) {
		chg_err("verify addr=0x%04x offset=%u len=%u actual=[%*ph] mask=[%*ph] value=[%*ph] fail\n",
			addr, offset, len, len, buf, len, mask, len, value);
		return -EINVAL;
	}

	return 0;
}

static int oplus_gauge_reg_cfg_read_vfy_cached(struct oplus_gauge_reg_cfg *cfg,
					       struct oplus_gauge_reg_cfg_vfy_cache *cache,
					       u16 addr, u8 offset, u8 len,
					       u8 *buf)
{
	int rc;

	if (!len || len > OPLUS_GAUGE_REG_CFG_MAX_DATA_LEN)
		return -EINVAL;

	if (cache->valid && cache->addr == addr && cache->offset == offset &&
	    cache->len == len) {
		memmove(buf, cache->buf, len);
		return 0;
	}

	rc = cfg->ops->read_block(cfg->ctx, addr, buf, len, offset);
	if (rc < 0)
		return rc;

	cache->valid = true;
	cache->addr = addr;
	cache->offset = offset;
	cache->len = len;
	memmove(cache->buf, buf, len);
	return 0;
}

static int oplus_gauge_reg_cfg_prepare_write_data(struct oplus_gauge_reg_cfg *cfg,
						  u16 addr, u8 offset, u8 data_len,
						  const u8 *data, const u8 *wr_mask,
						  u8 *out)
{
	u8 old[OPLUS_GAUGE_REG_CFG_MAX_DATA_LEN] = { 0 };
	int i;
	int rc;

	if (!data_len || data_len > OPLUS_GAUGE_REG_CFG_MAX_DATA_LEN)
		return -EINVAL;

	rc = cfg->ops->read_block(cfg->ctx, addr, old, data_len, offset);
	if (rc < 0)
		return rc;

	for (i = 0; i < data_len; i++) {
		if (!wr_mask[i])
			out[i] = old[i];
		else
			out[i] = (old[i] & ~wr_mask[i]) | (data[i] & wr_mask[i]);
	}

	return 0;
}

static void oplus_gauge_reg_cfg_verify_schedule_locked(struct oplus_gauge_reg_cfg *cfg)
{
	struct oplus_gauge_reg_cfg_verify_task *task;
	unsigned long earliest = 0;
	unsigned long delay;
	bool found = false;

	list_for_each_entry(task, &cfg->verify_queue, list) {
		if (!found || time_before(task->due_jiffies, earliest)) {
			earliest = task->due_jiffies;
			found = true;
		}
	}

	if (!found)
		return;

	delay = time_after(earliest, jiffies) ? earliest - jiffies : 0;
	mod_delayed_work(system_wq, &cfg->verify_work, delay);
}

static int oplus_gauge_reg_cfg_verify_enqueue(struct oplus_gauge_reg_cfg *cfg,
					      int record_pos, u8 flags, u16 delay_ms,
					      u16 addr, u8 offset, u8 len,
					      const u8 *mask, const u8 *value)
{
	struct oplus_gauge_reg_cfg_verify_task *task;

	if (!len || len > OPLUS_GAUGE_REG_CFG_MAX_DATA_LEN)
		return -EINVAL;

	task = kzalloc(sizeof(*task), GFP_KERNEL);
	if (!task)
		return -ENOMEM;

	task->flags = flags & OPLUS_GAUGE_REG_CFG_F_NEED_UNSEAL;
	task->record_pos = record_pos;
	task->addr = addr;
	task->offset = offset;
	task->len = len;
	task->due_jiffies = jiffies + msecs_to_jiffies(delay_ms);
	memmove(task->mask, mask, len);
	memmove(task->value, value, len);

	mutex_lock(&cfg->verify_lock);
	list_add_tail(&task->list, &cfg->verify_queue);
	oplus_gauge_reg_cfg_verify_schedule_locked(cfg);
	mutex_unlock(&cfg->verify_lock);

	return 0;
}

static void oplus_gauge_reg_cfg_log_async_verify(int pos, u16 verify_addr, u8 offset,
						 u8 len, const u8 *mask, const u8 *value,
						 int rc)
{
	if (rc < 0)
		chg_err("record@%d verify 0x%04x offset=%u mask=[%*ph] value=[%*ph] failed rc=%d\n",
			pos, verify_addr, offset, len, mask, len, value, rc);
	else
		chg_info("record@%d verify 0x%04x offset=%u mask=[%*ph] value=[%*ph] success\n",
			 pos, verify_addr, offset, len, mask, len, value);
}

static bool oplus_gauge_reg_cfg_verify_need_unseal(struct list_head *due_list)
{
	struct oplus_gauge_reg_cfg_verify_task *task;

	list_for_each_entry(task, due_list, list) {
		if (task->flags & OPLUS_GAUGE_REG_CFG_F_NEED_UNSEAL)
			return true;
	}

	return false;
}

static void oplus_gauge_reg_cfg_verify_run_list(struct oplus_gauge_reg_cfg *cfg,
						struct list_head *due_list)
{
	struct oplus_gauge_reg_cfg_verify_task *task;
	struct oplus_gauge_reg_cfg_verify_task *tmp;
	struct oplus_gauge_reg_cfg_vfy_cache cache = { 0 };
	u8 buf[OPLUS_GAUGE_REG_CFG_MAX_DATA_LEN];
	int rc;
	int fail_cnt = 0;
	int ok_cnt = 0;

	list_for_each_entry_safe(task, tmp, due_list, list) {
		rc = oplus_gauge_reg_cfg_read_vfy_cached(cfg, &cache, task->addr,
							 task->offset, task->len, buf);
		if (rc < 0) {
			oplus_gauge_reg_cfg_log_async_verify(task->record_pos, task->addr,
							     task->offset, task->len,
							     task->mask, task->value, rc);
			fail_cnt++;
		} else if (!oplus_gauge_reg_cfg_compare(buf, task->mask, task->value,
							task->len)) {
			chg_err("verify 0x%04x offset=%u actual=[%*ph] mask=[%*ph] value=[%*ph] fail\n",
				task->addr, task->offset, task->len, buf,
				task->len, task->mask, task->len, task->value);
			oplus_gauge_reg_cfg_log_async_verify(task->record_pos, task->addr,
							     task->offset, task->len,
							     task->mask, task->value,
							     -EINVAL);
			fail_cnt++;
		} else {
			oplus_gauge_reg_cfg_log_async_verify(task->record_pos, task->addr,
							     task->offset, task->len,
							     task->mask, task->value, 0);
			ok_cnt++;
		}

		list_del(&task->list);
		kfree(task);
	}

	if (fail_cnt)
		chg_err("async verify batch finished ok=%d fail=%d\n", ok_cnt, fail_cnt);
	else if (ok_cnt)
		chg_info("async verify batch finished ok=%d fail=%d\n", ok_cnt, fail_cnt);
}

static void oplus_gauge_reg_cfg_verify_work(struct work_struct *work)
{
	struct oplus_gauge_reg_cfg *cfg =
		container_of(work, struct oplus_gauge_reg_cfg, verify_work.work);
	struct oplus_gauge_reg_cfg_verify_task *task;
	struct oplus_gauge_reg_cfg_verify_task *tmp;
	LIST_HEAD(due_list);
	bool need_unseal;
	bool unseal_held = false;
	int rc;

	mutex_lock(&cfg->verify_lock);
	list_for_each_entry_safe(task, tmp, &cfg->verify_queue, list) {
		if (time_after(task->due_jiffies, jiffies))
			continue;
		list_move_tail(&task->list, &due_list);
	}
	oplus_gauge_reg_cfg_verify_schedule_locked(cfg);
	mutex_unlock(&cfg->verify_lock);

	if (list_empty(&due_list))
		return;

	need_unseal = oplus_gauge_reg_cfg_verify_need_unseal(&due_list);
	if (need_unseal) {
		rc = cfg->ops->unseal_get(cfg->ctx, OPLUS_GAUGE_REG_CFG_VOTER_VERIFY);
		if (rc < 0) {
			chg_err("verify unseal vote failed rc=%d, continue verify\n", rc);
		} else {
			unseal_held = true;
			rc = cfg->ops->ensure_unsealed(cfg->ctx);
			if (rc < 0)
				chg_err("verify ensure unseal failed rc=%d, continue verify\n", rc);
		}
	}

	oplus_gauge_reg_cfg_verify_run_list(cfg, &due_list);

	if (unseal_held)
		cfg->ops->unseal_put(cfg->ctx, OPLUS_GAUGE_REG_CFG_VOTER_VERIFY);
}

static void oplus_gauge_reg_cfg_verify_flush(struct oplus_gauge_reg_cfg *cfg)
{
	struct oplus_gauge_reg_cfg_verify_task *task;
	struct oplus_gauge_reg_cfg_verify_task *tmp;

	mutex_lock(&cfg->verify_lock);
	list_for_each_entry_safe(task, tmp, &cfg->verify_queue, list) {
		list_del(&task->list);
		kfree(task);
	}
	mutex_unlock(&cfg->verify_lock);
}

static int oplus_gauge_reg_cfg_parse_vfy_ext(const u8 *rec, int avail, int blob_pos,
					     int *off, const u8 **vfy, int hdr_len,
					     int cmp_len_off, const char *tag)
{
	u8 cmp_len;
	int need;

	need = *off + hdr_len;
	if (avail < need) {
		chg_err("record@%d %s header truncated need=%d avail=%d\n",
			blob_pos, tag, need, avail);
		return -EINVAL;
	}

	cmp_len = rec[*off + cmp_len_off];
	if (!cmp_len || cmp_len > OPLUS_GAUGE_REG_CFG_MAX_DATA_LEN) {
		chg_err("record@%d %s invalid cmp_len=%u\n", blob_pos, tag, cmp_len);
		return -EINVAL;
	}

	*vfy = rec + *off;
	*off += hdr_len + cmp_len * 2;
	if (avail >= *off)
		return 0;

	chg_err("record@%d %s truncated need=%d avail=%d cmp_len=%u\n",
		blob_pos, tag, *off, avail, cmp_len);
	return -EINVAL;
}

static int oplus_gauge_reg_cfg_check_delay_ms(int blob_pos, const char *tag,
					      u16 delay_ms)
{
	if (delay_ms <= OPLUS_GAUGE_REG_CFG_MAX_DELAY_MS)
		return 0;

	chg_err("record@%d %s delay=%u exceeds max=%u ms\n",
		blob_pos, tag, delay_ms, OPLUS_GAUGE_REG_CFG_MAX_DELAY_MS);
	return -EINVAL;
}

static int oplus_gauge_reg_cfg_parse_post_delay(const u8 *rec, int avail,
						struct oplus_gauge_reg_cfg_rec_view *view,
						int *off, int blob_pos)
{
	u16 delay_ms;
	int rc;

	if (!(view->flags & OPLUS_GAUGE_REG_CFG_F_POST_DELAY))
		return 0;

	if (avail < *off + 2) {
		chg_err("record@%d post_delay truncated need=%d avail=%d\n",
			blob_pos, *off + 2, avail);
		return -EINVAL;
	}

	view->post_delay = rec + *off;
	delay_ms = oplus_gauge_reg_cfg_le16(view->post_delay);
	rc = oplus_gauge_reg_cfg_check_delay_ms(blob_pos, "post_delay", delay_ms);
	if (rc < 0)
		return rc;

	*off += 2;
	return 0;
}

static int oplus_gauge_reg_cfg_parse_async_vfy(const u8 *rec, int avail,
					       struct oplus_gauge_reg_cfg_rec_view *view,
					       int *off, int blob_pos)
{
	u16 async_ms;
	u16 post_ms;
	int rc;

	if (!(view->flags & OPLUS_GAUGE_REG_CFG_F_ASYNC_VFY))
		return 0;

	rc = oplus_gauge_reg_cfg_parse_vfy_ext(rec, avail, blob_pos, off,
					       &view->async_vfy,
					       OPLUS_GAUGE_REG_CFG_ASYNC_VFY_HDR_LEN,
					       OPLUS_GAUGE_REG_CFG_ASYNC_VFY_OFF_CMP_LEN,
					       "async_vfy");
	if (rc < 0)
		return rc;

	async_ms = oplus_gauge_reg_cfg_le16(view->async_vfy +
					    OPLUS_GAUGE_REG_CFG_ASYNC_VFY_OFF_DELAY);
	rc = oplus_gauge_reg_cfg_check_delay_ms(blob_pos, "async_vfy", async_ms);
	if (rc < 0)
		return rc;

	if (!view->post_delay)
		return 0;

	post_ms = oplus_gauge_reg_cfg_le16(view->post_delay);
	if ((u32)async_ms + post_ms > OPLUS_GAUGE_REG_CFG_MAX_DELAY_MS) {
		chg_err("record@%d async+post delay=%u+%u exceeds max=%u ms\n",
			blob_pos, async_ms, post_ms,
			OPLUS_GAUGE_REG_CFG_MAX_DELAY_MS);
		return -EINVAL;
	}

	return 0;
}

static int oplus_gauge_reg_cfg_rec_parse_ext(const u8 *rec, int avail,
					     struct oplus_gauge_reg_cfg_rec_view *view,
					     int *off, int blob_pos)
{
	int rc;

	if (oplus_gauge_reg_cfg_wr_use_mask(view->wr_mode)) {
		view->wr_mask = view->data + view->data_len;
		*off += view->data_len;
		if (avail < *off) {
			chg_err("record@%d wr_mask truncated need=%d avail=%d\n",
				blob_pos, *off, avail);
			return -EINVAL;
		}
	}

	if (oplus_gauge_reg_cfg_wr_sync_verify(view->wr_mode)) {
		rc = oplus_gauge_reg_cfg_parse_vfy_ext(rec, avail, blob_pos, off,
						       &view->sync_vfy,
						       OPLUS_GAUGE_REG_CFG_SYNC_VFY_HDR_LEN,
						       OPLUS_GAUGE_REG_CFG_SYNC_VFY_OFF_CMP_LEN,
						       "sync_vfy");
		if (rc < 0)
			return rc;
	}

	rc = oplus_gauge_reg_cfg_parse_post_delay(rec, avail, view, off, blob_pos);
	if (rc < 0)
		return rc;

	return oplus_gauge_reg_cfg_parse_async_vfy(rec, avail, view, off, blob_pos);
}

static bool oplus_gauge_reg_cfg_in_range(int val, int min, int max)
{
	return val >= min && val <= max;
}

static int oplus_gauge_reg_cfg_rec_parse_hdr(const u8 *rec, int avail, int blob_pos,
					     struct oplus_gauge_reg_cfg_rec_view *view,
					     int *off)
{
	u8 wr_mode;

	if (avail < OPLUS_GAUGE_REG_CFG_REC_HDR_LEN) {
		chg_err("record@%d header truncated avail=%d need=%d\n",
			blob_pos, avail, OPLUS_GAUGE_REG_CFG_REC_HDR_LEN);
		return -EINVAL;
	}

	memset(view, 0, sizeof(*view));
	view->flags = rec[OPLUS_GAUGE_REG_CFG_REC_OFF_FLAGS];
	wr_mode = rec[OPLUS_GAUGE_REG_CFG_REC_OFF_WR_MODE];
	if (!oplus_gauge_reg_cfg_wr_mode_valid(wr_mode)) {
		chg_err("record@%d invalid wr_mode=%u (valid %u..%u)\n", blob_pos,
			wr_mode, OPLUS_GAUGE_REG_CFG_WR_RMW,
			OPLUS_GAUGE_REG_CFG_WR_MAX - 1);
		return -EINVAL;
	}

	view->wr_mode = wr_mode;
	view->data_len = rec[OPLUS_GAUGE_REG_CFG_REC_OFF_LEN];
	view->offset = rec[OPLUS_GAUGE_REG_CFG_REC_OFF_OFFSET];
	if (oplus_gauge_reg_cfg_wr_subcmd(wr_mode)) {
		if (view->data_len) {
			chg_err("record@%d SUBCMD requires len=0 got=%u\n",
				blob_pos, view->data_len);
			return -EINVAL;
		}
	} else {
		if (!oplus_gauge_reg_cfg_in_range(view->data_len, 1,
						  OPLUS_GAUGE_REG_CFG_MAX_DATA_LEN)) {
			chg_err("record@%d invalid data len=%u (valid 1..%u)\n",
				blob_pos, view->data_len, OPLUS_GAUGE_REG_CFG_MAX_DATA_LEN);
			return -EINVAL;
		}
		if (!oplus_gauge_reg_cfg_in_range(view->offset, 0,
						  OPLUS_GAUGE_REG_CFG_MAX_DATA_LEN - 1)) {
			chg_err("record@%d invalid offset=%u (valid 0..%u)\n",
				blob_pos, view->offset,
				OPLUS_GAUGE_REG_CFG_MAX_DATA_LEN - 1);
			return -EINVAL;
		}
		view->data = rec + OPLUS_GAUGE_REG_CFG_REC_OFF_DATA;
	}

	*off = OPLUS_GAUGE_REG_CFG_REC_OFF_DATA + view->data_len;
	if (avail < *off) {
		chg_err("record@%d data truncated need=%d avail=%d\n",
			blob_pos, *off, avail);
		return -EINVAL;
	}

	view->addr = oplus_gauge_reg_cfg_le16(rec + OPLUS_GAUGE_REG_CFG_REC_OFF_ADDR);

	return 0;
}

static int oplus_gauge_reg_cfg_rec_parse(const u8 *rec, int avail, int blob_pos,
					 int *rec_len,
					 struct oplus_gauge_reg_cfg_rec_view *view)
{
	int off;
	int rc;

	rc = oplus_gauge_reg_cfg_rec_parse_hdr(rec, avail, blob_pos, view, &off);
	if (rc < 0)
		return rc;

	rc = oplus_gauge_reg_cfg_rec_parse_ext(rec, avail, view, &off, blob_pos);
	if (rc < 0)
		return rc;

	if (avail < off + OPLUS_GAUGE_REG_CFG_REC_CHECKSUM_LEN) {
		chg_err("record@%d checksum truncated need=%d avail=%d\n",
			blob_pos, off + OPLUS_GAUGE_REG_CFG_REC_CHECKSUM_LEN, avail);
		return -EINVAL;
	}

	rc = oplus_gauge_reg_cfg_rec_verify_checksum(rec, off, blob_pos);
	if (rc < 0)
		return rc;

	*rec_len = off + OPLUS_GAUGE_REG_CFG_REC_CHECKSUM_LEN;
	return 0;
}

static int oplus_gauge_reg_cfg_record_len(const u8 *cfg, int len, int pos,
					  int *record_len)
{
	struct oplus_gauge_reg_cfg_rec_view view;

	if (pos < 0 || pos >= len) {
		chg_err("invalid record pos=%d blob_len=%d\n", pos, len);
		return -EINVAL;
	}

	return oplus_gauge_reg_cfg_rec_parse(&cfg[pos], len - pos, pos, record_len,
					     &view);
}

static int oplus_gauge_reg_cfg_precheck_configs(struct oplus_gauge_reg_cfg *cfg)
{
	const u8 *blob = cfg->configs;
	int len = cfg->configs_len;
	int pos = 0;
	int record_len;
	int rc;
	u8 flags;

	cfg->has_async_rec = false;
	cfg->sync_need_unseal = false;
	cfg->async_need_unseal = false;

	while (pos < len) {
		rc = oplus_gauge_reg_cfg_record_len(blob, len, pos, &record_len);
		if (rc < 0) {
			chg_err("group %s precheck failed at record pos=%d total_len=%d\n",
				cfg->name, pos, len);
			return rc;
		}

		flags = blob[pos];
		if (!(flags & OPLUS_GAUGE_REG_CFG_F_SYNC))
			cfg->has_async_rec = true;
		if ((flags & (OPLUS_GAUGE_REG_CFG_F_SYNC |
			      OPLUS_GAUGE_REG_CFG_F_NEED_UNSEAL)) ==
		    (OPLUS_GAUGE_REG_CFG_F_SYNC | OPLUS_GAUGE_REG_CFG_F_NEED_UNSEAL))
			cfg->sync_need_unseal = true;
		if ((flags & OPLUS_GAUGE_REG_CFG_F_NEED_UNSEAL) &&
		    !(flags & OPLUS_GAUGE_REG_CFG_F_SYNC))
			cfg->async_need_unseal = true;

		pos += record_len;
	}

	if (pos != len) {
		chg_err("group %s precheck trailing bytes=%d at pos=%d total_len=%d\n",
			cfg->name, len - pos, pos, len);
		return -EINVAL;
	}

	return 0;
}

static int oplus_gauge_reg_cfg_exec_write(struct oplus_gauge_reg_cfg *cfg,
					  const struct oplus_gauge_reg_cfg_rec_view *view)
{
	u8 wr_buf[OPLUS_GAUGE_REG_CFG_MAX_DATA_LEN];
	const u8 *data = view->data;
	bool direct;
	int rc;

	if (oplus_gauge_reg_cfg_wr_subcmd(view->wr_mode))
		return cfg->ops->tx_subcmd(cfg->ctx, view->offset, view->addr);

	if (view->wr_mask) {
		rc = oplus_gauge_reg_cfg_prepare_write_data(cfg, view->addr,
							     view->offset,
							     view->data_len, data,
							     view->wr_mask, wr_buf);
		if (rc < 0)
			return rc;
		data = wr_buf;
	}

	direct = oplus_gauge_reg_cfg_wr_direct(view->wr_mode);
	return cfg->ops->write_block(cfg->ctx, view->addr, (u8 *)data,
				     view->data_len, view->offset, direct);
}

static int oplus_gauge_reg_cfg_exec_sync_vfy(struct oplus_gauge_reg_cfg *cfg,
					     const struct oplus_gauge_reg_cfg_rec_view *view)
{
	u8 cmp_len = view->sync_vfy[OPLUS_GAUGE_REG_CFG_SYNC_VFY_OFF_CMP_LEN];

	return oplus_gauge_reg_cfg_verify_reg(cfg,
			oplus_gauge_reg_cfg_le16(view->sync_vfy +
						 OPLUS_GAUGE_REG_CFG_SYNC_VFY_OFF_ADDR),
			view->sync_vfy[OPLUS_GAUGE_REG_CFG_SYNC_VFY_OFF_OFFSET],
			cmp_len,
			view->sync_vfy + OPLUS_GAUGE_REG_CFG_SYNC_VFY_OFF_MASK,
			view->sync_vfy + OPLUS_GAUGE_REG_CFG_SYNC_VFY_OFF_MASK + cmp_len);
}

static int oplus_gauge_reg_cfg_exec_async_vfy(struct oplus_gauge_reg_cfg *cfg,
					      int pos,
					      const struct oplus_gauge_reg_cfg_rec_view *view,
					      u16 extra_delay_ms)
{
	u8 cmp_len = view->async_vfy[OPLUS_GAUGE_REG_CFG_ASYNC_VFY_OFF_CMP_LEN];
	u16 delay_ms = oplus_gauge_reg_cfg_le16(view->async_vfy +
						OPLUS_GAUGE_REG_CFG_ASYNC_VFY_OFF_DELAY) +
		       extra_delay_ms;
	u16 verify_addr = oplus_gauge_reg_cfg_le16(view->async_vfy +
						   OPLUS_GAUGE_REG_CFG_ASYNC_VFY_OFF_ADDR);
	u8 verify_off = view->async_vfy[OPLUS_GAUGE_REG_CFG_ASYNC_VFY_OFF_OFFSET];
	int rc;

	rc = oplus_gauge_reg_cfg_verify_enqueue(cfg, pos, view->flags, delay_ms,
			verify_addr, verify_off, cmp_len,
			view->async_vfy + OPLUS_GAUGE_REG_CFG_ASYNC_VFY_OFF_MASK,
			view->async_vfy + OPLUS_GAUGE_REG_CFG_ASYNC_VFY_OFF_MASK + cmp_len);
	oplus_gauge_reg_cfg_log_async_vfy_enqueue(pos, view, verify_addr, verify_off,
						  cmp_len, delay_ms, rc);
	return rc;
}

static int oplus_gauge_reg_cfg_try_skip_by_async_vfy(
	struct oplus_gauge_reg_cfg *cfg, int pos,
	const struct oplus_gauge_reg_cfg_rec_view *view,
	struct oplus_gauge_reg_cfg_vfy_cache *cache, bool *skip)
{
	u8 buf[OPLUS_GAUGE_REG_CFG_MAX_DATA_LEN];
	u8 cmp_len;
	u16 verify_addr;
	u8 verify_off;
	const u8 *mask;
	const u8 *value;
	int rc;

	*skip = false;
	if (!view->async_vfy)
		return 0;

	cmp_len = view->async_vfy[OPLUS_GAUGE_REG_CFG_ASYNC_VFY_OFF_CMP_LEN];
	verify_addr = oplus_gauge_reg_cfg_le16(view->async_vfy +
					       OPLUS_GAUGE_REG_CFG_ASYNC_VFY_OFF_ADDR);
	verify_off = view->async_vfy[OPLUS_GAUGE_REG_CFG_ASYNC_VFY_OFF_OFFSET];
	mask = view->async_vfy + OPLUS_GAUGE_REG_CFG_ASYNC_VFY_OFF_MASK;
	value = mask + cmp_len;

	rc = oplus_gauge_reg_cfg_read_vfy_cached(cfg, cache, verify_addr, verify_off,
						 cmp_len, buf);
	if (rc < 0)
		return rc;

	if (!oplus_gauge_reg_cfg_compare(buf, mask, value, cmp_len))
		return 0;

	chg_info("record@%d skip write 0x%04x, verify 0x%04x offset=%u mask=[%*ph] value=[%*ph] matched\n",
		 pos, view->addr, verify_addr, verify_off,
		 cmp_len, mask, cmp_len, value);
	*skip = true;
	return 0;
}

static int oplus_gauge_reg_cfg_exec_record(struct oplus_gauge_reg_cfg *cfg,
					   int pos,
					   const struct oplus_gauge_reg_cfg_rec_view *view,
					   struct oplus_gauge_reg_cfg_vfy_cache *cache)
{
	u16 post_delay_ms = 0;
	bool skip = false;
	int rc;

	if (cache) {
		rc = oplus_gauge_reg_cfg_try_skip_by_async_vfy(cfg, pos, view, cache,
							       &skip);
		if (rc < 0)
			return rc;
		if (skip)
			return 0;
	}

	rc = oplus_gauge_reg_cfg_exec_write(cfg, view);
	oplus_gauge_reg_cfg_log_record(pos, view, "write", rc);
	if (rc < 0)
		return rc;

	if (view->sync_vfy) {
		u8 cmp_len = view->sync_vfy[OPLUS_GAUGE_REG_CFG_SYNC_VFY_OFF_CMP_LEN];
		u16 verify_addr = oplus_gauge_reg_cfg_le16(view->sync_vfy +
							   OPLUS_GAUGE_REG_CFG_SYNC_VFY_OFF_ADDR);
		u8 verify_off = view->sync_vfy[OPLUS_GAUGE_REG_CFG_SYNC_VFY_OFF_OFFSET];

		rc = oplus_gauge_reg_cfg_exec_sync_vfy(cfg, view);
		oplus_gauge_reg_cfg_log_sync_vfy(pos, view, verify_addr, verify_off,
						 cmp_len, rc);
	}

	if (view->post_delay)
		post_delay_ms = oplus_gauge_reg_cfg_le16(view->post_delay);

	if (view->async_vfy)
		oplus_gauge_reg_cfg_exec_async_vfy(cfg, pos, view, post_delay_ms);
	else if (post_delay_ms)
		msleep(post_delay_ms);

	return 0;
}

static int oplus_gauge_reg_cfg_run(struct oplus_gauge_reg_cfg *cfg, bool sync_only,
				   const char *tag)
{
	const u8 *cfg_data = cfg->configs;
	int total_len = cfg->configs_len;
	struct oplus_gauge_reg_cfg_rec_view view;
	struct oplus_gauge_reg_cfg_vfy_cache vfy_cache = { 0 };
	int pos = 0;
	int rc = 0;
	int fail_cnt = 0;
	int ok_cnt = 0;

	while (pos < total_len) {
		int record_len;
		bool is_sync = !!(oplus_gauge_reg_cfg_rec_flags(cfg_data, pos) &
				  OPLUS_GAUGE_REG_CFG_F_SYNC);

		if (sync_only != is_sync) {
			rc = oplus_gauge_reg_cfg_record_len(cfg_data, total_len, pos,
							     &record_len);
			if (rc < 0)
				goto out;
			pos += record_len;
			continue;
		}

		rc = oplus_gauge_reg_cfg_rec_parse(&cfg_data[pos], total_len - pos, pos,
						    &record_len, &view);
		if (rc < 0)
			goto out;

		rc = oplus_gauge_reg_cfg_exec_record(cfg, pos, &view,
						     sync_only ? NULL : &vfy_cache);
		if (rc < 0)
			fail_cnt++;
		else
			ok_cnt++;

		pos += record_len;
		rc = 0;
	}

out:
	if (rc < 0)
		chg_err("reg config %s failed rc=%d pos=%d/%d\n", tag, rc, pos, total_len);
	else
		chg_info("reg config %s finished ok=%d fail=%d len=%d\n",
			 tag, ok_cnt, fail_cnt, total_len);

	return rc;
}

static int oplus_gauge_reg_cfg_run_with_unseal(struct oplus_gauge_reg_cfg *cfg,
					       bool sync_only, bool need_unseal,
					       const char *voter, const char *tag)
{
	int rc;

	if (need_unseal) {
		rc = cfg->ops->unseal_get(cfg->ctx, voter);
		if (rc < 0)
			return rc;
		rc = cfg->ops->ensure_unsealed(cfg->ctx);
		if (rc < 0) {
			cfg->ops->unseal_put(cfg->ctx, voter);
			return rc;
		}
	}

	rc = oplus_gauge_reg_cfg_run(cfg, sync_only, tag);

	if (need_unseal)
		cfg->ops->unseal_put(cfg->ctx, voter);

	return rc;
}

static void oplus_gauge_reg_cfg_work(struct work_struct *work)
{
	struct oplus_gauge_reg_cfg *cfg =
		container_of(work, struct oplus_gauge_reg_cfg, work.work);
	char tag[64];
	int rc;

	if (!cfg->registered || !cfg->ops || !cfg->parse_ok || !cfg->has_async_rec)
		return;

	scnprintf(tag, sizeof(tag), "async/%s", cfg->name);
	rc = oplus_gauge_reg_cfg_run_with_unseal(cfg, false,
						 cfg->async_need_unseal,
						 OPLUS_GAUGE_REG_CFG_VOTER_ASYNC,
						 tag);
	if (rc < 0)
		chg_err("reg config %s execute failed, rc=%d\n", tag, rc);
}

static int oplus_gauge_reg_cfg_setup(struct oplus_gauge_reg_cfg *cfg, struct device *dev)
{
	if (!cfg || !dev)
		return -EINVAL;

	memset(cfg, 0, sizeof(*cfg));
	cfg->dev = dev;
	mutex_init(&cfg->verify_lock);
	INIT_LIST_HEAD(&cfg->verify_queue);
	INIT_DELAYED_WORK(&cfg->work, oplus_gauge_reg_cfg_work);
	INIT_DELAYED_WORK(&cfg->verify_work, oplus_gauge_reg_cfg_verify_work);

	return 0;
}

void oplus_gauge_reg_cfg_deinit(struct oplus_gauge_reg_cfg *cfg)
{
	if (!cfg || !cfg->dev)
		return;

	cancel_delayed_work_sync(&cfg->work);
	cancel_delayed_work_sync(&cfg->verify_work);
	oplus_gauge_reg_cfg_verify_flush(cfg);
	mutex_destroy(&cfg->verify_lock);
	memset(cfg, 0, sizeof(*cfg));
}

static bool oplus_gauge_reg_cfg_ops_valid(const struct oplus_gauge_reg_cfg_ops *ops)
{
	if (!ops->read_block) {
		chg_err("reg_cfg ops missing read_block\n");
		return false;
	}
	if (!ops->write_block) {
		chg_err("reg_cfg ops missing write_block\n");
		return false;
	}
	if (!ops->tx_subcmd) {
		chg_err("reg_cfg ops missing tx_subcmd\n");
		return false;
	}
	if (!ops->unseal_get) {
		chg_err("reg_cfg ops missing unseal_get\n");
		return false;
	}
	if (!ops->unseal_put) {
		chg_err("reg_cfg ops missing unseal_put\n");
		return false;
	}
	if (!ops->ensure_unsealed) {
		chg_err("reg_cfg ops missing ensure_unsealed\n");
		return false;
	}
	if (!ops->check_fw_version) {
		chg_err("reg_cfg ops missing check_fw_version\n");
		return false;
	}

	return true;
}

struct oplus_gauge_reg_cfg_dt_entry {
	const char *name;
	u8 min_fw[OPLUS_GAUGE_REG_CFG_MIN_FW_LEN];
	const void *configs;
	int configs_len;
};

static int oplus_gauge_reg_cfg_dt_entry_cmp(const void *a, const void *b)
{
	const struct oplus_gauge_reg_cfg_dt_entry *ea = a;
	const struct oplus_gauge_reg_cfg_dt_entry *eb = b;

	return memcmp(eb->min_fw, ea->min_fw, OPLUS_GAUGE_REG_CFG_MIN_FW_LEN);
}

static int oplus_gauge_reg_cfg_collect_entries(struct device_node *table_np,
					       struct oplus_gauge_reg_cfg_dt_entry *entries,
					       int *entry_cnt)
{
	struct device_node *child;
	u8 min_fw[OPLUS_GAUGE_REG_CFG_MIN_FW_LEN];
	const void *data;
	int fw_cnt;
	int len;
	int rc;

	*entry_cnt = 0;
	for_each_child_of_node(table_np, child) {
		fw_cnt = of_property_count_u8_elems(child, OPLUS_GAUGE_REG_CFG_MIN_FW_PROP);
		if (fw_cnt != OPLUS_GAUGE_REG_CFG_MIN_FW_LEN) {
			chg_err("group %s %s must be %d bytes, got %d\n", child->name,
				OPLUS_GAUGE_REG_CFG_MIN_FW_PROP,
				OPLUS_GAUGE_REG_CFG_MIN_FW_LEN, fw_cnt);
			return -EINVAL;
		}

		rc = of_property_read_u8_array(child, OPLUS_GAUGE_REG_CFG_MIN_FW_PROP,
					       min_fw, OPLUS_GAUGE_REG_CFG_MIN_FW_LEN);
		if (rc < 0) {
			chg_err("group %s missing %s rc=%d\n", child->name,
				OPLUS_GAUGE_REG_CFG_MIN_FW_PROP, rc);
			return rc;
		}

		data = of_get_property(child, OPLUS_GAUGE_REG_CFG_CONFIGS_PROP, &len);
		if (!data || len <= 0) {
			chg_err("group %s missing %s\n", child->name,
				OPLUS_GAUGE_REG_CFG_CONFIGS_PROP);
			return -EINVAL;
		}
		if (len > OPLUS_GAUGE_REG_CFG_MAX_BLOB_LEN) {
			chg_err("group %s %s too long len=%d max=%d\n", child->name,
				OPLUS_GAUGE_REG_CFG_CONFIGS_PROP, len,
				OPLUS_GAUGE_REG_CFG_MAX_BLOB_LEN);
			return -EINVAL;
		}

		entries[*entry_cnt].name = child->name;
		memcpy(entries[*entry_cnt].min_fw, min_fw, OPLUS_GAUGE_REG_CFG_MIN_FW_LEN);
		entries[*entry_cnt].configs = data;
		entries[*entry_cnt].configs_len = len;
		(*entry_cnt)++;
	}

	return 0;
}

static int oplus_gauge_reg_cfg_select_group(struct oplus_gauge_reg_cfg *cfg,
					    struct oplus_gauge_reg_cfg_dt_entry *entries,
					    int entry_cnt)
{
	int i;
	int rc;

	sort(entries, entry_cnt, sizeof(entries[0]), oplus_gauge_reg_cfg_dt_entry_cmp, NULL);

	for (i = 0; i < entry_cnt; i++) {
		if (!cfg->ops->check_fw_version(cfg->ctx, entries[i].min_fw))
			continue;

		cfg->name = entries[i].name;
		cfg->configs = devm_kmemdup(cfg->dev, entries[i].configs,
					    entries[i].configs_len, GFP_KERNEL);
		if (!cfg->configs)
			return -ENOMEM;
		cfg->configs_len = entries[i].configs_len;

		rc = oplus_gauge_reg_cfg_precheck_configs(cfg);
		if (rc < 0) {
			chg_err("group %s precheck failed rc=%d, discarded\n",
				cfg->name, rc);
			cfg->configs = NULL;
			cfg->configs_len = 0;
			return 0;
		}

		chg_info("group %s selected len=%d\n", cfg->name, cfg->configs_len);
		cfg->parse_ok = true;
		return 0;
	}

	chg_err("reg_cfg fw not supported, no group matched\n");
	return 0;
}

static int oplus_gauge_reg_cfg_parse_dt(struct oplus_gauge_reg_cfg *cfg)
{
	struct device_node *table_np;
	struct oplus_gauge_reg_cfg_dt_entry entries[OPLUS_GAUGE_REG_CFG_MAX_GROUPS];
	int child_cnt;
	int entry_cnt;
	int rc;

	cfg->name = NULL;
	cfg->configs = NULL;
	cfg->configs_len = 0;
	cfg->parse_ok = false;
	cfg->has_async_rec = false;
	cfg->sync_need_unseal = false;
	cfg->async_need_unseal = false;

	table_np = of_parse_phandle(cfg->dev->of_node, OPLUS_GAUGE_REG_CFG_PROP, 0);
	if (!table_np) {
		chg_info("missing %s, reg_cfg disabled\n", OPLUS_GAUGE_REG_CFG_PROP);
		return 0;
	}

	child_cnt = of_get_child_count(table_np);
	if (child_cnt <= 0) {
		chg_err("%s has no child groups\n", OPLUS_GAUGE_REG_CFG_PROP);
		of_node_put(table_np);
		return -EINVAL;
	}
	if (child_cnt > OPLUS_GAUGE_REG_CFG_MAX_GROUPS) {
		chg_err("too many reg_cfg groups cnt=%d max=%d\n",
			child_cnt, OPLUS_GAUGE_REG_CFG_MAX_GROUPS);
		of_node_put(table_np);
		return -EINVAL;
	}

	rc = oplus_gauge_reg_cfg_collect_entries(table_np, entries, &entry_cnt);
	of_node_put(table_np);
	if (rc < 0)
		return rc;

	return oplus_gauge_reg_cfg_select_group(cfg, entries, entry_cnt);
}

static bool oplus_gauge_reg_cfg_has_data(const struct oplus_gauge_reg_cfg *cfg)
{
	return cfg && cfg->parse_ok;
}

static int oplus_gauge_reg_cfg_apply(struct oplus_gauge_reg_cfg *cfg)
{
	char tag[64];
	int rc;

	if (!oplus_gauge_reg_cfg_has_data(cfg))
		return 0;

	scnprintf(tag, sizeof(tag), "sync/%s", cfg->name);
	rc = oplus_gauge_reg_cfg_run_with_unseal(cfg, true,
						 cfg->sync_need_unseal,
						 OPLUS_GAUGE_REG_CFG_VOTER_SYNC,
						 tag);
	if (rc < 0)
		chg_err("reg config %s execute failed, rc=%d\n", tag, rc);

	if (cfg->has_async_rec)
		schedule_delayed_work(&cfg->work, 0);

	chg_info("group %s applied\n", cfg->name);
	return rc;
}

int oplus_gauge_reg_cfg_init(struct oplus_gauge_reg_cfg *cfg,
			     struct device *dev,
			     const struct oplus_gauge_reg_cfg_ops *ops,
			     void *ctx)
{
	int rc;

	if (!cfg || !dev || !ops || !ctx)
		return -EINVAL;
	if (!oplus_gauge_reg_cfg_ops_valid(ops))
		return -EINVAL;

	rc = oplus_gauge_reg_cfg_setup(cfg, dev);
	if (rc < 0)
		return rc;

	cfg->ops = ops;
	cfg->ctx = ctx;
	cfg->registered = true;

	if (oplus_is_rf_ftm_mode()) {
		chg_info("rf ftm mode, reg_cfg skipped\n");
		return 0;
	}

	rc = oplus_gauge_reg_cfg_parse_dt(cfg);
	if (rc < 0)
		return rc;

	oplus_gauge_reg_cfg_apply(cfg);
	return 0;
}
