// SPDX-License-Identifier: GPL-2.0-only
/*
 * ocpb_index.c — OCPS hierarchical index build and lookup implementation
 *                (IDX-SCALE-01/02, OBJ-API-01/04)
 *
 * The hierarchical index provides three-level lookup:
 *   module_name (hash) -> module_id (direct) -> feature_id (binary search)
 *   module_name (hash) -> module_id (direct) -> feature_name (per-module hash)
 *
 * Built synchronously at commit time under oplus_ocpb_commit_mutex.
 * Freed via call_rcu delayed callback after RCU pointer swap.
 */

#include <linux/bsearch.h>
#include <linux/errno.h>
#include <linux/hashtable.h>
#include <linux/kernel.h>
#include <linux/slab.h>
#include <linux/sort.h>
#include <linux/string.h>
#include <linux/mutex.h>

#include "oplus_ocpb.h"
#include "ocpb_index.h"
#include "ocpb_format.h"

/* Simple string hash for hashtable keys (kernel hash_add needs u32 key). */
static u32 ocpb_str_hash(const char *s)
{
	u32 h = 0;

	while (*s)
		h = h * 31 + (u8)*s++;
	return h;
}

/* -----------------------------------------------------------------------
 * Internal helpers
 * ----------------------------------------------------------------------- */

/**
 * feature_id_cmp() - comparison for binary search and sort on feature_id
 *
 * When called from sort(): a and b are both struct ocpb_feature_group.
 * When called from bsearch(): key is a u16*, elem is struct ocpb_feature_group.
 * We handle both cases by casting.
 */
static int feature_id_cmp(const void *a, const void *b)
{
	u16 id_a, id_b;

	id_a = ((const struct ocpb_feature_group *)a)->feature_id;
	id_b = ((const struct ocpb_feature_group *)b)->feature_id;

	if (id_a < id_b)
		return -1;
	if (id_a > id_b)
		return 1;
	return 0;
}

/* -----------------------------------------------------------------------
 * Index build helpers
 * ----------------------------------------------------------------------- */

static void compute_feature_param_range(struct oplus_ocpb_param_set *ps,
					u16 module_id, u16 feature_id,
					u32 *first_idx, u32 *count)
{
	u32 k, first = U32_MAX, cnt = 0;

	for (k = 0; k < ps->param_count; k++) {
		struct ocpb_param_record *r = &ps->params[k];

		if (r->feature_id == feature_id &&
		    ((r->sort_key >> 16) & 0xFFFF) == module_id) {
			if (first == U32_MAX)
				first = k;
			cnt++;
		}
	}
	*first_idx = (first == U32_MAX) ? 0 : first;
	*count = cnt;
}

static int populate_feature_group(struct oplus_ocpb_param_set *ps,
				  const struct ocpb_native_module_entry *me,
				  struct ocpb_module_bucket *mb,
				  u32 mod_idx, u32 fe_idx, u32 fg_idx)
{
	const struct ocpb_native_feature_entry *fe;
	struct ocpb_feature_group *fg;

	if (fe_idx >= ps->feature_entries_count) {
		pr_err("oplus_ocpb: module[%u] feature_index %u out of range (total=%u)\n",
		       mod_idx, fe_idx, ps->feature_entries_count);
		return -EINVAL;
	}
	fe = &ps->feature_entries[fe_idx];
	fg = &mb->features[fg_idx];
	fg->feature_id = fe->feature_id;

	if (fe->name_offset >= ps->string_pool_size) {
		pr_err("oplus_ocpb: feature[%u] name_offset %u out of range\n",
		       fe_idx, fe->name_offset);
		return -EINVAL;
	}
	fg->feature_name = (const char *)(ps->string_pool + fe->name_offset);

	compute_feature_param_range(ps, me->module_id, fe->feature_id,
				    &fg->first_param_idx, &fg->param_count);
	hash_add(mb->feature_name_hash, &fg->name_hash_node,
		 ocpb_str_hash(fg->feature_name));
	return 0;
}

static int init_module_bucket(struct oplus_ocpb_param_set *ps,
			      struct ocpb_hierarchical_index *idx, u32 i)
{
	const struct ocpb_native_module_entry *me = &ps->module_entries[i];
	struct ocpb_module_bucket *mb = &idx->buckets[i];

	mb->module_id = me->module_id;
	mb->mod_version_major = me->mod_version_major;
	mb->mod_version_minor = me->mod_version_minor;

	if (me->name_offset >= ps->string_pool_size) {
		pr_err("oplus_ocpb: module[%u] name_offset %u out of range (pool_size=%u)\n",
		       i, me->name_offset, ps->string_pool_size);
		return -EINVAL;
	}
	mb->module_name = (const char *)(ps->string_pool + me->name_offset);

