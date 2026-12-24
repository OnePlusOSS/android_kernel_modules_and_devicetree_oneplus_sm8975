/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * oplus_ocpb.h — OCPS base-kernel parameter-block public interface
 *
 * Phase 1 delivers:
 *   01-01 — module skeleton (lifecycle stubs, double-buffer pointers)
 *   01-03 — full struct oplus_ocpb_param_set definition (sorted-array index,
 *            string-pool copy), internal parse/pifo function declarations
 *   01-04 — commit_active, reader EXPORT symbols
 *
 * Naming conventions (D-06 ~ D-09):
 *   active_set  — committed, externally-readable parameter set
 *   staging_set — work-in-progress set built during firmware parsing;
 *                 never exposed to callers; promoted to active atomically
 *
 * Callers MUST read active_set only via the exported API below.
 * Direct access to g_active / g_staging is forbidden outside ocps/.
 */

#ifndef _OPLUS_OCPB_H_
#define _OPLUS_OCPB_H_

#include <linux/list.h>
#include <linux/types.h>
#include <linux/mutex.h>
#include <linux/rcupdate.h>

#include "ocpb_index.h"
#include "ocpb_format.h"

/* -----------------------------------------------------------------------
 * struct ocpb_param_record — one entry in the sorted parameter index
 *
 * sort_key = (module_id << 16) | param_id — used for binary search.
 * feature_id stored separately for feature-scoped queries.
 * Value is either inline (PARAM_FLAG_INLINE) or points into string_pool
 * (PARAM_FLAG_TAIL_IS_EXT).
 * ----------------------------------------------------------------------- */
struct ocpb_param_record {
	u32 sort_key;		/* (module_id << 16) | param_id */
	u16 feature_id;
	u8  type;		/* OCPB type encoding (uint8..pblb) */
	u8  flags;		/* PARAM_FLAG_INLINE / PARAM_FLAG_TAIL_IS_EXT */
	u32 name_offset;	/* byte offset into string_pool */
	u32 data_size;		/* logical size of the parameter value */
	u64 inline_val;		/* valid when flags & PARAM_FLAG_INLINE */
	u32 ext_offset;		/* valid when flags & PARAM_FLAG_TAIL_IS_EXT */
	u32 ext_size;		/* valid when flags & PARAM_FLAG_TAIL_IS_EXT */
};

/* -----------------------------------------------------------------------
 * struct oplus_ocpb_param_set — fully-parsed OCPB parameter set in memory
 *
 * Index strategy: sorted array + binary search (locked by 01-03, D-06).
 * sort_key = (module_id << 16 | param_id), sorted ascending.
 * Phase-2 path-based lookup ("module.feature.param") resolves numeric IDs
 * via the compiler-generated enum header, then binary-searches here.
 *
 * D-06: staging_set holds one base-firmware parse result.
 * D-07: commit_active does a single atomic active ← staging swap.
 * D-08: naming pre-reserved for Phase-3 merge/freeze pipeline.
 * ----------------------------------------------------------------------- */
struct oplus_ocpb_param_set {
	/* String-pool copy (UTF-8 NUL-terminated strings + blob data). */
	u8   *string_pool;
	u32   string_pool_size;

	/*
	 * Parameter records sorted by sort_key for binary search.
	 * Allocated with kcalloc(param_count, sizeof(*params)).
	 */
	struct ocpb_param_record *params;
	u32   param_count;

	/*
	 * Module and feature metadata preserved from wire format (native-endian).
	 * Allocated during parse; used by ocpb_build_hierarchical_index at commit.
	 * Freed in ocpb_param_set_free_with_index.
	 */
	struct ocpb_native_module_entry  *module_entries;
	struct ocpb_native_feature_entry *feature_entries;
	u32   module_entries_count;
	u32   feature_entries_count;

	/*
	 * Hierarchical index: module hash -> feature sorted groups -> param binary
	 * search. Built synchronously at commit time (IDX-SCALE-02). Not built
	 * during parse — index construction requires commit_mutex serialization.
	 */
	struct ocpb_hierarchical_index index;

	/* RCU delayed-free anchor for call_rcu() after commit swap (LOCK-SCALE-02). */
	struct rcu_head rcu_head;

	/* Format metadata retained for version-gated behaviour. */
	u8    format_version_minor;	/* 0 = legacy, 1 = explicit tail flags */
	u16   file_version_major;
	u16   file_version_minor;
	u8    file_type;		/* OCPB_FILE_TYPE_BASE / PATCH */
	u16   module_count;
	u16   feature_count;
};

