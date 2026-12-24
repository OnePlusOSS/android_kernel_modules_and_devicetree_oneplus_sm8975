// SPDX-License-Identifier: GPL-2.0-only
/*
 * oplus_ocpb.c — OCPS base-kernel parameter-block module
 *
 * Plan 01-03 deliverables (this file):
 *   • request_firmware(OPLUS_OCPB_BASE_FW_NAME) in oplus_ocpb_init()
 *   • ocpb_parse_into_staging() drives the full parse + PIFO gate
 *   • release_firmware() on every exit path (success and failure)
 *   • oplus_ocpb_last_load_err tracks firmware/parse failure for 01-04 API
 *   • oplus_ocpb_exit() frees staging (and active once 01-04 populates it)
 *
 * What is NOT here yet (deferred to plan 01-04):
 *   • commit_active (g_staging → g_active atomic swap)
 *   • EXPORT_SYMBOL_GPL for the reader API (oplus_ocpb_get_param_by_path etc.)
 *   • RUS patch merge / Phase-3 freeze pipeline
 *
 * This module does NOT use the oplus_chg charger-framework register macro
 * (D-01: oplus_chg_module_register is explicitly forbidden here).
 */

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/firmware.h>
#include <linux/mutex.h>
#include <linux/rcupdate.h>
#include <linux/slab.h>
#include <linux/sort.h>
#include <linux/workqueue.h>

#include "oplus_ocpb.h"
#include "ocpb_index.h"
#include "oplus_ocpb_report.h"
#include "ocpb_format.h"

/* -----------------------------------------------------------------------
 * Firmware name (D-02, D-03, RESEARCH §9)
 *
 * The product image deploys the base OCPB binary under:
 *   /odm/firmware/ocps/kernel/
 * The platform firmware search path includes that directory; we therefore
 * use a RELATIVE name here and never open an absolute path in-kernel.
 *
 * MODULE_FIRMWARE informs packaging tools so the binary is bundled into
 * the correct image partition.  Replace the placeholder below with the
 * ODM-manifest-assigned name when available (RESEARCH §9, OQ-3 RESOLVED:
 * OPLUS_OCPB_BASE_FW_NAME macro with relative name).
 * ----------------------------------------------------------------------- */
#define OPLUS_OCPB_BASE_FW_NAME  "ocps/kernel/product_kernel.ocpb"

/*
 * MODULE_FIRMWARE documents the expected firmware blob name for packaging
 * and udev/modprobe firmware-loading infrastructure.  The path prefix
 * /odm/firmware/ is part of the platform firmware search path, NOT
 * hard-coded here (D-02).
 */
MODULE_FIRMWARE(OPLUS_OCPB_BASE_FW_NAME);

/*
 * HAL manifest firmware name and per-candidate name size limit.
 *
 * OPLUS_OCPB_MANIFEST_FW_NAME — relative path to the HAL manifest file.
 *   The manifest lists candidate base OCPB names, one per line; the kernel
 *   tries them in order (LDR-01, LDR-02, LDR-03).  Path is relative to
 *   the platform firmware search path (/odm/firmware/); no absolute path
 *   is used (D-02, T-01.1-07).
 *
 *   Value matches OQ-1 convention from RESEARCH §2.1.  Align with HAL
 *   charger_interface/aidl/ocps before first production image.
 *
 * OPLUS_OCPB_FW_NAME_MAX — maximum bytes (excluding NUL) for a single
 *   candidate name line in the manifest.  Lines at or beyond this length
 *   are silently skipped (T-01.1-08 manifest-overflow guard).
 */
#define OPLUS_OCPB_MANIFEST_FW_NAME  "ocps/kernel/manifest.ocpsm"

MODULE_FIRMWARE(OPLUS_OCPB_MANIFEST_FW_NAME);

