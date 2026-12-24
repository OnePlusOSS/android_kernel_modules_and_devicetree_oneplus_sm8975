// SPDX-License-Identifier: GPL-2.0-only
/*
 * ocpb_notify.c — OCPS feature registration, owner lock, and update dispatch
 *
 * Wave 4 (05-04): Static validation copies removed; replaced with extern
 * functions from ocpb_validate.c declared in ocpb_format.h (PATH-SCALE-04).
 * ocpb_validate_symbolic_path calls replaced with ocpb_validate_feature_path
 * (exactly one dot, PATH-SCALE-05).
 */

#include <linux/errno.h>
#include <linux/export.h>
#include <linux/kernel.h>
#include <linux/list.h>
#include <linux/slab.h>
#include <linux/string.h>
#include <linux/kref.h>
#include <linux/wait.h>

#include "oplus_ocpb.h"
#include "ocpb_format.h"
#include "oplus_ocpb_report.h"
#include "ocpb_debugfs.h"

struct ocpb_lock_slot {
	char owner[OCPB_LOCK_OWNER_NAME_MAX + 1];
	bool held;
};

struct ocpb_feature_node {
	struct list_head node;
	char *feature_path;
	int (*update)(void *priv, const char *const *changed, int count);
	void *priv;
	const struct ocpb_feature_ops *owner;
	struct ocpb_lock_slot feature_owners[OCPB_LOCK_OWNER_MAX];
	bool updating;
	wait_queue_head_t lock_wait;
	bool pending_update;
	struct kref ref;
};

static void ocpb_feature_node_release(struct kref *ref)
{
	struct ocpb_feature_node *n =
		container_of(ref, struct ocpb_feature_node, ref);

	kfree(n->feature_path);
	kfree(n);
}

struct ocpb_module_lock_node {
	struct list_head node;
	char *module;
	struct mutex lock;		/* per-module mutex (LOCK-SCALE-03): survives commit RCU swap */
	struct ocpb_lock_slot owners[OCPB_LOCK_OWNER_MAX];
	wait_queue_head_t lock_wait;	/* module-level wait for updating clear (LOCK-DISP-09) */
};

static LIST_HEAD(ocpb_feature_list);
static LIST_HEAD(ocpb_module_lock_list);
static DEFINE_MUTEX(ocpb_notify_mutex);

bool ocpb_has_registered_features(void)
{
	bool has;

	mutex_lock(&ocpb_notify_mutex);
	has = !list_empty(&ocpb_feature_list);
	mutex_unlock(&ocpb_notify_mutex);
	return has;
}

static int ocpb_validate_owner_name(const char *owner)
{
	size_t len;
	size_t i;

	if (!owner)
		return -EINVAL;

	len = strlen(owner);
	if (len == 0 || len > OCPB_LOCK_OWNER_NAME_MAX)
		return -EINVAL;

	for (i = 0; i < len; i++) {
		if (!ocpb_path_char_ok(owner[i]))
			return -EINVAL;
	}
	return 0;
}

static bool ocpb_slots_any_held(const struct ocpb_lock_slot slots[])
{
	int i;

	for (i = 0; i < OCPB_LOCK_OWNER_MAX; i++) {
		if (slots[i].held)
			return true;
	}
	return false;
}

static int ocpb_owner_hold(struct ocpb_lock_slot slots[], const char *owner)
{
	int i;
	int free_idx = -1;

	for (i = 0; i < OCPB_LOCK_OWNER_MAX; i++) {
		if (slots[i].held && !strncmp(slots[i].owner, owner, OCPB_LOCK_OWNER_NAME_MAX))
			return 0;
		if (!slots[i].held && free_idx < 0)
			free_idx = i;
	}

	if (free_idx < 0)
		return -ENOMEM;

	strscpy(slots[free_idx].owner, owner, sizeof(slots[free_idx].owner));
	slots[free_idx].held = true;
	return 0;
}

static int ocpb_owner_release(struct ocpb_lock_slot slots[], const char *owner)
{
	int i;

	for (i = 0; i < OCPB_LOCK_OWNER_MAX; i++) {
		if (slots[i].held && !strncmp(slots[i].owner, owner, OCPB_LOCK_OWNER_NAME_MAX)) {
			slots[i].held = false;
			slots[i].owner[0] = '\0';
			return 0;
		}
	}
	return -EINVAL;
}

