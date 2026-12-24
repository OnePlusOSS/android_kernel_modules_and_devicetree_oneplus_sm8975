// SPDX-License-Identifier: GPL-2.0-only

#include <linux/ktime.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/rcupdate.h>
#include <linux/spinlock.h>
#include <linux/trace_events.h>

#include "kgsl.h"
#include "kgsl_device.h"
#include "kgsl_drawobj.h"
#include "oplus_kgsl_gameopt.h"
#include "adreno.h"
#include "adreno_hwsched.h"

#define GAMEOPT_ENTRY_COUNT 256U
#define GAMEOPT_PROBE_COUNT 4U
#define GAMEOPT_CONTEXT_COUNT 32U
#define GAMEOPT_TRACE_MSG_MAX 192
#define GAMEOPT_ENTRY_TIMEOUT_NS 5000000000ULL

struct gameopt_entry {
	struct oplus_kgsl_gameopt_frame frame;
	bool sampled;
	bool valid;
};

struct gameopt_context_state {
	u32 context_id;
	u64 session_id;
	u64 frame_count;
	u64 retired_ns;
	bool valid;
};

struct gameopt_subscriber {
	oplus_kgsl_gameopt_event_cb cb;
	void *priv;
};

static struct gameopt_entry gameopt_entries[GAMEOPT_ENTRY_COUNT];
static struct gameopt_context_state gameopt_contexts[GAMEOPT_CONTEXT_COUNT];
static DEFINE_RAW_SPINLOCK(gameopt_lock);
static DEFINE_MUTEX(gameopt_subscriber_lock);
static struct gameopt_subscriber gameopt_subscriber;
static struct gameopt_subscriber __rcu *active_subscriber;
static struct oplus_kgsl_gameopt_stats gameopt_stats;
static u32 target_tgid;
static u64 target_session_id;
static bool target_trace_enable;
static u32 target_delivery_mode;
static u32 target_type_mask;
static s32 target_frame_period;
static DEFINE_MUTEX(gameopt_dcvs_lock);
static u32 gameopt_dcvs_owner_tgid;
static u64 gameopt_dcvs_owner_session_id;
static struct kgsl_dcvs_attrs gameopt_dcvs_owned_attrs;

static int gameopt_dcvs_profile_ready(struct adreno_device *adreno_dev,
	struct kgsl_process_private *proc_priv)
{
	const struct adreno_hwsched_ops *ops = adreno_dev->hwsched.hwsched_ops;
	struct kgsl_memdesc *md = &proc_priv->profile.md;

	if (!adreno_dev->dcvs_profile_enabled || !ops || !ops->set_dcvs_profile)
		return -EOPNOTSUPP;
	if (!md->hostptr || !((size_t)md->size >> 1))
		return -ENOMEM;
	return 0;
}

static void gameopt_build_dcvs_attrs(struct kgsl_dcvs_attrs *attrs,
	const struct oplus_kgsl_gameopt_dcvs_config *config)
{
	memset(attrs, 0xFF, sizeof(*attrs));
	attrs->target_fps = config->target_fps;
	attrs->min_gpu_freq = config->min_gpu_freq_mhz ?: KGSL_DCVS_ATTR_UNUSED;
	attrs->max_gpu_freq = config->max_gpu_freq_mhz ?: KGSL_DCVS_ATTR_UNUSED;
	attrs->penalty_up = config->penalty_up ?: KGSL_DCVS_ATTR_UNUSED;
	attrs->num_samples_up = config->num_samples_up ?: KGSL_DCVS_ATTR_UNUSED;
	attrs->strict_frame = config->strict_frame;
}

static int gameopt_write_dcvs_profile_locked(struct kgsl_device *device,
	struct kgsl_process_private *proc_priv,
	const struct kgsl_dcvs_attrs *attrs, bool registered)
{
	struct adreno_device *adreno_dev = ADRENO_DEVICE(device);
	const struct adreno_hwsched_ops *ops = adreno_dev->hwsched.hwsched_ops;
	struct kgsl_memdesc *md = &proc_priv->profile.md;
	int ret;

	memset(md->hostptr, 0xFF, (size_t)(md->size >> 1));
	memcpy(md->hostptr, attrs, sizeof(*attrs));
	ret = ops->set_dcvs_profile(adreno_dev, proc_priv);
	if (!ret)
		proc_priv->profile.user_profile_registered = registered;
	return ret;
}