/* -----------------------------------------------------------------------
 * active_set / staging_set lifecycle (D-06 ~ D-09, OCPS-07, LOCK-SCALE-01/02/05)
 *
 * D-06: staging_set holds one base-firmware parse result in memory.
 *       If parsing or PIFO/D-16 gate fails, staging is discarded and
 *       active is NOT updated (module stays "not ready").
 *
 * D-07: commit_active() is the single atomic point that promotes
 *       staging → active (RCU pointer swap under commit_mutex).
 *       commit_active() builds the hierarchical index before the swap
 *       (IDX-SCALE-02). Old active is freed via call_rcu() delayed free
 *       after all RCU readers exit (LOCK-SCALE-02).
 *
 * LOCK-SCALE-01/05/06: ocpb_g_active is RCU-protected. Readers use
 *       rcu_dereference() inside rcu_read_lock()/rcu_read_unlock() —
 *       no mutex needed for reads. Writers use rcu_assign_pointer()
 *       under oplus_ocpb_commit_mutex. ocpb_g_lock is removed entirely.
 * ----------------------------------------------------------------------- */

/*
 * g_active  — RCU-protected pointer to the committed parameter set.
 *             NULL until a base OCPB binary has been successfully loaded,
 *             parsed, PIFO-gated, and commit_active()-d.
 *             Readers MUST use rcu_dereference() inside rcu_read_lock().
 *             Writers MUST use rcu_assign_pointer() under commit_mutex.
 */
struct oplus_ocpb_param_set __rcu *ocpb_g_active;
#ifdef CONFIG_OPLUS_OCPB_TEST_API
EXPORT_SYMBOL_GPL(ocpb_g_active);
#endif

/*
 * g_staging — pointer to the work-in-progress set built during firmware
 *             parsing. Never RCU-visible (never assigned via
 *             rcu_assign_pointer). Accessed under oplus_ocpb_commit_mutex
 *             or during init (before RCU readers can exist). Plain pointer.
 */
struct oplus_ocpb_param_set *ocpb_g_staging;

DEFINE_MUTEX(oplus_ocpb_commit_mutex);

static struct delayed_work ocpb_load_dwork;
static bool ocpb_shutting_down;
static int ocpb_load_retries;

#define OCPB_LOAD_MAX_RETRIES		200
#define OCPB_LOAD_RETRY_DELAY_MS	1000

/* Manifest candidate scoring globals (Phase 06, Wave 2 → Wave 3 reads). */
static struct ocpb_manifest_candidate *ocpb_manifest_candidates;
static u32 ocpb_manifest_candidates_count;
static char ocpb_selected_base_name[OPLUS_OCPB_FW_NAME_MAX];

/*
 * oplus_ocpb_merge_staging() — Phase-3 RUS-patch merge stub (D-08).
 * Returns -EOPNOTSUPP until Phase 3 implements the full pipeline.
 */
int oplus_ocpb_merge_staging(void)
{
	return ocpb_patch_merge_locked();
}

/**
 * ocpb_param_set_free_rcu() - RCU delayed-free callback (LOCK-SCALE-02)
 *
 * Called by call_rcu() after all pre-existing RCU readers have exited
 * their critical sections. Uses container_of to recover the param_set
 * pointer from the rcu_head embedded in the struct.
 */
static void ocpb_param_set_free_rcu(struct rcu_head *head)
{
	struct oplus_ocpb_param_set *ps =
		container_of(head, struct oplus_ocpb_param_set, rcu_head);
	ocpb_param_set_free_with_index(ps);
}

/**
 * oplus_ocpb_commit_active() - RCU-safe promote staging → active (D-07, LOCK-SCALE-02)
 *
 * Acquires oplus_ocpb_commit_mutex, builds the hierarchical index in staging
 * (IDX-SCALE-02), then uses rcu_assign_pointer() for the RCU swap. Old active
 * is scheduled for delayed free via call_rcu() after all RCU readers exit.
 *
 * ocpb_g_lock is no longer used (LOCK-SCALE-05: removed entirely).
 * Readers access ocpb_g_active via rcu_dereference() under rcu_read_lock().
 */