struct oplus_ocpb_version_info {
	u16 major;
	u16 minor;
	bool valid;
};

/*
 * Reader/writer state (defined in oplus_ocpb.c, read paths in ocpb_api.c).
 * Not for use outside ocps/.
 *
 * LOCK-SCALE-01/05/06: ocpb_g_active is RCU-protected (__rcu annotation).
 * Readers MUST use rcu_dereference() inside rcu_read_lock()/rcu_read_unlock().
 * Writers use rcu_assign_pointer() under oplus_ocpb_commit_mutex.
 * ocpb_g_lock is removed — reads use RCU, writes use commit_mutex.
 */
extern struct oplus_ocpb_param_set __rcu *ocpb_g_active;
extern struct oplus_ocpb_param_set *ocpb_g_staging;

/* Commit serialization mutex — defined in oplus_ocpb.c, used by ocpb_patch.c. */
extern struct mutex oplus_ocpb_commit_mutex;

int oplus_ocpb_commit_active(void);

/* -----------------------------------------------------------------------
 * Internal parse/pifo interface (ocps/ internal only — not EXPORT_SYMBOL)
 *
 * Declared here so oplus_ocpb.c can call them without a separate internal
 * header.  ocpb_parse.c provides the implementation.
 * ----------------------------------------------------------------------- */

/**
 * ocpb_parse_into_staging() - validate and parse a raw OCPB buffer
 * @buf:         pointer to firmware data (fw->data)
 * @len:         firmware size in bytes (fw->size)
 * @out_staging: on success, *out_staging points to a newly allocated
 *               oplus_ocpb_param_set; caller must call
 *               oplus_ocpb_param_set_free() when done
 *
 * Performs full header, table, and string-pool boundary checks (OCPS-02),
 * param-tail flags validation (OCPS-03), and calls ocpb_apply_pifo_gate()
 * for D-16 device-identity enforcement.
 *
 * Returns 0 on success, negative errno on any validation failure.
 * On failure, *out_staging is set to NULL; no partial allocation escapes.
 */
int ocpb_parse_into_staging(const u8 *buf, size_t len,
			     struct oplus_ocpb_param_set **out_staging);

/**
 * oplus_ocpb_param_set_free() - release core memory held by a param set
 * @ps: pointer to param set (may be NULL — treated as no-op)
 *
 * Frees string_pool, params array, module_entries, feature_entries,
 * and the oplus_ocpb_param_set itself.
 * Safe to call on a partially-initialised set (NULL sub-pointers ignored).
 * Does NOT free the hierarchical index or per-module mutexes — use
 * ocpb_param_set_free_with_index() for full cleanup including index.
 */
void oplus_ocpb_param_set_free(struct oplus_ocpb_param_set *ps);

/* -----------------------------------------------------------------------
 * Public API (OCPS-05, OCPS-07)
 * ----------------------------------------------------------------------- */

/**
 * Maximum length (characters, excluding NUL) for the path argument of
 * oplus_ocpb_get_param_by_path().  Enforced by T-01-04-T.
 */
#define OCPB_MAX_PATH  192U

/**
 * oplus_ocpb_is_ready() - check whether a committed active set is available
 *
 * Returns true once a base OCPB binary has been successfully loaded,
 * parsed, PIFO-gated, and committed to the active set (D-06, D-07, OCPS-07).
 * Phase-2 UFCS callers test this before calling oplus_ocpb_get_param_by_path();
 * if false they fall back to DTS parameters and propagate -ENODATA upstream.
 */
bool oplus_ocpb_is_ready(void);

/**
 * oplus_ocpb_get_param_by_path() - copy a parameter value from the active set
 * @path:   NUL-terminated dot-separated path "module.feature.param".
 *          Maximum length OCPB_MAX_PATH (192) characters (excl. NUL).
 *          Allowed charset: [A-Za-z0-9._-@].  ".." and leading/trailing/
 *          consecutive dots are rejected. @ allowed only in module portion.
 * @buf:    destination buffer; NULL enables probe mode.
 * @size:   capacity of @buf in bytes; 0 enables probe mode.
 * @actual: output — set to bytes required for the full value.  MUST NOT be NULL.
 *
 * Probe mode (buf==NULL or size==0): sets *actual, returns 0, no copy.
 * Callers can use this to size an allocation before a second call.
 *
 * ERRNO TABLE (OCPS-05):
 *   -ENODATA       module not ready (active set not committed yet)
 *   -ENOENT        path/name not found in active index
 *   -EINVAL        bad argument (NULL path/actual, bad chars, torn state)
 *   -EPROTO        format/protocol incompatibility in active record
 *   -ERANGE        @size < actual value size (buffer too small)
 *   -EKEYREJECTED  reserved — signature verify failure (Phase 1+ extension)
 *
 * String-type values: if @size > actual size, a NUL byte is written after
 * the raw data to ensure NUL-termination (OCPS-05 contract).
 */