static char *ocpb_path_module(const char *feature_path)
{
	const char *dot = strchr(feature_path, '.');
	size_t len;
	char *module;

	if (!dot)
		return NULL;
	len = dot - feature_path;
	module = kmalloc(len + 1, GFP_KERNEL);
	if (!module)
		return NULL;
	memmove(module, feature_path, len);
	module[len] = '\0';
	return module;
}

static struct ocpb_module_lock_node *ocpb_find_module_lock(const char *module)
{
	struct ocpb_module_lock_node *ml;

	list_for_each_entry(ml, &ocpb_module_lock_list, node) {
		if (!strncmp(ml->module, module, OCPB_MAX_PATH))
			return ml;
	}

	return NULL;
}

static struct ocpb_module_lock_node *ocpb_get_module_lock(const char *module)
{
	struct ocpb_module_lock_node *ml;

	ml = ocpb_find_module_lock(module);
	if (ml)
		return ml;

	ml = kzalloc(sizeof(*ml), GFP_KERNEL);
	if (!ml)
		return NULL;

	ml->module = kstrdup(module, GFP_KERNEL);
	if (!ml->module) {
		kfree(ml);
		return NULL;
	}
	mutex_init(&ml->lock);
	init_waitqueue_head(&ml->lock_wait);
	list_add(&ml->node, &ocpb_module_lock_list);
	return ml;
}

static bool ocpb_module_is_locked(const char *module)
{
	struct ocpb_module_lock_node *ml;

	if (!module)
		return false;

	ml = ocpb_find_module_lock(module);
	return ml && ocpb_slots_any_held(ml->owners);
}

static bool ocpb_feature_scope_locked(struct ocpb_feature_node *n, char *module_buf)
{
	if (ocpb_slots_any_held(n->feature_owners))
		return true;
	if (module_buf && ocpb_module_is_locked(module_buf))
		return true;
	return false;
}

static bool ocpb_module_any_feature_updating(const char *module)
{
	struct ocpb_feature_node *fn;
	size_t mlen = strlen(module);

	list_for_each_entry(fn, &ocpb_feature_list, node) {
		const char *dot = strchr(fn->feature_path, '.');
		size_t flen;

		if (!dot)
			continue;
		flen = dot - fn->feature_path;
		if (flen != mlen || strncmp(fn->feature_path, module, mlen))
			continue;
		if (fn->updating)
			return true;
	}
	return false;
}

static int ocpb_wait_feature_lock_ready(struct ocpb_feature_node *n,
					struct ocpb_module_lock_node *ml)
{
	int ret;

	while (n->updating) {
		mutex_unlock(&ml->lock);
		ret = wait_event_interruptible(n->lock_wait, !n->updating);
		if (ret) {
			mutex_lock(&ml->lock);
			return ret;
		}
		mutex_lock(&ml->lock);
	}
	return 0;
}

static int ocpb_wait_module_lock_ready(struct ocpb_module_lock_node *ml)
{
	int ret;

	while (ocpb_module_any_feature_updating(ml->module)) {
		mutex_unlock(&ml->lock);
		ret = wait_event_interruptible(
			ml->lock_wait,
			!ocpb_module_any_feature_updating(ml->module));
		if (ret) {
			mutex_lock(&ml->lock);
			return ret;
		}
		mutex_lock(&ml->lock);
	}
	return 0;
}

static void ocpb_report_feature_result(const char *feature_path, int ret)
{
	ocpb_debugfs_feature_apply_result(feature_path, ret);
	if (ret) {
		struct oplus_ocpb_err_report rep = {
			.stage = OCPB_ERR_STAGE_FEATURE_UPDATE,
			.err = ret,
		};

		strscpy(rep.feature_path, feature_path,
			sizeof(rep.feature_path));
		oplus_ocpb_report_err(&rep);
		pr_warn("oplus_ocpb: feature \"%s\" update failed: %d\n",
			feature_path, ret);
	} else {
		pr_info("oplus_ocpb: feature \"%s\" update ok\n", feature_path);
	}
}

