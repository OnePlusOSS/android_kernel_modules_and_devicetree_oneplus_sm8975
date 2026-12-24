// SPDX-License-Identifier: GPL-2.0-only
/*
 * ocpb_report.c — OCPS error notifier chain (ERR-ARCH-01/02)
 */

#include <linux/export.h>
#include <linux/kernel.h>
#include <linux/list.h>
#include <linux/mutex.h>
#include <linux/string.h>

#include "oplus_ocpb_report.h"

static LIST_HEAD(ocpb_err_notifier_list);
static DEFINE_MUTEX(ocpb_report_mutex);

static const char * const ocpb_err_stage_names[OCPB_ERR_STAGE_COUNT] = {
	"BASE_LOAD",
	"BASE_PARSE",
	"PATCH_READ",
	"PATCH_VERIFY",
	"PATCH_MERGE",
	"PATCH_COMMIT",
	"FEATURE_UPDATE",
	"FEATURE_PROBE",
};

const char *ocpb_err_stage_name(enum ocpb_err_stage stage)
{
	if (stage < 0 || stage >= OCPB_ERR_STAGE_COUNT)
		return "UNKNOWN";
	return ocpb_err_stage_names[stage];
}
EXPORT_SYMBOL_GPL(ocpb_err_stage_name);

int oplus_ocpb_register_err_notifier(struct oplus_ocpb_err_notifier *n)
{
	struct oplus_ocpb_err_notifier *existing;

	if (!n || !n->notify)
		return -EINVAL;

	INIT_LIST_HEAD(&n->node);

	mutex_lock(&ocpb_report_mutex);
	list_for_each_entry(existing, &ocpb_err_notifier_list, node) {
		if (existing == n) {
			mutex_unlock(&ocpb_report_mutex);
			return -EEXIST;
		}
	}
	list_add_tail(&n->node, &ocpb_err_notifier_list);
	mutex_unlock(&ocpb_report_mutex);
	return 0;
}
EXPORT_SYMBOL_GPL(oplus_ocpb_register_err_notifier);

void oplus_ocpb_unregister_err_notifier(struct oplus_ocpb_err_notifier *n)
{
	if (!n)
		return;

	mutex_lock(&ocpb_report_mutex);
	list_del_init(&n->node);
	mutex_unlock(&ocpb_report_mutex);
}
EXPORT_SYMBOL_GPL(oplus_ocpb_unregister_err_notifier);

void oplus_ocpb_report_err(const struct oplus_ocpb_err_report *rep)
{
	struct oplus_ocpb_err_notifier *n;
	struct oplus_ocpb_err_notifier *dispatch[16];
	unsigned int count = 0;
	unsigned int i;
	u8 extra_count;

	if (!rep)
		return;

	extra_count = rep->extra_count;
	if (extra_count > OCPB_ERR_EXTRA_MAX) {
		pr_warn_once("oplus_ocpb: err extra_count %u truncated to %u\n",
			     extra_count, OCPB_ERR_EXTRA_MAX);
		extra_count = OCPB_ERR_EXTRA_MAX;
	}

	mutex_lock(&ocpb_report_mutex);
	list_for_each_entry(n, &ocpb_err_notifier_list, node) {
		if (count >= ARRAY_SIZE(dispatch))
			break;
		dispatch[count++] = n;
	}
	mutex_unlock(&ocpb_report_mutex);

	pr_err("oplus_ocpb: err stage=%s errno=%d path=%s\n",
	       ocpb_err_stage_name(rep->stage), rep->err, rep->feature_path);

	for (i = 0; i < count; i++) {
		n = dispatch[i];
		if (n->notify)
			n->notify(rep, n->priv);
	}
}
EXPORT_SYMBOL_GPL(oplus_ocpb_report_err);

void ocpb_report_init(void)
{
	/* SCALE-05: static list head already initialized at compile time.
	 * No pointless mutex lock/unlock overhead. Per-module error state
	 * is lazily populated via oplus_ocpb_report_err.
	 */
	pr_debug("oplus_ocpb: report subsystem initialized\n");
}

void ocpb_report_shutdown(void)
{
	struct oplus_ocpb_err_notifier *n, *tmp;
	bool leaked = false;

	mutex_lock(&ocpb_report_mutex);
	list_for_each_entry_safe(n, tmp, &ocpb_err_notifier_list, node) {
		leaked = true;
		list_del_init(&n->node);
	}
	mutex_unlock(&ocpb_report_mutex);

	if (leaked)
		pr_warn("oplus_ocpb: err notifiers still registered at shutdown\n");
}