static bool gameopt_dcvs_profile_conflicts(
	const struct kgsl_process_private *proc_priv, u32 tgid, u64 session_id)
{
	bool owned = gameopt_dcvs_owner_tgid == tgid &&
		gameopt_dcvs_owner_session_id == session_id;

	if (!proc_priv->profile.user_profile_registered)
		return false;
	if (!owned)
		return true;
	return memcmp(proc_priv->profile.md.hostptr,
		&gameopt_dcvs_owned_attrs, sizeof(gameopt_dcvs_owned_attrs)) != 0;
}

static bool gameopt_dcvs_request_valid(u32 tgid, u64 session_id,
	const struct oplus_kgsl_gameopt_dcvs_config *config)
{
	return config && tgid && session_id && config->target_fps;
}

static bool gameopt_dcvs_target_matches(u32 tgid, u64 session_id)
{
	return tgid == READ_ONCE(target_tgid) &&
		session_id == READ_ONCE(target_session_id);
}

int oplus_kgsl_gameopt_apply_dcvs_profile(u32 tgid, u64 session_id,
	const struct oplus_kgsl_gameopt_dcvs_config *config)
{
	struct kgsl_process_private *proc_priv;
	struct kgsl_device *device;
	struct kgsl_dcvs_attrs attrs;
	int ret;

	if (!gameopt_dcvs_request_valid(tgid, session_id, config))
		return -EINVAL;
	if (!gameopt_dcvs_target_matches(tgid, session_id))
		return -ESTALE;
	mutex_lock(&gameopt_dcvs_lock);
	if (!gameopt_dcvs_target_matches(tgid, session_id)) {
		ret = -ESTALE;
		goto unlock;
	}
	proc_priv = kgsl_process_private_find(tgid);
	device = kgsl_get_device(0);
	if (!proc_priv) {
		ret = -ENODEV;
		goto unlock;
	}
	if (!device) {
		ret = -ENODEV;
		goto put_process;
	}
	ret = gameopt_dcvs_profile_ready(ADRENO_DEVICE(device), proc_priv);
	if (ret)
		goto put_process;
	kgsl_mutex_lock(&device->mutex);
	if (gameopt_dcvs_profile_conflicts(proc_priv, tgid, session_id)) {
		ret = -EBUSY;
		goto unlock_device;
	}
	gameopt_build_dcvs_attrs(&attrs, config);
	ret = gameopt_write_dcvs_profile_locked(device, proc_priv, &attrs, true);
	if (!ret) {
		gameopt_dcvs_owner_tgid = tgid;
		gameopt_dcvs_owner_session_id = session_id;
		gameopt_dcvs_owned_attrs = attrs;
	}
unlock_device:
	kgsl_mutex_unlock(&device->mutex);
put_process:
	kgsl_process_private_put(proc_priv);
unlock:
	mutex_unlock(&gameopt_dcvs_lock);
	return ret;
}
EXPORT_SYMBOL_GPL(oplus_kgsl_gameopt_apply_dcvs_profile);

int oplus_kgsl_gameopt_clear_dcvs_profile(u32 tgid, u64 session_id)
{
	struct kgsl_process_private *proc_priv;
	struct kgsl_device *device;
	struct kgsl_dcvs_attrs attrs;
	int ret = 0;

	mutex_lock(&gameopt_dcvs_lock);
	if (gameopt_dcvs_owner_tgid != tgid ||
		gameopt_dcvs_owner_session_id != session_id)
		goto unlock;
	proc_priv = kgsl_process_private_find(tgid);
	device = kgsl_get_device(0);
	if (!proc_priv)
		goto clear_owner;
	if (!device) {
		kgsl_process_private_put(proc_priv);
		goto clear_owner;
	}
	ret = gameopt_dcvs_profile_ready(ADRENO_DEVICE(device), proc_priv);
	if (!ret) {
		kgsl_mutex_lock(&device->mutex);
		if (gameopt_dcvs_profile_conflicts(proc_priv, tgid, session_id)) {
			ret = -ESTALE;
		} else {
			memset(&attrs, 0xFF, sizeof(attrs));
			ret = gameopt_write_dcvs_profile_locked(device, proc_priv,
				&attrs, false);
		}
		kgsl_mutex_unlock(&device->mutex);
	}
	kgsl_process_private_put(proc_priv);
	if (ret && ret != -ESTALE)
		goto unlock;
clear_owner:
	gameopt_dcvs_owner_tgid = 0;
	gameopt_dcvs_owner_session_id = 0;
	memset(&gameopt_dcvs_owned_attrs, 0, sizeof(gameopt_dcvs_owned_attrs));
unlock:
	mutex_unlock(&gameopt_dcvs_lock);
	return ret;
}
EXPORT_SYMBOL_GPL(oplus_kgsl_gameopt_clear_dcvs_profile);