static void ocpb_dispatch_update(struct ocpb_feature_node *n)
{
	char *module_name;
	struct ocpb_module_lock_node *ml = NULL;
	int ret;

	if (!n->update)
		return;

	module_name = ocpb_path_module(n->feature_path);
	if (module_name) {
		mutex_lock(&ocpb_notify_mutex);
		ml = ocpb_find_module_lock(module_name);
		mutex_unlock(&ocpb_notify_mutex);
	}

	/* LOCK-DISP-04: state changes under ml->lock, callback outside */
	if (ml)
		mutex_lock(&ml->lock);
	n->updating = true;
	if (ml)
		mutex_unlock(&ml->lock);

	ret = n->update(n->priv, NULL, 0);

	if (ml)
		mutex_lock(&ml->lock);
	n->updating = false;
	wake_up_all(&n->lock_wait);
	if (ml)
		wake_up_all(&ml->lock_wait);
	if (ml)
		mutex_unlock(&ml->lock);
	kfree(module_name);

	ocpb_report_feature_result(n->feature_path, ret);
}

static void ocpb_try_dispatch_feature(struct ocpb_feature_node *n)
{
	char *module;
	struct ocpb_module_lock_node *ml;
	bool locked;

	if (!oplus_ocpb_is_ready())
		return;

	module = ocpb_path_module(n->feature_path);

	/* Find ml under global mutex briefly, then check scope under ml->lock */
	mutex_lock(&ocpb_notify_mutex);
	ml = ocpb_find_module_lock(module);
	mutex_unlock(&ocpb_notify_mutex);

	if (ml)
		mutex_lock(&ml->lock);
	locked = ocpb_feature_scope_locked(n, module);
	if (!locked && n->pending_update) {
		n->pending_update = false;
		if (ml)
			mutex_unlock(&ml->lock);
		ocpb_dispatch_update(n);
	} else {
		if (ml)
			mutex_unlock(&ml->lock);
	}
	kfree(module);
}

static struct ocpb_feature_node *ocpb_find_feature(const char *feature_path)
{
	struct ocpb_feature_node *n;

	list_for_each_entry(n, &ocpb_feature_list, node) {
		if (!strncmp(n->feature_path, feature_path, OCPB_MAX_PATH))
			return n;
	}
	return NULL;
}

bool ocpb_any_feature_owner_held(void)
{
	struct ocpb_feature_node *n;
	struct ocpb_module_lock_node *ml;
	bool held = false;

	mutex_lock(&ocpb_notify_mutex);
	list_for_each_entry(n, &ocpb_feature_list, node) {
		if (ocpb_slots_any_held(n->feature_owners)) {
			held = true;
			break;
		}
	}
	if (!held) {
		list_for_each_entry(ml, &ocpb_module_lock_list, node) {
			if (ocpb_slots_any_held(ml->owners)) {
				held = true;
				break;
			}
		}
	}
	mutex_unlock(&ocpb_notify_mutex);
	return held;
}

void ocpb_notify_init(void)
{
	/* Lists are static empty heads; no initialization needed.
	 * Per-module mutexes are lazily initialized in ocpb_get_module_lock.
	 * SCALE-05: Wave 4 may add actual init functionality.
	 */
	pr_debug("oplus_ocpb: notify layer initialized\n");
}

void ocpb_notify_shutdown(void)
{
	struct ocpb_feature_node *n, *tmp;
	struct ocpb_module_lock_node *ml, *ml_tmp;

	mutex_lock(&ocpb_notify_mutex);
	list_for_each_entry_safe(n, tmp, &ocpb_feature_list, node) {
		list_del(&n->node);
		kref_put(&n->ref, ocpb_feature_node_release);
	}
	list_for_each_entry_safe(ml, ml_tmp, &ocpb_module_lock_list, node) {
		list_del(&ml->node);
		mutex_destroy(&ml->lock);
		kfree(ml->module);
		kfree(ml);
	}
	mutex_unlock(&ocpb_notify_mutex);
}

void ocpb_on_active_committed(bool first_ready)
{
	if (first_ready)
		ocpb_mark_all_features_pending();
}

