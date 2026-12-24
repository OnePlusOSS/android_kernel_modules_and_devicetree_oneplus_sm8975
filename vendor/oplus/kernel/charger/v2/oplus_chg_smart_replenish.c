// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2020-2026 Oplus. All rights reserved.
 *
 * Smart Replenish: post-full replenishment policy in comm.
 * - idle_replenish: wired fast-charge (switch_ffc exit) + primary full below WARM,
 *   then wait_min dwell timer.
 * - thermal_replenish: primary full below WARM, temp-region switch with FV increase.
 * Shared gate (both): full temp region < WARM, charger online.
 * Once thermal starts in a plug session, idle is blocked until charger offline.
 */

#define pr_fmt(fmt) "[SMART_REPLENISH]([%s][%d]): " fmt, __func__, __LINE__

#include <linux/delay.h>
#include <linux/fs.h>
#include <linux/jiffies.h>
#include <linux/kernel.h>
#include <linux/ktime.h>
#include <linux/mutex.h>
#include <linux/proc_fs.h>
#include <linux/slab.h>
#include <linux/string.h>
#include <linux/uaccess.h>
#include <linux/version.h>
#include <linux/workqueue.h>

#if (LINUX_VERSION_CODE < KERNEL_VERSION(5, 17, 0))
#define pde_data(inode) PDE_DATA(inode)
#endif
#include <oplus_chg.h>
#include <oplus_chg_smart_replenish.h>
#include "oplus_chg_smart_replenish_comm_ops.h"
#include "../monitor/oplus_chg_track.h"

#define OPLUS_SMART_REPLENISH_IDLE_DT		"oplus_spec,idle_replenish"
#define OPLUS_SMART_REPLENISH_THERMAL_DT	"oplus_spec,thermal_replenish"
#define OPLUS_SMART_REPLENISH_IDLE_DT_ELEMS		6
#define OPLUS_SMART_REPLENISH_THERMAL_DT_ELEMS		4

/*
 * idle_replenish (6): enable, wait_min, interval_min, batt_cc_max, temp_min_c, temp_max_c
 * thermal_replenish (4): enable, fv_delta_mv, temp_min_c, temp_max_c
 *   omitted in DTS -> default <1 10 16 45>, thermal enabled for all projects
 * Omit idle property to disable idle.  Temp in Celsius, stored as mc (*10), [min, max).
 */
#define OPLUS_SMART_REPLENISH_THERMAL_ENABLE_DEFAULT		true
#define OPLUS_SMART_REPLENISH_THERMAL_FV_DELTA_MV_DEFAULT	10
#define OPLUS_SMART_REPLENISH_IDLE_WAIT_MIN_DEFAULT		30
#define OPLUS_SMART_REPLENISH_INTERVAL_MIN_DEFAULT		(24 * 60)
#define OPLUS_SMART_REPLENISH_BATT_CC_MAX_DEFAULT		100
#define OPLUS_SMART_REPLENISH_TEMP_MIN_C_DEFAULT		16
#define OPLUS_SMART_REPLENISH_TEMP_MAX_C_DEFAULT		45
#define OPLUS_SMART_REPLENISH_THERMAL_MAX_PER_SESSION		3
#define OPLUS_SMART_REPLENISH_DEFER_RETRY_SEC			60

#define OPLUS_SMART_REPLENISH_IDX_IDLE_ENABLE			0
#define OPLUS_SMART_REPLENISH_IDX_IDLE_WAIT_MIN			1
#define OPLUS_SMART_REPLENISH_IDX_IDLE_INTERVAL_MIN		2
#define OPLUS_SMART_REPLENISH_IDX_IDLE_BATT_CC_MAX		3
#define OPLUS_SMART_REPLENISH_IDX_IDLE_TEMP_MIN_C		4
#define OPLUS_SMART_REPLENISH_IDX_IDLE_TEMP_MAX_C		5

#define OPLUS_SMART_REPLENISH_IDX_THERMAL_ENABLE		0
#define OPLUS_SMART_REPLENISH_IDX_THERMAL_FV_DELTA_MV		1
#define OPLUS_SMART_REPLENISH_IDX_THERMAL_TEMP_MIN_C		2
#define OPLUS_SMART_REPLENISH_IDX_THERMAL_TEMP_MAX_C		3

enum oplus_smart_replenish_path {
	OPLUS_REPLENISH_PATH_NONE = 0,
	OPLUS_REPLENISH_PATH_IDLE,
	OPLUS_REPLENISH_PATH_THERMAL,
};

struct oplus_smart_replenish_cfg {
	bool idle_enable;
	bool thermal_enable;
	int idle_wait_min;
	int thermal_fv_delta_mv;
	int interval_min;
	int batt_cc_max;
	int idle_temp_min_mc;
	int idle_temp_max_mc;
	int thermal_temp_min_mc;
	int thermal_temp_max_mc;
};

struct oplus_smart_replenish_debug {
	bool enabled;
	bool use_fastchg_full;
	bool fastchg_full;
	bool use_mmi_allow;
	bool mmi_allow;
	bool bypass_interval;
	bool bypass_rechg_blk;
	int idle_wait_sec;
	int batt_temp_mc;
};

struct oplus_smart_replenish_track {
	bool episode_active;
	s64 repl_start_ts;
	int episode_start_rm;
	int episode_start_car_c;
	enum oplus_smart_replenish_path episode_path;
	int repl_total_car_c_mah;
	int repl_total_cap_mah;
	int idle_cnt;
	int thermal_cnt;
	int idle_cap_mah;
	int thermal_cap_mah;
};

struct oplus_smart_replenish {
	struct oplus_mms *comm_topic;
	struct device *dev;
	struct oplus_smart_replenish_cfg cfg;
	struct oplus_smart_replenish_debug debug;
	struct oplus_smart_replenish_track track;
	struct mutex lock;

	enum oplus_smart_replenish_state state;
	enum oplus_smart_replenish_path path;
	enum oplus_temp_region session_temp_region;
	time64_t last_replenish_time;

	/* One plugged post-primary-full cycle until charger offline */
	bool post_full_session;
	bool idle_superseded;
	bool idle_replenish_done;
	bool rechg_blocked_idle;

	int thermal_max_eff_fv_mv;
	int thermal_replenish_count;

	struct delayed_work idle_wait_work;
	struct proc_dir_entry *debug_proc;
};

static bool replenish_any_enabled(const struct oplus_smart_replenish_cfg *cfg)
{
	return cfg && (cfg->idle_enable || cfg->thermal_enable);
}

static const char *replenish_state_str(enum oplus_smart_replenish_state state)
{
	switch (state) {
	case OPLUS_REPLENISH_STATE_WAIT_IDLE:
		return "WAIT_IDLE";
	case OPLUS_REPLENISH_STATE_WAIT_THERMAL:
		return "WAIT_THERMAL";
	case OPLUS_REPLENISH_STATE_ACTIVE:
		return "ACTIVE";
	default:
		return "IDLE";
	}
}

static void replenish_log_session(struct oplus_smart_replenish *replenish,
				  const char *tag)
{
	if (!replenish || !tag)
		return;

	chg_debug("%s state=%s path=%d post_full=%d superseded=%d idle_done=%d rechg_blk=%d thermal_cnt=%d max_fv=%d last_ts=%lld full_region=%s\n",
		  tag, replenish_state_str(replenish->state), replenish->path,
		  replenish->post_full_session, replenish->idle_superseded,
		  replenish->idle_replenish_done, replenish->rechg_blocked_idle,
		  replenish->thermal_replenish_count, replenish->thermal_max_eff_fv_mv,
		  (long long)replenish->last_replenish_time,
		  oplus_comm_get_temp_region_str(replenish->session_temp_region));
}

