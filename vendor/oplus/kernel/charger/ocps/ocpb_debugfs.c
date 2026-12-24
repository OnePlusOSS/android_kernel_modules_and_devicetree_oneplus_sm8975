// SPDX-License-Identifier: GPL-2.0-only
/*
 * ocpb_debugfs.c — debugfs/ocps feature observability (OBS-03/04)
 */

#include <linux/debugfs.h>
#include <linux/errno.h>
#include <linux/kernel.h>
#include <linux/list.h>
#include <linux/mutex.h>
#include <linux/seq_file.h>
#include <linux/slab.h>
#include <linux/string.h>

#include "ocpb_debugfs.h"
#include "ocpb_format.h"
#include "oplus_ocpb.h"

struct ocpb_debugfs_feature {
	struct list_head node;
	char *feature_path;
	struct dentry *dir;
	u32 apply_ok;
	u32 last_err;
	char param_source[16];
	char *param_source_ptr;
};

static struct dentry *ocpb_debugfs_root;
static char ocpb_debugfs_staging_ver[32];
static char *ocpb_debugfs_staging_ver_ptr;
static DEFINE_MUTEX(ocpb_debugfs_mutex);
static LIST_HEAD(ocpb_debugfs_features);

/* Manifest candidates storage (Phase 06, OBS-02). */
static struct ocpb_manifest_candidate *ocpb_debugfs_candidates;
static u32 ocpb_debugfs_candidates_count;
static char ocpb_debugfs_selected_name[OPLUS_OCPB_FW_NAME_MAX];

/* PATH-SCALE-04: path validation deduped to ocpb_validate_feature_path in ocpb_validate.c */

static int ocpb_debugfs_split_path(const char *path, char *mod, size_t mod_sz,
				   char *feat, size_t feat_sz)
{
	const char *dot = strchr(path, '.');

	if (!dot || dot == path || dot[1] == '\0')
		return -EINVAL;
	if ((size_t)(dot - path) >= mod_sz)
		return -EINVAL;
	if (strlen(dot + 1) >= feat_sz)
		return -EINVAL;
	memmove(mod, path, (size_t)(dot - path));
	mod[dot - path] = '\0';
	strscpy(feat, dot + 1, feat_sz);
	return 0;
}

static struct ocpb_debugfs_feature *ocpb_debugfs_find(const char *feature_path)
{
	struct ocpb_debugfs_feature *f;

	list_for_each_entry(f, &ocpb_debugfs_features, node) {
		if (!strncmp(f->feature_path, feature_path, OCPB_MAX_PATH))
			return f;
	}
	return NULL;
}

static struct dentry *ocpb_debugfs_ensure_root(void)
{
	if (!ocpb_debugfs_root)
		ocpb_debugfs_root = debugfs_create_dir("ocps", NULL);
	return ocpb_debugfs_root;
}

static struct dentry *ocpb_debugfs_create_feature_dir(const char *mod, const char *feat)
{
	struct dentry *root, *mod_dir, *feat_dir;

	root = ocpb_debugfs_ensure_root();
	if (!root)
		return NULL;

	mod_dir = debugfs_lookup(mod, root);
	if (!mod_dir)
		mod_dir = debugfs_create_dir(mod, root);
	if (IS_ERR(mod_dir))
		return NULL;

	feat_dir = debugfs_create_dir(feat, mod_dir);
	if (IS_ERR(feat_dir))
		return NULL;

	return feat_dir;
}

int ocpb_debugfs_register_feature(const char *feature_path)
{
	struct ocpb_debugfs_feature *f;
	struct dentry *feat_dir;
	char mod[64], feat[128];
	int ret;

	ret = ocpb_validate_feature_path(feature_path);
	if (ret)
		return ret;
	ret = ocpb_debugfs_split_path(feature_path, mod, sizeof(mod),
				      feat, sizeof(feat));
	if (ret)
		return ret;

	mutex_lock(&ocpb_debugfs_mutex);
	if (ocpb_debugfs_find(feature_path)) {
		mutex_unlock(&ocpb_debugfs_mutex);
		return -EEXIST;
	}

	f = kzalloc(sizeof(*f), GFP_KERNEL);
	if (!f) {
		mutex_unlock(&ocpb_debugfs_mutex);
		return -ENOMEM;
	}
	f->feature_path = kstrdup(feature_path, GFP_KERNEL);
	if (!f->feature_path) {
		kfree(f);
		mutex_unlock(&ocpb_debugfs_mutex);
		return -ENOMEM;
	}

	feat_dir = ocpb_debugfs_create_feature_dir(mod, feat);
	if (feat_dir == NULL) {
		ret = -ENOMEM;
		goto err;
	}

	f->dir = feat_dir;
	f->apply_ok = 0;
	f->last_err = 0;
	strscpy(f->param_source, "none", sizeof(f->param_source));
	f->param_source_ptr = f->param_source;
	debugfs_create_u32("apply_ok", 0444, feat_dir, &f->apply_ok);
	debugfs_create_u32("last_err", 0444, feat_dir, &f->last_err);
	debugfs_create_str("param_source", 0444, feat_dir, &f->param_source_ptr);

	list_add_tail(&f->node, &ocpb_debugfs_features);
	mutex_unlock(&ocpb_debugfs_mutex);
	return 0;

err:
	kfree(f->feature_path);
	kfree(f);
	mutex_unlock(&ocpb_debugfs_mutex);
	return ret;
}

