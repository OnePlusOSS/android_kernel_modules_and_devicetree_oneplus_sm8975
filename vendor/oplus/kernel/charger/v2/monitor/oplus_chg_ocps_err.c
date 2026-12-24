// SPDX-License-Identifier: GPL-2.0-only
/*
 * oplus_chg_ocps_err.c — OCPS error topic bridge (ERR-ARCH-03/04)
 */

#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/sched/clock.h>
#include <linux/slab.h>
#include <linux/string.h>

#include <oplus_mms.h>
#include <oplus_chg_monitor.h>
#include <oplus_chg_ocps_err.h>

#if IS_ENABLED(CONFIG_OPLUS_OCPB)
#include "oplus_ocpb_report.h"

#define OCPS_ERR_UPLOAD_MAX  3
#define OCPS_ERR_PERIOD_S    (24 * 3600)

struct oplus_chg_ocps_err {
	struct oplus_ocpb_err_notifier notifier;
	int upload_count;
	int last_upload_s;
};

static struct oplus_chg_ocps_err *g_ocps_err;

static int ocps_err_kv_safe(const char *s)
{
	const char *p;

	if (!s)
		return 0;
	for (p = s; *p; p++) {
		if (*p == ';' || *p == '=')
			return -EINVAL;
	}
	return 0;
}

static bool ocps_err_extra_valid(const struct ocpb_err_kv *kv)
{
	if (!kv->key || !kv->value)
		return false;
	if (ocps_err_kv_safe(kv->key) || ocps_err_kv_safe(kv->value))
		return false;
	return true;
}

static void oplus_chg_ocps_err_encode_extras(const struct oplus_ocpb_err_report *rep,
					      char *buf, size_t size, int offset)
{
	int n = offset;
	u8 i;

	for (i = 0; i < rep->extra_count && i < OCPB_ERR_EXTRA_MAX; i++) {
		if (!ocps_err_extra_valid(&rep->extra[i]))
			continue;
		n += scnprintf(buf + n, size - n, ";%s=%s",
			       rep->extra[i].key, rep->extra[i].value);
		if (n < 0 || (size_t)n >= size)
			break;
	}
}

static int oplus_chg_ocps_err_encode_kv(const struct oplus_ocpb_err_report *rep,
					char *buf, size_t size)
{
	int n;

	if (!rep || !buf || size == 0)
		return -EINVAL;

	n = scnprintf(buf, size, "v=1;stage=%s;errno=%d;feature=%s",
		      ocpb_err_stage_name(rep->stage), rep->err,
		      rep->feature_path);
	if (n < 0 || (size_t)n >= size)
		return -ENOMEM;

	oplus_chg_ocps_err_encode_extras(rep, buf, size, n);
	return 0;
}

static bool ocps_err_rate_allow(struct oplus_chg_ocps_err *ctx)
{
	int now = (int)(local_clock() / 1000000000);

	if (now - ctx->last_upload_s > OCPS_ERR_PERIOD_S)
		ctx->upload_count = 0;
	if (ctx->upload_count >= OCPS_ERR_UPLOAD_MAX)
		return false;
	ctx->last_upload_s = now;
	ctx->upload_count++;
	return true;
}

static void oplus_chg_ocps_err_notify(const struct oplus_ocpb_err_report *rep,
				      void *priv)
{
	struct oplus_chg_ocps_err *ctx = priv;
	struct oplus_mms *err_topic;
	struct mms_msg *msg;
	char *buf;
	int rc;

	if (!ctx || !rep)
		return;

	if (!ocps_err_rate_allow(ctx))
		return;

	buf = kzalloc(TOPIC_MSG_STR_BUF, GFP_KERNEL);
	if (!buf)
		return;

	if (oplus_chg_ocps_err_encode_kv(rep, buf, TOPIC_MSG_STR_BUF)) {
		kfree(buf);
		return;
	}

	err_topic = oplus_mms_get_by_name("error");
	if (!err_topic) {
		kfree(buf);
		return;
	}

	msg = oplus_mms_alloc_str_msg(MSG_TYPE_ITEM, MSG_PRIO_MEDIUM,
				      ERR_ITEM_OCPS, buf);
	kfree(buf);
	if (!msg)
		return;

	rc = oplus_mms_publish_msg_sync(err_topic, msg);
	if (rc < 0)
		kfree(msg);
}

int oplus_chg_ocps_err_init(void)
{
	struct oplus_chg_ocps_err *ctx;
	int ret;

	if (g_ocps_err)
		return 0;

	ctx = kzalloc(sizeof(*ctx), GFP_KERNEL);
	if (!ctx)
		return -ENOMEM;

	ctx->notifier.notify = oplus_chg_ocps_err_notify;
	ctx->notifier.priv = ctx;
	ret = oplus_ocpb_register_err_notifier(&ctx->notifier);
	if (ret) {
		kfree(ctx);
		return ret;
	}

	g_ocps_err = ctx;
	return 0;
}

void oplus_chg_ocps_err_exit(void)
{
	if (!g_ocps_err)
		return;

	oplus_ocpb_unregister_err_notifier(&g_ocps_err->notifier);
	kfree(g_ocps_err);
	g_ocps_err = NULL;
}

#endif /* CONFIG_OPLUS_OCPB */