int oplus_ocpb_commit_active(void)
{
	struct oplus_ocpb_param_set *old;
	struct oplus_ocpb_param_set *st;
	int ret = 0;
	bool first_ready = false;
	struct oplus_ocpb_param_set *new_active;

	mutex_lock(&oplus_ocpb_commit_mutex);
	st = ocpb_g_staging;
	if (!st) {
		mutex_unlock(&oplus_ocpb_commit_mutex);
		return -EINVAL;
	}

	/* Build hierarchical index in staging before promoting (IDX-SCALE-02). */
	ret = ocpb_build_hierarchical_index(st);
	if (ret) {
		pr_err("oplus_ocpb: hierarchical index build failed: %d\n", ret);
		mutex_unlock(&oplus_ocpb_commit_mutex);
		return ret;
	}

	/* RCU swap: old active pointer read under commit_mutex. */
	old = ocpb_g_active;
	rcu_assign_pointer(ocpb_g_active, st);
	ocpb_g_staging = NULL;
	first_ready = !old;
	new_active = st;
	mutex_unlock(&oplus_ocpb_commit_mutex);

	/* Delayed free: wait for all RCU readers to exit before freeing old. */
	if (old)
		call_rcu(&old->rcu_head, ocpb_param_set_free_rcu);

	if (first_ready)
		ocpb_sysfs_on_base_committed(true);
	else if (new_active &&
		 new_active->file_type == OCPB_FILE_TYPE_PATCH)
		ocpb_sysfs_on_patch_committed(new_active);
	ocpb_on_active_committed(first_ready);
	ocpb_flush_pending_updates();
	return 0;
}

/* -----------------------------------------------------------------------
 * Manifest PIFO score-priority multi-candidate loader (Phase 06, EVAL-01/02/03)
 * ----------------------------------------------------------------------- */

/**
 * ocpb_cmp_score_field() - compare two u32 score fields for descending sort
 * @a_val: first candidate's score
 * @b_val: second candidate's score
 *
 * Returns 1 if b_val > a_val, -1 if a_val > b_val, 0 if equal.
 */
static int ocpb_cmp_score_field(u32 a_val, u32 b_val)
{
	if (a_val != b_val)
		return (b_val > a_val) ? 1 : -1;
	return 0;
}

/** Sort candidates by total_score descending; tie-break: code > region > phase > battery_type (SCORE-03). */
static int ocpb_cmp_manifest_candidates(const void *a, const void *b)
{
	const struct ocpb_manifest_candidate *ca = a;
	const struct ocpb_manifest_candidate *cb = b;
	int cmp;

	cmp = ocpb_cmp_score_field(ca->total_score, cb->total_score);
	if (cmp)
		return cmp;
	cmp = ocpb_cmp_score_field(ca->code_score, cb->code_score);
	if (cmp)
		return cmp;
	cmp = ocpb_cmp_score_field(ca->region_score, cb->region_score);
	if (cmp)
		return cmp;
	cmp = ocpb_cmp_score_field(ca->phase_score, cb->phase_score);
	if (cmp)
		return cmp;
	return ocpb_cmp_score_field(ca->battery_type_score, cb->battery_type_score);
}

static const char *ocpb_next_line(const char *pos, const char *end, const char **nl)
{
	*nl = memchr(pos, '\n', (size_t)(end - pos));
	return *nl ? *nl + 1 : end;
}

static int ocpb_parse_manifest_candidates(const struct firmware *mfw,
					  struct ocpb_manifest_candidate *candidates,
					  const struct ocpb_device_identity *dev_id,
					  u32 *n_candidates)
{
	const char *pos = mfw->data, *end = pos + mfw->size, *nl;
	size_t line_len;
	int ret;

	*n_candidates = 0;
	nl = memchr(pos, '\n', (size_t)(end - pos));

	while (pos < end && *n_candidates < OCPB_MAX_MANIFEST_CANDIDATES) {
		struct ocpb_manifest_candidate *c = &candidates[*n_candidates];

		line_len = nl ? (size_t)(nl - pos) : (size_t)(end - pos);
		if (line_len && line_len < OPLUS_OCPB_FW_NAME_MAX + OCPB_PIFO_SUMMARY_MAX_LEN) {
			ret = ocpb_parse_manifest_line(pos, line_len, c);
			if (!ret && !ocpb_pifo_score_manifest(&c->summary, dev_id, c))
				(*n_candidates)++;
		}

		pos = ocpb_next_line(pos, end, &nl);
	}

	return *n_candidates ? 0 : -ENODATA;
}

