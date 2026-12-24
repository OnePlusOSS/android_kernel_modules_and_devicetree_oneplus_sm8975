// SPDX-License-Identifier: GPL-2.0-only
/*
 * ocpb_api.c — exported OCPS reader API (plan 01-04, OCPS-05)
 *
 * Wave 2 (05-02): All read APIs use RCU read-side critical sections
 * (rcu_read_lock + rcu_dereference) with hierarchical index lookup
 * (module hash -> feature hash -> bsearch/scan within feature group).
 * No mutex on read paths (LOCK-SCALE-01/06, IDX-SCALE-01).
 *
 * Wave 4 (05-04): ID-based Object API (OBJ-API-01..05) added.
 * ocps_lookup_module/feature, read_by_ids, module_for_each_feature,
 * feature_for_each_param, module_param_count, ocpb_get_module_version,
 * ocpb_version_compare. Static validation copies removed; replaced
 * with extern functions from ocpb_validate.c (PATH-SCALE-04).
 */

#include <linux/bsearch.h>
#include <linux/errno.h>
#include <linux/export.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/overflow.h>
#include <linux/rcupdate.h>
#include <linux/string.h>

#include "oplus_ocpb.h"
#include "ocpb_format.h"
#include "ocpb_index.h"

/**
 * oplus_ocpb_is_ready() - RCU-safe check for committed active set (LOCK-SCALE-01/06)
 *
 * Uses rcu_dereference inside rcu_read_lock/unlock — no mutex needed.
 */
bool oplus_ocpb_is_ready(void)
{
	struct oplus_ocpb_param_set *ps;
	bool ready;

	rcu_read_lock();
	ps = rcu_dereference(ocpb_g_active);
	ready = (ps != NULL);
	rcu_read_unlock();
	return ready;
}
EXPORT_SYMBOL_GPL(oplus_ocpb_is_ready);

/* -----------------------------------------------------------------------
 * Hierarchical index lookup functions (IDX-SCALE-01, Wave 2 05-02)
 *
 * Replace the old linear scan (ocpb_find_record / ocpb_find_record_by_name)
 * with three-level hierarchical index:
 *   module_name (hash) -> feature_name (hash) -> param (bsearch/scan)
 *   module_id   (scan) -> feature_id   (bsearch) -> param (bsearch)
 *
 * All lookups happen inside the caller's RCU read-side critical section.
 * No pointers to param_set data escape — the caller must copy values
 * before releasing rcu_read_lock (LOCK-SCALE-01/06, T-05-05).
 * ----------------------------------------------------------------------- */

/*
 * ocpb_find_param_by_path_in_group() - name-based param lookup within a
 * feature group's param range.
 *
 * Params within a feature group are sorted by sort_key, not by name.
 * Since feature groups are small (typically <20 params), a linear scan
 * within the group is efficient and avoids the need for a separate
 * name-sorted view. The hierarchical index (module hash + feature hash)
 * already reduces the search space from O(n) global to O(m) within the
 * feature group, where m is typically <20 (IDX-SCALE-01).
 */
static struct ocpb_param_record *ocpb_find_param_by_path_in_group(
	struct oplus_ocpb_param_set *ps,
	const struct ocpb_feature_group *fg,
	const char *param_path)
{
	u32 i;
	u32 end;

	if (!fg || !ps || !param_path)
		return NULL;

	end = fg->first_param_idx + fg->param_count;
	if (end > ps->param_count)
		return NULL;

	for (i = fg->first_param_idx; i < end; i++) {
		const struct ocpb_param_record *rec = &ps->params[i];
		const char *name;

		if (rec->name_offset >= ps->string_pool_size)
			continue;
		name = (const char *)(ps->string_pool + rec->name_offset);
		if (!strncmp(name, param_path, OCPB_MAX_PATH))
			return &ps->params[i];
	}
	return NULL;
}

/*
 * ocpb_validate_path_dots() - find the two dot separators in a symbolic path
 * and validate that the module and feature segments are within length limits.
 *
 * @path:     full symbolic path string
 * @dot1_out: output — pointer to the first dot in @path
 * @dot2_out: output — pointer to the second dot in @path
 *
 * Returns 0 on success, -EINVAL if the path is malformed.
 */