void ocpb_mark_all_features_pending(void)
{
	struct ocpb_feature_node *n;

	mutex_lock(&ocpb_notify_mutex);
	list_for_each_entry(n, &ocpb_feature_list, node)
		n->pending_update = true;
	mutex_unlock(&ocpb_notify_mutex);
}

static bool ocpb_ps_param_touches_feature(struct oplus_ocpb_param_set *ps, u32 idx,
					  const char *feature_path, size_t feat_len)
{
	const struct ocpb_param_record *rec = &ps->params[idx];
	const char *path;

	if (!ps->string_pool || rec->name_offset >= ps->string_pool_size)
		return false;

	path = (const char *)(ps->string_pool + rec->name_offset);
	return strlen(path) > feat_len && !strncmp(path, feature_path, feat_len) &&
	       path[feat_len] == '.';
}

static bool ocpb_ps_affects_feature(struct oplus_ocpb_param_set *ps,
				    const char *feature_path)
{
	size_t feat_len;
	u32 i;

	if (!ps || !feature_path || !ps->param_count)
		return false;

	feat_len = strlen(feature_path);
	for (i = 0; i < ps->param_count; i++) {
		if (ocpb_ps_param_touches_feature(ps, i, feature_path, feat_len))
			return true;
	}
	return false;
}

void ocpb_mark_affected_features_pending(struct oplus_ocpb_param_set *ps)
{
	struct ocpb_feature_node *n;
	struct ocpb_module_lock_node *ml;
	int marked = 0;

	if (!ps || !ps->param_count)
		return;

	/* Hold ocpb_notify_mutex to prevent concurrent list modification. */
	mutex_lock(&ocpb_notify_mutex);
	list_for_each_entry(ml, &ocpb_module_lock_list, node) {
		bool module_marked = false;
		size_t mlen = strlen(ml->module);

		list_for_each_entry(n, &ocpb_feature_list, node) {
			const char *dot;
			size_t flen;

			dot = strchr(n->feature_path, '.');
			if (!dot)
				continue;
			flen = dot - n->feature_path;
			if (flen != mlen || strncmp(n->feature_path, ml->module, mlen))
				continue;
			if (!ocpb_ps_affects_feature(ps, n->feature_path))
				continue;
			n->pending_update = true;
			module_marked = true;
			marked++;
			pr_info("oplus_ocpb: patch pending_update feature \"%s\"\n",
				n->feature_path);
		}

		if (module_marked)
			pr_info("oplus_ocpb: patch marked module \"%s\" affected feature(s) pending_update\n",
				ml->module);
	}
	mutex_unlock(&ocpb_notify_mutex);

	if (marked)
		pr_info("oplus_ocpb: patch marked %d affected feature(s) pending_update\n",
			marked);
}

static bool ocpb_node_needs_dispatch(struct ocpb_feature_node *n,
				     struct ocpb_module_lock_node *ml,
				     size_t mlen)
{
	const char *dot;
	size_t flen;

	if (!n->pending_update)
		return false;
	dot = strchr(n->feature_path, '.');
	if (!dot)
		return false;
	flen = dot - n->feature_path;
	if (flen != mlen || strncmp(n->feature_path, ml->module, mlen))
		return false;
	return !(ocpb_slots_any_held(n->feature_owners) ||
		 ocpb_slots_any_held(ml->owners));
}

static int ocpb_collect_dispatch_batch(struct ocpb_feature_node *dispatch[],
				       int max)
{
	struct ocpb_feature_node *n;
	struct ocpb_module_lock_node *ml;
	int ndispatch = 0;

	/* LOCK-DISP-05: hold ocpb_notify_mutex while iterating feature_list */
	mutex_lock(&ocpb_notify_mutex);
	list_for_each_entry(ml, &ocpb_module_lock_list, node) {
		size_t mlen = strlen(ml->module);
		list_for_each_entry(n, &ocpb_feature_list, node) {
			if (!ocpb_node_needs_dispatch(n, ml, mlen))
				continue;
			if (ndispatch < max) {
				n->pending_update = false;
				kref_get(&n->ref);
				dispatch[ndispatch++] = n;
			}
		}
	}
	mutex_unlock(&ocpb_notify_mutex);
	return ndispatch;
}

