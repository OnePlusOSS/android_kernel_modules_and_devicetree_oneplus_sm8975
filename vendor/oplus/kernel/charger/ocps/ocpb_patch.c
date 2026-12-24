// SPDX-License-Identifier: GPL-2.0-only
/*
 * ocpb_patch.c — RUS patch verify, merge (RUS-01/02/03)
 *
 * v2 merge: sorted merge-join — patch params override base on matching sort_key,
 * base-only params preserved. String pools concatenated with offset remapping.
 *
 * Production patch delivery: HAL writes bytes via sysfs patch_load, then
 * trigger commit. No VFS /data/vendor read and no request_firmware patch load.
 */

#include <linux/errno.h>
#include <linux/kernel.h>
#include <linux/mutex.h>
#include <linux/overflow.h>
#include <linux/rcupdate.h>
#include <linux/slab.h>
#include <linux/string.h>
#include <linux/types.h>
#include <linux/workqueue.h>

#include "ocpb_format.h"
#include "ocpb_debugfs.h"
#include "ocpb_index.h"
#include "oplus_ocpb.h"
#include "oplus_ocpb_report.h"

#define OCPB_PATCH_RX_MAX        (4 * 1024 * 1024)
#define OCPB_PATCH_DETAIL_SYSFS  "sysfs"

enum ocpb_patch_load_state {
	OCPB_PATCH_RX_IDLE,
	OCPB_PATCH_RX_RECEIVING,
};

static struct {
	struct mutex lock;
	void *buf;
	size_t len;
	size_t cap;
	enum ocpb_patch_load_state state;
} ocpb_patch_rx;

static struct work_struct ocpb_patch_work;

static void ocpb_patch_rx_reset_locked(void)
{
	kvfree(ocpb_patch_rx.buf);
	ocpb_patch_rx.buf = NULL;
	ocpb_patch_rx.len = 0;
	ocpb_patch_rx.cap = 0;
	ocpb_patch_rx.state = OCPB_PATCH_RX_IDLE;
}

void ocpb_patch_rx_cancel(void)
{
	size_t dropped;

	mutex_lock(&ocpb_patch_rx.lock);
	dropped = ocpb_patch_rx.len;
	ocpb_patch_rx_reset_locked();
	mutex_unlock(&ocpb_patch_rx.lock);
	if (dropped)
		pr_info("oplus_ocpb: patch_load cancel, dropped %zu bytes\n", dropped);
}

const char *ocpb_patch_load_state_str(void)
{
	const char *s;

	mutex_lock(&ocpb_patch_rx.lock);
	if (ocpb_patch_rx.len > 0)
		s = "ready";
	else if (ocpb_patch_rx.state == OCPB_PATCH_RX_RECEIVING)
		s = "receiving";
	else
		s = "idle";
	mutex_unlock(&ocpb_patch_rx.lock);
	return s;
}

static int ocpb_patch_rx_ensure_cap(size_t needed)
{
	void *new_buf;
	size_t new_cap;

	if (needed <= ocpb_patch_rx.cap)
		return 0;

	new_cap = max_t(size_t, needed, 4096);
	if (new_cap > OCPB_PATCH_RX_MAX)
		new_cap = OCPB_PATCH_RX_MAX;
	new_buf = kvzalloc(new_cap, GFP_KERNEL);
	if (!new_buf)
		return -ENOMEM;
	if (ocpb_patch_rx.buf && ocpb_patch_rx.len)
		memmove(new_buf, ocpb_patch_rx.buf, ocpb_patch_rx.len);
	kvfree(ocpb_patch_rx.buf);
	ocpb_patch_rx.buf = new_buf;
	ocpb_patch_rx.cap = new_cap;
	return 0;
}