int oplus_kgsl_gameopt_request_deadline_boost(u32 tgid, u64 session_id,
	u32 context_id)
{
	struct kgsl_device *device;
	struct kgsl_context *context;
	struct adreno_device *adreno_dev;
	const struct adreno_hwsched_ops *ops;
	int owner_tgid;
	int ret = 0;

	if (!tgid || !session_id || !context_id ||
		tgid != READ_ONCE(target_tgid) ||
		session_id != READ_ONCE(target_session_id))
		return -EINVAL;
	device = kgsl_get_device(0);
	if (!device)
		return -ENODEV;
	context = kgsl_context_get(device, context_id);
	if (!context)
		return -ENOENT;
	if (!context->proc_priv) {
		kgsl_context_put(context);
		return -ENOENT;
	}
	owner_tgid = pid_nr(context->proc_priv->pid);
	adreno_dev = ADRENO_DEVICE(device);
	ops = adreno_dev->hwsched.hwsched_ops;
	if (owner_tgid != tgid || tgid != READ_ONCE(target_tgid) ||
		session_id != READ_ONCE(target_session_id))
		ret = -ESTALE;
	else if (!device->fence_deadline_boost || !ops ||
		!ops->notify_deadline_boost)
		ret = -EOPNOTSUPP;
	else
		ops->notify_deadline_boost(adreno_dev, context_id);
	kgsl_context_put(context);
	return ret;
}
EXPORT_SYMBOL_GPL(oplus_kgsl_gameopt_request_deadline_boost);

static u32 gameopt_hash(u32 context_id, u32 timestamp)
{
	return (context_id * 31U + timestamp) % GAMEOPT_ENTRY_COUNT;
}

static bool gameopt_key_matches(const struct gameopt_entry *entry,
	u32 context_id, u32 timestamp, u64 session_id)
{
	return entry->valid && entry->frame.context_id == context_id &&
		entry->frame.timestamp == timestamp &&
		entry->frame.session_id == session_id &&
		entry->frame.tgid == target_tgid;
}

static struct gameopt_entry *gameopt_find_locked(u32 context_id,
	u32 timestamp, u64 session_id)
{
	u32 start = gameopt_hash(context_id, timestamp);
	u32 i;

	for (i = 0; i < GAMEOPT_PROBE_COUNT; i++) {
		struct gameopt_entry *entry =
			&gameopt_entries[(start + i) % GAMEOPT_ENTRY_COUNT];

		if (gameopt_key_matches(entry, context_id, timestamp, session_id))
			return entry;
	}

	return NULL;
}

static bool gameopt_target_active(void)
{
	return READ_ONCE(target_tgid) != 0 &&
		READ_ONCE(target_session_id) != 0 &&
		READ_ONCE(target_frame_period) > 0;
}

static struct gameopt_context_state *gameopt_get_context_locked(
	u32 context_id, u64 session_id)
{
	struct gameopt_context_state *free_slot = NULL;
	u32 i;

	for (i = 0; i < GAMEOPT_CONTEXT_COUNT; i++) {
		struct gameopt_context_state *state = &gameopt_contexts[i];

		if (state->valid && state->context_id == context_id &&
			state->session_id == session_id)
			return state;
		if (!state->valid && !free_slot)
			free_slot = state;
	}

	if (!free_slot)
		free_slot = &gameopt_contexts[context_id % GAMEOPT_CONTEXT_COUNT];
	memset(free_slot, 0, sizeof(*free_slot));
	free_slot->context_id = context_id;
	free_slot->session_id = session_id;
	free_slot->valid = true;
	return free_slot;
}

static bool gameopt_sample_frame_locked(struct gameopt_context_state *state)
{
	u64 frame_count = ++state->frame_count;

	return target_frame_period > 0 &&
		((frame_count - 1) % target_frame_period) == 0;
}

static bool gameopt_type_enabled_locked(u32 type)
{
	return target_delivery_mode == OPLUS_KGSL_GAMEOPT_DELIVERY_TYPE &&
		(target_type_mask & BIT(type));
}

static bool gameopt_get_target_drawobj(struct kgsl_drawobj *drawobj,
	struct kgsl_context **context_out, u32 *tgid_out)
{
	struct kgsl_context *context;
	u32 tgid;

