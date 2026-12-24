/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * ocpb_index.h — OCPS hierarchical index struct definitions and function
 *                declarations (IDX-SCALE-01/02, OBJ-API-01)
 *
 * Three-level index: module hash -> feature sorted groups -> param binary
 * search. Module names are hashed into a fixed-size bucket array. Each
 * module bucket contains feature groups sorted by feature_id. Within each
 * feature group, params are sorted by sort_key for binary search.
 *
 * The hierarchical index is built synchronously at commit time
 * (IDX-SCALE-02: ocpb_build_hierarchical_index called from commit_active
 * under oplus_ocpb_commit_mutex). It is NOT built during parse.
 *
 * Lookup conventions (OBJ-API-01):
 *   - module_id is a stable u16 compiler-assigned identifier.
 *   - feature_id is a stable u16 compiler-assigned identifier.
 *   - Name -> ID hash mappings are built at commit time (OBJ-API-04).
 */

#ifndef _OCPB_INDEX_H_
#define _OCPB_INDEX_H_

#include <linux/hashtable.h>
#include <linux/list.h>
#include <linux/mutex.h>
#include <linux/types.h>

/* -----------------------------------------------------------------------
 * Constants
 * ----------------------------------------------------------------------- */

/** Module name hash table: 2^5 = 32 buckets (sufficient for 30+ modules). */
#define OCPB_MODULE_HASH_BITS	5

/** Per-module feature name hash table: 2^3 = 8 buckets per module. */
#define OCPB_FEATURE_HASH_BITS	3

/* -----------------------------------------------------------------------
 * Native-endian metadata structs
 *
 * These mirror the wire-format structs in ocpb_format.h but use native
 * u16/u32 instead of __le16/__le32. They are NOT __packed — the compiler
 * may add natural alignment padding. Created during parse by converting
 * wire-format entries to native-endian, stored in param_set, and used
 * by ocpb_build_hierarchical_index at commit time.
 * ----------------------------------------------------------------------- */

/**
 * struct ocpb_native_module_entry - native-endian copy of Module Table entry
 *
 * Mirrors wire-format struct ocpb_module_entry (ocpb_format.h:96-107)
 * but with native u16/u32 fields instead of __le16/__le32.
 * Not packed — uses natural alignment.
 */
struct ocpb_native_module_entry {
	u16	module_id;
	u8	mod_version_major;
	u8	mod_version_minor;
	u32	name_offset;		/* byte offset into string pool */
	u16	param_count;
	u16	feature_count;
	u32	first_param_index;
	u32	first_feature_index;
	u8	flags;
	u8	reserved[3];
};

/**
 * struct ocpb_native_feature_entry - native-endian copy of Feature Table entry
 *
 * Mirrors wire-format struct ocpb_feature_entry (ocpb_format.h:139-145)
 * but with native u16/u32 fields instead of __le16/__le32.
 * Not packed — uses natural alignment.
 */
struct ocpb_native_feature_entry {
	u16	feature_id;
	u16	module_id;
	u32	name_offset;		/* byte offset into string pool */
	u8	enabled;
	u8	padding[3];
};

/* -----------------------------------------------------------------------
 * struct ocpb_feature_group — one feature within a module bucket
 *
 * Features are sorted by feature_id within their module bucket for
 * binary search via bucket array iteration.
 * ----------------------------------------------------------------------- */
struct ocpb_feature_group {
	u16	feature_id;
	const char *feature_name;	/* pointer into string_pool */
	u32	first_param_idx;	/* index into ps->params[] */
	u32	param_count;
	struct hlist_node name_hash_node; /* per-module feature_name hash */
};

/* -----------------------------------------------------------------------
 * struct ocpb_module_bucket — one module in the hierarchical index
 *
 * Buckets are allocated as a contiguous array (module_count entries)
 * and can be iterated for module_id-based lookup by scanning buckets.
 * Module names are also hashed into
 * a global hash table for name-based O(1) lookup.
 *
 * Per-module mutex (module_mutex) protects write-side operations scoped
 * to this module: lock/unlock_feature, lock/unlock_module, dispatch_update
 * (LOCK-SCALE-03). Initialized during ocpb_build_hierarchical_index(),
 * destroyed during ocpb_param_set_free_with_index().
 *
 * Version info is populated from ocpb_module_entry.mod_version_major/minor
 * (SCALE-04: per-module version, distinct from file-level version).
 * ----------------------------------------------------------------------- */