int ocpb_patch_rx_append(const void *data, size_t count, loff_t pos)
{
	size_t new_len;
	int ret = 0;

	if (!data && count)
		return -EINVAL;

	mutex_lock(&ocpb_patch_rx.lock);

	if (pos != (loff_t)ocpb_patch_rx.len) {
		pr_err("oplus_ocpb: patch_load append gap pos=%lld len=%zu\n",
		       (long long)pos, ocpb_patch_rx.len);
		ret = -EINVAL;
		goto out;
	}

	new_len = ocpb_patch_rx.len + count;
	if (new_len > OCPB_PATCH_RX_MAX) {
		pr_err("oplus_ocpb: patch_load too large %zu (max %u)\n",
		       new_len, OCPB_PATCH_RX_MAX);
		ret = -EFBIG;
		goto out;
	}

	if (count == 0)
		goto out;

	ret = ocpb_patch_rx_ensure_cap(new_len);
	if (ret)
		goto out;

	memmove((u8 *)ocpb_patch_rx.buf + ocpb_patch_rx.len, data, count);
	ocpb_patch_rx.len = new_len;
	ocpb_patch_rx.state = OCPB_PATCH_RX_RECEIVING;

out:
	mutex_unlock(&ocpb_patch_rx.lock);
	return ret;
}

int ocpb_patch_feed(const void *buf, size_t len)
{
	int ret;

	if (!buf || len == 0)
		return -EINVAL;
	if (len > OCPB_PATCH_RX_MAX)
		return -EFBIG;

	mutex_lock(&ocpb_patch_rx.lock);
	ocpb_patch_rx_reset_locked();
	mutex_unlock(&ocpb_patch_rx.lock);

	ret = ocpb_patch_rx_append(buf, len, 0);
	if (!ret)
		pr_info("oplus_ocpb: patch_feed %zu bytes (test path)\n", len);
	return ret;
}
EXPORT_SYMBOL_GPL(ocpb_patch_feed);
#ifdef CONFIG_OPLUS_OCPB_TEST_API
EXPORT_SYMBOL_GPL(ocpb_patch_load_state_str);
#endif

static void ocpb_patch_report(enum ocpb_err_stage stage, int err,
			    const char *detail)
{
	struct oplus_ocpb_err_report rep = {
		.stage = stage,
		.err = err,
	};
	struct ocpb_err_kv extra[] = {
		{ "detail", detail ? detail : "" },
	};

	if (detail)
		strscpy(rep.feature_path, detail, sizeof(rep.feature_path));
	rep.extra = extra;
	rep.extra_count = 1;
	oplus_ocpb_report_err(&rep);
}

static int ocpb_patch_verify_and_stage(const void *buf, size_t len,
				       struct oplus_ocpb_param_set **out_ps)
{
	struct oplus_ocpb_param_set *ps = NULL;
	struct oplus_ocpb_param_set *active;
	int ret;
	char ver[32];

	ret = ocpb_parse_into_staging(buf, len, &ps);
	if (ret)
		return ret;

	if (ps->file_type != OCPB_FILE_TYPE_PATCH) {
		pr_err("oplus_ocpb: patch verify failed, file type not patch: %d\n", ps->file_type);
		oplus_ocpb_param_set_free(ps);
		return -EINVAL;
	}

	rcu_read_lock();
	active = rcu_dereference(ocpb_g_active);
	if (active && ps->file_version_major != active->file_version_major) {
		rcu_read_unlock();
		pr_err("oplus_ocpb: patch version incompatible: patch major=%u, active major=%u\n",
		       ps->file_version_major, active->file_version_major);
		oplus_ocpb_param_set_free(ps);
		return -EPROTO;
	}
	rcu_read_unlock();

	snprintf(ver, sizeof(ver), "%u.%u", ps->file_version_major,
		 ps->file_version_minor);
	ocpb_debugfs_set_staging_version(ver);
	*out_ps = ps;
	return 0;
}

static void ocpb_patch_drop_staging(void)
{
	struct oplus_ocpb_param_set *st;

	mutex_lock(&oplus_ocpb_commit_mutex);
	st = ocpb_g_staging;
	ocpb_g_staging = NULL;
	mutex_unlock(&oplus_ocpb_commit_mutex);
	oplus_ocpb_param_set_free(st);
}