	if (!drawobj || !(drawobj->flags & KGSL_DRAWOBJ_END_OF_FRAME))
		return false;
	context = drawobj->context;
	if (!context || !context->proc_priv)
		return false;
	tgid = pid_nr(context->proc_priv->pid);
	if (!tgid || tgid != READ_ONCE(target_tgid))
		return false;
	*context_out = context;
	*tgid_out = tgid;
	return true;
}

static bool gameopt_entry_expired(const struct gameopt_entry *entry,
	u64 session_id, u64 now)
{
	return entry->valid && entry->frame.session_id == session_id &&
		now > entry->frame.queued_ns &&
		now - entry->frame.queued_ns >= GAMEOPT_ENTRY_TIMEOUT_NS;
}

static struct gameopt_entry *gameopt_alloc_locked(u32 context_id,
	u32 timestamp, u64 session_id, u64 now)
{
	u32 start = gameopt_hash(context_id, timestamp);
	u32 i;

	for (i = 0; i < GAMEOPT_PROBE_COUNT; i++) {
		struct gameopt_entry *entry =
			&gameopt_entries[(start + i) % GAMEOPT_ENTRY_COUNT];
		bool expired = gameopt_entry_expired(entry, session_id, now);

		if (!entry->valid || entry->frame.session_id != session_id ||
			entry->frame.tgid != target_tgid ||
			expired) {
			if (expired)
				gameopt_stats.timeout_reclaim_count++;
			memset(entry, 0, sizeof(*entry));
			entry->valid = true;
			return entry;
		}
	}

	gameopt_stats.alloc_drop_count++;
	return NULL;
}

static void gameopt_trace_point(const char *name,
	const struct oplus_kgsl_gameopt_frame *frame, u64 timestamp_ns)
{
#ifdef CONFIG_TRACING
	char buf[GAMEOPT_TRACE_MSG_MAX];
	int len;

	if (!READ_ONCE(target_trace_enable))
		return;

	len = scnprintf(buf, sizeof(buf),
		"I|%u|%s ctx=%u ts=%u time=%llu session=%llu\n",
		frame->tgid, name, frame->context_id, frame->timestamp,
		(unsigned long long)timestamp_ns,
		(unsigned long long)frame->session_id);
	if (len > 0 && len < sizeof(buf))
		trace_puts(buf);
#endif
}

static void gameopt_notify_event(u32 type,
	const struct oplus_kgsl_gameopt_frame *frame, u64 timestamp_ns)
{
	struct oplus_kgsl_gameopt_event event = {
		.type = type,
		.timestamp_ns = timestamp_ns,
		.frame = *frame,
	};
	struct gameopt_subscriber *subscriber;

	rcu_read_lock();
	subscriber = rcu_dereference(active_subscriber);
	if (subscriber && subscriber->cb)
		subscriber->cb(&event, subscriber->priv);
	rcu_read_unlock();
}

static void gameopt_emit_event(u32 type, const char *trace_name,
	const struct oplus_kgsl_gameopt_frame *frame, u64 timestamp_ns)
{
	gameopt_trace_point(trace_name, frame, timestamp_ns);
	gameopt_notify_event(type, frame, timestamp_ns);
}

void oplus_kgsl_gameopt_queued(struct kgsl_drawobj *drawobj)
{
	struct oplus_kgsl_gameopt_frame frame = {0};
	struct gameopt_entry *entry;
	struct gameopt_context_state *state;
	struct kgsl_context *context;
	unsigned long irq_flags;
	u64 now;
	u32 tgid;
	bool found = false;
	bool emit = false;

	if (!gameopt_get_target_drawobj(drawobj, &context, &tgid))
		return;

	now = ktime_get_mono_fast_ns();
	raw_spin_lock_irqsave(&gameopt_lock, irq_flags);
	if (tgid != target_tgid || !target_session_id)
		goto unlock;

	entry = gameopt_alloc_locked(context->id, drawobj->timestamp,
		target_session_id, now);
	if (!entry)
		goto unlock;

	entry->frame.version = OPLUS_KGSL_GAMEOPT_FRAME_VERSION;
	entry->frame.tgid = tgid;
	entry->frame.context_id = context->id;
	entry->frame.timestamp = drawobj->timestamp;
	entry->frame.flags = drawobj->flags;
	entry->frame.session_id = target_session_id;
	entry->frame.queued_ns = now;
	state = gameopt_get_context_locked(context->id, target_session_id);
	entry->sampled = gameopt_sample_frame_locked(state);
	frame = entry->frame;
	found = true;
	emit = entry->sampled &&
		gameopt_type_enabled_locked(OPLUS_KGSL_GAMEOPT_EVENT_QUEUED);
unlock:
	raw_spin_unlock_irqrestore(&gameopt_lock, irq_flags);
	if (found && emit)
		gameopt_emit_event(OPLUS_KGSL_GAMEOPT_EVENT_QUEUED,
			"gameopt_kgsl_queued", &frame, now);
}