struct ocpb_module_bucket {
	struct hlist_node	hash_node;	/* global module_name hash */
	u16			module_id;
	const char		*module_name;	/* pointer into string_pool */
	struct mutex		module_mutex;	/* per-module write-side lock */
	struct ocpb_feature_group *features; /* sorted by feature_id */
	u32			feature_count;
	u32			param_count;
	u32			first_param_idx; /* index into ps->params[] */
	u16			mod_version_major; /* from ocpb_module_entry */
	u16			mod_version_minor; /* from ocpb_module_entry */
	DECLARE_HASHTABLE(feature_name_hash, OCPB_FEATURE_HASH_BITS);
};

/* -----------------------------------------------------------------------
 * struct ocpb_hierarchical_index — top-level index embedded in param_set
 *
 * module_hash provides name -> module_id O(1) lookup (OBJ-API-04).
 * buckets is a contiguous array of module_count entries, indexed directly
 * for module_id-based O(1) lookup (IDX-SCALE-01).
 * ----------------------------------------------------------------------- */
struct ocpb_hierarchical_index {
	DECLARE_HASHTABLE(module_hash, OCPB_MODULE_HASH_BITS);
	struct ocpb_module_bucket *buckets; /* contiguous, module_count entries */
	u16	module_count;
};

/* -----------------------------------------------------------------------
 * Function declarations — implemented in ocpb_index.c
 * ----------------------------------------------------------------------- */

struct oplus_ocpb_param_set; /* forward reference */

/**
 * ocpb_build_hierarchical_index() - build module->feature->param index
 * @ps: param_set with module_entries/feature_entries already populated
 *
 * Reads ps->module_entries and ps->feature_entries, allocates buckets,
 * initializes per-module mutexes, hashes module_name into module_hash,
 * builds per-module feature groups sorted by feature_id, and creates
 * per-module feature_name -> feature_id hash tables.
 *
 * Called under oplus_ocpb_commit_mutex in commit_active (IDX-SCALE-02).
 * All allocations use GFP_KERNEL (no concurrency concern under mutex).
 *
 * Returns 0 on success, -ENOMEM on allocation failure.
 */
int ocpb_build_hierarchical_index(struct oplus_ocpb_param_set *ps);

/**
 * ocpb_find_module_bucket_by_name() - hash lookup by module name string
 * @idx: pointer to the hierarchical index
 * @module_name: module name (may include @instance suffix)
 *
 * Hashes module_name into module_hash table for O(1) lookup (OBJ-API-04).
 *
 * Returns pointer to the module bucket, or NULL if name not found.
 */
struct ocpb_module_bucket *
ocpb_find_module_bucket_by_name(const struct ocpb_hierarchical_index *idx,
				const char *module_name);

/**
 * ocpb_find_feature_group_by_name() - per-module name hash lookup
 * @mb: module bucket to search within
 * @feature_name: feature name string
 *
 * Uses per-module feature_name_hash for O(1) lookup (OBJ-API-04).
 *
 * Returns pointer to the feature group, or NULL if name not found.
 */
struct ocpb_feature_group *
ocpb_find_feature_group_by_name(const struct ocpb_module_bucket *mb,
				const char *feature_name);

/**
 * ocpb_param_set_free_with_index() - full cleanup including index
 * @ps: param set to free (NULL is a no-op)
 *
 * Frees: index.buckets (with mutex_destroy for each), feature groups,
 * module_entries, feature_entries, then calls oplus_ocpb_param_set_free
 * for string_pool, params, and the struct itself.
 * Used as the call_rcu callback payload (LOCK-SCALE-02).
 */
void ocpb_param_set_free_with_index(struct oplus_ocpb_param_set *ps);

#endif /* _OCPB_INDEX_H_ */