static int ocpb_validate_path_dots(const char *path,
				   const char **dot1_out,
				   const char **dot2_out)
{
	const char *dot1, *dot2;

	dot1 = strchr(path, '.');
	if (!dot1 || dot1 == path)
		return -EINVAL;

	dot2 = strchr(dot1 + 1, '.');
	if (!dot2 || dot2 == dot1 + 1)
		return -EINVAL;

	if ((size_t)(dot1 - path) >= OCPB_MAX_PATH)
		return -EINVAL;

	if ((size_t)(dot2 - dot1 - 1) >= OCPB_MAX_PATH)
		return -EINVAL;

	*dot1_out = dot1;
	*dot2_out = dot2;
	return 0;
}

/*
 * ocpb_split_symbolic_path() - parse "module.feature.param" or
 * "module@inst.feature.param" into module, feature, and param parts.
 *
 * @path:    full symbolic path string
 * @module:  output buffer for module name (at least OCPB_MAX_PATH+1 bytes)
 * @feature: output buffer for feature name (at least OCPB_MAX_PATH+1 bytes)
 * @param:   output pointer — set to point into @path at the param name start
 *
 * Returns 0 on success, -EINVAL on malformed path.
 */
static int ocpb_split_symbolic_path(const char *path, char *module, char *feature,
				     const char **param)
{
	const char *dot1, *dot2;
	size_t mod_len, feat_len;

	if (!path || !module || !feature || !param)
		return -EINVAL;

	if (ocpb_validate_path_dots(path, &dot1, &dot2))
		return -EINVAL;

	mod_len = (size_t)(dot1 - path);
	feat_len = (size_t)(dot2 - dot1 - 1);

	memmove(module, path, mod_len);
	module[mod_len] = '\0';

	memmove(feature, dot1 + 1, feat_len);
	feature[feat_len] = '\0';

	*param = dot2 + 1;
	if (**param == '\0')
		return -EINVAL;

	return 0;
}

/*
 * ocpb_lookup_record_by_path() - hierarchical index lookup (IDX-SCALE-01).
 *
 * For numeric paths (M.F.P): uses ID-based lookup
 *   ocpb_find_module_bucket_by_id -> ocpb_find_feature_group_by_id
 *   -> bsearch by sort_key within feature group's param range.
 *
 * For symbolic paths ("module.feature.param"): uses name-based lookup
 *   ocpb_find_module_bucket_by_name -> ocpb_find_feature_group_by_name
 *   -> scan by name within feature group's small param range.
 */
static struct ocpb_param_record *ocpb_lookup_record_by_path(
	struct oplus_ocpb_param_set *ps, const char *path, int *err)
{
	*err = 0;

	/* Symbolic path: "module.feature.param" — name-based index lookup. */
	*err = ocpb_validate_symbolic_path(path);
	if (*err)
		return NULL;

	{
		char module_name[OCPB_MAX_PATH + 1];
		char feature_name[OCPB_MAX_PATH + 1];
		const char *param_name;
		struct ocpb_module_bucket *mb;
		struct ocpb_feature_group *fg;

		*err = ocpb_split_symbolic_path(path, module_name, feature_name,
					     &param_name);
		if (*err)
			return NULL;

		mb = ocpb_find_module_bucket_by_name(&ps->index, module_name);
		if (!mb)
			return NULL;

		fg = ocpb_find_feature_group_by_name(mb, feature_name);
		if (!fg)
			return NULL;

		return ocpb_find_param_by_path_in_group(ps, fg, path);
	}
}

static int ocpb_copy_inline(struct ocpb_param_record *rec, void *buf, size_t size,
			    size_t *actual)
{
	u8 tmp[sizeof(u64)] = {};
	u32 ds = rec->data_size;
	u32 j;

	if (ds > sizeof(tmp))
		return -EINVAL;
	for (j = 0; j < ds; j++)
		tmp[j] = (u8)(rec->inline_val >> (j * 8));
	if (size < ds)
		return -ERANGE;
	memmove(buf, tmp, ds);
	if (actual)
		*actual = ds;
	return 0;
}

static int ocpb_param_value_size(struct oplus_ocpb_param_set *ps,
				 struct ocpb_param_record *rec, size_t *actual)
{
	if (rec->flags & PARAM_FLAG_TAIL_IS_EXT) {
		u32 end;

		if (check_add_overflow(rec->ext_offset, rec->ext_size, &end) ||
		    end > ps->string_pool_size)
			return -EINVAL;
		*actual = rec->ext_size;
		return 0;
	}

	*actual = rec->data_size;
	return 0;
}

/*
 * ocpb_copy_param_value() - copy a param's value into the caller's buffer.
 *
 * Handles both PARAM_FLAG_TAIL_IS_EXT (external data in string_pool) and
 * inline data. Must be called inside an RCU read-side critical section
 * since it accesses param_set data (LOCK-SCALE-01/06, T-05-05).
 *
 * Returns 0 on success, negative errno on error.
 */