void oplus_kgsl_gameopt_ready(struct kgsl_drawobj *drawobj, u32 requeue_count)
{
	struct oplus_kgsl_gameopt_frame frame = {0};
	struct gameopt_entry *entry;
	unsigned long irq_flags;
	u64 now;
	bool found = false;
	bool emit = false;

	if (!drawobj || !drawobj->context ||
		!(drawobj->flags & KGSL_DRAWOBJ_END_OF_FRAME) ||
		!gameopt_target_active())
		return;

	now = ktime_get_mono_fast_ns();
	raw_spin_lock_irqsave(&gameopt_lock, irq_flags);
	entry = gameopt_find_locked(drawobj->context->id, drawobj->timestamp,
		target_session_id);
	if (entry) {
		entry->frame.ready_ns = now;
		entry->frame.requeue_count = requeue_count;
		frame = entry->frame;
		found = true;
		emit = entry->sampled &&
			gameopt_type_enabled_locked(OPLUS_KGSL_GAMEOPT_EVENT_READY);
	} else {
		gameopt_stats.ready_miss_count++;
	}
	raw_spin_unlock_irqrestore(&gameopt_lock, irq_flags);
	if (found && emit)
		gameopt_emit_event(OPLUS_KGSL_GAMEOPT_EVENT_READY,
			"gameopt_kgsl_ready", &frame, now);
}

void oplus_kgsl_gameopt_submitted(struct kgsl_drawobj *drawobj,
	const struct submission_info *info)
{
	struct oplus_kgsl_gameopt_frame frame = {0};
	struct gameopt_entry *entry;
	unsigned long irq_flags;
	u64 now;
	bool found = false;
	bool emit = false;

	if (!drawobj || !drawobj->context || !info ||
		!(drawobj->flags & KGSL_DRAWOBJ_END_OF_FRAME) ||
		!gameopt_target_active())
		return;

	now = ktime_get_mono_fast_ns();
	raw_spin_lock_irqsave(&gameopt_lock, irq_flags);
	entry = gameopt_find_locked(drawobj->context->id, drawobj->timestamp,
		target_session_id);
	if (entry) {
		entry->frame.submitted_ns = now;
		entry->frame.inflight = info->inflight;
		frame = entry->frame;
		found = true;
		emit = entry->sampled &&
			gameopt_type_enabled_locked(OPLUS_KGSL_GAMEOPT_EVENT_SUBMITTED);
	} else {
		gameopt_stats.submitted_miss_count++;
	}
	raw_spin_unlock_irqrestore(&gameopt_lock, irq_flags);
	if (found && emit)
		gameopt_emit_event(OPLUS_KGSL_GAMEOPT_EVENT_SUBMITTED,
			"gameopt_kgsl_submitted", &frame, now);
}

void oplus_kgsl_gameopt_retired(struct kgsl_context *context,
	const struct retire_info *info, u32 flags)
{
	struct oplus_kgsl_gameopt_frame frame = {0};
	struct gameopt_entry *entry;
	struct gameopt_context_state *state;
	unsigned long irq_flags;
	u64 now;
	bool found = false;
	bool emit_type = false;
	bool emit_finish = false;

	if (!context || !info || !gameopt_target_active())
		return;

	now = ktime_get_mono_fast_ns();
	raw_spin_lock_irqsave(&gameopt_lock, irq_flags);
	entry = gameopt_find_locked(context->id, info->timestamp,
		target_session_id);
	if (entry) {
		frame = entry->frame;
		frame.flags |= flags;
		frame.retired_ns = now;
		frame.submitted_to_rb_ticks = info->submitted_to_rb;
		frame.sop_ticks = info->sop;
		frame.eop_ticks = info->eop;
		frame.active_ticks = info->active;
		frame.retired_on_gmu_ticks = info->retired_on_gmu;
		state = gameopt_get_context_locked(context->id,
			frame.session_id);
		frame.prev_retired_ns = state->retired_ns;
		state->retired_ns = now;
		emit_type = entry->sampled &&
			gameopt_type_enabled_locked(OPLUS_KGSL_GAMEOPT_EVENT_RETIRED);
		emit_finish = entry->sampled &&
			target_delivery_mode == OPLUS_KGSL_GAMEOPT_DELIVERY_FINISH;
		entry->valid = false;
		found = true;
	} else if (flags & KGSL_DRAWOBJ_END_OF_FRAME) {
		gameopt_stats.retired_miss_count++;
	}
	raw_spin_unlock_irqrestore(&gameopt_lock, irq_flags);

	if (!found)
		return;
	if (emit_type)
		gameopt_emit_event(OPLUS_KGSL_GAMEOPT_EVENT_RETIRED,
			"gameopt_kgsl_retired", &frame, now);
	else if (emit_finish)
		gameopt_notify_event(OPLUS_KGSL_GAMEOPT_EVENT_FINISH,
			&frame, now);
}