static void replenish_log_status(const struct oplus_smart_replenish_status *st,
				 const char *tag)
{
	if (!st || !tag)
		return;

	chg_debug("%s region=%s cc=%d temp=%d wired=%d wls=%d fastchg_full=%d mmi_ok=%d rechg=%d vooc_norm=%d slow=%d over_time=%d anti=%d/%d\n",
		  tag, oplus_comm_get_temp_region_str(st->temp_region), st->batt_cc,
		  st->batt_temp, st->wired_online, st->wls_online, st->fastchg_full,
		  st->mmi_allows_start, st->rechging, st->vooc_by_normal_path,
		  st->slow_chg_enable, st->chging_over_time,
		  st->anti_expansion_warning, st->anti_expansion_error);
}

static bool replenish_batt_temp_in_span(int batt_temp_mc, int min_mc, int max_mc)
{
	return batt_temp_mc >= min_mc && batt_temp_mc < max_mc;
}

static bool replenish_parse_temp_range_c(u32 min_c, u32 max_c, int *min_mc, int *max_mc,
				       const char *tag)
{
	if (!min_mc || !max_mc)
		return false;
	if (min_c >= max_c) {
		chg_err("%s invalid temp range %u %u c\n", tag, min_c, max_c);
		return false;
	}
	*min_mc = (int)min_c * 10;
	*max_mc = (int)max_c * 10;
	return true;
}

static void replenish_cfg_init_defaults(struct oplus_smart_replenish_cfg *cfg)
{
	cfg->idle_enable = false;
	cfg->thermal_enable = OPLUS_SMART_REPLENISH_THERMAL_ENABLE_DEFAULT;
	cfg->idle_wait_min = OPLUS_SMART_REPLENISH_IDLE_WAIT_MIN_DEFAULT;
	cfg->thermal_fv_delta_mv = OPLUS_SMART_REPLENISH_THERMAL_FV_DELTA_MV_DEFAULT;
	cfg->interval_min = OPLUS_SMART_REPLENISH_INTERVAL_MIN_DEFAULT;
	cfg->batt_cc_max = OPLUS_SMART_REPLENISH_BATT_CC_MAX_DEFAULT;
	cfg->idle_temp_min_mc = OPLUS_SMART_REPLENISH_TEMP_MIN_C_DEFAULT * 10;
	cfg->idle_temp_max_mc = OPLUS_SMART_REPLENISH_TEMP_MAX_C_DEFAULT * 10;
	cfg->thermal_temp_min_mc = OPLUS_SMART_REPLENISH_TEMP_MIN_C_DEFAULT * 10;
	cfg->thermal_temp_max_mc = OPLUS_SMART_REPLENISH_TEMP_MAX_C_DEFAULT * 10;
}

static bool replenish_primary_full_temp_ok(const struct oplus_smart_replenish_cfg *cfg,
					   int batt_temp_mc)
{
	if (!cfg)
		return false;
	if (cfg->idle_enable &&
	    replenish_batt_temp_in_span(batt_temp_mc, cfg->idle_temp_min_mc,
					cfg->idle_temp_max_mc))
		return true;
	if (cfg->thermal_enable &&
	    replenish_batt_temp_in_span(batt_temp_mc, cfg->thermal_temp_min_mc,
					cfg->thermal_temp_max_mc))
		return true;
	return false;
}

static bool replenish_fill_status(struct oplus_smart_replenish *replenish,
				  struct oplus_smart_replenish_status *st)
{
	if (!replenish || !replenish->comm_topic || !st)
		return false;
	return oplus_comm_replenish_fill_status(replenish->comm_topic, st);
}

static bool replenish_charger_online(const struct oplus_smart_replenish_status *st)
{
	return st->wired_online || st->wls_online;
}

static void replenish_debug_clear(struct oplus_smart_replenish_debug *dbg)
{
	memset(dbg, 0, sizeof(*dbg));
	dbg->idle_wait_sec = -1;
	dbg->batt_temp_mc = -1;
}

static void replenish_debug_apply_status(struct oplus_smart_replenish *replenish,
					 struct oplus_smart_replenish_status *st)
{
	struct oplus_smart_replenish_debug *dbg = &replenish->debug;

	if (!dbg->enabled || !st)
		return;
	if (dbg->batt_temp_mc >= 0)
		st->batt_temp = dbg->batt_temp_mc;
	if (dbg->use_fastchg_full)
		st->fastchg_full = dbg->fastchg_full;
	if (dbg->use_mmi_allow)
		st->mmi_allows_start = dbg->mmi_allow;
}

/*
 * Shared gate (idle + thermal): primary-full temp region below WARM, charger online.
 */
static bool replenish_gate_shared(struct oplus_smart_replenish *replenish,
				  const struct oplus_smart_replenish_status *st,
				  enum oplus_temp_region full_region)
{
	(void)replenish;
	if (full_region >= TEMP_REGION_WARM) {
		chg_debug("shared gate reject: full_region=%s >= WARM\n",
			  oplus_comm_get_temp_region_str(full_region));
		return false;
	}
	if (!replenish_charger_online(st)) {
		chg_debug("shared gate reject: charger offline\n");
		return false;
	}
	return true;
}

static bool replenish_thermal_fv_above_max(struct oplus_smart_replenish *replenish,
					 enum oplus_temp_region prev,
					 enum oplus_temp_region curr)
{
	int eff_prev, eff_curr, delta;

	if (!replenish->comm_topic || prev == curr)
		return false;

	eff_prev = oplus_comm_replenish_get_eff_fv_mv(replenish->comm_topic, prev);
	eff_curr = oplus_comm_replenish_get_eff_fv_mv(replenish->comm_topic, curr);
	if (eff_prev <= 0 || eff_curr <= 0)
		return false;

	delta = eff_curr - replenish->thermal_max_eff_fv_mv;
	if (delta <= replenish->cfg.thermal_fv_delta_mv) {
		chg_info("thermal skip prev=%s eff=%d curr=%s eff=%d max_eff=%d delta=%d (need > max+delta)\n",
			 oplus_comm_get_temp_region_str(prev), eff_prev,
			 oplus_comm_get_temp_region_str(curr), eff_curr,
			 replenish->thermal_max_eff_fv_mv, delta);
		return false;
	}

	replenish->thermal_max_eff_fv_mv = eff_curr;
	chg_info("thermal FV above max prev=%s eff=%d curr=%s eff=%d new_max=%d delta=%d\n",
		 oplus_comm_get_temp_region_str(prev), eff_prev,
		 oplus_comm_get_temp_region_str(curr), eff_curr,
		 replenish->thermal_max_eff_fv_mv, delta);
	return true;
}

static bool replenish_start_deferred(const struct oplus_smart_replenish_status *st)
{
	return !st->mmi_allows_start || st->rechging;
}

static bool replenish_can_start(struct oplus_smart_replenish *replenish,
				const struct oplus_smart_replenish_status *st,
				enum oplus_smart_replenish_path path)
{
	if (!st->mmi_allows_start) {
		chg_info("start blocked: mmi protection active\n");
		return false;
	}
	if (st->rechging) {
		chg_info("start blocked: rechg active\n");
		return false;
	}
	if (path == OPLUS_REPLENISH_PATH_IDLE && replenish->rechg_blocked_idle &&
	    !(replenish->debug.enabled && replenish->debug.bypass_rechg_blk)) {
		chg_info("start blocked: idle disabled after rechg\n");
		return false;
	}
	return true;
}