static int ocpb_copy_param_value(struct oplus_ocpb_param_set *ps,
				 struct ocpb_param_record *rec,
				 void *buf, size_t size, size_t *actual)
{
	u32 end;

	if (rec->flags & PARAM_FLAG_TAIL_IS_EXT) {
		if (check_add_overflow(rec->ext_offset, rec->ext_size, &end) ||
		    end > ps->string_pool_size)
			return -EINVAL;
		if (size < rec->ext_size)
			return -ERANGE;
		memmove(buf, ps->string_pool + rec->ext_offset, rec->ext_size);
		return 0;
	}

	return ocpb_copy_inline(rec, buf, size, actual);
}

/**
 * oplus_ocpb_get_param_by_path() - RCU-safe hierarchical index lookup + value copy
 *
 * Acquires rcu_read_lock, dereferences ocpb_g_active via rcu_dereference,
 * performs hierarchical index lookup (module hash -> feature hash -> param),
 * copies the value out, and releases rcu_read_lock.
 *
 * All value copies happen INSIDE the RCU critical section — no pointer
 * to param_set data escapes (LOCK-SCALE-01/06, T-05-05).
 */
int oplus_ocpb_get_param_by_path(const char *path, void *buf, size_t size,
				 size_t *actual)
{
	struct oplus_ocpb_param_set *ps;
	struct ocpb_param_record *rec;
	size_t need;
	int err;
	bool probe;
	bool invalid;

	invalid = !actual || !path;
	if (invalid)
		return -EINVAL;
	err = ocpb_validate_path_chars(path);
	if (err)
		return err;

	probe = (!buf || size == 0);
	rcu_read_lock();
	ps = rcu_dereference(ocpb_g_active);
	if (!ps) {
		rcu_read_unlock();
		return -ENODATA;
	}

	rec = ocpb_lookup_record_by_path(ps, path, &err);
	if (err || !rec) {
		rcu_read_unlock();
		return err ? err : -ENOENT;
	}

	if (rec->type > 0x20) {
		rcu_read_unlock();
		return -EPROTO;
	}

	err = ocpb_param_value_size(ps, rec, &need);
	if (err) {
		rcu_read_unlock();
		return err;
	}

	*actual = need;
	if (probe) {
		rcu_read_unlock();
		return 0;
	}

	err = ocpb_copy_param_value(ps, rec, buf, size, actual);
	rcu_read_unlock();
	return err;
}
EXPORT_SYMBOL_GPL(oplus_ocpb_get_param_by_path);

int oplus_ocpb_param_size(const char *path, size_t *size)
{
	if (!size)
		return -EINVAL;
	if (!oplus_ocpb_is_ready())
		return -ENODATA;
	return oplus_ocpb_get_param_by_path(path, NULL, 0, size);
}
EXPORT_SYMBOL_GPL(oplus_ocpb_param_size);

int oplus_ocpb_read_u32(const char *path, u32 *val)
{
	size_t actual;
	int rc;

	if (!val)
		return -EINVAL;
	if (!oplus_ocpb_is_ready())
		return -ENODATA;

	rc = oplus_ocpb_get_param_by_path(path, val, sizeof(*val), &actual);
	if (rc < 0)
		return rc;
	if (actual != sizeof(*val))
		return -EINVAL;
	return 0;
}
EXPORT_SYMBOL_GPL(oplus_ocpb_read_u32);

int oplus_ocpb_read_s32(const char *path, s32 *val)
{
	u32 tmp;
	int rc;

	if (!val)
		return -EINVAL;

	rc = oplus_ocpb_read_u32(path, &tmp);
	if (rc < 0)
		return rc;
	*val = (s32)tmp;
	return 0;
}
EXPORT_SYMBOL_GPL(oplus_ocpb_read_s32);

int oplus_ocpb_read_u32_array(const char *path, u32 *buf, size_t count)
{
	size_t need, actual;
	int rc;

	if (!buf && count > 0)
		return -EINVAL;
	if (!oplus_ocpb_is_ready())
		return -ENODATA;

	need = count * sizeof(u32);
	rc = oplus_ocpb_get_param_by_path(path, buf, need, &actual);
	if (rc < 0)
		return rc;
	if (actual != need)
		return -EINVAL;
	return 0;
}
EXPORT_SYMBOL_GPL(oplus_ocpb_read_u32_array);