static void ocpb_patch_try_commit(void)
{
	int ret;
	struct oplus_ocpb_param_set *active;
	bool is_patch = false;

	mutex_lock(&oplus_ocpb_commit_mutex);
	if (ocpb_g_staging)
		is_patch = (ocpb_g_staging->file_type == OCPB_FILE_TYPE_PATCH);
	mutex_unlock(&oplus_ocpb_commit_mutex);

	if (!is_patch) {
		pr_info("oplus_ocpb: patch commit skip, staging not patch type\n");
		return;
	}

	pr_info("oplus_ocpb: patch commit_active start\n");
	ret = oplus_ocpb_commit_active();
	if (ret) {
		pr_err("oplus_ocpb: patch commit_active failed: %d\n", ret);
		ocpb_sysfs_set_patch_error(ret);
		ocpb_patch_report(OCPB_ERR_STAGE_PATCH_COMMIT, ret,
				  OCPB_PATCH_DETAIL_SYSFS);
		return;
	}

	rcu_read_lock();
	active = rcu_dereference(ocpb_g_active);
	if (active) {
		ocpb_sysfs_on_patch_committed(active);
		pr_info("oplus_ocpb: patch applied %u.%u, notify features\n",
			active->file_version_major, active->file_version_minor);
	}
	rcu_read_unlock();

	ocpb_sysfs_set_patch_state("idle");
}

static int ocpb_find_module_entry_idx(
	const struct ocpb_native_module_entry *entries, u32 count, u16 module_id)
{
	u32 i;

	for (i = 0; i < count; i++)
		if (entries[i].module_id == module_id)
			return (int)i;
	return -1;
}

static int ocpb_find_feature_entry_idx(
	const struct ocpb_native_feature_entry *entries, u32 count,
	u16 module_id, u16 feature_id)
{
	u32 i;

	for (i = 0; i < count; i++)
		if (entries[i].module_id == module_id &&
		    entries[i].feature_id == feature_id)
			return (int)i;
	return -1;
}

static u32 ocpb_count_merged_params(const struct oplus_ocpb_param_set *base,
				    const struct oplus_ocpb_param_set *patch)
{
	u32 i = 0, j = 0, count = 0;

	while (i < base->param_count || j < patch->param_count) {
		if (j >= patch->param_count ||
		    (i < base->param_count &&
		     base->params[i].sort_key < patch->params[j].sort_key)) {
			count++;
			i++;
		} else if (i >= base->param_count ||
			   base->params[i].sort_key > patch->params[j].sort_key) {
			count++;
			j++;
		} else {
			/* equal sort_key: patch overrides base (one merged slot) */
			count++;
			i++;
			j++;
		}
	}
	return count;
}

static void ocpb_adjust_patch_param(struct ocpb_param_record *rec, u32 base_pool_sz)
{
	rec->name_offset += base_pool_sz;
	if (rec->flags & PARAM_FLAG_TAIL_IS_EXT)
		rec->ext_offset += base_pool_sz;
}

static u32 ocpb_merge_param_records(struct ocpb_param_record *dst,
				    const struct oplus_ocpb_param_set *base,
				    const struct oplus_ocpb_param_set *patch,
				    u32 base_pool_sz)
{
	u32 i = 0, j = 0, k = 0;

	while (i < base->param_count || j < patch->param_count) {
		if (j >= patch->param_count ||
		    (i < base->param_count &&
		     base->params[i].sort_key < patch->params[j].sort_key)) {
			dst[k++] = base->params[i++];
		} else if (i >= base->param_count ||
			   base->params[i].sort_key > patch->params[j].sort_key) {
			dst[k] = patch->params[j++];
			ocpb_adjust_patch_param(&dst[k++], base_pool_sz);
		} else {
			dst[k] = patch->params[j++];
			ocpb_adjust_patch_param(&dst[k++], base_pool_sz);
			i++;
		}
	}
	return k;
}