static void replenish_schedule_defer_retry(struct oplus_smart_replenish *replenish)
{
	unsigned long delay_jiffies;

	if (replenish->state != OPLUS_REPLENISH_STATE_WAIT_IDLE)
		return;

	delay_jiffies = msecs_to_jiffies(OPLUS_SMART_REPLENISH_DEFER_RETRY_SEC * 1000);
	schedule_delayed_work(&replenish->idle_wait_work, delay_jiffies);
	chg_info("defer idle start, retry in %ds\n", OPLUS_SMART_REPLENISH_DEFER_RETRY_SEC);
}

static bool replenish_gate_interval(struct oplus_smart_replenish *replenish)
{
	time64_t now = ktime_get_real_seconds();

	if (replenish->debug.enabled && replenish->debug.bypass_interval)
		return true;
	if (replenish->last_replenish_time > 0 &&
	    now - replenish->last_replenish_time <
	    (time64_t)replenish->cfg.interval_min * 60) {
		chg_info("idle interval gate reject, last=%lld now=%lld\n",
			 (long long)replenish->last_replenish_time, (long long)now);
		return false;
	}

	return true;
}

static bool replenish_gate_idle_protections(struct oplus_smart_replenish *replenish,
					      const struct oplus_smart_replenish_status *st)
{
	if (st->batt_cc > replenish->cfg.batt_cc_max) {
		chg_debug("idle gate reject: batt_cc=%d max=%d\n", st->batt_cc,
			  replenish->cfg.batt_cc_max);
		return false;
	}
	if (st->chging_over_time) {
		chg_debug("idle gate reject: chging_over_time\n");
		return false;
	}
	if (st->anti_expansion_warning || st->anti_expansion_error) {
		chg_debug("idle gate reject: anti_expansion warn=%d err=%d\n",
			  st->anti_expansion_warning, st->anti_expansion_error);
		return false;
	}
	if (st->slow_chg_enable) {
		chg_debug("idle gate reject: slow_chg_enable\n");
		return false;
	}
	if (!replenish_batt_temp_in_span(st->batt_temp, replenish->cfg.idle_temp_min_mc,
					replenish->cfg.idle_temp_max_mc)) {
		chg_info("idle gate reject: batt_temp=%d range=[%d,%d)mc\n",
			 st->batt_temp, replenish->cfg.idle_temp_min_mc,
			 replenish->cfg.idle_temp_max_mc);
		return false;
	}
	return true;
}

static bool replenish_gate_idle_precond(struct oplus_smart_replenish *replenish)
{
	if (!replenish->cfg.idle_enable)
		return false;
	/*
	 * Once thermal has started this plug session, idle must stay off
	 * until charger offline (idle_superseded sticky + thermal_cnt).
	 */
	if (replenish->idle_superseded ||
	    replenish->thermal_replenish_count > 0) {
		chg_info("idle reject: superseded by thermal (superseded=%d thermal_cnt=%d)\n",
			 replenish->idle_superseded,
			 replenish->thermal_replenish_count);
		return false;
	}
	if (replenish->rechg_blocked_idle &&
	    !(replenish->debug.enabled && replenish->debug.bypass_rechg_blk)) {
		chg_info("idle reject: rechg blocked this plug session\n");
		return false;
	}
	return true;
}

static bool replenish_gate_idle_wired_ok(const struct oplus_smart_replenish_status *st)
{
	if (st->wls_online) {
		chg_info("idle reject: wireless charging\n");
		return false;
	}
	if (!st->wired_online) {
		chg_debug("idle reject: wired offline\n");
		return false;
	}
	if (!st->fastchg_full) {
		chg_info("idle reject: fastchg_full=0 (need wired switch_ffc exit)\n");
		return false;
	}
	if (st->vooc_by_normal_path) {
		chg_info("idle reject: vooc_by_normal_path\n");
		return false;
	}
	return true;
}

static bool replenish_gate_idle(struct oplus_smart_replenish *replenish,
				const struct oplus_smart_replenish_status *st,
				bool at_arm)
{
	if (!replenish_gate_idle_precond(replenish))
		return false;
	if (!replenish_gate_shared(replenish, st, replenish->session_temp_region))
		return false;
	if (!replenish_gate_idle_wired_ok(st))
		return false;
	if (at_arm && !replenish_gate_interval(replenish))
		return false;
	return replenish_gate_idle_protections(replenish, st);
}

/*
 * Thermal gate only (no fastchg_full / vooc_by_normal_path / wired-only):
 *   a) primary-full region < WARM  (session_temp_region, via replenish_gate_shared)
 *   b) charger online (wired or wls)
 *   c) temp region switched and eff(curr) > session max_eff_fv + fv_delta_mv
 *   d) thermal count < OPLUS_SMART_REPLENISH_THERMAL_MAX_PER_SESSION per plug
 */
static bool replenish_gate_thermal(struct oplus_smart_replenish *replenish,
				   const struct oplus_smart_replenish_status *st,
				   enum oplus_temp_region prev,
				   enum oplus_temp_region curr)
{
	if (!replenish->cfg.thermal_enable)
		return false;
	if (!replenish_gate_shared(replenish, st, replenish->session_temp_region))
		return false;
	if (!replenish_batt_temp_in_span(st->batt_temp, replenish->cfg.thermal_temp_min_mc,
					replenish->cfg.thermal_temp_max_mc)) {
		chg_info("thermal gate reject: batt_temp=%d range=[%d,%d)mc\n",
			 st->batt_temp, replenish->cfg.thermal_temp_min_mc,
			 replenish->cfg.thermal_temp_max_mc);
		return false;
	}
	if (prev == curr)
		return false;
	if (replenish->thermal_replenish_count >=
	    OPLUS_SMART_REPLENISH_THERMAL_MAX_PER_SESSION) {
		chg_info("thermal gate reject: count=%d max=%d\n",
			 replenish->thermal_replenish_count,
			 OPLUS_SMART_REPLENISH_THERMAL_MAX_PER_SESSION);
		return false;
	}
	return replenish_thermal_fv_above_max(replenish, prev, curr);
}

static bool replenish_is_waiting_state(enum oplus_smart_replenish_state state)
{
	return state == OPLUS_REPLENISH_STATE_WAIT_IDLE ||
	       state == OPLUS_REPLENISH_STATE_WAIT_THERMAL;
}

static void replenish_cancel_idle_timer(struct oplus_smart_replenish *replenish)
{
	cancel_delayed_work(&replenish->idle_wait_work);
}

static void replenish_track_reset(struct oplus_smart_replenish *replenish)
{
	if (!replenish)
		return;

	memset(&replenish->track, 0, sizeof(replenish->track));
}

static int replenish_track_read_car_c(struct oplus_smart_replenish *replenish)
{
	int car_c;

	if (!replenish || !replenish->comm_topic)
		return -EINVAL;

	car_c = oplus_comm_replenish_get_car_c_mah(replenish->comm_topic);
	return car_c;
}

static void replenish_track_episode_start(struct oplus_smart_replenish *replenish,
					enum oplus_smart_replenish_path path)
{
	struct oplus_smart_replenish_track *track;
	int car_c;

	if (!replenish)
		return;

	track = &replenish->track;
	if (track->episode_active)
		return;

	if (track->repl_start_ts <= 0)
		track->repl_start_ts = ktime_get_real_seconds();

	track->episode_active = true;
	track->episode_path = path;
	track->episode_start_rm = oplus_comm_replenish_get_batt_rm(replenish->comm_topic);
	car_c = replenish_track_read_car_c(replenish);
	track->episode_start_car_c = car_c >= 0 ? car_c : 0;
}