int oplus_ocpb_get_param_by_path(const char *path, void *buf,
				 size_t size, size_t *actual);

/** Upper bound for oplus_ocpb_read_blob() (1 MiB). */
#define OCPB_READ_BLOB_MAX_BYTES	(1024U * 1024U)

/**
 * oplus_ocpb_param_size() - probe parameter size (DTS-like of_property_count)
 * @path: "module.feature.param"
 * @size: output byte length
 *
 * Returns 0 on success; -ENODATA if not ready; other errno from get_param.
 */
int oplus_ocpb_param_size(const char *path, size_t *size);

/**
 * oplus_ocpb_read_u32() - read a scalar u32 inline parameter
 * @path: symbolic path
 * @val:  output
 */
int oplus_ocpb_read_u32(const char *path, u32 *val);

/**
 * oplus_ocpb_read_s32() - read scalar s32 (stored as u32 wire in OCPB inline)
 */
int oplus_ocpb_read_s32(const char *path, s32 *val);

/**
 * oplus_ocpb_read_u32_array() - read u32 vector (exact @count elements)
 */
int oplus_ocpb_read_u32_array(const char *path, u32 *buf, size_t count);

/**
 * oplus_ocpb_read_s32_array() - read s32 vector (exact @count elements)
 */
int oplus_ocpb_read_s32_array(const char *path, s32 *buf, size_t count);

/**
 * oplus_ocpb_read_blob() - allocate and read a blob parameter
 * @path: symbolic path
 * @buf:  output kmalloc buffer; caller must kfree()
 * @len:  output length in bytes
 *
 * Returns 0 on success; -ENOMEM on allocation failure.
 */
int oplus_ocpb_read_blob(const char *path, void **buf, size_t *len);

/**
 * oplus_ocpb_merge_staging() — Phase-3 RUS-patch merge stub (D-08).
 *
 * Pre-reserved name so Phase-3 callers can compile against a stable header.
 * Returns -EOPNOTSUPP until Phase 3 implements the full merge pipeline.
 */
int oplus_ocpb_merge_staging(void);

/* -----------------------------------------------------------------------
 * Feature notification API (Phase 02.1 / 02.2, API-01 / LOCK-OWN / LOCK-UPD)
 * ----------------------------------------------------------------------- */

/** Max concurrent owner slots per feature/module scope (voter-style). */
#define OCPB_LOCK_OWNER_MAX		32
/** Max owner name length excluding NUL (LOCK-OWN-01). */
#define OCPB_LOCK_OWNER_NAME_MAX	32

/**
 * struct ocpb_feature_ops — per-feature callback registration (§6.1)
 * @feature_path: "module.feature" (exactly one dot, e.g. "ufcs.ufcs_charge_oplus_strategy")
 * @update:       called when base is ready and this scope is unlocked
 * @priv:         opaque handle passed to @update
 * @list:         internal list node; caller must INIT_LIST_HEAD() before register
 *
 * changed/count contract (API-01):
 *   count == 0 && changed == NULL  → full refresh of this feature
 *   count > 0                      → reserved for Phase-3 patch param list
 */
struct ocpb_feature_ops {
	const char *feature_path;
	int (*update)(void *priv, const char *const *changed, int count);
	void *priv;
	struct list_head list;
};

int oplus_ocpb_register_feature(const struct ocpb_feature_ops *ops);
void oplus_ocpb_unregister_feature(const struct ocpb_feature_ops *ops);

/**
 * oplus_ocpb_lock_feature() - hold a feature scope lock for @owner
 * @feature_path: "module.feature"
 * @owner:        caller identity (LOCK-OWN-01); same owner re-lock is idempotent (LOCK-OWN-02)
 *
 * Blocks while an update() callback runs on this feature or its module (LOCK-UPD-01/02).
 * Returns -ENODATA if OCPB not ready; -ENOMEM if owner table full.
 */