static void ocpb_dispatch_batch(struct ocpb_feature_node *dispatch[],
				int ndispatch)
{
	int i;

	for (i = 0; i < ndispatch; i++) {
		ocpb_dispatch_update(dispatch[i]);
		kref_put(&dispatch[i]->ref, ocpb_feature_node_release);
	}
}

void ocpb_flush_pending_updates(void)
{
	struct ocpb_feature_node *dispatch[16];
	int ndispatch;

	if (!oplus_ocpb_is_ready())
		return;

	do {
		ndispatch = ocpb_collect_dispatch_batch(dispatch, (int)ARRAY_SIZE(dispatch));
		ocpb_dispatch_batch(dispatch, ndispatch);
	} while (ndispatch == (int)ARRAY_SIZE(dispatch));
}

static struct ocpb_feature_node *ocpb_alloc_feature_node(const struct ocpb_feature_ops *ops)
{
	struct ocpb_feature_node *n;

	n = kzalloc(sizeof(*n), GFP_KERNEL);
	if (!n)
		return NULL;

	n->feature_path = kstrdup(ops->feature_path, GFP_KERNEL);
	if (!n->feature_path) {
		kfree(n);
		return NULL;
	}

	n->update = ops->update;
	n->priv = ops->priv;
	n->owner = ops;
	n->pending_update = true;
	kref_init(&n->ref);
	init_waitqueue_head(&n->lock_wait);
	return n;
}

static bool ocpb_should_dispatch_on_register(struct ocpb_feature_node *n,
					      struct ocpb_module_lock_node *ml)
{
	bool dispatch_now = false;

	if (!oplus_ocpb_is_ready() || !ml)
		return false;

	mutex_lock(&ml->lock);
	if (!ocpb_slots_any_held(n->feature_owners) &&
	    !ocpb_slots_any_held(ml->owners))
		dispatch_now = true;
	mutex_unlock(&ml->lock);
	return dispatch_now;
}

int oplus_ocpb_register_feature(const struct ocpb_feature_ops *ops)
{
	struct ocpb_feature_node *n;
	struct ocpb_module_lock_node *ml;
	char *module_name;
	int ret;
	bool dispatch_now = false;

	if (!ops || !ops->feature_path || !ops->update)
		return -EINVAL;

	ret = ocpb_validate_feature_path(ops->feature_path);
	if (ret)
		return ret;

	/* Registration under global mutex (LOCK-SCALE-04) */
	mutex_lock(&ocpb_notify_mutex);
	if (ocpb_find_feature(ops->feature_path)) {
		mutex_unlock(&ocpb_notify_mutex);
		return -EEXIST;
	}

	n = ocpb_alloc_feature_node(ops);
	if (!n) {
		mutex_unlock(&ocpb_notify_mutex);
		return -ENOMEM;
	}
	list_add_tail(&n->node, &ocpb_feature_list);

	module_name = ocpb_path_module(n->feature_path);
	ml = module_name ? ocpb_get_module_lock(module_name) : NULL;
	kfree(module_name);

	dispatch_now = ocpb_should_dispatch_on_register(n, ml);
	if (dispatch_now)
		kref_get(&n->ref);

	ocpb_debugfs_register_feature(n->feature_path);

	mutex_unlock(&ocpb_notify_mutex);

	if (dispatch_now) {
		ocpb_try_dispatch_feature(n);
		kref_put(&n->ref, ocpb_feature_node_release);
	}

	return 0;
}
EXPORT_SYMBOL_GPL(oplus_ocpb_register_feature);

void oplus_ocpb_unregister_feature(const struct ocpb_feature_ops *ops)
{
	struct ocpb_feature_node *n, *tmp;
	char path[OCPB_MAX_PATH + 1];

	if (!ops)
		return;

	path[0] = '\0';
	mutex_lock(&ocpb_notify_mutex);
	list_for_each_entry_safe(n, tmp, &ocpb_feature_list, node) {
		if (n->owner != ops)
			continue;
		strscpy(path, n->feature_path, sizeof(path));
		list_del(&n->node);
		kref_put(&n->ref, ocpb_feature_node_release);
		break;
	}
	mutex_unlock(&ocpb_notify_mutex);

	if (path[0])
		ocpb_debugfs_unregister_feature(path);
}
EXPORT_SYMBOL_GPL(oplus_ocpb_unregister_feature);