static void replenish_track_episode_close(struct oplus_smart_replenish *replenish)
{
	struct oplus_smart_replenish_track *track;
	int end_rm, end_car_c, delta_rm, delta_car_c, seg_cap;

	if (!replenish)
		return;

	track = &replenish->track;
	if (!track->episode_active)
		return;

	end_rm = oplus_comm_replenish_get_batt_rm(replenish->comm_topic);
	end_car_c = replenish_track_read_car_c(replenish);
	delta_rm = end_rm - track->episode_start_rm;
	if (end_car_c >= 0)
		delta_car_c = end_car_c - track->episode_start_car_c;
	else
		delta_car_c = 0;
	if (delta_rm < 0)
		delta_rm = 0;
	if (delta_car_c < 0)
		delta_car_c = 0;

	track->repl_total_cap_mah += delta_rm;
	track->repl_total_car_c_mah += delta_car_c;
	seg_cap = delta_car_c > 0 ? delta_car_c : delta_rm;

	if (track->episode_path == OPLUS_REPLENISH_PATH_IDLE) {
		track->idle_cnt++;
		track->idle_cap_mah += seg_cap;
	} else if (track->episode_path == OPLUS_REPLENISH_PATH_THERMAL) {
		track->thermal_cnt++;
		track->thermal_cap_mah += seg_cap;
	}

	track->episode_active = false;
	track->episode_path = OPLUS_REPLENISH_PATH_NONE;
}

static void replenish_track_upload_session(struct oplus_smart_replenish *replenish)
{
	struct oplus_smart_replenish_track *track;
	struct oplus_smart_replenish_track_session session;

	if (!replenish)
		return;

	track = &replenish->track;
	if (track->idle_cnt <= 0 && track->thermal_cnt <= 0)
		return;

	memset(&session, 0, sizeof(session));
	session.repl_start_ts = track->repl_start_ts;
	session.repl_end_ts = ktime_get_real_seconds();
	session.repl_total_car_c_mah = track->repl_total_car_c_mah;
	session.repl_total_cap_mah = track->repl_total_cap_mah;
	session.idle_cnt = track->idle_cnt;
	session.thermal_cnt = track->thermal_cnt;
	session.idle_cap_mah = track->idle_cap_mah;
	session.thermal_cap_mah = track->thermal_cap_mah;

	oplus_chg_track_upload_smart_replenish_session(&session);
}

static void replenish_clear_post_full_session(struct oplus_smart_replenish *replenish)
{
	replenish->post_full_session = false;
	replenish->idle_superseded = false;
	replenish->idle_replenish_done = false;
}

static void replenish_reset_session(struct oplus_smart_replenish *replenish)
{
	if (!replenish)
		return;

	replenish_log_session(replenish, "reset_session");
	replenish_cancel_idle_timer(replenish);
	replenish_track_reset(replenish);
	replenish->state = OPLUS_REPLENISH_STATE_IDLE;
	replenish->path = OPLUS_REPLENISH_PATH_NONE;
	replenish_clear_post_full_session(replenish);
}

static void replenish_enter_thermal_listen(struct oplus_smart_replenish *replenish)
{
	replenish_cancel_idle_timer(replenish);
	replenish->state = OPLUS_REPLENISH_STATE_WAIT_THERMAL;
	replenish->path = OPLUS_REPLENISH_PATH_THERMAL;
	chg_info("enter thermal listen (post_full=%d idle_done=%d)\n",
		 replenish->post_full_session, replenish->idle_replenish_done);
}

static void replenish_start(struct oplus_smart_replenish *replenish,
			    enum oplus_temp_region fv_region,
			    enum oplus_smart_replenish_path path,
			    const struct oplus_smart_replenish_status *st)
{
	if (!replenish->comm_topic || !st)
		return;
	if (!replenish_can_start(replenish, st, path))
		return;

	replenish_cancel_idle_timer(replenish);
	replenish->path = path;
	replenish->state = OPLUS_REPLENISH_STATE_ACTIVE;
	replenish_track_episode_start(replenish, path);
	if (path == OPLUS_REPLENISH_PATH_THERMAL) {
		replenish->thermal_replenish_count++;
		/* Block idle for the rest of this plug session. */
		replenish->idle_superseded = true;
	}
	chg_info("start path=%d fv_region=%s thermal_cnt=%d idle_superseded=%d\n",
		 path, oplus_comm_get_temp_region_str(fv_region),
		 replenish->thermal_replenish_count, replenish->idle_superseded);
	oplus_comm_replenish_resume_charging(replenish->comm_topic, fv_region);
}

static void replenish_try_thermal(struct oplus_smart_replenish *replenish,
				  enum oplus_temp_region prev,
				  enum oplus_temp_region curr)
{
	struct oplus_smart_replenish_status st;
	bool from_idle_wait;

	if (!replenish_is_waiting_state(replenish->state)) {
		chg_debug("thermal skip: state=%s not in wait state\n",
			  replenish_state_str(replenish->state));
		return;
	}
	if (!replenish_fill_status(replenish, &st)) {
		chg_debug("thermal skip: fill_status failed\n");
		return;
	}
	replenish_debug_apply_status(replenish, &st);

	from_idle_wait = (replenish->state == OPLUS_REPLENISH_STATE_WAIT_IDLE);
	chg_debug("thermal try %s -> %s state=%s\n",
		  oplus_comm_get_temp_region_str(prev),
		  oplus_comm_get_temp_region_str(curr),
		  replenish_state_str(replenish->state));
	replenish_log_status(&st, "thermal try");

	if (!replenish_gate_thermal(replenish, &st, prev, curr)) {
		chg_debug("thermal gate reject %s -> %s\n",
			  oplus_comm_get_temp_region_str(prev),
			  oplus_comm_get_temp_region_str(curr));
		return;
	}
	if (!replenish_can_start(replenish, &st, OPLUS_REPLENISH_PATH_THERMAL)) {
		if (replenish_start_deferred(&st))
			chg_info("thermal deferred: keep listening\n");
		return;
	}

	if (from_idle_wait)
		chg_info("thermal preempts idle wait\n");
	else
		chg_info("thermal starts from listen, block idle this plug session\n");

	/* idle_superseded set inside replenish_start(PATH_THERMAL) */
	replenish_start(replenish, curr, OPLUS_REPLENISH_PATH_THERMAL, &st);
}

static bool replenish_idle_timer_skip_locked(struct oplus_smart_replenish *replenish,
					     struct oplus_smart_replenish_status *st)
{
	if (replenish->state != OPLUS_REPLENISH_STATE_WAIT_IDLE)
		return true;
	if (replenish->idle_superseded ||
	    replenish->thermal_replenish_count > 0) {
		chg_info("idle timer skip: thermal already preempted (superseded=%d thermal_cnt=%d)\n",
			 replenish->idle_superseded,
			 replenish->thermal_replenish_count);
		return true;
	}
	if (!replenish_fill_status(replenish, st)) {
		chg_debug("idle timer skip: fill_status failed\n");
		return true;
	}
	replenish_debug_apply_status(replenish, st);
	replenish_log_status(st, "idle timer");
	return false;
}

static void replenish_idle_timer_defer_or_reset(struct oplus_smart_replenish *replenish,
						const struct oplus_smart_replenish_status *st)
{
	if (replenish_start_deferred(st))
		replenish_schedule_defer_retry(replenish);
	else
		replenish_reset_session(replenish);
}