int oplus_ocpb_lock_feature(const char *feature_path, const char *owner);
/**
 * oplus_ocpb_unlock_feature() - release @owner's hold on @feature_path
 *
 * Returns -EINVAL if @owner did not hold the lock (LOCK-OWN-03).
 * Last owner release with pending_update flushes update(NULL,0) outside mutex (LOCK-OWN-04).
 * Unlock is not blocked by updating (LOCK-UPD-03).
 */
int oplus_ocpb_unlock_feature(const char *feature_path, const char *owner);
int oplus_ocpb_lock_module(const char *module, const char *owner);
int oplus_ocpb_unlock_module(const char *module, const char *owner);

/* -----------------------------------------------------------------------
 * Name-based Object API (Phase 05, OBJ-API-01..05, SCALE-04)
 *
 * All public APIs use module_name/feature_name strings as input.
 * Internally, hash lookup (O(1)) resolves names to index buckets.
 * module_id/feature_id are internal OCPB format identifiers, not
 * exposed as API parameters (OBJ-API-01: stable name, not numeric ID).
 *
 * All operations enter RCU read-side, lookup via hierarchical index,
 * and copy values before releasing rcu_read_lock. No internal pointers
 * escape the RCU critical section (OBJ-API-03, T-05-05).
 *
 * for_each callbacks: invoked inside RCU read-side critical section;
 * callbacks MUST NOT sleep (T-05-11, documented caller responsibility).
 * ----------------------------------------------------------------------- */

/**
 * ocps_lookup_feature() - check whether a feature exists in a module
 * @module_name:  module name string (may include @instance suffix, e.g. "ufcs@1")
 * @feature_name: feature name string (no @instance suffix)
 *
 * Uses RCU + module name hash + per-module feature name hash for O(1) lookup.
 * Returns 0 on success, -ENOENT if not found, -ENODATA if not ready.
 */
int ocps_lookup_feature(const char *module_name, const char *feature_name);

/**
 * oplus_ocpb_module_for_each_feature() - iterate features of a module
 * @module_name: module name string (may include @instance suffix)
 * @cb:          callback invoked for each feature; receives feature_name and @ctx
 * @ctx:         opaque context passed to @cb
 *
 * Callback invoked inside RCU read-side — MUST NOT sleep (T-05-11).
 * feature_name points into string_pool; valid only during callback invocation.
 * Returns 0 on success, negative errno on error.
 */
int oplus_ocpb_module_for_each_feature(const char *module_name,
				       void (*cb)(const char *feature_name,
						  void *ctx),
				       void *ctx);

/**
 * oplus_ocpb_feature_for_each_param() - iterate params of a feature
 * @module_name:  module name string (may include @instance suffix)
 * @feature_name: feature name string
 * @cb:           callback invoked for each param; receives param metadata
 * @ctx:          opaque context passed to @cb
 *
 * Callback invoked inside RCU read-side — MUST NOT sleep (T-05-11).
 * param_name points into string_pool; valid only during callback invocation.
 * Returns 0 on success, negative errno on error.
 */
int oplus_ocpb_feature_for_each_param(const char *module_name,
				      const char *feature_name,
				      void (*cb)(const char *param_name,
						 u8 type, void *ctx),
				      void *ctx);

/**
 * oplus_ocpb_module_param_count() - total param count for a module
 * @module_name: module name string (may include @instance suffix)
 *
 * Uses RCU + module name hash lookup.
 * Returns param count on success, 0 on not-found or not-ready.
 */
u32 oplus_ocpb_module_param_count(const char *module_name);

/**
 * ocpb_get_module_version() - copy per-module version info (SCALE-04)
 * @module_name: module name string (may include @instance suffix)
 * @out:         output struct; caller must allocate
 *
 * Copies mod_version_major/minor from the module bucket in the
 * hierarchical index. Per-module version (from Module Table entry),
 * distinct from file-level file_version_major/minor.
 *
 * Returns 0 on success, -EINVAL if @out is NULL, -ENODATA if
 * param set not ready, -ENOENT if module_name not found.
 */
int ocpb_get_module_version(const char *module_name,
			    struct oplus_ocpb_version_info *out);

/**
 * ocpb_version_compare() - compare two version_info structs (SCALE-04)
 * @a: first version
 * @b: second version
 *
 * Integer comparison: major first, then minor.
 * Returns <0 if a < b, 0 if equal, >0 if a > b.
 */
int ocpb_version_compare(const struct oplus_ocpb_version_info *a,
			 const struct oplus_ocpb_version_info *b);