static int ocpb_try_manifest_candidate(struct ocpb_manifest_candidate *c)
{
	const struct firmware *fw;
	struct oplus_ocpb_param_set *staging = NULL;
	int ret;

	ret = request_firmware(&fw, c->name, NULL);
	if (ret)
		return ret;

	ret = ocpb_parse_into_staging(fw->data, fw->size, &staging);
	release_firmware(fw);

	if (ret)
		return ret;

	ocpb_sysfs_on_staging_parsed(staging);
	mutex_lock(&oplus_ocpb_commit_mutex);
	ocpb_g_staging = staging;
	mutex_unlock(&oplus_ocpb_commit_mutex);

	ret = oplus_ocpb_commit_active();
	if (ret) {
		ocpb_sysfs_set_base_error(ret);
		oplus_ocpb_param_set_free(staging);
		ocpb_g_staging = NULL;
	}

	return ret;
}

/**
 * oplus_ocpb_load_from_manifest() - PIFO score-priority multi-candidate selection
 *
 * Return: 0 on success, -ENODATA if no candidates, or negative error code
 */
static int oplus_ocpb_load_from_manifest(void)
{
	const struct firmware *mfw = NULL;
	struct ocpb_manifest_candidate *candidates = NULL;
	struct ocpb_device_identity dev_id;
	u32 n_candidates = 0;
	int ret;
	u32 i;

	ret = request_firmware(&mfw, OPLUS_OCPB_MANIFEST_FW_NAME, NULL);
	if (ret)
		return ret;

	ret = ocpb_read_device_identity(&dev_id);
	if (ret) {
		release_firmware(mfw);
		return -ENODATA;
	}

	candidates = kcalloc(OCPB_MAX_MANIFEST_CANDIDATES, sizeof(*candidates), GFP_KERNEL);
	if (!candidates) {
		release_firmware(mfw);
		return -ENOMEM;
	}

	ret = ocpb_parse_manifest_candidates(mfw, candidates, &dev_id, &n_candidates);
	if (ret) {
		kfree(candidates);
		release_firmware(mfw);
		return ret;
	}

	sort(candidates, n_candidates, sizeof(*candidates), ocpb_cmp_manifest_candidates, NULL);

	for (i = 0; i < n_candidates; i++) {
		struct ocpb_manifest_candidate *c = &candidates[i];

		if (c->excluded)
			continue;

		ret = ocpb_try_manifest_candidate(c);
		if (ret == 0) {
			c->selected = true;
			strscpy(ocpb_selected_base_name, c->name, sizeof(ocpb_selected_base_name));
			ocpb_manifest_candidates = candidates;
			ocpb_manifest_candidates_count = n_candidates;
			ocpb_sysfs_set_base_source(c->name);
			ocpb_debugfs_set_candidates(candidates, n_candidates, c->name);
			release_firmware(mfw);
			return 0;
		}

		pr_info("oplus_ocpb: candidate \"%s\" rejected: %d\n", c->name, ret);
	}

	kfree(candidates);
	release_firmware(mfw);
	return -ENODATA;
}

/* -----------------------------------------------------------------------
 * Module lifecycle
 * ----------------------------------------------------------------------- */

static int oplus_ocpb_load_firmware_once(void)
{
	const struct firmware *fw = NULL;
	struct oplus_ocpb_param_set *staging = NULL;
	int ret;

	ocpb_sysfs_set_base_loading();

	/*
	 * LDR-01: try the HAL manifest multi-candidate path first.
	 */
	ret = oplus_ocpb_load_from_manifest();
	if (ret == 0) {
		pr_info("oplus_ocpb: base OCPB committed via manifest\n");
		return 0;
	}

	if (ret == -ENODATA) {
		pr_err("oplus_ocpb: all manifest candidates failed — module not ready\n");
		ocpb_sysfs_set_base_error(-ENODATA);
		return 0;
	}

	pr_warn("oplus_ocpb: manifest not found (%d), trying direct load\n", ret);

	ret = request_firmware(&fw, OPLUS_OCPB_BASE_FW_NAME, NULL);
	if (ret) {
		pr_err("oplus_ocpb: request_firmware(\"%s\") failed: %d\n",
		       OPLUS_OCPB_BASE_FW_NAME, ret);
		ocpb_sysfs_set_base_error(ret);
		return ret;
	}

	ret = ocpb_parse_into_staging(fw->data, fw->size, &staging);
	release_firmware(fw);
	fw = NULL;

	if (ret) {
		pr_err("oplus_ocpb: OCPB parse/gate failed: %d — module not ready\n",
		       ret);
		ocpb_sysfs_set_base_error(ret);
		return 0;
	}

	ocpb_sysfs_on_staging_parsed(staging);
	mutex_lock(&oplus_ocpb_commit_mutex);
	ocpb_g_staging = staging;
	mutex_unlock(&oplus_ocpb_commit_mutex);

	ret = oplus_ocpb_commit_active();
	if (ret) {
		pr_err("oplus_ocpb: commit_active failed: %d\n", ret);
		ocpb_sysfs_set_base_error(ret);
		return 0;
	}

	pr_info("oplus_ocpb: base OCPB committed to active (%u params)\n",
		staging->param_count);

	/* Direct load path: record base source name for observability. */
	strscpy(ocpb_selected_base_name, OPLUS_OCPB_BASE_FW_NAME,
		sizeof(ocpb_selected_base_name));
	ocpb_sysfs_set_base_source(OPLUS_OCPB_BASE_FW_NAME);

	return 0;
}