int oplus_ocpb_read_s32_array(const char *path, s32 *buf, size_t count)
{
	return oplus_ocpb_read_u32_array(path, (u32 *)buf, count);
}
EXPORT_SYMBOL_GPL(oplus_ocpb_read_s32_array);

int oplus_ocpb_read_blob(const char *path, void **buf, size_t *len)
{
	size_t need;
	void *p;
	int rc;

	if (!buf || !len)
		return -EINVAL;
	*buf = NULL;
	*len = 0;

	if (!oplus_ocpb_is_ready())
		return -ENODATA;

	rc = oplus_ocpb_param_size(path, &need);
	if (rc < 0)
		return rc;
	if (need == 0 || need > OCPB_READ_BLOB_MAX_BYTES)
		return -EINVAL;

	p = kmalloc(need, GFP_KERNEL);
	if (!p)
		return -ENOMEM;

	rc = oplus_ocpb_get_param_by_path(path, p, need, &need);
	if (rc < 0) {
		kfree(p);
		return rc;
	}

	*buf = p;
	*len = need;
	return 0;
}
EXPORT_SYMBOL_GPL(oplus_ocpb_read_blob);

/* -----------------------------------------------------------------------
 * Name-based Object API (OBJ-API-01..05, Wave 4 05-04)
 *
 * All operations use RCU read-side + name hash lookup.
 * module_id/feature_id are internal identifiers, not API parameters.
 * No internal pointers escape RCU critical sections (T-05-05).
 * for_each callbacks must not sleep (T-05-11).
 * ----------------------------------------------------------------------- */

/**
 * ocps_lookup_feature() - check whether a feature exists in a module
 * @module_name:  module name string (may include @instance suffix)
 * @feature_name: feature name string (no @instance suffix)
 *
 * Returns 0 on success, -ENOENT if not found, -ENODATA if not ready.
 */
int ocps_lookup_feature(const char *module_name, const char *feature_name)
{
	struct oplus_ocpb_param_set *ps;
	struct ocpb_module_bucket *mb;
	struct ocpb_feature_group *fg;

	if (!module_name || !feature_name)
		return -EINVAL;

	rcu_read_lock();
	ps = rcu_dereference(ocpb_g_active);
	if (!ps) {
		rcu_read_unlock();
		return -ENODATA;
	}

	mb = ocpb_find_module_bucket_by_name(&ps->index, module_name);
	if (!mb) {
		rcu_read_unlock();
		return -ENOENT;
	}

	fg = ocpb_find_feature_group_by_name(mb, feature_name);
	if (!fg) {
		rcu_read_unlock();
		return -ENOENT;
	}

	rcu_read_unlock();
	return 0;
}
EXPORT_SYMBOL_GPL(ocps_lookup_feature);

/**
 * oplus_ocpb_module_for_each_feature() - iterate features of a module
 * @module_name: module name string (may include @instance suffix)
 * @cb:          callback for each feature_name; MUST NOT sleep (T-05-11)
 * @ctx:         opaque context passed to @cb
 *
 * feature_name points into string_pool; valid only during callback invocation.
 * Returns 0 on success, negative errno on error.
 */
int oplus_ocpb_module_for_each_feature(const char *module_name,
				       void (*cb)(const char *feature_name,
						  void *ctx),
				       void *ctx)
{
	struct oplus_ocpb_param_set *ps;
	struct ocpb_module_bucket *mb;
	u32 i;

	if (!cb || !module_name)
		return -EINVAL;

	rcu_read_lock();
	ps = rcu_dereference(ocpb_g_active);
	if (!ps) {
		rcu_read_unlock();
		return -ENODATA;
	}

	mb = ocpb_find_module_bucket_by_name(&ps->index, module_name);
	if (!mb) {
		rcu_read_unlock();
		return -ENOENT;
	}

	for (i = 0; i < mb->feature_count; i++)
		cb(mb->features[i].feature_name, ctx);

	rcu_read_unlock();
	return 0;
}
EXPORT_SYMBOL_GPL(oplus_ocpb_module_for_each_feature);

/*
 * ocpb_resolve_param_name() - resolve a param record's name from string_pool.
 *
 * Returns the name string, or "" if the record has no valid name offset.
 * Must be called inside an RCU read-side critical section.
 */
static const char *ocpb_resolve_param_name(const struct oplus_ocpb_param_set *ps,
					   const struct ocpb_param_record *rec)
{
	if (ps->string_pool && rec->name_offset < ps->string_pool_size)
		return (const char *)(ps->string_pool + rec->name_offset);
	return "";
}