static int ocpb_merge_string_pool(struct oplus_ocpb_param_set *m,
				  const struct oplus_ocpb_param_set *base,
				  const struct oplus_ocpb_param_set *patch)
{
	u32 pool_sz;

	if (check_add_overflow(base->string_pool_size, patch->string_pool_size, &pool_sz))
		return -EINVAL;
	if (!pool_sz) {
		m->string_pool = NULL;
		m->string_pool_size = 0;
		return 0;
	}
	m->string_pool = kzalloc(pool_sz, GFP_KERNEL);
	if (!m->string_pool)
		return -ENOMEM;
	memmove(m->string_pool, base->string_pool, base->string_pool_size);
	memmove(m->string_pool + base->string_pool_size, patch->string_pool,
	       patch->string_pool_size);
	m->string_pool_size = pool_sz;
	return 0;
}

static void ocpb_update_module_param_info(struct ocpb_native_module_entry *mod,
					  struct ocpb_param_record *params,
					  u32 param_cnt)
{
	u16 mid = mod->module_id;
	u32 i, pc = 0, fpi = U32_MAX;

	for (i = 0; i < param_cnt; i++) {
		if ((params[i].sort_key >> 16) != mid)
			continue;
		if (fpi == U32_MAX)
			fpi = i;
		pc++;
	}
	mod->param_count = pc;
	mod->first_param_index = (fpi == U32_MAX) ? 0 : fpi;
}

static int ocpb_merge_module_entries(struct oplus_ocpb_param_set *m,
				     const struct oplus_ocpb_param_set *base,
				     const struct oplus_ocpb_param_set *patch,
				     struct ocpb_param_record *m_params,
				     u32 m_param_cnt, u32 base_pool_sz)
{
	u32 b_cnt = base->module_entries_count, p_cnt = patch->module_entries_count;
	u32 m_cnt = b_cnt, i, j, p;
	struct ocpb_native_module_entry *m_mods;

	for (p = 0; p < p_cnt; p++)
		if (ocpb_find_module_entry_idx(base->module_entries, b_cnt,
					       patch->module_entries[p].module_id) < 0)
			m_cnt++;
	if (!m_cnt) {
		m->module_entries = NULL;
		m->module_entries_count = 0;
		return 0;
	}
	m_mods = kcalloc(m_cnt, sizeof(*m_mods), GFP_KERNEL);
	if (!m_mods)
		return -ENOMEM;
	memmove(m_mods, base->module_entries, b_cnt * sizeof(*m_mods));
	for (p = 0, j = b_cnt; p < p_cnt; p++) {
		u16 mid = patch->module_entries[p].module_id;
		int idx = ocpb_find_module_entry_idx(base->module_entries, b_cnt, mid);
		if (idx >= 0) {
			m_mods[idx] = patch->module_entries[p];
			m_mods[idx].name_offset += base_pool_sz;
		} else {
			m_mods[j] = patch->module_entries[p];
			m_mods[j++].name_offset += base_pool_sz;
		}
	}
	for (i = 0; i < m_cnt; i++)
		ocpb_update_module_param_info(&m_mods[i], m_params, m_param_cnt);
	m->module_entries = m_mods;
	m->module_entries_count = m_cnt;
	m->module_count = (u16)m_cnt;
	return 0;
}

static bool ocpb_is_new_patch_feature(u16 mid, u16 fid,
				      const struct ocpb_native_feature_entry *base_feats,
				      u32 b_cnt)
{
	int idx = ocpb_find_feature_entry_idx(base_feats, b_cnt, mid, fid);
	return idx < 0;
}