static void replenish_idle_wait_work(struct work_struct *work)
{
	struct delayed_work *dwork = to_delayed_work(work);
	struct oplus_smart_replenish *replenish =
		container_of(dwork, struct oplus_smart_replenish, idle_wait_work);
	struct oplus_smart_replenish_status st;

	mutex_lock(&replenish->lock);
	if (replenish_idle_timer_skip_locked(replenish, &st))
		goto out;
	if (!replenish_gate_idle(replenish, &st, false)) {
		chg_info("idle gate reject at timeout\n");
		if (!replenish->rechg_blocked_idle)
			replenish_idle_timer_defer_or_reset(replenish, &st);
		else
			replenish_reset_session(replenish);
		goto out;
	}
	if (!replenish_can_start(replenish, &st, OPLUS_REPLENISH_PATH_IDLE)) {
		replenish_idle_timer_defer_or_reset(replenish, &st);
		goto out;
	}

	replenish_start(replenish, st.temp_region, OPLUS_REPLENISH_PATH_IDLE, &st);
out:
	mutex_unlock(&replenish->lock);
}

static void replenish_arm_idle_timer(struct oplus_smart_replenish *replenish)
{
	unsigned long delay_jiffies;

	replenish->state = OPLUS_REPLENISH_STATE_WAIT_IDLE;
	replenish->path = OPLUS_REPLENISH_PATH_IDLE;
	if (replenish->debug.enabled && replenish->debug.idle_wait_sec > 0)
		delay_jiffies = msecs_to_jiffies(replenish->debug.idle_wait_sec * 1000);
	else
		delay_jiffies = msecs_to_jiffies(replenish->cfg.idle_wait_min * 60 * 1000);
	schedule_delayed_work(&replenish->idle_wait_work, delay_jiffies);
	chg_info("idle timer started (%s)\n",
		 (replenish->debug.enabled && replenish->debug.idle_wait_sec > 0) ?
		 "debug sec" : "dts min");
}

static bool replenish_primary_full_validate(struct oplus_smart_replenish *replenish,
					    struct oplus_smart_replenish_status *st)
{
	if (!replenish_any_enabled(&replenish->cfg))
		return false;
	if (!replenish_fill_status(replenish, st))
		return false;
	replenish_debug_apply_status(replenish, st);
	if (!replenish_primary_full_temp_ok(&replenish->cfg, st->batt_temp)) {
		chg_info("primary full skip: batt_temp=%d idle=[%d,%d)mc thermal=[%d,%d)mc idle_en=%d thermal_en=%d\n",
			 st->batt_temp, replenish->cfg.idle_temp_min_mc,
			 replenish->cfg.idle_temp_max_mc,
			 replenish->cfg.thermal_temp_min_mc,
			 replenish->cfg.thermal_temp_max_mc,
			 replenish->cfg.idle_enable, replenish->cfg.thermal_enable);
		return false;
	}
	if (!replenish_charger_online(st)) {
		chg_debug("primary full skip: charger offline\n");
		return false;
	}
	return true;
}

static void replenish_primary_full_arm_session(struct oplus_smart_replenish *replenish,
					       const struct oplus_smart_replenish_status *st)
{
	int eff_fv;

	eff_fv = oplus_comm_replenish_get_eff_fv_mv(replenish->comm_topic, st->temp_region);
	replenish->thermal_max_eff_fv_mv = eff_fv > 0 ? eff_fv : 0;
	replenish->post_full_session = true;
	replenish->idle_superseded = false;
	replenish->idle_replenish_done = false;
	replenish->session_temp_region = st->temp_region;
	chg_info("primary full region=%s wired=%d wls=%d idle_en=%d thermal_en=%d\n",
		 oplus_comm_get_temp_region_str(st->temp_region),
		 st->wired_online, st->wls_online,
		 replenish->cfg.idle_enable, replenish->cfg.thermal_enable);
	if (replenish->cfg.idle_enable)
		chg_info("primary full idle context: fastchg_full=%d vooc_norm=%d\n",
			 st->fastchg_full, st->vooc_by_normal_path);
	replenish_log_status(st, "primary full");
	replenish_log_session(replenish, "primary full armed");
}

static bool replenish_primary_full_try_arm_idle(struct oplus_smart_replenish *replenish,
					      const struct oplus_smart_replenish_status *st)
{
	if (!replenish->cfg.idle_enable)
		return false;
	if (!replenish_gate_idle(replenish, st, true)) {
		chg_info("idle not armed at primary full\n");
		return false;
	}
	replenish_arm_idle_timer(replenish);
	return true;
}

static void replenish_on_primary_full(struct oplus_smart_replenish *replenish)
{
	struct oplus_smart_replenish_status st;

	if (!replenish_primary_full_validate(replenish, &st))
		return;
	replenish_primary_full_arm_session(replenish, &st);
	if (replenish_primary_full_try_arm_idle(replenish, &st))
		return;
	if (replenish->cfg.thermal_enable)
		replenish_enter_thermal_listen(replenish);
	else
		replenish_reset_session(replenish);
}

static bool replenish_on_active_full_done(struct oplus_smart_replenish *replenish)
{
	enum oplus_smart_replenish_path done_path;

	if (replenish->state != OPLUS_REPLENISH_STATE_ACTIVE)
		return false;

	replenish_track_episode_close(replenish);
	done_path = replenish->path;
	replenish->last_replenish_time = ktime_get_real_seconds();
	oplus_comm_replenish_finish_session(replenish->comm_topic);
	chg_info("smart replenish done, path=%d last_ts=%lld\n", done_path,
		 (long long)replenish->last_replenish_time);

	if (done_path == OPLUS_REPLENISH_PATH_IDLE &&
	    replenish->cfg.thermal_enable && replenish->post_full_session) {
		replenish->idle_replenish_done = true;
		replenish->idle_superseded = false;
		replenish_enter_thermal_listen(replenish);
		chg_info("idle done, keep listening for thermal\n");
		return true;
	}

	replenish_cancel_idle_timer(replenish);
	replenish->state = OPLUS_REPLENISH_STATE_IDLE;
	replenish->path = OPLUS_REPLENISH_PATH_NONE;
	/*
	 * Thermal (or other non-idle) done: keep idle_superseded if set so
	 * idle cannot re-arm / debug-trigger for the rest of this plug.
	 */
	if (done_path == OPLUS_REPLENISH_PATH_THERMAL)
		replenish->idle_superseded = true;
	replenish->idle_replenish_done = true;
	return true;
}

static int replenish_read_dt_u32_array(struct device_node *node, const char *prop,
				       u32 *arr, int expect_elems)
{
	int count, rc;

	if (!node || !prop || !arr || expect_elems <= 0)
		return -EINVAL;

	count = of_property_count_elems_of_size(node, prop, sizeof(u32));
	if (count <= 0)
		return count ? count : -ENOENT;
	if (count != expect_elems) {
		chg_err("%s expects %d u32, got %d\n", prop, expect_elems, count);
		return -EINVAL;
	}

	rc = of_property_read_u32_array(node, prop, arr, expect_elems);
	if (rc) {
		chg_err("read %s failed, rc=%d\n", prop, rc);
		return rc;
	}

	return 0;
}