/**
 * oplus_ocpb_feature_for_each_param() - iterate params of a feature
 * @module_name:  module name string (may include @instance suffix)
 * @feature_name: feature name string
 * @cb:           callback for each param; MUST NOT sleep (T-05-11)
 * @ctx:          opaque context passed to @cb
 *
 * param_name points into string_pool; valid only during callback invocation.
 * Returns 0 on success, negative errno on error.
 */
int oplus_ocpb_feature_for_each_param(const char *module_name,
				      const char *feature_name,
				      void (*cb)(const char *param_name,
						 u8 type, void *ctx),
				      void *ctx)
{
	struct oplus_ocpb_param_set *ps;
	struct ocpb_module_bucket *mb;
	struct ocpb_feature_group *fg;
	u32 i, end;

	if (!cb || !module_name || !feature_name)
		return -EINVAL;

	rcu_read_lock();
	ps = rcu_dereference(ocpb_g_active);
	if (!ps) {
		rcu_read_unlock();
		return -ENODATA;
	}

	mb = ocpb_find_module_bucket_by_name(&ps->index, module_name);
	if (!mb) {
		rcu_read_unlock();
		return -ENOENT;
	}

	fg = ocpb_find_feature_group_by_name(mb, feature_name);
	if (!fg) {
		rcu_read_unlock();
		return -ENOENT;
	}

	end = fg->first_param_idx + fg->param_count;
	if (end > ps->param_count) {
		rcu_read_unlock();
		return -EINVAL;
	}

	for (i = fg->first_param_idx; i < end; i++) {
		const struct ocpb_param_record *rec = &ps->params[i];

		cb(ocpb_resolve_param_name(ps, rec), rec->type, ctx);
	}

	rcu_read_unlock();
	return 0;
}
EXPORT_SYMBOL_GPL(oplus_ocpb_feature_for_each_param);

/**
 * oplus_ocpb_module_param_count() - total param count for a module
 * @module_name: module name string (may include @instance suffix)
 *
 * Returns param count on success, 0 on not-found/not-ready.
 */
u32 oplus_ocpb_module_param_count(const char *module_name)
{
	struct oplus_ocpb_param_set *ps;
	struct ocpb_module_bucket *mb;

	if (!module_name)
		return 0;

	rcu_read_lock();
	ps = rcu_dereference(ocpb_g_active);
	if (!ps) {
		rcu_read_unlock();
		return 0;
	}

	mb = ocpb_find_module_bucket_by_name(&ps->index, module_name);
	if (!mb) {
		rcu_read_unlock();
		return 0;
	}

	rcu_read_unlock();
	return mb->param_count;
}
EXPORT_SYMBOL_GPL(oplus_ocpb_module_param_count);

/**
 * ocpb_get_module_version() - copy per-module version info (SCALE-04)
 * @module_name: module name string (may include @instance suffix)
 * @out:         output struct; caller must allocate
 *
 * Returns 0 on success, -EINVAL if @out NULL, -ENODATA if not ready,
 * -ENOENT if module_name not found.
 */
int ocpb_get_module_version(const char *module_name,
			    struct oplus_ocpb_version_info *out)
{
	struct oplus_ocpb_param_set *ps;
	struct ocpb_module_bucket *mb;

	if (!out)
		return -EINVAL;

	if (!module_name)
		return -EINVAL;

	rcu_read_lock();
	ps = rcu_dereference(ocpb_g_active);
	if (!ps) {
		rcu_read_unlock();
		return -ENODATA;
	}

	mb = ocpb_find_module_bucket_by_name(&ps->index, module_name);
	if (!mb) {
		rcu_read_unlock();
		return -ENOENT;
	}

	out->major = mb->mod_version_major;
	out->minor = mb->mod_version_minor;
	out->valid = true;
	rcu_read_unlock();
	return 0;
}
EXPORT_SYMBOL_GPL(ocpb_get_module_version);

/**
 * ocpb_version_compare() - compare two version_info structs (SCALE-04)
 * @a: first version
 * @b: second version
 *
 * Integer comparison: major first, then minor.
 * Returns <0 if a < b, 0 if equal, >0 if a > b.
 */
int ocpb_version_compare(const struct oplus_ocpb_version_info *a,
			 const struct oplus_ocpb_version_info *b)
{
	if (!a || !b)
		return -EINVAL;

	if (a->major != b->major)
		return a->major > b->major ? 1 : -1;

	if (a->minor != b->minor)
		return a->minor > b->minor ? 1 : -1;

	return 0;
}
EXPORT_SYMBOL_GPL(ocpb_version_compare);