/* ocps/ internal — oplus_ocpb.c commit / shutdown paths */
void ocpb_report_init(void);
void ocpb_report_shutdown(void);
int ocpb_debugfs_init(void);
void ocpb_debugfs_exit(void);
int ocpb_sysfs_init(void);
void ocpb_sysfs_exit(void);
void ocpb_sysfs_set_base_loading(void);
void ocpb_sysfs_set_base_error(int err);
void ocpb_sysfs_set_patch_error(int err);
void ocpb_sysfs_on_staging_parsed(struct oplus_ocpb_param_set *ps);
void ocpb_sysfs_on_base_committed(bool first_ready);
void ocpb_sysfs_on_patch_committed(struct oplus_ocpb_param_set *ps);
void ocpb_sysfs_clear_patch_version(void);
void ocpb_sysfs_set_patch_state(const char *state);
void ocpb_patch_init(void);
void ocpb_patch_shutdown(void);
bool ocpb_has_registered_features(void);
bool ocpb_any_feature_owner_held(void);
void ocpb_patch_rx_cancel(void);
int ocpb_patch_rx_append(const void *data, size_t count, loff_t pos);
int ocpb_patch_schedule_commit(void);
const char *ocpb_patch_load_state_str(void);
int ocpb_patch_feed(const void *buf, size_t len);
int ocpb_patch_merge_locked(void);
void ocpb_notify_init(void);
void ocpb_notify_shutdown(void);
void ocpb_on_active_committed(bool first_ready);
void ocpb_mark_all_features_pending(void);
void ocpb_mark_affected_features_pending(struct oplus_ocpb_param_set *ps);
void ocpb_flush_pending_updates(void);

/* -----------------------------------------------------------------------
 * Test-only API (CONFIG_OPLUS_OCPB_TEST_API gate, TEST-MODEL-04)
 *
 * These functions are for the OCPS KUnit test module only. They allow
 * the test KO to precisely control OCPS module state (force load a
 * specific fixture, reset active/staging) rather than relying on the
 * workqueue natural readiness path.
 *
 * Gate: CONFIG_OPLUS_OCPB_TEST_API (depends on DEBUG_KERNEL || EXPERT,
 * default n). EXPORT_SYMBOL_GPL restricts to GPL modules (T-04-01).
 * Production builds must never include these symbols.
 * ----------------------------------------------------------------------- */

#ifdef CONFIG_OPLUS_OCPB_TEST_API

/**
 * ocpb_test_force_load() - load a named firmware and commit as active
 * @firmware_name: relative firmware path (e.g. "minimal/ufcs_base.ocpb")
 *
 * Calls request_firmware() to load the named file from the firmware
 * search path, then ocpb_parse_into_staging() on the data. On success,
 * sets ocpb_g_staging under oplus_ocpb_commit_mutex and calls
 * oplus_ocpb_commit_active(). Releases the firmware after use.
 *
 * Returns the commit result (0 on success, negative errno on failure).
 * Failures include -EPROTO/-EINVAL from parse, or commit errors.
 */
int ocpb_test_force_load(const char *firmware_name);

/**
 * ocpb_test_reset_state() - clear active/staging and reset ready flag
 *
 * Under oplus_ocpb_commit_mutex: frees ocpb_g_active via
 * oplus_ocpb_param_set_free + call_rcu pattern, nulls both
 * ocpb_g_active and ocpb_g_staging, resets ready flag to false.
 *
 * Used between test cases to ensure isolation (no stale active set).
 */
int ocpb_test_reset_state(void);

/**
 * ocpb_test_feed_patch() - load patch firmware and run patch pipeline synchronously
 * @firmware_name: firmware path (e.g. "ocps/test/patch/ufcs_patch_compatible.ocpb")
 *
 * Calls request_firmware() to load the patch .ocpb, then passes its
 * raw data directly to the synchronous patch pipeline for immediate
 * verify/merge/commit processing. Returns 0 on successful commit,
 * negative errno on rejection.
 */
int ocpb_test_feed_patch(const char *firmware_name);

#ifdef CONFIG_OPLUS_OCPB_TEST_API
int ocpb_patch_run_buf_test(const void *buf, size_t len);
int ocpb_merge_param_sets_test(
	const struct oplus_ocpb_param_set *base,
	const struct oplus_ocpb_param_set *patch,
	struct oplus_ocpb_param_set **out_merged);
#endif

#endif /* CONFIG_OPLUS_OCPB_TEST_API */

void ocpb_sysfs_set_base_source(const char *name);
void ocpb_debugfs_set_candidates(struct ocpb_manifest_candidate *candidates,
				 u32 count, const char *selected_name);

#endif /* _OPLUS_OCPB_H_ */