int oplus_kgsl_gameopt_register_event_cb(oplus_kgsl_gameopt_event_cb cb,
	void *priv)
{
	int ret = 0;

	if (!cb)
		return -EINVAL;

	mutex_lock(&gameopt_subscriber_lock);
	if (rcu_access_pointer(active_subscriber)) {
		ret = -EBUSY;
		goto unlock;
	}
	gameopt_subscriber.cb = cb;
	gameopt_subscriber.priv = priv;
	rcu_assign_pointer(active_subscriber, &gameopt_subscriber);
unlock:
	mutex_unlock(&gameopt_subscriber_lock);
	return ret;
}
EXPORT_SYMBOL_GPL(oplus_kgsl_gameopt_register_event_cb);

void oplus_kgsl_gameopt_unregister_event_cb(oplus_kgsl_gameopt_event_cb cb,
	void *priv)
{
	mutex_lock(&gameopt_subscriber_lock);
	if (gameopt_subscriber.cb == cb && gameopt_subscriber.priv == priv &&
		rcu_access_pointer(active_subscriber)) {
		RCU_INIT_POINTER(active_subscriber, NULL);
		synchronize_rcu();
		gameopt_subscriber.cb = NULL;
		gameopt_subscriber.priv = NULL;
	}
	mutex_unlock(&gameopt_subscriber_lock);
}
EXPORT_SYMBOL_GPL(oplus_kgsl_gameopt_unregister_event_cb);

void oplus_kgsl_gameopt_set_config(u32 tgid, u64 session_id,
	bool trace_enable, u32 delivery_mode, u32 type_mask,
	s32 frame_period)
{
	unsigned long irq_flags;
	bool active = tgid && session_id && frame_period > 0;
	u64 effective_session_id = active ? session_id : 0;
	bool effective_trace_enable = active && trace_enable;
	u32 effective_mode = active ? delivery_mode :
		OPLUS_KGSL_GAMEOPT_DELIVERY_FINISH;
	u32 effective_mask = active ? type_mask : 0;
	s32 effective_period = active ? frame_period : 0;

	raw_spin_lock_irqsave(&gameopt_lock, irq_flags);
	if (target_tgid != (active ? tgid : 0) ||
		target_session_id != effective_session_id ||
		target_delivery_mode != effective_mode ||
		target_type_mask != effective_mask ||
		target_frame_period != effective_period) {
		memset(&gameopt_stats, 0, sizeof(gameopt_stats));
		memset(gameopt_entries, 0, sizeof(gameopt_entries));
		memset(gameopt_contexts, 0, sizeof(gameopt_contexts));
	}
	WRITE_ONCE(target_tgid, active ? tgid : 0);
	target_session_id = effective_session_id;
	WRITE_ONCE(target_trace_enable, effective_trace_enable);
	target_delivery_mode = effective_mode;
	target_type_mask = effective_mask;
	WRITE_ONCE(target_frame_period, effective_period);
	raw_spin_unlock_irqrestore(&gameopt_lock, irq_flags);
}
EXPORT_SYMBOL_GPL(oplus_kgsl_gameopt_set_config);

void oplus_kgsl_gameopt_get_stats(struct oplus_kgsl_gameopt_stats *stats)
{
	unsigned long irq_flags;

	if (!stats)
		return;

	raw_spin_lock_irqsave(&gameopt_lock, irq_flags);
	*stats = gameopt_stats;
	raw_spin_unlock_irqrestore(&gameopt_lock, irq_flags);
}
EXPORT_SYMBOL_GPL(oplus_kgsl_gameopt_get_stats);