static u32 ocpb_merge_module_features(struct ocpb_native_feature_entry *m_feats,
				      u32 feat_idx, u16 mid,
				      const struct oplus_ocpb_param_set *base,
				      const struct oplus_ocpb_param_set *patch,
				      u32 b_cnt, u32 p_cnt, u32 base_pool_sz)
{
	u32 j, p, mod_feat_cnt = 0;

	for (j = 0; j < b_cnt; j++) {
		if (base->feature_entries[j].module_id != mid)
			continue;
		m_feats[feat_idx] = base->feature_entries[j];
		p = ocpb_find_feature_entry_idx(patch->feature_entries, p_cnt, mid,
						base->feature_entries[j].feature_id);
		if (p >= 0) {
			m_feats[feat_idx] = patch->feature_entries[p];
			m_feats[feat_idx].name_offset += base_pool_sz;
		}
		feat_idx++;
		mod_feat_cnt++;
	}
	for (p = 0; p < p_cnt; p++) {
		u16 fid;
		if (patch->feature_entries[p].module_id != mid)
			continue;
		fid = patch->feature_entries[p].feature_id;
		if (!ocpb_is_new_patch_feature(mid, fid, base->feature_entries, b_cnt))
			continue;
		m_feats[feat_idx] = patch->feature_entries[p];
		m_feats[feat_idx++].name_offset += base_pool_sz;
		mod_feat_cnt++;
	}
	return mod_feat_cnt;
}

static int ocpb_merge_feature_entries(struct oplus_ocpb_param_set *m,
				      const struct oplus_ocpb_param_set *base,
				      const struct oplus_ocpb_param_set *patch,
				      u32 base_pool_sz)
{
	u32 b_cnt = base->feature_entries_count, p_cnt = patch->feature_entries_count;
	u32 m_cnt = b_cnt, i, p, feat_idx = 0;
	struct ocpb_native_feature_entry *m_feats;

	for (p = 0; p < p_cnt; p++)
		if (ocpb_find_feature_entry_idx(base->feature_entries, b_cnt,
						patch->feature_entries[p].module_id,
						patch->feature_entries[p].feature_id) < 0)
			m_cnt++;
	if (!m_cnt) {
		m->feature_entries = NULL;
		m->feature_entries_count = 0;
		return 0;
	}
	m_feats = kcalloc(m_cnt, sizeof(*m_feats), GFP_KERNEL);
	if (!m_feats)
		return -ENOMEM;
	for (i = 0; i < m->module_entries_count; i++) {
		u16 mid = m->module_entries[i].module_id;
		u32 first_feat = feat_idx;
		u32 mod_feat_cnt = ocpb_merge_module_features(m_feats, feat_idx, mid,
							      base, patch, b_cnt, p_cnt,
							      base_pool_sz);
		feat_idx += mod_feat_cnt;
		m->module_entries[i].feature_count = mod_feat_cnt;
		m->module_entries[i].first_feature_index = first_feat;
	}
	m->feature_entries = m_feats;
	m->feature_entries_count = m_cnt;
	m->feature_count = (u16)m_cnt;
	return 0;
}

static int ocpb_merge_param_sets(
	const struct oplus_ocpb_param_set *base,
	const struct oplus_ocpb_param_set *patch,
	struct oplus_ocpb_param_set **out_merged)
{
	struct oplus_ocpb_param_set *m;
	struct ocpb_param_record *m_params;
	u32 m_param_cnt, base_pool_sz = base->string_pool_size;
	int ret;

	*out_merged = NULL;
	m_param_cnt = ocpb_count_merged_params(base, patch);
	m = kzalloc(sizeof(*m), GFP_KERNEL);
	if (!m)
		return -ENOMEM;
	m_params = kcalloc(m_param_cnt, sizeof(*m_params), GFP_KERNEL);
	if (!m_params) {
		ret = -ENOMEM;
		goto err_free_m;
	}
	m->param_count = m_param_cnt;
	m->params = m_params;
	ocpb_merge_param_records(m_params, base, patch, base_pool_sz);
	ret = ocpb_merge_string_pool(m, base, patch);
	if (ret)
		goto err_free_params;
	ret = ocpb_merge_module_entries(m, base, patch, m_params, m_param_cnt,
					base_pool_sz);
	if (ret)
		goto err_free_pool;
	ret = ocpb_merge_feature_entries(m, base, patch, base_pool_sz);
	if (ret)
		goto err_free_mods;
	m->file_type = OCPB_FILE_TYPE_PATCH;
	m->file_version_major = patch->file_version_major;
	m->file_version_minor = patch->file_version_minor;
	m->format_version_minor = max(base->format_version_minor,
				      patch->format_version_minor);
	*out_merged = m;
	return 0;

err_free_mods:
	kfree(m->module_entries);
err_free_pool:
	kfree(m->string_pool);
err_free_params:
	kfree(m->params);
err_free_m:
	kfree(m);
	return ret;
}