static int ocpb_acquire_feature_lock_for_lock(const char *feature_path,
					      const char *owner,
					      struct ocpb_feature_node **out_n,
					      struct ocpb_module_lock_node **out_ml)
{
	struct ocpb_feature_node *n;
	struct ocpb_module_lock_node *ml;
	char *module_name;
	int ret;

	if (!feature_path)
		return -EINVAL;

	if (!oplus_ocpb_is_ready())
		return -ENODATA;

	ret = ocpb_validate_feature_path(feature_path);
	if (ret)
		return ret;

	ret = ocpb_validate_owner_name(owner);
	if (ret)
		return ret;

	/* Extract module name from feature_path */
	module_name = ocpb_path_module(feature_path);
	if (!module_name)
		return -EINVAL;

	/* Get module_lock_node under global mutex briefly (LOCK-SCALE-04) */
	mutex_lock(&ocpb_notify_mutex);
	ml = ocpb_get_module_lock(module_name);
	mutex_unlock(&ocpb_notify_mutex);
	kfree(module_name);
	if (!ml)
		return -ENOMEM;

	/* Acquire per-module mutex for lock/dispatch (LOCK-SCALE-03) */
	mutex_lock(&ml->lock);
	n = ocpb_find_feature(feature_path);
	if (!n) {
		mutex_unlock(&ml->lock);
		return -ENOENT;
	}

	*out_n = n;
	*out_ml = ml;
	return 0;
}