static void replenish_log_parsed_cfg(struct device_node *node,
				   const struct oplus_smart_replenish_cfg *cfg,
				   bool idle_present, bool thermal_present)
{
	const char *node_name = node && node->full_name ? node->full_name : "unknown";

	if (!replenish_any_enabled(cfg)) {
		chg_info("smart replenish: not support on %s (idle_present=%d thermal_present=%d, both disabled)\n",
			 node_name, idle_present, thermal_present);
		return;
	}

	chg_info("smart replenish: dts parsed on %s\n", node_name);
	if (idle_present) {
		chg_info("  idle: en=%d wait=%dmin interval=%dmin cc_max=%d temp=[%d,%d)mc\n",
			 cfg->idle_enable, cfg->idle_wait_min, cfg->interval_min,
			 cfg->batt_cc_max, cfg->idle_temp_min_mc, cfg->idle_temp_max_mc);
	}
	if (cfg->thermal_enable) {
		chg_info("  thermal: en=%d fv_delta=%dmV temp=[%d,%d)mc%s\n",
			 cfg->thermal_enable, cfg->thermal_fv_delta_mv,
			 cfg->thermal_temp_min_mc, cfg->thermal_temp_max_mc,
			 thermal_present ? "" : " (dts default)");
	}
}

static int replenish_parse_idle_dt(struct device_node *node,
				   struct oplus_smart_replenish_cfg *cfg,
				   bool *idle_present)
{
	u32 idle[OPLUS_SMART_REPLENISH_IDLE_DT_ELEMS] = { 0 };
	int rc;

	*idle_present = false;
	rc = replenish_read_dt_u32_array(node, OPLUS_SMART_REPLENISH_IDLE_DT,
					 idle, OPLUS_SMART_REPLENISH_IDLE_DT_ELEMS);
	if (rc == -ENOENT)
		return 0;
	if (rc)
		return rc;

	*idle_present = true;
	cfg->idle_enable = !!idle[OPLUS_SMART_REPLENISH_IDX_IDLE_ENABLE];
	cfg->idle_wait_min = (int)idle[OPLUS_SMART_REPLENISH_IDX_IDLE_WAIT_MIN];
	cfg->interval_min = (int)idle[OPLUS_SMART_REPLENISH_IDX_IDLE_INTERVAL_MIN];
	cfg->batt_cc_max = (int)idle[OPLUS_SMART_REPLENISH_IDX_IDLE_BATT_CC_MAX];
	if (!replenish_parse_temp_range_c(
		    idle[OPLUS_SMART_REPLENISH_IDX_IDLE_TEMP_MIN_C],
		    idle[OPLUS_SMART_REPLENISH_IDX_IDLE_TEMP_MAX_C],
		    &cfg->idle_temp_min_mc, &cfg->idle_temp_max_mc,
		    OPLUS_SMART_REPLENISH_IDLE_DT))
		return -EINVAL;
	return 0;
}

static int replenish_parse_thermal_dt(struct device_node *node,
				      struct oplus_smart_replenish_cfg *cfg,
				      bool *thermal_present)
{
	u32 thermal[OPLUS_SMART_REPLENISH_THERMAL_DT_ELEMS] = { 0 };
	int rc;

	*thermal_present = false;
	rc = replenish_read_dt_u32_array(node, OPLUS_SMART_REPLENISH_THERMAL_DT,
					 thermal, OPLUS_SMART_REPLENISH_THERMAL_DT_ELEMS);
	if (rc == -ENOENT)
		return 0;
	if (rc)
		return rc;

	*thermal_present = true;
	cfg->thermal_enable = !!thermal[OPLUS_SMART_REPLENISH_IDX_THERMAL_ENABLE];
	cfg->thermal_fv_delta_mv =
		(int)thermal[OPLUS_SMART_REPLENISH_IDX_THERMAL_FV_DELTA_MV];
	if (!replenish_parse_temp_range_c(
		    thermal[OPLUS_SMART_REPLENISH_IDX_THERMAL_TEMP_MIN_C],
		    thermal[OPLUS_SMART_REPLENISH_IDX_THERMAL_TEMP_MAX_C],
		    &cfg->thermal_temp_min_mc, &cfg->thermal_temp_max_mc,
		    OPLUS_SMART_REPLENISH_THERMAL_DT))
		return -EINVAL;
	return 0;
}

static int oplus_smart_replenish_parse_dt(struct device_node *node,
					  struct oplus_smart_replenish_cfg *cfg)
{
	bool idle_present = false;
	bool thermal_present = false;
	int rc;

	if (!node || !cfg)
		return -EINVAL;

	replenish_cfg_init_defaults(cfg);

	rc = replenish_parse_idle_dt(node, cfg, &idle_present);
	if (rc)
		return rc;

	rc = replenish_parse_thermal_dt(node, cfg, &thermal_present);
	if (rc)
		return rc;

	replenish_log_parsed_cfg(node, cfg, idle_present, thermal_present);
	return 0;
}

struct oplus_smart_replenish *
oplus_smart_replenish_attach(struct oplus_mms *comm_topic,
			     struct device *dev,
			     struct device_node *node)
{
	struct oplus_smart_replenish *replenish;
	struct oplus_smart_replenish_cfg cfg;

	if (!comm_topic || !dev || !node) {
		chg_err("attach invalid args\n");
		return NULL;
	}

	if (oplus_smart_replenish_parse_dt(node, &cfg)) {
		chg_err("smart replenish: not support, parse dts failed on %s\n",
			node->full_name ? node->full_name : "unknown");
		return NULL;
	}
	if (!replenish_any_enabled(&cfg)) {
		chg_info("smart replenish: not support, feature disabled on %s\n",
			 node->full_name ? node->full_name : "unknown");
		return NULL;
	}

	replenish = devm_kzalloc(dev, sizeof(*replenish), GFP_KERNEL);
	if (!replenish) {
		chg_err("attach alloc failed\n");
		return NULL;
	}

	replenish->comm_topic = comm_topic;
	replenish->dev = dev;
	replenish->cfg = cfg;
	mutex_init(&replenish->lock);
	replenish->state = OPLUS_REPLENISH_STATE_IDLE;
	replenish_debug_clear(&replenish->debug);
	replenish_track_reset(replenish);
	INIT_DELAYED_WORK(&replenish->idle_wait_work, replenish_idle_wait_work);

	chg_info("smart replenish: attach ok idle=%d wait=%dmin thermal=%d fv_delta=%dmV interval=%dmin cc_max=%d idle_temp=[%d,%d)mc thermal_temp=[%d,%d)mc\n",
		 cfg.idle_enable, cfg.idle_wait_min, cfg.thermal_enable,
		 cfg.thermal_fv_delta_mv, cfg.interval_min, cfg.batt_cc_max,
		 cfg.idle_temp_min_mc, cfg.idle_temp_max_mc,
		 cfg.thermal_temp_min_mc, cfg.thermal_temp_max_mc);

	return replenish;
}

void oplus_smart_replenish_detach(struct oplus_smart_replenish *replenish)
{
	if (!replenish)
		return;
	oplus_smart_replenish_debug_proc_remove(replenish);
	mutex_lock(&replenish->lock);
	replenish_reset_session(replenish);
	mutex_unlock(&replenish->lock);
	cancel_delayed_work_sync(&replenish->idle_wait_work);
}

void oplus_smart_replenish_on_batt_full(struct oplus_smart_replenish *replenish)
{
	/* Called after CHG_FULL_VOTER stops charging, not from UI-only full report. */
	if (!replenish || !replenish_any_enabled(&replenish->cfg))
		return;

	mutex_lock(&replenish->lock);
	chg_info("on_batt_full enter state=%s path=%d\n",
		 replenish_state_str(replenish->state), replenish->path);

	if (replenish_on_active_full_done(replenish))
		goto out;

	if (replenish_is_waiting_state(replenish->state)) {
		chg_debug("on_batt_full ignored in wait state=%s\n",
			  replenish_state_str(replenish->state));
		goto out;
	}

	if (replenish->state == OPLUS_REPLENISH_STATE_IDLE &&
	    replenish->post_full_session) {
		/* One plug-in post-full cycle only; keep ACTIVE completion from re-arming. */
		chg_debug("on_batt_full ignored duplicate primary full\n");
		goto out;
	}

	if (replenish->state != OPLUS_REPLENISH_STATE_IDLE) {
		chg_debug("on_batt_full reset stale state=%s\n",
			  replenish_state_str(replenish->state));
		replenish_reset_session(replenish);
	}

	replenish_on_primary_full(replenish);
out:
	mutex_unlock(&replenish->lock);
}

