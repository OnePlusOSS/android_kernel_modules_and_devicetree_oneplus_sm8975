// SPDX-License-Identifier: GPL-2.0-only
/*
 * ocpb_test_api.c — OCPS test-only API export (TEST-MODEL-04)
 *
 * Two functions gated by CONFIG_OPLUS_OCPB_TEST_API:
 *   ocpb_test_force_load()  — load a named firmware, parse, commit as active
 *   ocpb_test_reset_state() — clear active/staging, reset ready flag
 *   ocpb_test_feed_patch()  — load patch firmware and feed to ocpb_patch_feed()
 *
 * Gate: CONFIG_OPLUS_OCPB_TEST_API (depends on DEBUG_KERNEL || EXPERT,
 * default n).  EXPORT_SYMBOL_GPL restricts to GPL modules (T-04-01).
 * Production builds must never include these symbols.
 *
 * Pattern follows ocpb_rsa_pkcs1_sha256.c: all code wrapped in
 * #ifdef CONFIG_OPLUS_OCPB_TEST_API, EXPORT_SYMBOL_GPL at end.
 */

#ifdef CONFIG_OPLUS_OCPB_TEST_API

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/firmware.h>
#include <linux/mutex.h>
#include <linux/rcupdate.h>
#include <linux/slab.h>

#include "oplus_ocpb.h"
#include "ocpb_format.h"

/**
 * ocpb_test_force_load() - load a named firmware and commit as active
 * @firmware_name: relative firmware path (e.g. "ocps/test/minimal/ufcs_base.ocpb")
 *
 * Calls request_firmware() to load the named file from the firmware
 * search path, then ocpb_parse_into_staging() on the data. On parse
 * success, sets ocpb_g_staging under oplus_ocpb_commit_mutex and calls
 * oplus_ocpb_commit_active(). Releases the firmware after use.
 *
 * Returns the commit result (0 on success, negative errno on failure).
 * Parse failures propagate -EPROTO/-EINVAL; commit failures propagate
 * commit error codes.
 */
int ocpb_test_force_load(const char *firmware_name)
{
	const struct firmware *fw = NULL;
	struct oplus_ocpb_param_set *staging = NULL;
	int ret;

	if (!firmware_name)
		return -EINVAL;

	ret = request_firmware(&fw, firmware_name, NULL);
	if (ret) {
		pr_err("oplus_ocpb_test: request_firmware(\"%s\") failed: %d\n",
		       firmware_name, ret);
		return ret;
	}

	ret = ocpb_parse_into_staging(fw->data, fw->size, &staging);
	release_firmware(fw);
	fw = NULL;

	if (ret) {
		pr_err("oplus_ocpb_test: OCPB parse failed for \"%s\": %d\n",
		       firmware_name, ret);
		/* staging is NULL on parse failure — no cleanup needed */
		return ret;
	}

	ocpb_sysfs_on_staging_parsed(staging);

	mutex_lock(&oplus_ocpb_commit_mutex);
	ocpb_g_staging = staging;
	mutex_unlock(&oplus_ocpb_commit_mutex);

	ret = oplus_ocpb_commit_active();
	if (ret) {
		pr_err("oplus_ocpb_test: commit_active failed for \"%s\": %d\n",
		       firmware_name, ret);
		/* Staging has been consumed or committed; no additional cleanup */
		return ret;
	}

	pr_info("oplus_ocpb_test: force-loaded \"%s\" as active (%u params)\n",
		firmware_name, staging->param_count);

	/* Update base source for observability (direct load path). */
	ocpb_sysfs_set_base_source(firmware_name);

	return 0;
}
EXPORT_SYMBOL_GPL(ocpb_test_force_load);

/**
 * ocpb_test_reset_state() - clear active/staging and reset ready flag
 *
 * Under oplus_ocpb_commit_mutex: frees ocpb_g_active via
 * oplus_ocpb_param_set_free + call_rcu pattern, nulls both
 * ocpb_g_active and ocpb_g_staging. Used between test cases
 * to ensure isolation (no stale active set).
 *
 * After this call, oplus_ocpb_is_ready() returns false.
 *
 * Returns 0 on success. No error case — always succeeds even if no state
 * exists to reset.
 */
int ocpb_test_reset_state(void)
{
	struct oplus_ocpb_param_set *old_active;
	struct oplus_ocpb_param_set *old_staging;

	mutex_lock(&oplus_ocpb_commit_mutex);

	old_active = ocpb_g_active;
	old_staging = ocpb_g_staging;

	/* RCU-safe: make NULL visible to RCU readers, they will see -ENODATA. */
	rcu_assign_pointer(ocpb_g_active, NULL);
	ocpb_g_staging = NULL;

	mutex_unlock(&oplus_ocpb_commit_mutex);

	/* Wait for all pre-existing RCU readers to exit before freeing. */
	synchronize_rcu();

	/* Free old active (with index) and staging (without index). */
	if (old_active)
		ocpb_param_set_free_with_index(old_active);
	if (old_staging)
		oplus_ocpb_param_set_free(old_staging);

	ocpb_patch_rx_cancel();

	pr_info("oplus_ocpb_test: state reset — active, staging, and patch rx cleared\n");

	return 0;
}
EXPORT_SYMBOL_GPL(ocpb_test_reset_state);

/**
 * ocpb_test_feed_patch() - load patch firmware and run patch pipeline synchronously
 * @firmware_name: firmware path (e.g. "ocps/test/patch/ufcs_patch_compatible.ocpb")
 *
 * Calls request_firmware() to load the patch .ocpb, then passes its
 * raw data directly to ocpb_patch_run_buf() for synchronous verify/merge/commit
 * processing.  This bypasses the async workqueue so KUnit tests get immediate
 * results.  Releases the firmware after processing.
 *
 * Returns 0 if patch was committed successfully, negative errno on rejection.
 */
int ocpb_test_feed_patch(const char *firmware_name)
{
	const struct firmware *fw;
	int ret;

	if (!firmware_name)
		return -EINVAL;

	ret = request_firmware(&fw, firmware_name, NULL);
	if (ret) {
		pr_err("oplus_ocpb_test: patch request_firmware(\"%s\") failed: %d\n",
		       firmware_name, ret);
		return ret;
	}

	ret = ocpb_patch_run_buf_test(fw->data, fw->size);
	release_firmware(fw);

	pr_info("oplus_ocpb_test: feed_patch \"%s\" -> ocpb_patch_run_buf_test ret=%d\n",
		firmware_name, ret);

	return ret;
}
EXPORT_SYMBOL_GPL(ocpb_test_feed_patch);

#endif /* CONFIG_OPLUS_OCPB_TEST_API */