int ocpb_patch_merge_locked(void)
{
	struct oplus_ocpb_param_set *base;
	struct oplus_ocpb_param_set *patch;
	struct oplus_ocpb_param_set *merged;
	int ret;

	mutex_lock(&oplus_ocpb_commit_mutex);
	patch = ocpb_g_staging;
	if (!patch || patch->file_type != OCPB_FILE_TYPE_PATCH) {
		mutex_unlock(&oplus_ocpb_commit_mutex);
		return -EINVAL;
	}

	rcu_read_lock();
	base = rcu_dereference(ocpb_g_active);
	rcu_read_unlock();

	if (!base) {
		pr_err("oplus_ocpb: patch merge failed, no active base\n");
		mutex_unlock(&oplus_ocpb_commit_mutex);
		return -EINVAL;
	}

	ret = ocpb_merge_param_sets(base, patch, &merged);
	if (ret) {
		pr_err("oplus_ocpb: patch merge alloc failed: %d\n", ret);
		mutex_unlock(&oplus_ocpb_commit_mutex);
		return ret;
	}

	ocpb_g_staging = merged;
	mutex_unlock(&oplus_ocpb_commit_mutex);

	oplus_ocpb_param_set_free(patch);
	ocpb_sysfs_set_patch_state("merged");
	pr_info("oplus_ocpb: patch merge ok (%u params merged)\n",
		merged->param_count);
	return 0;
}

#ifdef CONFIG_OPLUS_OCPB_TEST_API
static void ocpb_patch_run_buf(const void *buf, size_t len);

int ocpb_patch_run_buf_test(const void *buf, size_t len)
{
	ocpb_patch_run_buf(buf, len);
	struct oplus_ocpb_param_set *active;
	bool patch_committed = false;

	rcu_read_lock();
	active = rcu_dereference(ocpb_g_active);
	if (active && active->file_type == OCPB_FILE_TYPE_PATCH)
		patch_committed = true;
	rcu_read_unlock();

	return patch_committed ? 0 : -EPROTO;
}
EXPORT_SYMBOL_GPL(ocpb_patch_run_buf_test);

int ocpb_merge_param_sets_test(
	const struct oplus_ocpb_param_set *base,
	const struct oplus_ocpb_param_set *patch,
	struct oplus_ocpb_param_set **out_merged)
{
	return ocpb_merge_param_sets(base, patch, out_merged);
}
EXPORT_SYMBOL_GPL(ocpb_merge_param_sets_test);
#endif