void oplus_smart_replenish_on_temp_region_changed(struct oplus_smart_replenish *replenish,
						  enum oplus_temp_region prev,
						  enum oplus_temp_region curr)
{
	if (!replenish || !replenish_any_enabled(&replenish->cfg))
		return;
	if (prev == curr)
		return;

	mutex_lock(&replenish->lock);
	chg_debug("on_temp_region_changed %s -> %s state=%s\n",
		  oplus_comm_get_temp_region_str(prev),
		  oplus_comm_get_temp_region_str(curr),
		  replenish_state_str(replenish->state));

	replenish_try_thermal(replenish, prev, curr);
	mutex_unlock(&replenish->lock);
}

static void replenish_rechg_to_thermal_or_idle(struct oplus_smart_replenish *replenish)
{
	if (replenish->cfg.thermal_enable && replenish->post_full_session)
		replenish_enter_thermal_listen(replenish);
	else
		replenish->state = OPLUS_REPLENISH_STATE_IDLE;
}

static void replenish_rechg_handle_active(struct oplus_smart_replenish *replenish)
{
	replenish_track_episode_close(replenish);
	oplus_comm_replenish_finish_session(replenish->comm_topic);
	replenish_cancel_idle_timer(replenish);
	replenish->path = OPLUS_REPLENISH_PATH_NONE;
	replenish_rechg_to_thermal_or_idle(replenish);
}

static void replenish_rechg_handle_wait_idle(struct oplus_smart_replenish *replenish)
{
	replenish_cancel_idle_timer(replenish);
	/* Do not clear idle_superseded if thermal already ran this plug. */
	if (replenish->thermal_replenish_count <= 0)
		replenish->idle_superseded = false;
	replenish_rechg_to_thermal_or_idle(replenish);
}

void oplus_smart_replenish_on_rechg_start(struct oplus_smart_replenish *replenish)
{
	if (!replenish || !replenish_any_enabled(&replenish->cfg))
		return;

	mutex_lock(&replenish->lock);
	replenish->rechg_blocked_idle = true;
	chg_info("rechg priority: block idle, state=%s path=%d\n",
		 replenish_state_str(replenish->state), replenish->path);

	/* ACTIVE: check_rechg returns early via is_active(); keep as safety net */
	if (replenish->state == OPLUS_REPLENISH_STATE_ACTIVE)
		replenish_rechg_handle_active(replenish);
	else if (replenish->state == OPLUS_REPLENISH_STATE_WAIT_IDLE)
		replenish_rechg_handle_wait_idle(replenish);
	mutex_unlock(&replenish->lock);
}

void oplus_smart_replenish_on_charger_offline(struct oplus_smart_replenish *replenish)
{
	if (!replenish)
		return;
	mutex_lock(&replenish->lock);
	if (replenish->state == OPLUS_REPLENISH_STATE_IDLE &&
	    !replenish->post_full_session)
		goto out;
	chg_info("charger offline, cancel state=%s post_full=%d\n",
		 replenish_state_str(replenish->state), replenish->post_full_session);
	if (replenish->state == OPLUS_REPLENISH_STATE_ACTIVE)
		replenish_track_episode_close(replenish);
	replenish_track_upload_session(replenish);
	replenish->rechg_blocked_idle = false;
	replenish->thermal_max_eff_fv_mv = 0;
	replenish->thermal_replenish_count = 0;
	replenish_reset_session(replenish);
out:
	mutex_unlock(&replenish->lock);
}

bool oplus_smart_replenish_is_active(struct oplus_smart_replenish *replenish)
{
	return replenish &&
	       READ_ONCE(replenish->state) == OPLUS_REPLENISH_STATE_ACTIVE;
}

enum oplus_smart_replenish_state
oplus_smart_replenish_get_state(struct oplus_smart_replenish *replenish)
{
	if (!replenish)
		return OPLUS_REPLENISH_STATE_IDLE;
	return READ_ONCE(replenish->state);
}

#define REPLENISH_DBG_NO_OVERRIDE	(-1)

static int replenish_debug_parse_set(struct oplus_smart_replenish *replenish,
				     const char *buf)
{
	struct oplus_smart_replenish_debug *dbg = &replenish->debug;
	int fastchg_full, mmi_allow, bypass_interval, bypass_rechg_blk;
	int idle_wait_sec, batt_temp_mc;

	if (sscanf(buf, "set,%d,%d,%d,%d,%d,%d",
		   &fastchg_full, &mmi_allow, &bypass_interval, &bypass_rechg_blk,
		   &idle_wait_sec, &batt_temp_mc) != 6)
		return -EINVAL;

	if (fastchg_full >= 0) {
		dbg->use_fastchg_full = true;
		dbg->fastchg_full = !!fastchg_full;
	}
	if (mmi_allow >= 0) {
		dbg->use_mmi_allow = true;
		dbg->mmi_allow = !!mmi_allow;
	}
	if (bypass_interval >= 0)
		dbg->bypass_interval = !!bypass_interval;
	if (bypass_rechg_blk >= 0)
		dbg->bypass_rechg_blk = !!bypass_rechg_blk;
	if (idle_wait_sec >= 0)
		dbg->idle_wait_sec = idle_wait_sec;
	if (batt_temp_mc >= 0)
		dbg->batt_temp_mc = batt_temp_mc;

	chg_info("debug set fastchg=%d mmi=%d bypass_int=%d bypass_rechg=%d wait_s=%d temp_mc=%d\n",
		 dbg->use_fastchg_full ? dbg->fastchg_full : REPLENISH_DBG_NO_OVERRIDE,
		 dbg->use_mmi_allow ? dbg->mmi_allow : REPLENISH_DBG_NO_OVERRIDE,
		 dbg->bypass_interval, dbg->bypass_rechg_blk,
		 dbg->idle_wait_sec, dbg->batt_temp_mc);
	return 0;
}

static int replenish_debug_trigger_idle(struct oplus_smart_replenish *replenish)
{
	struct oplus_smart_replenish_status st;

	if (replenish->state == OPLUS_REPLENISH_STATE_ACTIVE ||
	    replenish->idle_superseded ||
	    replenish->thermal_replenish_count > 0) {
		chg_info("idle reject: superseded by thermal (debug trigger, state=%s superseded=%d thermal_cnt=%d)\n",
			 replenish_state_str(replenish->state),
			 replenish->idle_superseded,
			 replenish->thermal_replenish_count);
		return -EPERM;
	}
	if (!replenish_fill_status(replenish, &st))
		return -EIO;
	replenish_debug_apply_status(replenish, &st);
	if (!replenish_gate_idle(replenish, &st, false) ||
	    !replenish_can_start(replenish, &st, OPLUS_REPLENISH_PATH_IDLE))
		return -EPERM;
	replenish_start(replenish, st.temp_region, OPLUS_REPLENISH_PATH_IDLE, &st);
	return 0;
}

static int replenish_debug_trigger_thermal(struct oplus_smart_replenish *replenish,
					   const char *buf)
{
	int prev, curr;

	if (sscanf(buf, "trigger,thermal,%d,%d", &prev, &curr) != 2)
		return -EINVAL;
	if (prev < TEMP_REGION_COLD || prev >= TEMP_REGION_MAX ||
	    curr < TEMP_REGION_COLD || curr >= TEMP_REGION_MAX)
		return -EINVAL;
	replenish_try_thermal(replenish, prev, curr);
	return 0;
}