int oplus_ocpb_lock_feature(const char *feature_path, const char *owner)
{
	struct ocpb_feature_node *n;
	struct ocpb_module_lock_node *ml;
	int ret;

	ret = ocpb_acquire_feature_lock_for_lock(feature_path, owner, &n, &ml);
	if (ret)
		return ret;

	ret = ocpb_wait_feature_lock_ready(n, ml);
	if (ret) {
		mutex_unlock(&ml->lock);
		return ret;
	}

	ret = ocpb_owner_hold(n->feature_owners, owner);
	mutex_unlock(&ml->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(oplus_ocpb_lock_feature);

static int ocpb_acquire_feature_lock(const char *feature_path,
				     struct ocpb_feature_node **out_n,
				     struct ocpb_module_lock_node **out_ml)
{
	struct ocpb_feature_node *n;
	struct ocpb_module_lock_node *ml;
	char *module_name;

	module_name = ocpb_path_module(feature_path);
	if (!module_name)
		return -EINVAL;

	mutex_lock(&ocpb_notify_mutex);
	ml = ocpb_find_module_lock(module_name);
	mutex_unlock(&ocpb_notify_mutex);
	kfree(module_name);
	if (!ml)
		return -ENOENT;

	/* Acquire per-module mutex for state changes (LOCK-DISP-03) */
	mutex_lock(&ml->lock);
	n = ocpb_find_feature(feature_path);
	if (!n) {
		mutex_unlock(&ml->lock);
		return -ENOENT;
	}

	*out_n = n;
	*out_ml = ml;
	return 0;
}

int oplus_ocpb_unlock_feature(const char *feature_path, const char *owner)
{
	struct ocpb_feature_node *n;
	struct ocpb_module_lock_node *ml;
	bool flush = false;
	int ret;

	if (!feature_path)
		return -EINVAL;

	if (!oplus_ocpb_is_ready())
		return -ENODATA;

	ret = ocpb_validate_feature_path(feature_path);
	if (ret)
		return ret;

	ret = ocpb_validate_owner_name(owner);
	if (ret)
		return ret;

	ret = ocpb_acquire_feature_lock(feature_path, &n, &ml);
	if (ret)
		return ret;

	ret = ocpb_owner_release(n->feature_owners, owner);
	if (ret) {
		mutex_unlock(&ml->lock);
		return ret;
	}

	/* Check if scope fully unlocked: feature owners + module owners both empty */
	flush = !ocpb_slots_any_held(n->feature_owners) &&
		!ocpb_slots_any_held(ml->owners) &&
		n->pending_update;
	if (flush)
		kref_get(&n->ref);

	mutex_unlock(&ml->lock);

	if (flush) {
		ocpb_try_dispatch_feature(n);
		kref_put(&n->ref, ocpb_feature_node_release);
	}

	return 0;
}
EXPORT_SYMBOL_GPL(oplus_ocpb_unlock_feature);

int oplus_ocpb_lock_module(const char *module, const char *owner)
{
	struct ocpb_module_lock_node *ml;
	int ret;

	if (!module)
		return -EINVAL;

	if (!oplus_ocpb_is_ready())
		return -ENODATA;

	ret = ocpb_validate_module_name(module);
	if (ret)
		return ret;

	ret = ocpb_validate_owner_name(owner);
	if (ret)
		return ret;

	/* Get module_lock_node under global mutex briefly (LOCK-SCALE-04) */
	mutex_lock(&ocpb_notify_mutex);
	ml = ocpb_get_module_lock(module);
	mutex_unlock(&ocpb_notify_mutex);
	if (!ml)
		return -ENOMEM;

	/* Acquire per-module mutex for lock/dispatch (LOCK-SCALE-03) */
	mutex_lock(&ml->lock);

	ret = ocpb_wait_module_lock_ready(ml);
	if (ret) {
		mutex_unlock(&ml->lock);
		return ret;
	}

	ret = ocpb_owner_hold(ml->owners, owner);
	mutex_unlock(&ml->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(oplus_ocpb_lock_module);

static int ocpb_collect_unlocked_features(const char *module, size_t mlen,
					  struct ocpb_feature_node *flush[],
					  int max_flush)
{
	struct ocpb_feature_node *n;
	int nflush = 0;

	list_for_each_entry(n, &ocpb_feature_list, node) {
		const char *dot;
		size_t flen;

		if (!n->pending_update)
			continue;

		dot = strchr(n->feature_path, '.');
		if (!dot)
			continue;
		flen = dot - n->feature_path;
		if (flen != mlen || strncmp(n->feature_path, module, mlen))
			continue;
		if (ocpb_slots_any_held(n->feature_owners))
			continue;
		n->pending_update = false;
		if (nflush < max_flush) {
			kref_get(&n->ref);
			flush[nflush++] = n;
		}
	}
	return nflush;
}

int oplus_ocpb_unlock_module(const char *module, const char *owner)
{
	struct ocpb_module_lock_node *ml;
	struct ocpb_feature_node *flush[16];
	int nflush = 0, i, ret;
	size_t mlen;

	if (!module || !oplus_ocpb_is_ready())
		return module ? -ENODATA : -EINVAL;

	ret = ocpb_validate_module_name(module);
	if (ret)
		return ret;
	ret = ocpb_validate_owner_name(owner);
	if (ret)
		return ret;

	/* Find module_lock_node under global mutex briefly (LOCK-SCALE-04) */
	mutex_lock(&ocpb_notify_mutex);
	ml = ocpb_find_module_lock(module);
	mutex_unlock(&ocpb_notify_mutex);
	if (!ml)
		return -ENOENT;

	mlen = strlen(module);

	/* Acquire per-module mutex for state changes (LOCK-DISP-03) */
	mutex_lock(&ml->lock);
	ret = ocpb_owner_release(ml->owners, owner);
	if (ret) {
		mutex_unlock(&ml->lock);
		return ret;
	}

	if (ocpb_slots_any_held(ml->owners)) {
		mutex_unlock(&ml->lock);
		return 0;
	}

	/* Module scope unlocked: collect features for dispatch */
	nflush = ocpb_collect_unlocked_features(module, mlen, flush,
						(int)ARRAY_SIZE(flush));
	mutex_unlock(&ml->lock);

	for (i = 0; i < nflush; i++) {
		ocpb_dispatch_update(flush[i]);
		kref_put(&flush[i]->ref, ocpb_feature_node_release);
	}

	return 0;
}
EXPORT_SYMBOL_GPL(oplus_ocpb_unlock_module);
