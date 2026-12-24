/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * oplus_ocpb_report.h — OCPS error report API (no v2/MMS dependency)
 */

#ifndef _OPLUS_OCPB_REPORT_H_
#define _OPLUS_OCPB_REPORT_H_

#include <linux/list.h>
#include <linux/types.h>

#define OCPB_ERR_FEATURE_PATH_MAX  128
#define OCPB_ERR_EXTRA_MAX         8

enum ocpb_err_stage {
	OCPB_ERR_STAGE_BASE_LOAD,
	OCPB_ERR_STAGE_BASE_PARSE,
	OCPB_ERR_STAGE_PATCH_READ,
	OCPB_ERR_STAGE_PATCH_VERIFY,
	OCPB_ERR_STAGE_PATCH_MERGE,
	OCPB_ERR_STAGE_PATCH_COMMIT,
	OCPB_ERR_STAGE_FEATURE_UPDATE,
	OCPB_ERR_STAGE_FEATURE_PROBE,
	OCPB_ERR_STAGE_COUNT,
};

const char *ocpb_err_stage_name(enum ocpb_err_stage stage);

struct ocpb_err_kv {
	const char *key;
	const char *value;
};

struct oplus_ocpb_err_report {
	enum ocpb_err_stage stage;
	int err;
	char feature_path[OCPB_ERR_FEATURE_PATH_MAX];
	const struct ocpb_err_kv *extra;
	u8 extra_count;
};

struct oplus_ocpb_err_notifier {
	void (*notify)(const struct oplus_ocpb_err_report *rep, void *priv);
	void *priv;
	struct list_head node;
};

int oplus_ocpb_register_err_notifier(struct oplus_ocpb_err_notifier *n);
void oplus_ocpb_unregister_err_notifier(struct oplus_ocpb_err_notifier *n);
void oplus_ocpb_report_err(const struct oplus_ocpb_err_report *rep);

/* ocps/ internal — oplus_ocpb.c lifecycle */
void ocpb_report_init(void);
void ocpb_report_shutdown(void);

#endif /* _OPLUS_OCPB_REPORT_H_ */