static int replenish_debug_parse_trigger(struct oplus_smart_replenish *replenish,
					 const char *buf)
{
	if (!strncmp(buf, "trigger,primary_full", 20)) {
		replenish_on_primary_full(replenish);
		return 0;
	}
	if (!strncmp(buf, "trigger,idle", 12))
		return replenish_debug_trigger_idle(replenish);
	if (!strncmp(buf, "trigger,thermal,", 16))
		return replenish_debug_trigger_thermal(replenish, buf);
	if (!strncmp(buf, "trigger,full_done", 17)) {
		if (!replenish_on_active_full_done(replenish))
			return -EINVAL;
		return 0;
	}
	return -EINVAL;
}

static ssize_t replenish_debug_dispatch_locked(struct oplus_smart_replenish *replenish,
					       char *cmd, size_t count)
{
	int rc;

	if (!strcmp(cmd, "off")) {
		replenish_debug_clear(&replenish->debug);
		chg_info("debug mode off, overrides cleared\n");
		return (ssize_t)count;
	}
	if (!strcmp(cmd, "on")) {
		replenish->debug.enabled = true;
		replenish->debug.idle_wait_sec = REPLENISH_DBG_NO_OVERRIDE;
		replenish->debug.batt_temp_mc = REPLENISH_DBG_NO_OVERRIDE;
		chg_info("debug mode on\n");
		return (ssize_t)count;
	}
	if (!replenish->debug.enabled)
		return -EPERM;
	if (!strncmp(cmd, "set,", 4)) {
		rc = replenish_debug_parse_set(replenish, cmd);
		return rc ? rc : (ssize_t)count;
	}
	if (!strncmp(cmd, "trigger,", 8)) {
		rc = replenish_debug_parse_trigger(replenish, cmd);
		return rc ? rc : (ssize_t)count;
	}

	chg_err("debug unknown cmd: %s\n", cmd);
	return -EINVAL;
}

static ssize_t replenish_debug_write(struct oplus_smart_replenish *replenish,
				     const char *buf, size_t count)
{
	char cmd[128];
	ssize_t rc;

	if (!replenish || !buf || count == 0)
		return -EINVAL;
	if (count >= sizeof(cmd))
		return -EINVAL;

	memcpy(cmd, buf, count);
	cmd[count] = '\0';
	if (cmd[count - 1] == '\n')
		cmd[count - 1] = '\0';

	mutex_lock(&replenish->lock);
	rc = replenish_debug_dispatch_locked(replenish, cmd, count);
	mutex_unlock(&replenish->lock);
	return rc;
}

static ssize_t replenish_debug_read(struct oplus_smart_replenish *replenish,
				    char *buf, size_t count, loff_t *pos)
{
	struct oplus_smart_replenish_debug *dbg;
	ssize_t len;

	if (!replenish || !buf || !pos)
		return -EINVAL;
	if (*pos > 0)
		return 0;

	mutex_lock(&replenish->lock);
	dbg = &replenish->debug;
	len = scnprintf(buf, count,
			"=== smart_replenish debug ===\n"
			"write 'on'  : enter debug\n"
			"write 'off' : exit debug, clear overrides\n"
			"write set,<fastchg>,<mmi>,<bypass_int>,<bypass_rechg>,<idle_wait_s>,<batt_temp_mc>\n"
			"  -1 = do not override that field; 0/1 for bool fields\n"
			"write trigger,primary_full | trigger,idle | trigger,thermal,<prev>,<curr> | trigger,full_done\n"
			"---\n"
			"debug_en=%d state=%s path=%d post_full=%d thermal_cnt=%d max_fv=%d\n"
			"idle_temp_mc=[%d,%d) thermal_temp_mc=[%d,%d) idle_wait_min=%d interval_min=%d\n"
			"ov_fastchg=%d(%d) ov_mmi=%d(%d) bypass_int=%d bypass_rechg=%d idle_wait_s=%d ov_temp_mc=%d\n",
			dbg->enabled,
			replenish_state_str(replenish->state), replenish->path,
			replenish->post_full_session, replenish->thermal_replenish_count,
			replenish->thermal_max_eff_fv_mv,
			replenish->cfg.idle_temp_min_mc, replenish->cfg.idle_temp_max_mc,
			replenish->cfg.thermal_temp_min_mc, replenish->cfg.thermal_temp_max_mc,
			replenish->cfg.idle_wait_min, replenish->cfg.interval_min,
			dbg->use_fastchg_full, dbg->fastchg_full,
			dbg->use_mmi_allow, dbg->mmi_allow,
			dbg->bypass_interval, dbg->bypass_rechg_blk,
			dbg->idle_wait_sec, dbg->batt_temp_mc);
	mutex_unlock(&replenish->lock);
	*pos = len;
	return len;
}

#define REPLENISH_DBG_PROC_BUF_LEN 128

static ssize_t replenish_debug_proc_write(struct file *file,
					  const char __user *user_buf,
					  size_t len, loff_t *data)
{
	struct oplus_smart_replenish *replenish = pde_data(file_inode(file));
	char buf[REPLENISH_DBG_PROC_BUF_LEN];
	ssize_t rc;

	if (!replenish)
		return -ENODEV;
	if (len < 1 || len >= REPLENISH_DBG_PROC_BUF_LEN)
		return -EINVAL;
	if (copy_from_user(buf, user_buf, len))
		return -EFAULT;

	buf[len] = '\0';
	rc = replenish_debug_write(replenish, buf, len);
	return rc < 0 ? rc : (ssize_t)len;
}

static ssize_t replenish_debug_proc_read(struct file *file,
					 char __user *user_buf,
					 size_t count, loff_t *off)
{
	struct oplus_smart_replenish *replenish = pde_data(file_inode(file));
	char buf[1024];
	ssize_t len;

	if (!replenish)
		return -ENODEV;

	len = replenish_debug_read(replenish, buf, sizeof(buf), off);
	if (len <= 0)
		return len;
	if (copy_to_user(user_buf, buf, len))
		return -EFAULT;
	return len;
}

#if (LINUX_VERSION_CODE < KERNEL_VERSION(5, 10, 0))
static const struct file_operations replenish_debug_proc_ops = {
	.write = replenish_debug_proc_write,
	.read = replenish_debug_proc_read,
	.owner = THIS_MODULE,
};
#else
static const struct proc_ops replenish_debug_proc_ops = {
	.proc_write = replenish_debug_proc_write,
	.proc_read = replenish_debug_proc_read,
	.proc_lseek = noop_llseek,
};
#endif

int oplus_smart_replenish_debug_proc_init(struct proc_dir_entry *parent,
					  struct oplus_smart_replenish *replenish)
{
	if (!parent || !replenish)
		return -EINVAL;
	if (replenish->debug_proc)
		return 0;

	replenish->debug_proc = proc_create_data("smart_replenish_debug", 0644,
					       parent, &replenish_debug_proc_ops,
					       replenish);
	if (!replenish->debug_proc) {
		chg_err("create smart_replenish_debug proc failed\n");
		return -ENOMEM;
	}

	chg_info("smart_replenish_debug proc created\n");
	return 0;
}

void oplus_smart_replenish_debug_proc_remove(struct oplus_smart_replenish *replenish)
{
	if (!replenish || !replenish->debug_proc)
		return;

	proc_remove(replenish->debug_proc);
	replenish->debug_proc = NULL;
}
