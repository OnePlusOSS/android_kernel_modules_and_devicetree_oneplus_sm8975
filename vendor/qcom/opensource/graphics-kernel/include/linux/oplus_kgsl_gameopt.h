/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef _OPLUS_KGSL_GAMEOPT_H_
#define _OPLUS_KGSL_GAMEOPT_H_

#include <linux/bits.h>
#include <linux/types.h>

#define OPLUS_KGSL_GAMEOPT_FRAME_VERSION 2

enum oplus_kgsl_gameopt_delivery_mode {
	OPLUS_KGSL_GAMEOPT_DELIVERY_FINISH = 0,
	OPLUS_KGSL_GAMEOPT_DELIVERY_TYPE,
};

enum oplus_kgsl_gameopt_event_type {
	OPLUS_KGSL_GAMEOPT_EVENT_QUEUED = 0,
	OPLUS_KGSL_GAMEOPT_EVENT_READY,
	OPLUS_KGSL_GAMEOPT_EVENT_SUBMITTED,
	OPLUS_KGSL_GAMEOPT_EVENT_RETIRED,
	OPLUS_KGSL_GAMEOPT_EVENT_FINISH,
};

#define OPLUS_KGSL_GAMEOPT_TYPE_QUEUED BIT(0)
#define OPLUS_KGSL_GAMEOPT_TYPE_READY BIT(1)
#define OPLUS_KGSL_GAMEOPT_TYPE_SUBMITTED BIT(2)
#define OPLUS_KGSL_GAMEOPT_TYPE_RETIRED BIT(3)
#define OPLUS_KGSL_GAMEOPT_TYPE_REQUIRED \
	(OPLUS_KGSL_GAMEOPT_TYPE_QUEUED | OPLUS_KGSL_GAMEOPT_TYPE_READY | \
	 OPLUS_KGSL_GAMEOPT_TYPE_SUBMITTED | OPLUS_KGSL_GAMEOPT_TYPE_RETIRED)

struct oplus_kgsl_gameopt_frame {
	u32 version;
	u32 tgid;
	u32 context_id;
	u32 timestamp;
	u32 flags;
	u32 requeue_count;
	u32 inflight;
	u64 session_id;
	u64 queued_ns;
	u64 ready_ns;
	u64 submitted_ns;
	u64 retired_ns;
	u64 prev_retired_ns;
	u64 submitted_to_rb_ticks;
	u64 sop_ticks;
	u64 eop_ticks;
	u64 active_ticks;
	u64 retired_on_gmu_ticks;
};

struct oplus_kgsl_gameopt_event {
	u32 type;
	u64 timestamp_ns;
	struct oplus_kgsl_gameopt_frame frame;
};

struct oplus_kgsl_gameopt_stats {
	u64 alloc_drop_count;
	u64 ready_miss_count;
	u64 submitted_miss_count;
	u64 retired_miss_count;
	u64 timeout_reclaim_count;
};

struct oplus_kgsl_gameopt_dcvs_config {
	u32 target_fps;
	u32 min_gpu_freq_mhz;
	u32 max_gpu_freq_mhz;
	u32 penalty_up;
	u32 num_samples_up;
	u32 strict_frame;
};

typedef void (*oplus_kgsl_gameopt_event_cb)(
	const struct oplus_kgsl_gameopt_event *event, void *priv);

int oplus_kgsl_gameopt_register_event_cb(oplus_kgsl_gameopt_event_cb cb,
	void *priv);
void oplus_kgsl_gameopt_unregister_event_cb(oplus_kgsl_gameopt_event_cb cb,
	void *priv);
void oplus_kgsl_gameopt_set_config(u32 tgid, u64 session_id,
	bool trace_enable, u32 delivery_mode, u32 type_mask,
	s32 frame_period);
void oplus_kgsl_gameopt_get_stats(struct oplus_kgsl_gameopt_stats *stats);
int oplus_kgsl_gameopt_request_deadline_boost(u32 tgid, u64 session_id,
	u32 context_id);
int oplus_kgsl_gameopt_apply_dcvs_profile(u32 tgid, u64 session_id,
	const struct oplus_kgsl_gameopt_dcvs_config *config);
int oplus_kgsl_gameopt_clear_dcvs_profile(u32 tgid, u64 session_id);

#endif /* _OPLUS_KGSL_GAMEOPT_H_ */