	mb->param_count = me->param_count;
	mb->first_param_idx = me->first_param_index;
	mb->feature_count = me->feature_count;
	mutex_init(&mb->module_mutex);
	hash_init(mb->feature_name_hash);

	if (mb->feature_count > 0) {
		mb->features = kcalloc(mb->feature_count, sizeof(*mb->features),
				       GFP_KERNEL);
		if (!mb->features)
			return -ENOMEM;
	}
	hash_add(idx->module_hash, &mb->hash_node, ocpb_str_hash(mb->module_name));
	return 0;
}

static int populate_module_features(struct oplus_ocpb_param_set *ps,
				    const struct ocpb_native_module_entry *me,
				    struct ocpb_module_bucket *mb,
				    u32 mod_idx)
{
	u32 j;
	int ret;

	for (j = 0; j < me->feature_count; j++) {
		ret = populate_feature_group(ps, me, mb, mod_idx,
					     me->first_feature_index + j, j);
		if (ret)
			return ret;
	}
	if (mb->feature_count > 1)
		sort(mb->features, mb->feature_count,
		     sizeof(*mb->features), feature_id_cmp, NULL);
	return 0;
}

/* -----------------------------------------------------------------------
 * Index build
 * ----------------------------------------------------------------------- */

int ocpb_build_hierarchical_index(struct oplus_ocpb_param_set *ps)
{
	struct ocpb_hierarchical_index *idx = &ps->index;
	struct ocpb_module_bucket *mb;
	u32 i, j;
	int ret = 0;

	if (!ps || !ps->module_entries || !ps->module_entries_count)
		return -EINVAL;

	idx->buckets = kcalloc(ps->module_entries_count,
			       sizeof(*idx->buckets), GFP_KERNEL);
	if (!idx->buckets)
		return -ENOMEM;

	idx->module_count = (u16)ps->module_entries_count;
	hash_init(idx->module_hash);

	for (i = 0; i < ps->module_entries_count; i++) {
		ret = init_module_bucket(ps, idx, i);
		if (ret)
			goto err_free_buckets;
	}

	for (i = 0; i < ps->module_entries_count; i++) {
		const struct ocpb_native_module_entry *me = &ps->module_entries[i];

		ret = populate_module_features(ps, me, &idx->buckets[i], i);
		if (ret)
			goto err_free_buckets;
	}

	return 0;

err_free_buckets:
	for (j = 0; j < ps->module_entries_count; j++) {
		mb = &idx->buckets[j];
		mutex_destroy(&mb->module_mutex);
		kfree(mb->features);
	}
	kfree(idx->buckets);
	idx->buckets = NULL;
	idx->module_count = 0;
	return ret;
}

/* -----------------------------------------------------------------------
 * Lookup functions
 * ----------------------------------------------------------------------- */

struct ocpb_module_bucket *
ocpb_find_module_bucket_by_name(const struct ocpb_hierarchical_index *idx,
				const char *module_name)
{
	struct ocpb_module_bucket *mb;

	if (!idx || !module_name)
		return NULL;

	hash_for_each_possible(idx->module_hash, mb, hash_node,
			       ocpb_str_hash(module_name)) {
		if (mb->module_name && !strncmp(mb->module_name, module_name, OCPB_MAX_PATH))
			return mb;
	}
	return NULL;
}

struct ocpb_feature_group *
ocpb_find_feature_group_by_name(const struct ocpb_module_bucket *mb,
				const char *feature_name)
{
	struct ocpb_feature_group *fg;

	if (!mb || !feature_name)
		return NULL;

	hash_for_each_possible(mb->feature_name_hash, fg, name_hash_node,
			       ocpb_str_hash(feature_name)) {
		if (fg->feature_name && !strncmp(fg->feature_name, feature_name, OCPB_MAX_PATH))
			return fg;
	}
	return NULL;
}

/* -----------------------------------------------------------------------
 * Full cleanup (including index, mutexes, metadata arrays)
 * ----------------------------------------------------------------------- */

void ocpb_param_set_free_with_index(struct oplus_ocpb_param_set *ps)
{
	u32 i;

	if (!ps)
		return;

	/* Destroy per-module mutexes and free feature groups. */
	if (ps->index.buckets) {
		for (i = 0; i < ps->index.module_count; i++) {
			struct ocpb_module_bucket *mb = &ps->index.buckets[i];
			mutex_destroy(&mb->module_mutex);
			kfree(mb->features);
		}
		kfree(ps->index.buckets);
	}

	/* Core allocations (module_entries, feature_entries, params, string_pool, ps)
	 * freed by oplus_ocpb_param_set_free — no need to kfree them here. */
	oplus_ocpb_param_set_free(ps);
}