void ocpb_debugfs_unregister_feature(const char *feature_path)
{
	struct ocpb_debugfs_feature *f;

	mutex_lock(&ocpb_debugfs_mutex);
	f = ocpb_debugfs_find(feature_path);
	if (!f) {
		mutex_unlock(&ocpb_debugfs_mutex);
		return;
	}
	list_del(&f->node);
	if (f->dir)
		debugfs_remove_recursive(f->dir);
	kfree(f->feature_path);
	kfree(f);
	mutex_unlock(&ocpb_debugfs_mutex);
}

void ocpb_debugfs_feature_apply_result(const char *feature_path, int err)
{
	struct ocpb_debugfs_feature *f;

	mutex_lock(&ocpb_debugfs_mutex);
	f = ocpb_debugfs_find(feature_path);
	if (!f) {
		mutex_unlock(&ocpb_debugfs_mutex);
		return;
	}
	if (err == 0) {
		f->apply_ok = 1;
		f->last_err = 0;
	} else {
		f->apply_ok = 0;
		f->last_err = (u32)err;
	}
	mutex_unlock(&ocpb_debugfs_mutex);
}

void ocpb_debugfs_set_staging_version(const char *ver)
{
	if (!ver)
		return;
	mutex_lock(&ocpb_debugfs_mutex);
	strscpy(ocpb_debugfs_staging_ver, ver, sizeof(ocpb_debugfs_staging_ver));
	mutex_unlock(&ocpb_debugfs_mutex);
}

void ocpb_debugfs_set_param_source(const char *feature_path,
				   enum ocpb_param_source src)
{
	struct ocpb_debugfs_feature *f;
	const char *name = "none";

	switch (src) {
	case OCPB_PARAM_SRC_OCPB:
		name = "ocpb";
		break;
	case OCPB_PARAM_SRC_DTS:
		name = "dts";
		break;
	case OCPB_PARAM_SRC_ERROR:
		name = "error";
		break;
	default:
		break;
	}

	mutex_lock(&ocpb_debugfs_mutex);
	f = ocpb_debugfs_find(feature_path);
	if (f)
		strscpy(f->param_source, name, sizeof(f->param_source));
	mutex_unlock(&ocpb_debugfs_mutex);
}
EXPORT_SYMBOL_GPL(ocpb_debugfs_set_param_source);

/* -----------------------------------------------------------------------
 * Manifest candidates seq_file node (Phase 06, OBS-02)
 * ----------------------------------------------------------------------- */

void ocpb_debugfs_set_candidates(struct ocpb_manifest_candidate *candidates,
				 u32 count, const char *selected_name)
{
	mutex_lock(&ocpb_debugfs_mutex);
	ocpb_debugfs_candidates = candidates;
	ocpb_debugfs_candidates_count = count;
	if (selected_name)
		strscpy(ocpb_debugfs_selected_name, selected_name,
			sizeof(ocpb_debugfs_selected_name));
	else
		strscpy(ocpb_debugfs_selected_name, "none",
			sizeof(ocpb_debugfs_selected_name));
	mutex_unlock(&ocpb_debugfs_mutex);
}

static int ocpb_debugfs_candidates_show(struct seq_file *m, void *v)
{
	u32 i;
	struct ocpb_manifest_candidate *c;

	mutex_lock(&ocpb_debugfs_mutex);
	if (!ocpb_debugfs_candidates || ocpb_debugfs_candidates_count == 0) {
		seq_puts(m, "no candidates\n");
		mutex_unlock(&ocpb_debugfs_mutex);
		return 0;
	}

	for (i = 0; i < ocpb_debugfs_candidates_count; i++) {
		c = &ocpb_debugfs_candidates[i];
		seq_printf(m, "%s | %s | score=%u | %s\n",
			   c->name,
			   c->summary.pifo_empty ? "N" : c->pifo_summary_raw,
			   c->total_score,
			   c->selected ? "selected=yes" :
			   (c->excluded ? "excluded=yes" : "selected=no"));
	}
	mutex_unlock(&ocpb_debugfs_mutex);
	return 0;
}

static int ocpb_debugfs_candidates_open(struct inode *inode, struct file *file)
{
	return single_open(file, ocpb_debugfs_candidates_show, NULL);
}

static const struct file_operations ocpb_debugfs_candidates_fops = {
	.owner   = THIS_MODULE,
	.open    = ocpb_debugfs_candidates_open,
	.read    = seq_read,
	.release = single_release,
};

int ocpb_debugfs_init(void)
{
	struct dentry *root;

	root = ocpb_debugfs_ensure_root();
	if (!root)
		return -ENODEV;

	ocpb_debugfs_staging_ver_ptr = ocpb_debugfs_staging_ver;
	ocpb_debugfs_staging_ver[0] = '\0';
	debugfs_create_str("staging_version", 0444, root, &ocpb_debugfs_staging_ver_ptr);
	debugfs_create_file("candidates", 0444, root, NULL,
			    &ocpb_debugfs_candidates_fops);
	return 0;
}

void ocpb_debugfs_exit(void)
{
	struct ocpb_debugfs_feature *f, *tmp;

	mutex_lock(&ocpb_debugfs_mutex);
	list_for_each_entry_safe(f, tmp, &ocpb_debugfs_features, node) {
		list_del(&f->node);
		if (f->dir)
			debugfs_remove_recursive(f->dir);
		kfree(f->feature_path);
		kfree(f);
	}
	mutex_unlock(&ocpb_debugfs_mutex);

	if (ocpb_debugfs_root) {
		debugfs_remove_recursive(ocpb_debugfs_root);
		ocpb_debugfs_root = NULL;
	}
}