static void ocpb_load_work_fn(struct work_struct *work)
{
	int ret;

	if (ocpb_shutting_down)
		return;

	ret = oplus_ocpb_load_firmware_once();
	if (ret && ocpb_load_retries < OCPB_LOAD_MAX_RETRIES) {
		ocpb_load_retries++;
		pr_info("oplus_ocpb: firmware load failed (attempt %d/%d), retrying in %dms\n",
			ocpb_load_retries, OCPB_LOAD_MAX_RETRIES,
			OCPB_LOAD_RETRY_DELAY_MS);
		schedule_delayed_work(&ocpb_load_dwork,
				      msecs_to_jiffies(OCPB_LOAD_RETRY_DELAY_MS));
	} else if (ret) {
		pr_err("oplus_ocpb: firmware load failed after %d retries, giving up\n",
		       OCPB_LOAD_MAX_RETRIES);
	}
}

static int __init oplus_ocpb_init(void)
{
	int ret;

	/* Direct pointer assignment — init runs before any RCU reader can exist. */
	ocpb_g_active  = NULL;
	ocpb_g_staging = NULL;

	ocpb_report_init();
	ocpb_notify_init();
	ret = ocpb_sysfs_init();
	if (ret)
		return ret;
	ret = ocpb_debugfs_init();
	if (ret) {
		ocpb_sysfs_exit();
		return ret;
	}
	ocpb_patch_init();
	ocpb_shutting_down = false;
	ocpb_load_retries = 0;
	INIT_DELAYED_WORK(&ocpb_load_dwork, ocpb_load_work_fn);
	schedule_delayed_work(&ocpb_load_dwork, 0);
	return 0;
}

static void __exit oplus_ocpb_exit(void)
{
	struct oplus_ocpb_param_set *active, *staging;

	ocpb_shutting_down = true;
	cancel_delayed_work_sync(&ocpb_load_dwork);
	ocpb_patch_shutdown();
	ocpb_debugfs_exit();
	ocpb_sysfs_exit();
	ocpb_notify_shutdown();
	ocpb_report_shutdown();

	/* RCU-safe teardown: make NULL visible to RCU readers via
	 * rcu_assign_pointer (they will see -ENODATA). Then synchronize
	 * to wait for all pre-existing RCU readers to exit their critical
	 * sections before freeing the param_set.
	 */
	/* Safe: module exit runs after cancel_work_sync, no RCU readers can exist */
	active = ocpb_g_active;
	rcu_assign_pointer(ocpb_g_active, NULL);
	staging = ocpb_g_staging;
	ocpb_g_staging = NULL;

	synchronize_rcu();

	kfree(ocpb_manifest_candidates);
	ocpb_manifest_candidates = NULL;
	ocpb_manifest_candidates_count = 0;

	ocpb_param_set_free_with_index(active);
	oplus_ocpb_param_set_free(staging);

	pr_info("oplus_ocpb: module unloaded\n");
}

module_init(oplus_ocpb_init);
module_exit(oplus_ocpb_exit);

MODULE_AUTHOR("OPLUS Charger Team");
MODULE_DESCRIPTION("OCPS base-kernel parameter-block loader (oplus_ocpb.ko)");
MODULE_LICENSE("GPL v2");