static void ocpb_patch_run_buf(const void *buf, size_t len)
{
	struct oplus_ocpb_param_set *ps = NULL;
	int ret;
	struct oplus_ocpb_param_set *old_st;

	if (!oplus_ocpb_is_ready()) {
		pr_warn("oplus_ocpb: patch run ignored, base not ready\n");
		return;
	}

	if (!buf || len == 0) {
		ocpb_sysfs_set_patch_state("idle");
		return;
	}

	pr_info("oplus_ocpb: patch pipeline start, %zu bytes (%s)\n", len, OCPB_PATCH_DETAIL_SYSFS);
	ocpb_sysfs_set_patch_state("verifying");
	ret = ocpb_patch_verify_and_stage(buf, len, &ps);
	if (ret) {
		pr_err("oplus_ocpb: patch verify failed: %d\n", ret);
		ocpb_sysfs_set_patch_error(ret);
		ocpb_patch_report(OCPB_ERR_STAGE_PATCH_VERIFY, ret, OCPB_PATCH_DETAIL_SYSFS);
		return;
	}

	pr_info("oplus_ocpb: patch verify ok %u.%u, merging staging\n",
		ps->file_version_major, ps->file_version_minor);
	ocpb_sysfs_set_patch_state("merging");

	mutex_lock(&oplus_ocpb_commit_mutex);
	old_st = ocpb_g_staging;
	ocpb_g_staging = ps;
	ps = NULL;
	mutex_unlock(&oplus_ocpb_commit_mutex);

	mutex_lock(&oplus_ocpb_commit_mutex);
	if (ocpb_g_staging)
		ocpb_mark_affected_features_pending(ocpb_g_staging);
	mutex_unlock(&oplus_ocpb_commit_mutex);

	ret = ocpb_patch_merge_locked();
	if (ret) {
		pr_err("oplus_ocpb: patch merge failed: %d\n", ret);
		ocpb_patch_drop_staging();
		if (old_st) {
			mutex_lock(&oplus_ocpb_commit_mutex);
			ocpb_g_staging = old_st;
			mutex_unlock(&oplus_ocpb_commit_mutex);
		}
		ocpb_sysfs_set_patch_error(ret);
		ocpb_patch_report(OCPB_ERR_STAGE_PATCH_MERGE, ret, OCPB_PATCH_DETAIL_SYSFS);
		return;
	}
	oplus_ocpb_param_set_free(old_st);
	pr_info("oplus_ocpb: patch merge ok, commit active\n");
	ocpb_patch_try_commit();
}

static void ocpb_patch_work_fn(struct work_struct *work)
{
	void *buf = NULL;
	size_t len = 0;

	mutex_lock(&ocpb_patch_rx.lock);
	if (ocpb_patch_rx.len > 0) {
		buf = ocpb_patch_rx.buf;
		len = ocpb_patch_rx.len;
		ocpb_patch_rx.buf = NULL;
		ocpb_patch_rx.len = 0;
		ocpb_patch_rx.cap = 0;
		ocpb_patch_rx.state = OCPB_PATCH_RX_IDLE;
	}
	mutex_unlock(&ocpb_patch_rx.lock);

	if (!buf || len == 0) {
		pr_warn("oplus_ocpb: patch work empty buffer\n");
		return;
	}

	pr_info("oplus_ocpb: patch work run %zu bytes\n", len);
	ocpb_patch_run_buf(buf, len);
	kvfree(buf);
}

int ocpb_patch_schedule_commit(void)
{
	size_t rx_len;

	mutex_lock(&ocpb_patch_rx.lock);
	rx_len = ocpb_patch_rx.len;
	if (rx_len == 0) {
		mutex_unlock(&ocpb_patch_rx.lock);
		pr_err("oplus_ocpb: patch commit schedule with empty rx\n");
		return -EINVAL;
	}
	mutex_unlock(&ocpb_patch_rx.lock);

	pr_info("oplus_ocpb: patch trigger commit scheduled, rx=%zu bytes\n",
		rx_len);
	schedule_work(&ocpb_patch_work);
	return 0;
}

void ocpb_patch_init(void)
{
	mutex_init(&ocpb_patch_rx.lock);
	ocpb_patch_rx.buf = NULL;
	ocpb_patch_rx.len = 0;
	ocpb_patch_rx.cap = 0;
	ocpb_patch_rx.state = OCPB_PATCH_RX_IDLE;
	INIT_WORK(&ocpb_patch_work, ocpb_patch_work_fn);
}

void ocpb_patch_shutdown(void)
{
	cancel_work_sync(&ocpb_patch_work);
	mutex_lock(&ocpb_patch_rx.lock);
	ocpb_patch_rx_reset_locked();
	mutex_unlock(&ocpb_patch_rx.lock);
}
