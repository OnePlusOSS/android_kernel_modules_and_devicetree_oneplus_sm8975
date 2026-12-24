// SPDX-License-Identifier: GPL-2.0-only
/*
 * batt_parallel.c — standalone dual-gauge parallel ibat derating path.
 *
 * Logic is copied from oplus_parallel.c: parallel_curr_spec_check_work and
 * oplus_chg_is_parellel_ibat_over_spec (and their DT / temp / anti-shake deps).
 * No MOS / switching HAL; always uses dual-gauge ratio curr-limit path.
 *
 * Built when CONFIG_OPLUS_CHG_PARALLEL is off. DT: compatible "oplus,batt-parallel"
 * with parallel_bat_table / oplus,bat_decidegc as oplus_parallel.c.
 */
#define pr_fmt(fmt) "[BATT_parallel]([%s][%d]): " fmt, __func__, __LINE__

#include <linux/delay.h>
#include <linux/kernel.h>
#include <linux/mutex.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/of_platform.h>
#include <linux/platform_device.h>
#include <linux/version.h>
#include <linux/kconfig.h>
#include <linux/miscdevice.h>
#include <linux/limits.h>
#include <linux/slab.h>
#include <linux/uaccess.h>
#include <linux/sched/clock.h>
#include <linux/timekeeping.h>
#include <linux/time64.h>
#include <oplus_chg.h>
#include <oplus_chg_monitor.h>
#include <oplus_chg_module.h>
#include "monitor/oplus_chg_track.h"
#include <oplus_chg_vooc.h>
#include <oplus_chg_ufcs.h>
#include <oplus_chg_pps.h>
#include <oplus_chg_wls.h>
#include <oplus_chg_voter.h>
#include <oplus_mms.h>
#include <oplus_mms_gauge.h>
#include <oplus_mms_wired.h>
#include "oplus_parallel.h"

#define OPLUS_CHG_GET_SUB_CURRENT	_IOWR('M', 1, char[256])
#define OPLUS_CHG_GET_SUB_VOLTAGE	_IOWR('M', 2, char[256])
#define OPLUS_CHG_GET_SUB_SOC		_IOWR('M', 3, char[256])
#define OPLUS_CHG_GET_SUB_TEMPERATURE	_IOWR('M', 4, char[256])
#define OPLUS_CHG_GET_PARALLEL_SUPPORT	_IOWR('M', 5, char[256])
#define OPLUS_CHG_GET_MAIN_CURRENT	_IOWR('M', 6, char[256])

#define HYSTERISIS_DECIDEGC		20
#define HYSTERISIS_DECIDEGC_0C		5
#define RATIO_ACC			100
#define OUT_OF_BALANCE_COUNT		10
/* consecutive cycles before committing a more-restrictive spec index */
#define SPEC_INDEX_UP_CONFIRM_COUNT	10
/* consecutive spec-check cycles before gauge-fault derating applies */
#define TOTAL_BRANCH_GAUGE_FAULT_STREAK_MAX	3
/* healthy-branch cap when peer gauge reads disconnected (%) */
#define TOTAL_BRANCH_HEALTHY_BRANCH_CAP_PCT	100
/* sub gauge I2C fault derate — cap at healthy (main) branch limit × this (%) */
#define TOTAL_BRANCH_SUB_ZERO_BOOST_CAP_PCT	120
/* branch ibat within ±threshold (mA) — suspect gauge disconnect */
#define TOTAL_BRANCH_IBAT_NEAR_ZERO_MA		100
/* min pack chg current (mA) to treat near/sub-zero reads as gauge fault */
#define TOTAL_BRANCH_FAULT_MIN_CHG_IBAT_MA	4000
/* CW2217 UVLO threshold per device_abnormal spec (mV) */
#define TOTAL_BRANCH_UVLO_VOLT_MV		2500
#define BATT_PAR_TRACK_REASON_LEN		512
#define BATT_PAR_TRACK_UPLOAD_MAX		10
#define BATT_PAR_TRACK_UPLOAD_PERIOD		(24 * 3600)

enum batt_par_track_reason {
	BATT_PAR_TRACK_UNBALANCE,
	BATT_PAR_TRACK_CHARGE_SLOW,
	BATT_PAR_TRACK_CHARGER_INFO,
	BATT_PAR_TRACK_DEVICE_ABNORMAL,
	BATT_PAR_TRACK_I2C_ERROR,
	BATT_PAR_TRACK_REASON_MAX,
};

struct batt_par_chg_power_snap {
	int chg_power_mw;
	int main_ibat_ma;
	int sub_ibat_ma;
	int batt_volt;
	int sub_batt_volt;
	int main_batt_soc;
	int sub_batt_soc;
	int main_batt_temp;
	int sub_batt_temp;
	int target_curr_limit;
	int i_ratio;
	time64_t record_time_s;
};

struct batt_par_daily_chg_track {
	time64_t window_start_time;
	int max_power_mw;
	struct batt_par_chg_power_snap snap;
};

#define OPLUS_CHG_UPDATE_INTERVAL(time) round_jiffies_relative(msecs_to_jiffies((time) * 1000))
#define CURR_SPEC_CHECK_TIME		1
#define CURR_SPEC_CHECK_SUBS_RETRY_MS	200
#define CURR_STEP			100
/* Hold last voted pack limit while raw tgt stays within ±half step (anti ping-pong). */
#define CURR_LIMIT_HYST_MA		(CURR_STEP / 2)

#define PARALLEL_BOUNDS_LEGACY		0u
#define PARALLEL_BOUNDS_TEMP_RANGE	1u
#define PARALLEL_TEMP_BOUNDS_MAX	16
#define PARALLEL_ZONE_RANK_MAX		10

#define MAIN_STATUS_CHG			1
#define SUB_STATUS_CHG			2
#define ALL_STATUS_CHG			3

enum {
	MAIN_TEMP_INIT,
	SUB_TEMP_INIT,
	ALL_TEMP_INIT
};

enum {
	BATTERY_STATUS__REMOVED,
	BATTERY_STATUS__LOW_TEMP,
	BATTERY_STATUS__COLD_TEMP,
	BATTERY_STATUS__LITTLE_COLD_TEMP,
	BATTERY_STATUS__COOL_TEMP,
	BATTERY_STATUS__LITTLE_COOL_TEMP,
	BATTERY_STATUS__LITTLE_COOL_HIGH_TEMP,
	BATTERY_STATUS__NORMAL_LOW_TEMP,
	BATTERY_STATUS__NORMAL_HIGH_TEMP,
	BATTERY_STATUS__WARM_TEMP,
	BATTERY_STATUS__HIGH_TEMP,
	BATTERY_STATUS__INVALID
};

struct batt_spec {
	int volt;
	int main_curr;
	int sub_curr;
};

#define BATT_SPEC_U32_COUNT	(sizeof(struct batt_spec) / sizeof(u32))
#define BATT_PAR_IOBUF_SIZE	128

struct parallel_bat_table {
	struct batt_spec *batt_table;
	int length;
};

struct parallel_zone_name_def {
	const char *ufcs;
	const char *legacy;
	int st;
};

struct batt_parallel_ctx {
	struct device *dev;
	struct delayed_work curr_spec_work;
	bool removing;

	struct oplus_mms *gauge_topic;
	struct oplus_mms *main_gauge_topic;
	struct oplus_mms *sub_gauge_topic;
	struct oplus_mms *wired_topic;
	struct oplus_mms *wls_topic;
	struct mms_subscribe *gauge_subs;
	struct mms_subscribe *main_gauge_subs;
	struct mms_subscribe *sub_gauge_subs;
	struct mms_subscribe *wired_subs;
	struct mms_subscribe *wls_subs;

	struct oplus_mms *batt_topic;

	struct parallel_bat_table *parallel_bat_data;
	int anti_shake_bound[BATTERY_STATUS__INVALID];
	int main_bat_decidegc[BATTERY_STATUS__INVALID];
	int sub_bat_decidegc[BATTERY_STATUS__INVALID];

	u32 parallel_bat_bounds_style;
	int parallel_temp_bounds[PARALLEL_TEMP_BOUNDS_MAX];
	int parallel_temp_bound_cnt;
	int parallel_region_cnt;
	int parallel_region_status[PARALLEL_ZONE_RANK_MAX];

	bool normal_chg_check;

	u32 track_unbalance_high;
	u32 track_unbalance_low;
	int unbalance_count;

	int batt_volt;
	int sub_batt_volt;
	int main_ibat_ma;
	int sub_ibat_ma;
	int main_batt_temp;
	int sub_batt_temp;
	int main_batt_soc;
	int sub_batt_soc;
	bool gauge_parallel_total_branch;
	bool wired_online;
	bool wls_online;

	u8 total_branch_near_zero_streak;
	u8 total_branch_sub_gauge_i2c_fault_streak;
	int pre_spec_index;
	int pre_sub_spec_index;
	int spec_up_pending_index;
	int sub_spec_up_pending_index;
	u8 spec_up_confirm_count;
	u8 sub_spec_up_confirm_count;
	int main_tbatt_status;
	int sub_tbatt_status;
	int main_pre_shake;
	int sub_pre_shake;

	int target_curr_limit;
	int batt_spec_status;
	bool charge_slow_active;
	bool device_abnormal_active;
	bool sub_ibat_i2c_error_active;
	int sub_ibat_read_rc;
	u8 sub_ibat_i2c_error_streak;
	atomic_t file_opened;
};

static struct batt_parallel_ctx *g_batt_parallel_chip;

static void parallel_variables_reset(struct batt_parallel_ctx *chip);
static time64_t parallel_track_get_system_time_s(void);

static int parallel_negate_curr(int curr_ma)
{
	if (curr_ma == INT_MIN)
		return INT_MAX;
	return -curr_ma;
}

static int parallel_curr_ratio(int main_curr_now, int sub_curr_now)
{
	s64 total_curr = (s64)main_curr_now + (s64)sub_curr_now;

	if (total_curr == 0)
		return 0;

	return (int)(((s64)main_curr_now * RATIO_ACC) / total_curr);
}

static bool parallel_ibat_near_zero(int ibat_ma)
{
	return ibat_ma >= -TOTAL_BRANCH_IBAT_NEAR_ZERO_MA &&
	       ibat_ma <= TOTAL_BRANCH_IBAT_NEAR_ZERO_MA;
}

/*
 * Real CW2217 bus fault vs bringup/sleep not-ready (same as cw2217_is_i2c_bus_error).
 * -EBUSY: branch asleep or driver suspended — not a bus fault.
 * -EAGAIN: hw bringup not finished — not a bus fault.
 */
static bool parallel_sub_ibat_read_is_i2c_error(int rc)
{
	if (rc >= 0)
		return false;
	if (rc == -EAGAIN || rc == -EBUSY)
		return false;
	return true;
}

static bool parallel_chg_online(struct batt_parallel_ctx *chip)
{
	if (!chip)
		return false;

	return chip->wired_online || chip->wls_online;
}

static void parallel_curr_spec_work_sched(struct batt_parallel_ctx *chip)
{
	if (!chip || chip->removing)
		return;
	if (parallel_chg_online(chip))
		schedule_delayed_work(&chip->curr_spec_work, 0);
}

static void parallel_present_update(struct batt_parallel_ctx *chip,
				    bool *present, bool online)
{
	bool was_online;

	if (!chip || !present || *present == online)
		return;

	was_online = parallel_chg_online(chip);
	*present = online;
	if (was_online && !parallel_chg_online(chip))
		parallel_variables_reset(chip);
	chg_info("wired_online:%d wls_online:%d\n",
		 chip->wired_online, chip->wls_online);
	parallel_curr_spec_work_sched(chip);
}

static const char* const batt_temp_table[BATTERY_STATUS__INVALID] = {
	[BATTERY_STATUS__REMOVED]		= "NA",
	[BATTERY_STATUS__LOW_TEMP]		= "very_cold_temp",
	[BATTERY_STATUS__COLD_TEMP]		= "cold_temp",
	[BATTERY_STATUS__LITTLE_COLD_TEMP]	= "little_cold_temp",
	[BATTERY_STATUS__COOL_TEMP]		= "cool_temp",
	[BATTERY_STATUS__LITTLE_COOL_TEMP]	= "little_cool_temp",
	[BATTERY_STATUS__LITTLE_COOL_HIGH_TEMP]	= "little_cool_high_temp",
	[BATTERY_STATUS__NORMAL_LOW_TEMP]	= "normal_low_temp",
	[BATTERY_STATUS__NORMAL_HIGH_TEMP]	= "normal_high_temp",
	[BATTERY_STATUS__WARM_TEMP]		= "warm_temp",
	[BATTERY_STATUS__HIGH_TEMP]		= "NA",
};

static const struct parallel_zone_name_def parallel_zone_cold_to_warm[] = {
	{ "strategy_temp_very_cold", "very_cold_temp", BATTERY_STATUS__LOW_TEMP },
	{ "strategy_temp_cold", "cold_temp", BATTERY_STATUS__COLD_TEMP },
	{ "strategy_temp_little_cold", "little_cold_temp", BATTERY_STATUS__LITTLE_COLD_TEMP },
	{ "strategy_temp_cool", "cool_temp", BATTERY_STATUS__COOL_TEMP },
	{ "strategy_temp_little_cool", "little_cool_temp", BATTERY_STATUS__LITTLE_COOL_TEMP },
	{ "strategy_temp_little_cool_high", "little_cool_high_temp",
	  BATTERY_STATUS__LITTLE_COOL_HIGH_TEMP },
	{ "strategy_temp_normal_low", "normal_low_temp", BATTERY_STATUS__NORMAL_LOW_TEMP },
	{ "strategy_temp_normal_high", "normal_high_temp", BATTERY_STATUS__NORMAL_HIGH_TEMP },
	{ "strategy_temp_warm", "warm_temp", BATTERY_STATUS__WARM_TEMP },
};

static void parallel_set_bat_decidegc_default(struct batt_parallel_ctx *chip)
{
	chip->anti_shake_bound[BATTERY_STATUS__LOW_TEMP] = -190;
	chip->anti_shake_bound[BATTERY_STATUS__COLD_TEMP] = -100;
	chip->anti_shake_bound[BATTERY_STATUS__LITTLE_COLD_TEMP] = 0;
	chip->anti_shake_bound[BATTERY_STATUS__COOL_TEMP] = 50;
	chip->anti_shake_bound[BATTERY_STATUS__LITTLE_COOL_TEMP] = 120;
	chip->anti_shake_bound[BATTERY_STATUS__LITTLE_COOL_HIGH_TEMP] = 160;
	chip->anti_shake_bound[BATTERY_STATUS__NORMAL_LOW_TEMP] = 210;
	chip->anti_shake_bound[BATTERY_STATUS__NORMAL_HIGH_TEMP] = 380;
	chip->anti_shake_bound[BATTERY_STATUS__WARM_TEMP] = 440;
	chip->anti_shake_bound[BATTERY_STATUS__HIGH_TEMP] = 530;
}

static void parallel_init_parallel_temp_threshold(struct batt_parallel_ctx *chip, int init_type)
{
	int i;

	if (!chip)
		return;
	if (init_type == MAIN_TEMP_INIT || init_type == ALL_TEMP_INIT) {
		for (i = BATTERY_STATUS__HIGH_TEMP; i >= BATTERY_STATUS__LOW_TEMP; i--)
			chip->main_bat_decidegc[i] = chip->anti_shake_bound[i];
	}
	if (init_type == SUB_TEMP_INIT || init_type == ALL_TEMP_INIT) {
		for (i = BATTERY_STATUS__HIGH_TEMP; i >= BATTERY_STATUS__LOW_TEMP; i--)
			chip->sub_bat_decidegc[i] = chip->anti_shake_bound[i];
	}
}

static bool parallel_mms_topic_charging(const char *name, u32 item_id)
{
	struct oplus_mms *topic;
	union mms_msg_data data = { 0 };
	int rc;

	topic = oplus_mms_get_by_name(name);
	if (!topic)
		return false;

	rc = oplus_mms_get_item_data(topic, item_id, &data, false);
	return !rc && !!data.intval;
}

static int parallel_get_wired_real_chg_type(struct batt_parallel_ctx *chip)
{
	union mms_msg_data data = { 0 };
	int rc;

	if (!chip || !chip->wired_topic)
		return OPLUS_CHG_USB_TYPE_UNKNOWN;

	rc = oplus_mms_get_item_data(chip->wired_topic, WIRED_ITEM_REAL_CHG_TYPE,
				     &data, false);
	if (rc >= 0)
		return data.intval;

	rc = oplus_mms_get_item_data(chip->wired_topic, WIRED_ITEM_CHG_TYPE,
				     &data, false);
	if (rc < 0)
		return OPLUS_CHG_USB_TYPE_UNKNOWN;
	return data.intval;
}

/*
 * Buck-side types: hardware already on normal/PD/QC path even if CPA protocol
 * name is still UFCS/PPS/PPS-online.
 */
static bool parallel_wired_on_buck_path(int chg_type)
{
	switch (chg_type) {
	case OPLUS_CHG_USB_TYPE_SDP:
	case OPLUS_CHG_USB_TYPE_DCP:
	case OPLUS_CHG_USB_TYPE_CDP:
	case OPLUS_CHG_USB_TYPE_PD:
	case OPLUS_CHG_USB_TYPE_PD_DRP:
	case OPLUS_CHG_USB_TYPE_PD_SDP:
	case OPLUS_CHG_USB_TYPE_QC2:
	case OPLUS_CHG_USB_TYPE_QC3:
	case OPLUS_CHG_USB_TYPE_ACA:
	case OPLUS_CHG_USB_TYPE_C:
	case OPLUS_CHG_USB_TYPE_APPLE_BRICK_ID:
		return true;
	default:
		return false;
	}
}

static bool parallel_proto_fastchg_really_active(int real_type, int expected_proto)
{
	if (parallel_wired_on_buck_path(real_type))
		return false;
	if (real_type == OPLUS_CHG_USB_TYPE_UNKNOWN)
		return false;

	return real_type == expected_proto;
}

static bool parallel_vooc_fastchg_really_active(int real_type)
{
	if (parallel_wired_on_buck_path(real_type))
		return false;
	if (real_type == OPLUS_CHG_USB_TYPE_UNKNOWN)
		return false;

	return real_type == OPLUS_CHG_USB_TYPE_VOOC ||
	       real_type == OPLUS_CHG_USB_TYPE_SVOOC;
}

static bool parallel_fastchg_active(struct batt_parallel_ctx *chip)
{
	int real_type;
	bool active;

	if (!chip)
		return false;

	real_type = parallel_get_wired_real_chg_type(chip);

	if (oplus_vooc_get_fastchg_started()) {
		active = parallel_vooc_fastchg_really_active(real_type);
		if (!active)
			chg_info("vooc fastchg but real=%s, use buck fcc\n",
				 oplus_wired_get_chg_type_str(real_type));
		return active;
	}
	if (parallel_mms_topic_charging("ufcs", UFCS_ITEM_CHARGING)) {
		active = parallel_proto_fastchg_really_active(real_type,
							    OPLUS_CHG_USB_TYPE_UFCS);
		if (!active)
			chg_info("ufcs charging but real=%s, use buck fcc\n",
				 oplus_wired_get_chg_type_str(real_type));
		return active;
	}
	if (parallel_mms_topic_charging("pps", PPS_ITEM_CHARGING)) {
		active = parallel_proto_fastchg_really_active(real_type,
							    OPLUS_CHG_USB_TYPE_PD_PPS);
		if (!active)
			chg_info("pps charging but real=%s, use buck fcc\n",
				 oplus_wired_get_chg_type_str(real_type));
		return active;
	}
	if (chip->wls_online &&
	    parallel_mms_topic_charging("wireless", WLS_ITEM_FASTCHG_STATUS))
		return true;
	return false;
}

static int parallel_fill_batt_table_named(struct batt_parallel_ctx *chip,
					  struct device_node *tn, const char *prop, int st)
{
	int rc, elem_cnt, j;
	u32 *raw = NULL;
	struct parallel_bat_table *p;

	if (!chip || !tn || !prop)
		return -EINVAL;
	rc = of_property_count_elems_of_size(tn, prop, sizeof(u32));
	if (rc <= 0 || rc % BATT_SPEC_U32_COUNT)
		return -EINVAL;
	elem_cnt = rc;
	p = &chip->parallel_bat_data[st];
	if (p->batt_table)
		return 0;
	p->length = elem_cnt / BATT_SPEC_U32_COUNT;
	p->batt_table = devm_kzalloc(chip->dev, p->length * sizeof(*p->batt_table), GFP_KERNEL);
	if (!p->batt_table) {
		p->length = 0;
		return -ENOMEM;
	}
	raw = kcalloc(elem_cnt, sizeof(*raw), GFP_KERNEL);
	if (!raw) {
		devm_kfree(chip->dev, p->batt_table);
		p->batt_table = NULL;
		p->length = 0;
		return -ENOMEM;
	}
	rc = of_property_read_u32_array(tn, prop, raw, elem_cnt);
	if (rc < 0) {
		kfree(raw);
		devm_kfree(chip->dev, p->batt_table);
		p->batt_table = NULL;
		p->length = 0;
		return rc;
	}
	for (j = 0; j < p->length; j++) {
		p->batt_table[j].volt = (int)raw[j * BATT_SPEC_U32_COUNT];
		p->batt_table[j].main_curr = (int)raw[j * BATT_SPEC_U32_COUNT + 1];
		p->batt_table[j].sub_curr = (int)raw[j * BATT_SPEC_U32_COUNT + 2];
		chg_info("%s row %d: v=%d main=%d sub=%d\n", prop, j,
			 p->batt_table[j].volt, p->batt_table[j].main_curr, p->batt_table[j].sub_curr);
	}
	kfree(raw);
	return 0;
}

static int parallel_load_one_zone_pair(struct batt_parallel_ctx *chip,
				       struct device_node *tn,
				       const struct parallel_zone_name_def *zd)
{
	int rc;

	rc = parallel_fill_batt_table_named(chip, tn, zd->ufcs, zd->st);
	if (rc == 0)
		return 0;
	return parallel_fill_batt_table_named(chip, tn, zd->legacy, zd->st);
}

static bool parallel_load_temp_range_zone_tables(struct batt_parallel_ctx *chip,
						struct device_node *tn, int r)
{
	int start, rr, loaded;
	const struct parallel_zone_name_def *zd;

	if (!chip || !tn || r < 1 || r > (int)ARRAY_SIZE(parallel_zone_cold_to_warm))
		return false;

	for (start = 0; start + r <= (int)ARRAY_SIZE(parallel_zone_cold_to_warm); start++) {
		loaded = 0;
		for (rr = 0; rr < r; rr++) {
			zd = &parallel_zone_cold_to_warm[start + rr];
			if (parallel_load_one_zone_pair(chip, tn, zd) < 0)
				break;
			chip->parallel_region_status[rr] = zd->st;
			loaded++;
		}
		if (loaded == r) {
			chg_info("temp_range zones: R=%d start_rank=%d\n", r, start);
			return true;
		}
		for (rr = 0; rr < loaded; rr++) {
			zd = &parallel_zone_cold_to_warm[start + rr];
			if (chip->parallel_bat_data[zd->st].batt_table) {
				devm_kfree(chip->dev, chip->parallel_bat_data[zd->st].batt_table);
				chip->parallel_bat_data[zd->st].batt_table = NULL;
				chip->parallel_bat_data[zd->st].length = 0;
			}
		}
	}
	chg_err("temp_range: no contiguous zone set matches R=%d\n", r);
	return false;
}

static void parallel_finish_temp_range_anti_shake(struct batt_parallel_ctx *chip)
{
	int r;

	parallel_set_bat_decidegc_default(chip);
	for (r = 0; r < chip->parallel_region_cnt; r++)
		chip->anti_shake_bound[chip->parallel_region_status[r]] =
			chip->parallel_temp_bounds[r];
}

static bool parallel_setup_temp_range_from_dt(struct batt_parallel_ctx *chip,
					      struct device_node *node,
					      struct device_node *temp_node)
{
	int m, r, i;
	u32 raw[PARALLEL_TEMP_BOUNDS_MAX];

	if (!chip || !node || !temp_node || !chip->parallel_bat_data)
		return false;

	m = of_property_count_elems_of_size(node, "oplus,bat_decidegc", sizeof(u32));
	if (m < 2 || m > PARALLEL_TEMP_BOUNDS_MAX) {
		chg_err("temp_range: oplus,bat_decidegc count=%d\n", m);
		return false;
	}
	if (of_property_read_u32_array(node, "oplus,bat_decidegc", raw, m)) {
		chg_err("temp_range: read oplus,bat_decidegc failed\n");
		return false;
	}
	for (i = 0; i < m; i++)
		chip->parallel_temp_bounds[i] = (int)(s32)raw[i];

	chip->parallel_temp_bound_cnt = m;
	chip->parallel_region_cnt = m - 1;
	r = chip->parallel_region_cnt;

	if (!parallel_load_temp_range_zone_tables(chip, temp_node, r))
		return false;

	if (chip->parallel_bat_data[BATTERY_STATUS__COLD_TEMP].length == 0 &&
	    chip->parallel_bat_data[BATTERY_STATUS__LITTLE_COLD_TEMP].batt_table &&
	    chip->parallel_bat_data[BATTERY_STATUS__LITTLE_COLD_TEMP].length > 0) {
		chip->parallel_bat_data[BATTERY_STATUS__COLD_TEMP].batt_table =
			chip->parallel_bat_data[BATTERY_STATUS__LITTLE_COLD_TEMP].batt_table;
		chip->parallel_bat_data[BATTERY_STATUS__COLD_TEMP].length =
			chip->parallel_bat_data[BATTERY_STATUS__LITTLE_COLD_TEMP].length;
	}

	parallel_finish_temp_range_anti_shake(chip);
	chg_info("temp_range: M=%d bounds; R=%d regions\n", m, r);
	return true;
}

static int parallel_temp_bounds_to_status(struct batt_parallel_ctx *chip, int temp)
{
	int i, m = chip->parallel_temp_bound_cnt;

	if (m < 2 || chip->parallel_region_cnt < 1)
		return BATTERY_STATUS__REMOVED;

	for (i = 0; i < m; i++) {
		if (temp < chip->parallel_temp_bounds[i]) {
			if (i > 0)
				return chip->parallel_region_status[i - 1];
			return BATTERY_STATUS__REMOVED;
		}
	}
	return chip->parallel_region_status[m - 2];
}

static void parallel_parse_legacy_bat_tables(struct batt_parallel_ctx *chip,
					   struct device_node *temp_node)
{
	int rc, i, j, elem_cnt;
	u32 *raw = NULL;

	if (!temp_node || !chip->parallel_bat_data)
		return;

	for (i = 0; i < BATTERY_STATUS__INVALID; i++) {
		if (!strcmp(batt_temp_table[i], "NA"))
			continue;
		rc = of_property_count_elems_of_size(temp_node, batt_temp_table[i], sizeof(u32));
		if (rc > 0 && rc % BATT_SPEC_U32_COUNT == 0) {
			elem_cnt = rc;
			chip->parallel_bat_data[i].length =
				elem_cnt / BATT_SPEC_U32_COUNT;
			chip->parallel_bat_data[i].batt_table = devm_kzalloc(
				chip->dev,
				chip->parallel_bat_data[i].length * sizeof(*chip->parallel_bat_data[i].batt_table),
				GFP_KERNEL);
			if (chip->parallel_bat_data[i].batt_table) {
				raw = kcalloc(elem_cnt, sizeof(*raw), GFP_KERNEL);
				if (!raw) {
					chip->parallel_bat_data[i].length = 0;
					devm_kfree(chip->dev, chip->parallel_bat_data[i].batt_table);
					chip->parallel_bat_data[i].batt_table = NULL;
					continue;
				}
				rc = of_property_read_u32_array(
					temp_node, batt_temp_table[i], raw, elem_cnt);
				if (rc < 0) {
					kfree(raw);
					raw = NULL;
					chip->parallel_bat_data[i].length = 0;
					devm_kfree(chip->dev, chip->parallel_bat_data[i].batt_table);
					chip->parallel_bat_data[i].batt_table = NULL;
				} else {
					for (j = 0; j < chip->parallel_bat_data[i].length; j++) {
						chip->parallel_bat_data[i].batt_table[j].volt =
							(int)raw[j * BATT_SPEC_U32_COUNT];
						chip->parallel_bat_data[i].batt_table[j].main_curr =
							(int)raw[j * BATT_SPEC_U32_COUNT + 1];
						chip->parallel_bat_data[i].batt_table[j].sub_curr =
							(int)raw[j * BATT_SPEC_U32_COUNT + 2];
						chg_info("%s %d: v=%d m=%d s=%d\n",
							 batt_temp_table[i], j,
							 chip->parallel_bat_data[i].batt_table[j].volt,
							 chip->parallel_bat_data[i].batt_table[j].main_curr,
							 chip->parallel_bat_data[i].batt_table[j].sub_curr);
					}
					kfree(raw);
					raw = NULL;
				}
			}
		}
	}
	if (chip->parallel_bat_data[BATTERY_STATUS__COLD_TEMP].length == 0 &&
	    chip->parallel_bat_data[BATTERY_STATUS__LITTLE_COLD_TEMP].batt_table &&
	    chip->parallel_bat_data[BATTERY_STATUS__LITTLE_COLD_TEMP].length > 0) {
		chip->parallel_bat_data[BATTERY_STATUS__COLD_TEMP].batt_table =
			chip->parallel_bat_data[BATTERY_STATUS__LITTLE_COLD_TEMP].batt_table;
		chip->parallel_bat_data[BATTERY_STATUS__COLD_TEMP].length =
			chip->parallel_bat_data[BATTERY_STATUS__LITTLE_COLD_TEMP].length;
	}
	if (chip->parallel_bat_data[BATTERY_STATUS__HIGH_TEMP].length == 0 &&
	    chip->parallel_bat_data[BATTERY_STATUS__WARM_TEMP].batt_table &&
	    chip->parallel_bat_data[BATTERY_STATUS__WARM_TEMP].length > 0) {
		chip->parallel_bat_data[BATTERY_STATUS__HIGH_TEMP].batt_table =
			chip->parallel_bat_data[BATTERY_STATUS__WARM_TEMP].batt_table;
		chip->parallel_bat_data[BATTERY_STATUS__HIGH_TEMP].length =
			chip->parallel_bat_data[BATTERY_STATUS__WARM_TEMP].length;
	}
}

static int parallel_parse_dt(struct batt_parallel_ctx *chip)
{
	struct device_node *node = chip->dev->of_node;
	struct device_node *temp_node;
	int rc, i;

	chip->normal_chg_check = of_property_read_bool(node, "normal_chg_check_support");

	rc = of_property_read_u32(node, "track_unbalance_high", &chip->track_unbalance_high);
	if (rc)
		chip->track_unbalance_high = 100;
	rc = of_property_read_u32(node, "track_unbalance_low", &chip->track_unbalance_low);
	if (rc)
		chip->track_unbalance_low = 0;

	rc = of_property_read_u32(node, "oplus,parallel_bat_bounds_style",
				  &chip->parallel_bat_bounds_style);
	if (rc)
		chip->parallel_bat_bounds_style = PARALLEL_BOUNDS_LEGACY;

	temp_node = of_get_child_by_name(node, "parallel_bat_table");
	chip->parallel_bat_data = devm_kzalloc(chip->dev,
			BATTERY_STATUS__INVALID * sizeof(struct parallel_bat_table), GFP_KERNEL);
	if (temp_node && chip->parallel_bat_data) {
		bool tr_ok = false;

		if (chip->parallel_bat_bounds_style == PARALLEL_BOUNDS_TEMP_RANGE) {
			tr_ok = parallel_setup_temp_range_from_dt(chip, node, temp_node);
			if (!tr_ok) {
				chip->parallel_bat_bounds_style = PARALLEL_BOUNDS_LEGACY;
				parallel_parse_legacy_bat_tables(chip, temp_node);
			}
		} else {
			parallel_parse_legacy_bat_tables(chip, temp_node);
		}
	}

	if (chip->parallel_bat_bounds_style != PARALLEL_BOUNDS_TEMP_RANGE) {
		rc = of_property_count_elems_of_size(node, "oplus,bat_decidegc", sizeof(u32));
		if (rc == 8) {
			u32 dgc[8];

			rc = of_property_read_u32_array(node, "oplus,bat_decidegc", dgc, 8);
			if (rc < 0) {
				parallel_set_bat_decidegc_default(chip);
			} else {
				int normal_one = (int)dgc[5];
				int warm = (int)dgc[6];
				int high = (int)dgc[7];

				chip->anti_shake_bound[BATTERY_STATUS__LOW_TEMP] = -(int)dgc[0];
				chip->anti_shake_bound[BATTERY_STATUS__COLD_TEMP] = -(int)dgc[1];
				chip->anti_shake_bound[BATTERY_STATUS__LITTLE_COLD_TEMP] = (int)dgc[2];
				chip->anti_shake_bound[BATTERY_STATUS__COOL_TEMP] = (int)dgc[3];
				chip->anti_shake_bound[BATTERY_STATUS__LITTLE_COOL_TEMP] = (int)dgc[4];
				chip->anti_shake_bound[BATTERY_STATUS__LITTLE_COOL_HIGH_TEMP] =
					(int)(((s64)chip->anti_shake_bound[BATTERY_STATUS__LITTLE_COOL_TEMP] +
						(s64)normal_one) / 2);
				chip->anti_shake_bound[BATTERY_STATUS__NORMAL_LOW_TEMP] = normal_one;
				chip->anti_shake_bound[BATTERY_STATUS__NORMAL_HIGH_TEMP] =
					(int)(((s64)normal_one + (s64)warm) / 2);
				chip->anti_shake_bound[BATTERY_STATUS__WARM_TEMP] = warm;
				chip->anti_shake_bound[BATTERY_STATUS__HIGH_TEMP] = high;
			}
		} else if (rc == 7) {
			chip->anti_shake_bound[BATTERY_STATUS__LOW_TEMP] = -190;
			chip->anti_shake_bound[BATTERY_STATUS__COLD_TEMP] = -100;
			rc = of_property_read_u32_array(node, "oplus,bat_decidegc",
				(u32 *)&chip->anti_shake_bound[BATTERY_STATUS__LITTLE_COLD_TEMP], 7);
			if (rc < 0)
				parallel_set_bat_decidegc_default(chip);
			else
				chip->anti_shake_bound[BATTERY_STATUS__HIGH_TEMP] = 530;
		} else if (rc >= 1 && rc <= 10) {
			int cnt = rc;
			u32 dgc[10];

			parallel_set_bat_decidegc_default(chip);
			rc = of_property_read_u32_array(node, "oplus,bat_decidegc", dgc, cnt);
			if (rc < 0) {
				parallel_set_bat_decidegc_default(chip);
			} else {
				for (i = 0; i < cnt && i < 10; i++)
					chip->anti_shake_bound[BATTERY_STATUS__LOW_TEMP + i] =
						(int)dgc[i];
			}
		} else {
			parallel_set_bat_decidegc_default(chip);
		}
	}

	chip->pre_spec_index = -1;
	chip->pre_sub_spec_index = -1;
	chip->spec_up_pending_index = -1;
	chip->sub_spec_up_pending_index = -1;
	chip->spec_up_confirm_count = 0;
	chip->sub_spec_up_confirm_count = 0;
	chip->main_tbatt_status = -1;
	chip->sub_tbatt_status = -1;
	chip->unbalance_count = 0;
	return 0;
}

static void parallel_battery_anti_shake(struct batt_parallel_ctx *chip, int change_type,
	int *bat_decidegc, int temp_status,
	int low_shake, int high_shake, int low_shake_0c, int high_shake_0c)
{
	parallel_init_parallel_temp_threshold(chip, change_type);
	if (temp_status == BATTERY_STATUS__HIGH_TEMP) {
		bat_decidegc[BATTERY_STATUS__HIGH_TEMP] =
			chip->anti_shake_bound[BATTERY_STATUS__HIGH_TEMP] + low_shake;
	} else if (temp_status == BATTERY_STATUS__LOW_TEMP) {
		bat_decidegc[BATTERY_STATUS__COLD_TEMP] =
			chip->anti_shake_bound[BATTERY_STATUS__COLD_TEMP] + high_shake;
	} else if (temp_status == BATTERY_STATUS__COLD_TEMP) {
		bat_decidegc[BATTERY_STATUS__LITTLE_COLD_TEMP] =
			chip->anti_shake_bound[BATTERY_STATUS__LITTLE_COLD_TEMP] + high_shake_0c;
	} else if (temp_status == BATTERY_STATUS__LITTLE_COLD_TEMP) {
		bat_decidegc[BATTERY_STATUS__LITTLE_COLD_TEMP] =
			chip->anti_shake_bound[BATTERY_STATUS__LITTLE_COLD_TEMP] + low_shake_0c;
		bat_decidegc[BATTERY_STATUS__COOL_TEMP] =
			chip->anti_shake_bound[BATTERY_STATUS__COOL_TEMP] + high_shake;
	} else if (temp_status == BATTERY_STATUS__COOL_TEMP) {
		bat_decidegc[BATTERY_STATUS__COOL_TEMP] =
			chip->anti_shake_bound[BATTERY_STATUS__COOL_TEMP] + low_shake;
		bat_decidegc[BATTERY_STATUS__LITTLE_COOL_TEMP] =
			chip->anti_shake_bound[BATTERY_STATUS__LITTLE_COOL_TEMP] + high_shake;
	} else if (temp_status == BATTERY_STATUS__LITTLE_COOL_TEMP) {
		bat_decidegc[BATTERY_STATUS__LITTLE_COOL_TEMP] =
			chip->anti_shake_bound[BATTERY_STATUS__LITTLE_COOL_TEMP] + low_shake;
		bat_decidegc[BATTERY_STATUS__LITTLE_COOL_HIGH_TEMP] =
			chip->anti_shake_bound[BATTERY_STATUS__LITTLE_COOL_HIGH_TEMP] + high_shake;
	} else if (temp_status == BATTERY_STATUS__LITTLE_COOL_HIGH_TEMP) {
		bat_decidegc[BATTERY_STATUS__LITTLE_COOL_HIGH_TEMP] =
			chip->anti_shake_bound[BATTERY_STATUS__LITTLE_COOL_HIGH_TEMP] + low_shake;
		bat_decidegc[BATTERY_STATUS__NORMAL_LOW_TEMP] =
			chip->anti_shake_bound[BATTERY_STATUS__NORMAL_LOW_TEMP] + high_shake;
	} else if (temp_status == BATTERY_STATUS__NORMAL_LOW_TEMP) {
		bat_decidegc[BATTERY_STATUS__NORMAL_LOW_TEMP] =
			chip->anti_shake_bound[BATTERY_STATUS__NORMAL_LOW_TEMP] + low_shake;
		bat_decidegc[BATTERY_STATUS__NORMAL_HIGH_TEMP] =
			chip->anti_shake_bound[BATTERY_STATUS__NORMAL_HIGH_TEMP] + high_shake;
	} else if (temp_status == BATTERY_STATUS__NORMAL_HIGH_TEMP) {
		bat_decidegc[BATTERY_STATUS__NORMAL_HIGH_TEMP] =
			chip->anti_shake_bound[BATTERY_STATUS__NORMAL_HIGH_TEMP] + low_shake;
		bat_decidegc[BATTERY_STATUS__WARM_TEMP] =
			chip->anti_shake_bound[BATTERY_STATUS__WARM_TEMP] + high_shake;
	} else if (temp_status == BATTERY_STATUS__WARM_TEMP) {
		bat_decidegc[BATTERY_STATUS__WARM_TEMP] =
			chip->anti_shake_bound[BATTERY_STATUS__WARM_TEMP] + low_shake;
		bat_decidegc[BATTERY_STATUS__HIGH_TEMP] =
			chip->anti_shake_bound[BATTERY_STATUS__HIGH_TEMP] + high_shake;
	}
}

static void parallel_battery_anti_shake_handle(struct batt_parallel_ctx *chip,
	int status_change, int main_temp, int sub_temp)
{
	int tbatt_cur_shake, low_shake = 0, high_shake = 0;
	int low_shake_0c = 0, high_shake_0c = 0;

	if (status_change == MAIN_STATUS_CHG || status_change == ALL_STATUS_CHG) {
		tbatt_cur_shake = main_temp;
		if (tbatt_cur_shake > chip->main_pre_shake) {
			low_shake = -HYSTERISIS_DECIDEGC;
			high_shake = 0;
			low_shake_0c = -HYSTERISIS_DECIDEGC_0C;
			high_shake_0c = 0;
		} else if (tbatt_cur_shake < chip->main_pre_shake) {
			low_shake = 0;
			high_shake = HYSTERISIS_DECIDEGC;
			low_shake_0c = 0;
			high_shake_0c = HYSTERISIS_DECIDEGC_0C;
		} else {
			chg_err("status change but temp not change");
		}
		parallel_battery_anti_shake(chip, MAIN_STATUS_CHG, chip->main_bat_decidegc,
			chip->main_tbatt_status,
			low_shake, high_shake, low_shake_0c, high_shake_0c);
		chip->main_pre_shake = tbatt_cur_shake;
	}

	if (status_change == SUB_STATUS_CHG || status_change == ALL_STATUS_CHG) {
		tbatt_cur_shake = sub_temp;
		if (tbatt_cur_shake > chip->sub_pre_shake) {
			low_shake = -HYSTERISIS_DECIDEGC;
			high_shake = 0;
			low_shake_0c = -HYSTERISIS_DECIDEGC_0C;
			high_shake_0c = 0;
		} else if (tbatt_cur_shake < chip->sub_pre_shake) {
			low_shake = 0;
			high_shake = HYSTERISIS_DECIDEGC;
			low_shake_0c = 0;
			high_shake_0c = HYSTERISIS_DECIDEGC_0C;
		} else {
			chg_err("status change but temp not change\n");
		}
		parallel_battery_anti_shake(chip, SUB_STATUS_CHG, chip->sub_bat_decidegc,
			chip->sub_tbatt_status,
			low_shake, high_shake, low_shake_0c, high_shake_0c);
		chip->sub_pre_shake = tbatt_cur_shake;
	}
}

static void parallel_check_parallel_tbatt_status(struct batt_parallel_ctx *chip,
	int main_temp, int sub_temp, int *main_status, int *sub_status)
{
	int status_change = 0;
	int i;
	bool find = false;

	if (chip->parallel_bat_bounds_style == PARALLEL_BOUNDS_TEMP_RANGE) {
		*main_status = parallel_temp_bounds_to_status(chip, main_temp);
		*sub_status = parallel_temp_bounds_to_status(chip, sub_temp);
		if (chip->main_tbatt_status == -1 || chip->sub_tbatt_status == -1)
			chg_info("first enter, don't need anti shake \n");
		else if (chip->main_tbatt_status != *main_status &&
			 chip->sub_tbatt_status != *sub_status)
			status_change = ALL_STATUS_CHG;
		else if (chip->main_tbatt_status != *main_status)
			status_change = MAIN_STATUS_CHG;
		else if (chip->sub_tbatt_status != *sub_status)
			status_change = SUB_STATUS_CHG;

		chip->main_tbatt_status = *main_status;
		chip->sub_tbatt_status = *sub_status;
		if (status_change)
			parallel_battery_anti_shake_handle(chip, status_change, main_temp, sub_temp);
		return;
	}

	for (i = BATTERY_STATUS__HIGH_TEMP; i >= BATTERY_STATUS__LOW_TEMP; i--) {
		if (main_temp >= chip->main_bat_decidegc[i]) {
			*main_status = i;
			find = true;
			break;
		}
	}
	if (!find)
		*main_status = BATTERY_STATUS__REMOVED;

	find = false;
	for (i = BATTERY_STATUS__HIGH_TEMP; i >= BATTERY_STATUS__LOW_TEMP; i--) {
		if (sub_temp >= chip->sub_bat_decidegc[i]) {
			*sub_status = i;
			find = true;
			break;
		}
	}
	if (!find)
		*sub_status = BATTERY_STATUS__REMOVED;

	if (chip->main_tbatt_status == -1 || chip->sub_tbatt_status == -1)
		chg_info("first enter, don't need anti shake \n");
	else if (chip->main_tbatt_status != *main_status && chip->sub_tbatt_status != *sub_status)
		status_change = ALL_STATUS_CHG;
	else if (chip->main_tbatt_status != *main_status)
		status_change = MAIN_STATUS_CHG;
	else if (chip->sub_tbatt_status != *sub_status)
		status_change = SUB_STATUS_CHG;

	chip->main_tbatt_status = *main_status;
	chip->sub_tbatt_status = *sub_status;
	if (status_change)
		parallel_battery_anti_shake_handle(chip, status_change, main_temp, sub_temp);
}

/*
 * Spec index only ratchets more restrictive. Confirm upward moves for
 * SPEC_INDEX_UP_CONFIRM_COUNT consecutive cycles so a brief volt glitch
 * does not outrun the fast-chg curve and over-limit early. Any cycle that
 * no longer needs the pending higher index clears the streak.
 */
static int parallel_spec_index_debounce_up(int raw_index, int *committed,
					   int *pending, u8 *confirm_cnt)
{
	if (!committed || !pending || !confirm_cnt)
		return raw_index;

	if (*committed < 0) {
		*committed = raw_index;
		*pending = -1;
		*confirm_cnt = 0;
		return raw_index;
	}

	if (raw_index > *committed) {
		if (raw_index != *pending) {
			*pending = raw_index;
			*confirm_cnt = 1;
		} else if (*confirm_cnt < SPEC_INDEX_UP_CONFIRM_COUNT) {
			(*confirm_cnt)++;
		}
		if (*confirm_cnt >= SPEC_INDEX_UP_CONFIRM_COUNT) {
			*committed = raw_index;
			*pending = -1;
			*confirm_cnt = 0;
		}
		return *committed;
	}

	*pending = -1;
	*confirm_cnt = 0;
	return *committed;
}

/*
 * Same algorithm as oplus_parallel.c:oplus_chg_is_parellel_ibat_over_spec
 * ratio path (no MOS / switching IC in this module).
 */
static int parallel_ibat_over_spec(struct batt_parallel_ctx *chip,
				 int main_temp, int sub_temp, int *target_curr)
{
	int main_volt = 0;
	int sub_volt = 0;
	int main_curr_now = 0;
	int sub_curr_now = 0;
	int i;
	int curr_radio = 0;
	int main_curr_radio = 0;
	int sub_curr_radio = 0;
	int curr_need_change = 0;
	int main_curr_need_change = 0;
	int sub_curr_need_change = 0;
	int index_main = 0;
	int index_sub = 0;
	int target_main_curr = 0;
	int target_sub_curr = 0;
	int main_tstatus = 0;
	int sub_tstatus = 0;
	s64 total_curr;
	static bool init_temp_thr = false;
	static int pre_main_tstatus, pre_sub_tstatus;

	if (!chip || !target_curr)
		return 0;

	chip->charge_slow_active = false;
	chip->device_abnormal_active = false;

	if (!init_temp_thr) {
		parallel_init_parallel_temp_threshold(chip, ALL_TEMP_INIT);
		init_temp_thr = true;
	}

	parallel_check_parallel_tbatt_status(chip, main_temp, sub_temp, &main_tstatus, &sub_tstatus);
	if (main_tstatus != pre_main_tstatus) {
		pre_main_tstatus = main_tstatus;
		chip->pre_spec_index = -1;
		chip->spec_up_pending_index = -1;
		chip->spec_up_confirm_count = 0;
	}
	if (sub_tstatus != pre_sub_tstatus) {
		pre_sub_tstatus = sub_tstatus;
		chip->pre_sub_spec_index = -1;
		chip->sub_spec_up_pending_index = -1;
		chip->sub_spec_up_confirm_count = 0;
	}

	if (!batt_temp_table[main_tstatus] || !batt_temp_table[sub_tstatus]
	    || !chip->parallel_bat_data
	    || !chip->parallel_bat_data[main_tstatus].batt_table
	    || !chip->parallel_bat_data[sub_tstatus].batt_table) {
		chg_err("parallel batt spec not found, limit to min curr\n");
		*target_curr = 0;
		return -1;
	}

	main_volt = chip->batt_volt;
	main_curr_now = parallel_negate_curr(chip->main_ibat_ma);
	sub_volt = chip->sub_batt_volt;
	sub_curr_now = parallel_negate_curr(chip->sub_ibat_ma);

	total_curr = (s64)main_curr_now + (s64)sub_curr_now;
	curr_radio = parallel_curr_ratio(main_curr_now, sub_curr_now);
	if (total_curr != 0) {
		if (main_curr_now > 0)
			main_curr_radio = (int)((total_curr * RATIO_ACC) / main_curr_now);
		if (sub_curr_now > 0)
			sub_curr_radio = (int)((total_curr * RATIO_ACC) / sub_curr_now);
	}

	if (parallel_fastchg_active(chip) &&
	    (curr_radio > chip->track_unbalance_high ||
	     curr_radio < chip->track_unbalance_low)) {
		if (chip->unbalance_count < OUT_OF_BALANCE_COUNT)
			chip->unbalance_count++;
	} else if (chip->unbalance_count < OUT_OF_BALANCE_COUNT) {
		chip->unbalance_count = 0;
	}

	for (i = 0; i < chip->parallel_bat_data[main_tstatus].length; i++) {
		if (main_volt > chip->parallel_bat_data[main_tstatus].batt_table[i].volt)
			continue;
		if (main_curr_now > chip->parallel_bat_data[main_tstatus].batt_table[i].main_curr)
			main_curr_need_change = MAIN_BATT_OVER_CURR;
		index_main = i;
		break;
	}

	for (i = 0; i < chip->parallel_bat_data[sub_tstatus].length; i++) {
		if (sub_volt > chip->parallel_bat_data[sub_tstatus].batt_table[i].volt)
			continue;
		if (sub_curr_now > chip->parallel_bat_data[sub_tstatus].batt_table[i].sub_curr)
			sub_curr_need_change = SUB_BATT_OVER_CURR;
		index_sub = i;
		break;
	}

	index_main = parallel_spec_index_debounce_up(index_main,
						     &chip->pre_spec_index,
						     &chip->spec_up_pending_index,
						     &chip->spec_up_confirm_count);
	index_sub = parallel_spec_index_debounce_up(index_sub,
						    &chip->pre_sub_spec_index,
						    &chip->sub_spec_up_pending_index,
						    &chip->sub_spec_up_confirm_count);

	target_main_curr = chip->parallel_bat_data[main_tstatus].batt_table[index_main].main_curr *
			   main_curr_radio / RATIO_ACC;
	target_sub_curr = chip->parallel_bat_data[sub_tstatus].batt_table[index_sub].sub_curr *
			  sub_curr_radio / RATIO_ACC;

	/* ratio overflow when peer branch ~0 — negative target is invalid */
	if (target_main_curr < 0)
		target_main_curr = 0;
	if (target_sub_curr < 0)
		target_sub_curr = 0;

	if (main_curr_need_change == MAIN_BATT_OVER_CURR && sub_curr_need_change == SUB_BATT_OVER_CURR)
		curr_need_change = (target_main_curr > target_sub_curr) ? SUB_BATT_OVER_CURR : MAIN_BATT_OVER_CURR;
	else if (main_curr_need_change == MAIN_BATT_OVER_CURR)
		curr_need_change = MAIN_BATT_OVER_CURR;
	else if (sub_curr_need_change == SUB_BATT_OVER_CURR)
		curr_need_change = SUB_BATT_OVER_CURR;
	else
		curr_need_change = 0;

	if (target_main_curr == 0 && target_sub_curr > 0)
		*target_curr = target_sub_curr;
	else if (target_sub_curr == 0 && target_main_curr > 0)
		*target_curr = target_main_curr;
	else
		*target_curr = (target_main_curr > target_sub_curr) ? target_sub_curr : target_main_curr;

	if (chip->gauge_parallel_total_branch && parallel_chg_online(chip)) {
		int pack_cap_ma = 0;
		bool main_near_zero = parallel_ibat_near_zero(chip->main_ibat_ma);
		bool sub_near_zero = parallel_ibat_near_zero(chip->sub_ibat_ma);

		if (chip->total_branch_sub_gauge_i2c_fault_streak >=
		    TOTAL_BRANCH_GAUGE_FAULT_STREAK_MAX) {
			/* sub gauge I2C fault — cap at 120% of main branch table limit */
			pack_cap_ma = chip->parallel_bat_data[main_tstatus].batt_table[index_main].main_curr;
			pack_cap_ma = pack_cap_ma * TOTAL_BRANCH_SUB_ZERO_BOOST_CAP_PCT / RATIO_ACC;
			if (pack_cap_ma > 0)
				chip->charge_slow_active = true;
		} else if (chip->total_branch_near_zero_streak >=
			   TOTAL_BRANCH_GAUGE_FAULT_STREAK_MAX) {
			/* use healthy branch spec when the other branch gauge reads disconnected */
			if (main_near_zero && !sub_near_zero)
				pack_cap_ma = chip->parallel_bat_data[sub_tstatus].batt_table[index_sub].sub_curr;
			else if (sub_near_zero && !main_near_zero)
				pack_cap_ma = chip->parallel_bat_data[main_tstatus].batt_table[index_main].main_curr;
			else
				pack_cap_ma = min(
					chip->parallel_bat_data[main_tstatus].batt_table[index_main].main_curr,
					chip->parallel_bat_data[sub_tstatus].batt_table[index_sub].sub_curr);
			pack_cap_ma = pack_cap_ma * TOTAL_BRANCH_HEALTHY_BRANCH_CAP_PCT / RATIO_ACC;
			if (pack_cap_ma > 0)
				chip->device_abnormal_active = true;
		}

		if (pack_cap_ma > 0) {
			if (*target_curr > pack_cap_ma)
				*target_curr = pack_cap_ma;
			else if (*target_curr <= 0 &&
				 (target_main_curr > 0 || target_sub_curr > 0))
				*target_curr = pack_cap_ma;
		}
	}

	if (*target_curr < 0)
		*target_curr = 0;

	chg_info("parallel: ts=%d/%d idx=%d/%d mv=%d/%d mc=%d/%d ibat=%d/%d(itot=%d) "
		 "radio=%d/%d/%d need=%d/%d/%d tgt_m=%d tgt_s=%d tgt=%d unbal=%d up=%u/%u\n",
		 main_tstatus, sub_tstatus, index_main, index_sub,
		 main_volt, sub_volt, main_curr_now, sub_curr_now,
		 chip->main_ibat_ma, chip->sub_ibat_ma,
		 chip->main_ibat_ma + chip->sub_ibat_ma,
		 curr_radio, main_curr_radio, sub_curr_radio,
		 main_curr_need_change, sub_curr_need_change, curr_need_change,
		 target_main_curr, target_sub_curr, *target_curr, chip->unbalance_count,
		 chip->spec_up_confirm_count, chip->sub_spec_up_confirm_count);

	return curr_need_change;
}

static void parallel_variables_reset(struct batt_parallel_ctx *chip)
{
	if (!chip)
		return;
	chip->pre_spec_index = -1;
	chip->pre_sub_spec_index = -1;
	chip->spec_up_pending_index = -1;
	chip->sub_spec_up_pending_index = -1;
	chip->spec_up_confirm_count = 0;
	chip->sub_spec_up_confirm_count = 0;
	chip->target_curr_limit = 0;
	chip->charge_slow_active = false;
	chip->device_abnormal_active = false;
	chip->sub_ibat_i2c_error_active = false;
	chip->sub_ibat_read_rc = 0;
	chip->sub_ibat_i2c_error_streak = 0;
	chip->main_tbatt_status = -1;
	chip->sub_tbatt_status = -1;
	chip->total_branch_near_zero_streak = 0;
	chip->total_branch_sub_gauge_i2c_fault_streak = 0;
}

static bool batt_parallel_gauge_topics_active(struct oplus_mms *topic)
{
	if (!topic)
		return false;
	if (oplus_gauge_connect_is_parallel_total_branch(topic))
		return true;
	return is_support_parallel_battery(topic) == PARALLEL_CONNECT_TYPE;
}

static int parallel_update_batt_info(struct batt_parallel_ctx *chip, bool update)
{
	union mms_msg_data data = { 0 };
	int ibat_rc;

	if (!chip->gauge_topic || !batt_parallel_gauge_topics_active(chip->gauge_topic))
		return 0;

	chip->gauge_parallel_total_branch = oplus_gauge_connect_is_parallel_total_branch(chip->gauge_topic);

	if (chip->gauge_parallel_total_branch) {
		oplus_mms_get_item_data(chip->gauge_topic, GAUGE_ITEM_VOL_MAX, &data, update);
		chip->batt_volt = data.intval;
		chip->sub_batt_volt = data.intval;
		oplus_mms_get_item_data(chip->gauge_topic, GAUGE_ITEM_TEMP, &data, update);
		chip->main_batt_temp = data.intval;
		chip->sub_batt_temp = data.intval;
		oplus_mms_get_item_data(chip->gauge_topic, GAUGE_ITEM_SOC, &data, update);
		chip->main_batt_soc = data.intval;
		chip->sub_batt_soc = data.intval;
		ibat_rc = oplus_gauge_parallel_total_branch_get_ibat(chip->gauge_topic,
				&chip->main_ibat_ma, &chip->sub_ibat_ma, &chip->sub_ibat_read_rc, update);
		if (ibat_rc < 0) {
			chip->main_ibat_ma = 0;
			chip->sub_ibat_ma = 0;
			if (!parallel_sub_ibat_read_is_i2c_error(chip->sub_ibat_read_rc))
				chip->sub_ibat_read_rc = ibat_rc;
		}
		return 1;
	}

	oplus_mms_get_item_data(chip->main_gauge_topic, GAUGE_ITEM_VOL_MAX, &data, update);
	chip->batt_volt = data.intval;
	oplus_mms_get_item_data(chip->main_gauge_topic, GAUGE_ITEM_CURR, &data, update);
	chip->main_ibat_ma = data.intval;
	oplus_mms_get_item_data(chip->main_gauge_topic, GAUGE_ITEM_TEMP, &data, update);
	chip->main_batt_temp = data.intval;
	oplus_mms_get_item_data(chip->main_gauge_topic, GAUGE_ITEM_SOC, &data, update);
	chip->main_batt_soc = data.intval;
	oplus_mms_get_item_data(chip->sub_gauge_topic, GAUGE_ITEM_VOL_MAX, &data, update);
	chip->sub_batt_volt = data.intval;
	oplus_mms_get_item_data(chip->sub_gauge_topic, GAUGE_ITEM_CURR, &data, update);
	chip->sub_ibat_ma = data.intval;
	oplus_mms_get_item_data(chip->sub_gauge_topic, GAUGE_ITEM_TEMP, &data, update);
	chip->sub_batt_temp = data.intval;
	oplus_mms_get_item_data(chip->sub_gauge_topic, GAUGE_ITEM_SOC, &data, update);
	chip->sub_batt_soc = data.intval;
	return 1;
}

static int parallel_vote_fcc(const char *client, int ma)
{
	struct votable *v = find_votable("WIRED_FCC");

	if (!v)
		return -EINVAL;
	return vote(v, client, true, ma, false);
}

static int parallel_disable_vote_fcc(const char *client)
{
	struct votable *v = find_votable("WIRED_FCC");

	if (!v)
		return -EINVAL;
	return vote(v, client, false, 0, false);
}

static int parallel_batt_update_curr_limit(struct oplus_mms *mms, union mms_msg_data *data)
{
	struct batt_parallel_ctx *chip;

	if (!mms || !data)
		return -EINVAL;

	chip = oplus_mms_get_drvdata(mms);
	if (!chip)
		return -EINVAL;
	if (chip->batt_spec_status < 0)
		data->intval = -1;
	else
		data->intval = chip->target_curr_limit;
	return 0;
}

static void parallel_mms_update(struct oplus_mms *mms, bool publish)
{
}

static struct mms_item parallel_batt_items[] = {
	{
		.desc = {
			.item_id = SWITCH_ITEM_CURR_LIMIT,
			.str_data = false,
			.up_thr_enable = false,
			.down_thr_enable = false,
			.dead_thr_enable = false,
			.update = parallel_batt_update_curr_limit,
		}
	},
};

static const struct oplus_mms_desc parallel_batt_mms_desc = {
	/*
	 * Must be "parallel": voocphy chglib / vooc / ufcs / pps / mms_gauge all use
	 * oplus_mms_wait_topic("parallel"). oplus_parallel.c uses the same name when
	 * CONFIG_OPLUS_CHG_PARALLEL; batt_parallel replaces it when that is off.
	 */
	.name = "parallel",
	.type = OPLUS_MMS_TYPE_PARALLEL,
	.item_table = parallel_batt_items,
	.item_num = ARRAY_SIZE(parallel_batt_items),
	.update_items = NULL,
	.update_items_num = 0,
	.update_interval = 0,
	.update = parallel_mms_update,
};

static void parallel_curr_limit_publish(struct batt_parallel_ctx *chip)
{
	struct mms_msg *msg;
	int rc;

	if (!chip->batt_topic)
		return;
	msg = oplus_mms_alloc_msg(MSG_TYPE_ITEM, MSG_PRIO_MEDIUM, SWITCH_ITEM_CURR_LIMIT);
	if (!msg) {
		chg_err("alloc msg error\n");
		return;
	}
	rc = oplus_mms_publish_msg(chip->batt_topic, msg);
	if (rc < 0) {
		chg_err("publish curr_limit error, rc=%d\n", rc);
		kfree(msg);
	} else {
		chg_info("publish parallel curr_limit %d mA (spec_status=%d)\n",
			 chip->target_curr_limit, chip->batt_spec_status);
	}
}

/*
 * total_branch: top "gauge" + wired/wls present (current via virtual gauge IC funcs).
 * dual-gauge: gauge:0 + gauge:1 + wired/wls.
 */
static bool parallel_curr_spec_subs_ready(struct batt_parallel_ctx *chip)
{
	if (!chip || IS_ERR_OR_NULL(chip->wired_subs))
		return false;

	if (chip->gauge_parallel_total_branch)
		return chip->gauge_topic && !IS_ERR_OR_NULL(chip->gauge_subs);

	return !IS_ERR_OR_NULL(chip->main_gauge_subs) &&
	       !IS_ERR_OR_NULL(chip->sub_gauge_subs);
}

static void parallel_u8_streak_bump(u8 *streak)
{
	if (*streak < 255)
		(*streak)++;
}

static void parallel_sub_ibat_i2c_error_streak_update(struct batt_parallel_ctx *chip,
						     bool sub_i2c_err)
{
	if (sub_i2c_err) {
		parallel_u8_streak_bump(&chip->sub_ibat_i2c_error_streak);
	} else {
		chip->sub_ibat_i2c_error_streak = 0;
	}

	if (chip->sub_ibat_i2c_error_streak >= TOTAL_BRANCH_GAUGE_FAULT_STREAK_MAX)
		chip->sub_ibat_i2c_error_active = true;
	else if (chip->sub_ibat_i2c_error_streak == 0)
		chip->sub_ibat_i2c_error_active = false;
}

static void parallel_total_branch_fault_streaks_update(struct batt_parallel_ctx *chip,
						       bool sub_i2c_err,
						       bool branch_near_zero,
						       int total_chg_ma)
{
	if (sub_i2c_err || chip->sub_ibat_read_rc == -EAGAIN) {
		parallel_u8_streak_bump(&chip->total_branch_sub_gauge_i2c_fault_streak);
	} else {
		chip->total_branch_sub_gauge_i2c_fault_streak = 0;
	}

	if (!sub_i2c_err && branch_near_zero &&
	    total_chg_ma > TOTAL_BRANCH_FAULT_MIN_CHG_IBAT_MA) {
		parallel_u8_streak_bump(&chip->total_branch_near_zero_streak);
	} else {
		chip->total_branch_near_zero_streak = 0;
	}
}

static void parallel_total_branch_gauge_fault_update(struct batt_parallel_ctx *chip)
{
	int total_chg_ma = parallel_negate_curr(chip->main_ibat_ma + chip->sub_ibat_ma);
	bool branch_near_zero = parallel_ibat_near_zero(chip->main_ibat_ma) ||
				parallel_ibat_near_zero(chip->sub_ibat_ma);
	bool sub_i2c_err = parallel_sub_ibat_read_is_i2c_error(chip->sub_ibat_read_rc);

	parallel_sub_ibat_i2c_error_streak_update(chip, sub_i2c_err);
	parallel_total_branch_fault_streaks_update(chip, sub_i2c_err, branch_near_zero,
						   total_chg_ma);
}

static void parallel_gauge_fault_streak_update(struct batt_parallel_ctx *chip)
{
	if (!chip->gauge_parallel_total_branch || !parallel_chg_online(chip)) {
		chip->total_branch_near_zero_streak = 0;
		chip->total_branch_sub_gauge_i2c_fault_streak = 0;
		chip->sub_ibat_i2c_error_streak = 0;
		chip->sub_ibat_i2c_error_active = false;
		return;
	}

	parallel_total_branch_gauge_fault_update(chip);
}

static int parallel_get_chg_power_mw(struct batt_parallel_ctx *chip)
{
	int main_curr, sub_curr;

	if (!chip)
		return 0;

	main_curr = parallel_negate_curr(chip->main_ibat_ma);
	sub_curr = parallel_negate_curr(chip->sub_ibat_ma);

	return (main_curr * chip->batt_volt + sub_curr * chip->sub_batt_volt) / 1000;
}

static void parallel_chg_power_snap_capture(struct batt_parallel_ctx *chip,
					    struct batt_par_chg_power_snap *snap,
					    int chg_power_mw)
{
	int main_curr, sub_curr;

	if (!chip || !snap)
		return;

	main_curr = parallel_negate_curr(chip->main_ibat_ma);
	sub_curr = parallel_negate_curr(chip->sub_ibat_ma);
	snap->chg_power_mw = chg_power_mw;
	snap->main_ibat_ma = chip->main_ibat_ma;
	snap->sub_ibat_ma = chip->sub_ibat_ma;
	snap->batt_volt = chip->batt_volt;
	snap->sub_batt_volt = chip->sub_batt_volt;
	snap->main_batt_soc = chip->main_batt_soc;
	snap->sub_batt_soc = chip->sub_batt_soc;
	snap->main_batt_temp = chip->main_batt_temp;
	snap->sub_batt_temp = chip->sub_batt_temp;
	snap->target_curr_limit = chip->target_curr_limit;
	snap->i_ratio = parallel_curr_ratio(main_curr, sub_curr);
	snap->record_time_s = parallel_track_get_system_time_s();
}

static int parallel_pack_track_info(const struct batt_par_chg_power_snap *info,
				    char *temp_str, int index)
{
	if (!info || !temp_str || index < 0 || index >= BATT_PAR_TRACK_REASON_LEN)
		return 0;

	return scnprintf(&temp_str[index], BATT_PAR_TRACK_REASON_LEN - index,
			 "$$mos_err_status@@"
			 "main_sub_soc %d %d,"
			 "main_sub_volt %d %d,"
			 "main_sub_curr %d %d,"
			 "main_sub_temp %d %d,"
			 "i_ratio %d,"
			 "chg_power %d,"
			 "curr_limit %d,"
			 "record_time %lld,"
			 "mos %s,",
			 info->main_batt_soc, info->sub_batt_soc,
			 info->batt_volt, info->sub_batt_volt,
			 info->main_ibat_ma, info->sub_ibat_ma,
			 info->main_batt_temp, info->sub_batt_temp,
			 info->i_ratio, info->chg_power_mw, info->target_curr_limit,
			 (long long)info->record_time_s, "batt_parallel");
}

static void parallel_snap_from_chip(struct batt_parallel_ctx *chip,
				    struct batt_par_chg_power_snap *snap)
{
	if (!chip || !snap)
		return;

	parallel_chg_power_snap_capture(chip, snap, parallel_get_chg_power_mw(chip));
}

static int batt_par_track_upload_count[BATT_PAR_TRACK_REASON_MAX];
static time64_t batt_par_track_pre_upload_time[BATT_PAR_TRACK_REASON_MAX];
static bool batt_par_track_latched[BATT_PAR_TRACK_REASON_MAX];
static struct batt_par_daily_chg_track batt_par_daily_chg;
static DEFINE_MUTEX(batt_par_track_lock);

struct parallel_track_pending {
	unsigned int type_reason;
	unsigned int flag_reason;
	char msg[BATT_PAR_TRACK_REASON_LEN];
};

struct parallel_track_batch {
	struct parallel_track_pending items[BATT_PAR_TRACK_REASON_MAX];
	int count;
};

/*
 * Pack reason + snap into batch. Caller holds batt_par_track_lock.
 * Actual blocking upload is flushed after unlock in parallel_track_check.
 */
static void parallel_track_report(struct batt_parallel_ctx *chip, const char *reason,
				  const struct batt_par_chg_power_snap *snap,
				  unsigned int type_reason, unsigned int flag_reason,
				  struct parallel_track_batch *batch)
{
	struct parallel_track_pending *item;
	struct batt_par_chg_power_snap live_snap;
	int index = 0;

	if (!chip || !reason || !batch)
		return;
	if (batch->count >= ARRAY_SIZE(batch->items)) {
		chg_err("pending track full, drop %s\n", reason);
		return;
	}

	if (!snap) {
		parallel_snap_from_chip(chip, &live_snap);
		snap = &live_snap;
	}

	item = &batch->items[batch->count];
	item->type_reason = type_reason;
	item->flag_reason = flag_reason;
	index += scnprintf(&item->msg[index], BATT_PAR_TRACK_REASON_LEN - index,
			   "%s", reason);
	index += parallel_pack_track_info(snap, item->msg, index);
	batch->count++;
}

static void parallel_track_flush_batch(struct parallel_track_batch *batch)
{
	int i;
	int rc;

	if (!batch)
		return;

	for (i = 0; i < batch->count; i++) {
		rc = oplus_chg_track_upload_batt_parallel_info(
			batch->items[i].type_reason,
			batch->items[i].flag_reason,
			batch->items[i].msg);
		if (rc)
			chg_err("upload fail rc=%d type=%u flag=%u\n", rc,
				batch->items[i].type_reason,
				batch->items[i].flag_reason);
	}
}

static void parallel_track_state_reset(void)
{
	mutex_lock(&batt_par_track_lock);
	memset(batt_par_track_upload_count, 0, sizeof(batt_par_track_upload_count));
	memset(batt_par_track_pre_upload_time, 0, sizeof(batt_par_track_pre_upload_time));
	memset(batt_par_track_latched, 0, sizeof(batt_par_track_latched));
	memset(&batt_par_daily_chg, 0, sizeof(batt_par_daily_chg));
	mutex_unlock(&batt_par_track_lock);
}

/* Wall-clock seconds so quota / daily window follow system time (testable via date). */
static time64_t parallel_track_get_system_time_s(void)
{
	return ktime_get_real_seconds();
}

/*
 * Atomically check quota and consume one upload slot.
 * Caller must hold batt_par_track_lock.
 */
static bool parallel_track_upload_try(enum batt_par_track_reason reason)
{
	time64_t curr_time, elapsed;

	if (reason >= BATT_PAR_TRACK_REASON_MAX)
		return false;

	curr_time = parallel_track_get_system_time_s();
	if (curr_time >= batt_par_track_pre_upload_time[reason])
		elapsed = curr_time - batt_par_track_pre_upload_time[reason];
	else
		elapsed = batt_par_track_pre_upload_time[reason] - curr_time;
	if (elapsed > BATT_PAR_TRACK_UPLOAD_PERIOD)
		batt_par_track_upload_count[reason] = 0;

	if (batt_par_track_upload_count[reason] >= BATT_PAR_TRACK_UPLOAD_MAX)
		return false;

	batt_par_track_upload_count[reason]++;
	batt_par_track_pre_upload_time[reason] = curr_time;
	return true;
}

static void parallel_curr_unbalance_track_check(struct batt_parallel_ctx *chip,
						struct parallel_track_batch *batch)
{
	if (!chip)
		return;

	if (chip->unbalance_count < OUT_OF_BALANCE_COUNT) {
		batt_par_track_latched[BATT_PAR_TRACK_UNBALANCE] = false;
		return;
	}

	if (batt_par_track_latched[BATT_PAR_TRACK_UNBALANCE])
		return;
	if (!parallel_track_upload_try(BATT_PAR_TRACK_UNBALANCE))
		return;

	chg_err("current out of balance\n");
	batt_par_track_latched[BATT_PAR_TRACK_UNBALANCE] = true;
	parallel_track_report(chip, "ParallelCellBranchUnbalance2To1", NULL,
			      TRACK_NOTIFY_TYPE_CHARGING_SLOW,
			      TRACK_NOTIFY_FLAG_PARALLEL_CELL_BRANCH_UNBALANCE_2TO1,
			      batch);
}

static void parallel_charge_slow_track_check(struct batt_parallel_ctx *chip,
					     struct parallel_track_batch *batch)
{
	if (!chip)
		return;

	if (!chip->charge_slow_active) {
		batt_par_track_latched[BATT_PAR_TRACK_CHARGE_SLOW] = false;
		return;
	}

	if (batt_par_track_latched[BATT_PAR_TRACK_CHARGE_SLOW])
		return;
	if (!parallel_track_upload_try(BATT_PAR_TRACK_CHARGE_SLOW))
		return;

	chg_err("branch current limit 60%% triggered\n");
	batt_par_track_latched[BATT_PAR_TRACK_CHARGE_SLOW] = true;
	parallel_track_report(chip, "ParallelCellCurrLimit60PCT", NULL,
			      TRACK_NOTIFY_TYPE_CHARGING_SLOW,
			      TRACK_NOTIFY_FLAG_PARALLEL_CELL_CURR_LIMIT_60PCT,
			      batch);
}

static void parallel_device_abnormal_track_check(struct batt_parallel_ctx *chip,
						 struct parallel_track_batch *batch)
{
	if (!chip)
		return;

	if (!chip->device_abnormal_active) {
		batt_par_track_latched[BATT_PAR_TRACK_DEVICE_ABNORMAL] = false;
		return;
	}

	if (batt_par_track_latched[BATT_PAR_TRACK_DEVICE_ABNORMAL])
		return;
	if (!parallel_track_upload_try(BATT_PAR_TRACK_DEVICE_ABNORMAL))
		return;

	chg_err("branch gauge disconnected, ParallelCellBranchOpen\n");
	batt_par_track_latched[BATT_PAR_TRACK_DEVICE_ABNORMAL] = true;
	parallel_track_report(chip, "ParallelCellBranchOpen", NULL,
			      TRACK_NOTIFY_TYPE_DEVICE_ABNORMAL,
			      TRACK_NOTIFY_FLAG_PARALLEL_CELL_BRANCH_OPEN,
			      batch);
}

static void parallel_sub_ibat_i2c_track_check(struct batt_parallel_ctx *chip,
					      struct parallel_track_batch *batch)
{
	if (!chip)
		return;

	if (!chip->sub_ibat_i2c_error_active) {
		batt_par_track_latched[BATT_PAR_TRACK_I2C_ERROR] = false;
		return;
	}

	if (batt_par_track_latched[BATT_PAR_TRACK_I2C_ERROR])
		return;
	if (!parallel_track_upload_try(BATT_PAR_TRACK_I2C_ERROR))
		return;

	if (chip->sub_batt_volt < TOTAL_BRANCH_UVLO_VOLT_MV) {
		chg_err("CW2217 communication UVLO, rc=%d v=%d mV\n",
			chip->sub_ibat_read_rc, chip->sub_batt_volt);
		parallel_track_report(chip, "CW2217UVLO", NULL,
				      TRACK_NOTIFY_TYPE_DEVICE_ABNORMAL,
				      TRACK_NOTIFY_FLAG_CW2217_UVLO,
				      batch);
	} else {
		chg_err("CW2217 I2C bus abnormal, rc=%d v=%d mV\n",
			chip->sub_ibat_read_rc, chip->sub_batt_volt);
		parallel_track_report(chip, "CW2217I2CError", NULL,
				      TRACK_NOTIFY_TYPE_DEVICE_ABNORMAL,
				      TRACK_NOTIFY_FLAG_CW2217_I2C_ERROR,
				      batch);
	}

	batt_par_track_latched[BATT_PAR_TRACK_I2C_ERROR] = true;
}

static void parallel_chg_power_daily_report(struct batt_parallel_ctx *chip,
					    struct parallel_track_batch *batch)
{
	/* Report only when the 24h window saw a positive peak update. */
	if (!chip || batt_par_daily_chg.max_power_mw <= 0)
		return;
	if (!parallel_track_upload_try(BATT_PAR_TRACK_CHARGER_INFO))
		return;

	chg_err("daily max chg power %d mW at %lld\n",
		batt_par_daily_chg.max_power_mw,
		(long long)batt_par_daily_chg.snap.record_time_s);
	parallel_track_report(chip, "ChargerInfo", &batt_par_daily_chg.snap,
			      TRACK_NOTIFY_TYPE_GENERAL_RECORD,
			      TRACK_NOTIFY_FLAG_CHARGER_INFO,
			      batch);
}

static void parallel_chg_power_daily_window_reset(time64_t curr_time)
{
	batt_par_daily_chg.max_power_mw = 0;
	batt_par_daily_chg.window_start_time = curr_time;
	memset(&batt_par_daily_chg.snap, 0, sizeof(batt_par_daily_chg.snap));
	batt_par_track_upload_count[BATT_PAR_TRACK_CHARGER_INFO] = 0;
}

static void parallel_chg_power_daily_track_check(struct batt_parallel_ctx *chip,
						 struct parallel_track_batch *batch)
{
	int chg_power_mw;
	time64_t curr_time, elapsed;

	if (!chip)
		return;

	curr_time = parallel_track_get_system_time_s();
	if (!batt_par_daily_chg.window_start_time)
		batt_par_daily_chg.window_start_time = curr_time;

	if (curr_time >= batt_par_daily_chg.window_start_time)
		elapsed = curr_time - batt_par_daily_chg.window_start_time;
	else
		elapsed = batt_par_daily_chg.window_start_time - curr_time;
	/* Report daily peak only when the 24h window expires. */
	if (elapsed > BATT_PAR_TRACK_UPLOAD_PERIOD) {
		parallel_chg_power_daily_report(chip, batch);
		parallel_chg_power_daily_window_reset(curr_time);
	}

	if (!parallel_chg_online(chip))
		return;

	chg_power_mw = parallel_get_chg_power_mw(chip);
	if (chg_power_mw <= 0 || chg_power_mw <= batt_par_daily_chg.max_power_mw)
		return;

	/* Refresh peak snapshot only; report exclusively at 24h window end. */
	batt_par_daily_chg.max_power_mw = chg_power_mw;
	parallel_chg_power_snap_capture(chip, &batt_par_daily_chg.snap, chg_power_mw);
}

static void parallel_track_init(struct batt_parallel_ctx *chip)
{
	if (!chip)
		return;

	parallel_track_state_reset();
}

static void parallel_track_check(struct batt_parallel_ctx *chip)
{
	struct parallel_track_batch *batch;

	if (!chip || chip->removing)
		return;

	/* Heap: 5 * ~520B exceeds Wframe-larger-than(2048) if on stack. */
	batch = kzalloc(sizeof(*batch), GFP_KERNEL);
	if (!batch) {
		chg_err("alloc track batch fail\n");
		return;
	}

	mutex_lock(&batt_par_track_lock);
	parallel_chg_power_daily_track_check(chip, batch);
	parallel_curr_unbalance_track_check(chip, batch);
	parallel_charge_slow_track_check(chip, batch);
	parallel_device_abnormal_track_check(chip, batch);
	parallel_sub_ibat_i2c_track_check(chip, batch);
	mutex_unlock(&batt_par_track_lock);

	/* Blocking track upload outside lock — avoids unlock/relock races. */
	parallel_track_flush_batch(batch);
	kfree(batch);
}

static void parallel_curr_spec_apply_wired_fcc(struct batt_parallel_ctx *chip,
					       int target_curr)
{
	if (!chip->wired_online || !chip->normal_chg_check)
		return;

	if (parallel_fastchg_active(chip)) {
		parallel_disable_vote_fcc(PARALLEL_VOTER);
		return;
	}

	if (target_curr == 0)
		parallel_disable_vote_fcc(PARALLEL_VOTER);
	else
		parallel_vote_fcc(PARALLEL_VOTER, target_curr);
}

/*
 * Compare pre-quantize raw against last applied limit. Stay on last while
 * raw is inside [last - HYST, last + HYST]; otherwise take stepped raw.
 * raw<=0 always clears so FCC can disable; spec_status != 0 bypasses hold.
 */
static int parallel_curr_limit_with_hyst(struct batt_parallel_ctx *chip,
					 int raw_curr, int spec_status)
{
	int last = chip->target_curr_limit;

	if (raw_curr <= 0)
		return 0;

	if (spec_status == 0 && last > 0 &&
	    raw_curr >= last - CURR_LIMIT_HYST_MA &&
	    raw_curr <= last + CURR_LIMIT_HYST_MA)
		return last;

	return raw_curr / CURR_STEP * CURR_STEP;
}

static void parallel_curr_spec_apply_vote(struct batt_parallel_ctx *chip,
					  int spec_status, int target_curr)
{
	chip->batt_spec_status = spec_status;
	if (spec_status < 0) {
		parallel_curr_limit_publish(chip);
		return;
	}

	target_curr = parallel_curr_limit_with_hyst(chip, target_curr, spec_status);
	if (parallel_chg_online(chip)) {
		chip->target_curr_limit = target_curr;
		parallel_curr_limit_publish(chip);
		parallel_curr_spec_apply_wired_fcc(chip, target_curr);
		/* WLS FCC vote: oplus_chg_wls_parallel_curr_limit_work */
	} else {
		chip->target_curr_limit = 0;
		if (chip->normal_chg_check)
			parallel_disable_vote_fcc(PARALLEL_VOTER);
	}
}

static void parallel_curr_spec_check_work(struct work_struct *work)
{
	struct delayed_work *dwork = to_delayed_work(work);
	struct batt_parallel_ctx *chip = container_of(dwork, struct batt_parallel_ctx, curr_spec_work);
	int target_curr = 0;
	int spec_status;

	if (!parallel_curr_spec_subs_ready(chip)) {
		if (!chip->removing && parallel_chg_online(chip)) {
			schedule_delayed_work(&chip->curr_spec_work,
					      msecs_to_jiffies(CURR_SPEC_CHECK_SUBS_RETRY_MS));
		} else {
			chg_err("wait gauge topic\n");
		}
		return;
	}

	parallel_update_batt_info(chip, true);
	parallel_gauge_fault_streak_update(chip);

	spec_status = parallel_ibat_over_spec(chip,
					      chip->main_batt_temp, chip->sub_batt_temp, &target_curr);
	parallel_curr_spec_apply_vote(chip, spec_status, target_curr);
	parallel_track_check(chip);

	if (!chip->removing && parallel_chg_online(chip))
		schedule_delayed_work(&chip->curr_spec_work,
				      OPLUS_CHG_UPDATE_INTERVAL(CURR_SPEC_CHECK_TIME));
	else
		parallel_variables_reset(chip);
}

static void parallel_wired_cb(struct mms_subscribe *subs, enum mms_msg_type type, u32 id, bool sync)
{
	struct batt_parallel_ctx *chip = subs->priv_data;
	union mms_msg_data data = { 0 };

	if (type != MSG_TYPE_ITEM || id != WIRED_ITEM_ONLINE)
		return;
	oplus_mms_get_item_data(chip->wired_topic, id, &data, false);
	parallel_present_update(chip, &chip->wired_online, !!data.intval);
}

static void parallel_wls_cb(struct mms_subscribe *subs, enum mms_msg_type type, u32 id, bool sync)
{
	struct batt_parallel_ctx *chip = subs->priv_data;
	union mms_msg_data data = { 0 };

	if (type != MSG_TYPE_ITEM || id != WLS_ITEM_PRESENT)
		return;
	oplus_mms_get_item_data(chip->wls_topic, id, &data, false);
	parallel_present_update(chip, &chip->wls_online, !!data.intval);
}

static void parallel_subscribe_wired(struct oplus_mms *topic, void *prv)
{
	struct batt_parallel_ctx *chip = prv;
	union mms_msg_data data = { 0 };

	chip->wired_topic = topic;
	chip->wired_subs = oplus_mms_subscribe(topic, chip, parallel_wired_cb, "batt_parallel");
	if (IS_ERR_OR_NULL(chip->wired_subs)) {
		chg_err("subscribe wired error %ld\n", PTR_ERR(chip->wired_subs));
		return;
	}
	oplus_mms_get_item_data(chip->wired_topic, WIRED_ITEM_ONLINE, &data, true);
	chip->wired_online = !!data.intval;
	chg_info("wired_online:%d wls_online:%d\n",
		 chip->wired_online, chip->wls_online);
	parallel_curr_spec_work_sched(chip);
}

static void parallel_subscribe_wls(struct oplus_mms *topic, void *prv)
{
	struct batt_parallel_ctx *chip = prv;
	union mms_msg_data data = { 0 };

	chip->wls_topic = topic;
	chip->wls_subs = oplus_mms_subscribe(topic, chip, parallel_wls_cb, "batt_parallel");
	if (IS_ERR_OR_NULL(chip->wls_subs)) {
		chg_err("subscribe wls error %ld\n", PTR_ERR(chip->wls_subs));
		return;
	}
	oplus_mms_get_item_data(chip->wls_topic, WLS_ITEM_PRESENT, &data, true);
	chip->wls_online = !!data.intval;
	chg_info("wired_online:%d wls_online:%d\n",
		 chip->wired_online, chip->wls_online);
	parallel_curr_spec_work_sched(chip);
}

static void parallel_gauge_cb(struct mms_subscribe *subs, enum mms_msg_type type, u32 id, bool sync)
{
}

static void parallel_main_gauge_cb(struct mms_subscribe *subs, enum mms_msg_type type, u32 id, bool sync)
{
}

static void parallel_subscribe_main_gauge(struct oplus_mms *topic, void *prv)
{
	struct batt_parallel_ctx *chip = prv;

	chip->main_gauge_topic = topic;
	chip->main_gauge_subs = oplus_mms_subscribe(topic, chip, parallel_main_gauge_cb, "batt_parallel");
	if (IS_ERR_OR_NULL(chip->main_gauge_subs))
		chg_err("subscribe main gauge error %ld\n", PTR_ERR(chip->main_gauge_subs));
}

static void parallel_sub_gauge_cb(struct mms_subscribe *subs, enum mms_msg_type type, u32 id, bool sync)
{
}

static void parallel_subscribe_sub_gauge(struct oplus_mms *topic, void *prv)
{
	struct batt_parallel_ctx *chip = prv;

	chip->sub_gauge_topic = topic;
	chip->sub_gauge_subs = oplus_mms_subscribe(topic, chip, parallel_sub_gauge_cb, "batt_parallel");
	if (IS_ERR_OR_NULL(chip->sub_gauge_subs))
		chg_err("subscribe sub gauge error %ld\n", PTR_ERR(chip->sub_gauge_subs));

	if (!chip->removing && parallel_chg_online(chip) &&
	    !IS_ERR_OR_NULL(chip->main_gauge_subs))
		parallel_curr_spec_work_sched(chip);
}

static void parallel_subscribe_gauge(struct oplus_mms *topic, void *prv)
{
	struct batt_parallel_ctx *chip = prv;
	int rc;

	chip->gauge_topic = topic;
	chip->gauge_parallel_total_branch =
		oplus_gauge_connect_is_parallel_total_branch(topic);
	chip->gauge_subs = oplus_mms_subscribe(topic, chip, parallel_gauge_cb, "batt_parallel");
	if (IS_ERR_OR_NULL(chip->gauge_subs))
		chg_err("subscribe gauge error %ld\n", PTR_ERR(chip->gauge_subs));
	if (!chip->gauge_parallel_total_branch) {
		rc = oplus_mms_wait_topic("gauge:0", parallel_subscribe_main_gauge, chip);
		if (rc < 0)
			chg_err("wait gauge:0 failed, rc=%d\n", rc);
		rc = oplus_mms_wait_topic("gauge:1", parallel_subscribe_sub_gauge, chip);
		if (rc < 0)
			chg_err("wait gauge:1 failed, rc=%d\n", rc);
	} else if (!chip->removing && parallel_chg_online(chip)) {
		parallel_curr_spec_work_sched(chip);
	}
}

static int parallel_topic_init(struct batt_parallel_ctx *chip)
{
	struct oplus_mms_config mms_cfg = {};
	int rc;

	mms_cfg.drv_data = chip;
	mms_cfg.of_node = chip->dev->of_node;
	chip->batt_topic = devm_oplus_mms_register(chip->dev, &parallel_batt_mms_desc, &mms_cfg);
	if (IS_ERR(chip->batt_topic)) {
		rc = PTR_ERR(chip->batt_topic);
		chg_err("register batt_parallel topic failed %d\n", rc);
		return rc;
	}

	rc = oplus_mms_wait_topic("wired", parallel_subscribe_wired, chip);
	if (rc < 0)
		return rc;
	rc = oplus_mms_wait_topic("wireless", parallel_subscribe_wls, chip);
	if (rc < 0)
		return rc;
	rc = oplus_mms_wait_topic("gauge", parallel_subscribe_gauge, chip);
	if (rc < 0)
		return rc;
	return 0;
}

static ssize_t batt_parallel_chg_read(struct file *fp, char __user *buff,
				      size_t count, loff_t *off)
{
	struct batt_parallel_ctx *chip = g_batt_parallel_chip;
	char page[BATT_PAR_IOBUF_SIZE] = { 0 };
	int len;

	if (!chip)
		return -ENODEV;

	parallel_update_batt_info(chip, true);

	len = scnprintf(page, sizeof(page),
			"main_current=%d\nsub_current=%d\nsub_voltage=%d\nsub_soc=%d\nsub_temperature=%d\nmain_soc=%d\n",
			chip->main_ibat_ma, chip->sub_ibat_ma, chip->sub_batt_volt,
			chip->sub_batt_soc, chip->sub_batt_temp,
			chip->main_batt_soc);

	return simple_read_from_buffer(buff, count, off, page, len);
}

static ssize_t batt_parallel_chg_write(struct file *fp, const char __user *buf,
				       size_t count, loff_t *pos)
{
	return count;
}

static long batt_parallel_chg_ioctl(struct file *fp, unsigned int code,
				    unsigned long value)
{
	struct batt_parallel_ctx *chip = g_batt_parallel_chip;
	char src[BATT_PAR_IOBUF_SIZE] = { 0 };
	void __user *user_buf = (void __user *)value;
	int ret = -EINVAL;

	if (!chip)
		return -ENODEV;

	parallel_update_batt_info(chip, true);

	chg_info("ioctl code=0x%x tb=%d main_i=%d sub_i=%d\n",
		 code, chip->gauge_parallel_total_branch,
		 chip->main_ibat_ma, chip->sub_ibat_ma);

	switch (code) {
	case OPLUS_CHG_GET_SUB_CURRENT:
		ret = scnprintf(src, sizeof(src), "sub_current=%d\n", chip->sub_ibat_ma);
		break;
	case OPLUS_CHG_GET_MAIN_CURRENT:
		ret = scnprintf(src, sizeof(src), "main_current=%d\n", chip->main_ibat_ma);
		break;
	case OPLUS_CHG_GET_SUB_VOLTAGE:
		ret = scnprintf(src, sizeof(src), "sub_voltage=%d\n", chip->sub_batt_volt);
		break;
	case OPLUS_CHG_GET_SUB_SOC:
		ret = scnprintf(src, sizeof(src), "sub_soc=%d\n", chip->sub_batt_soc);
		break;
	case OPLUS_CHG_GET_SUB_TEMPERATURE:
		ret = scnprintf(src, sizeof(src), "sub_temperature=%d\n", chip->sub_batt_temp);
		break;
	case OPLUS_CHG_GET_PARALLEL_SUPPORT:
		if (oplus_chg_parallel_support()) {
			ret = scnprintf(src, sizeof(src), "support\n");
		} else {
			return -EINVAL;
		}
		break;
	default:
		return -EINVAL;
	}

	if (ret <= 0)
		return -EINVAL;
	if (!access_ok(user_buf, ret))
		return -EFAULT;
	if (copy_to_user(user_buf, src, ret))
		return -EFAULT;
	return ret;
}

static int batt_parallel_chg_open(struct inode *ip, struct file *fp)
{
	struct batt_parallel_ctx *chip = g_batt_parallel_chip;

	if (!chip)
		return -ENODEV;
	if (atomic_cmpxchg(&chip->file_opened, 0, 1))
		return -EBUSY;
	fp->private_data = chip;
	return 0;
}

static int batt_parallel_chg_release(struct inode *ip, struct file *fp)
{
	struct batt_parallel_ctx *chip = fp->private_data;

	fp->private_data = NULL;
	if (chip)
		WARN_ON(atomic_cmpxchg(&chip->file_opened, 1, 0) != 1);
	return 0;
}

static const struct file_operations batt_parallel_chg_fops = {
	.owner = THIS_MODULE,
	.read = batt_parallel_chg_read,
	.write = batt_parallel_chg_write,
	.unlocked_ioctl = batt_parallel_chg_ioctl,
	.open = batt_parallel_chg_open,
	.release = batt_parallel_chg_release,
};

static struct miscdevice batt_parallel_chg_device = {
	.name = "oplus_chg",
	.fops = &batt_parallel_chg_fops,
};

static int batt_parallel_probe(struct platform_device *pdev)
{
	struct batt_parallel_ctx *chip;
	int rc;

	chip = devm_kzalloc(&pdev->dev, sizeof(*chip), GFP_KERNEL);
	if (!chip)
		return -ENOMEM;
	chip->dev = &pdev->dev;
	platform_set_drvdata(pdev, chip);

	rc = parallel_parse_dt(chip);
	if (rc < 0)
		return rc;

	INIT_DELAYED_WORK(&chip->curr_spec_work, parallel_curr_spec_check_work);
	parallel_track_init(chip);

	rc = parallel_topic_init(chip);
	if (rc < 0)
		return rc;

#if !IS_ENABLED(CONFIG_OPLUS_CHG_PARALLEL)
	rc = misc_register(&batt_parallel_chg_device);
	if (rc < 0) {
		chg_err("misc_register oplus_chg failed, rc=%d\n", rc);
		return rc;
	}
#endif

	g_batt_parallel_chip = chip;
	chg_info("probe ok\n");
	return 0;
}

#if (LINUX_VERSION_CODE >= KERNEL_VERSION(6, 12, 0))
static void batt_parallel_remove(struct platform_device *pdev)
#else
static int batt_parallel_remove(struct platform_device *pdev)
#endif
{
	struct batt_parallel_ctx *chip = platform_get_drvdata(pdev);

#if !IS_ENABLED(CONFIG_OPLUS_CHG_PARALLEL)
	misc_deregister(&batt_parallel_chg_device);
#endif
	g_batt_parallel_chip = NULL;

	if (chip) {
		chip->removing = true;
		cancel_delayed_work_sync(&chip->curr_spec_work);
		if (!IS_ERR_OR_NULL(chip->wired_subs)) {
			oplus_mms_unsubscribe(chip->wired_subs);
			chip->wired_subs = NULL;
		}
		if (!IS_ERR_OR_NULL(chip->wls_subs)) {
			oplus_mms_unsubscribe(chip->wls_subs);
			chip->wls_subs = NULL;
		}
		if (!IS_ERR_OR_NULL(chip->gauge_subs)) {
			oplus_mms_unsubscribe(chip->gauge_subs);
			chip->gauge_subs = NULL;
		}
		if (!IS_ERR_OR_NULL(chip->main_gauge_subs)) {
			oplus_mms_unsubscribe(chip->main_gauge_subs);
			chip->main_gauge_subs = NULL;
		}
		if (!IS_ERR_OR_NULL(chip->sub_gauge_subs)) {
			oplus_mms_unsubscribe(chip->sub_gauge_subs);
			chip->sub_gauge_subs = NULL;
		}
		parallel_track_state_reset();
		chip->wired_topic = NULL;
		chip->wls_topic = NULL;
		chip->gauge_topic = NULL;
		chip->main_gauge_topic = NULL;
		chip->sub_gauge_topic = NULL;
	}
	platform_set_drvdata(pdev, NULL);

#if (LINUX_VERSION_CODE < KERNEL_VERSION(6, 12, 0))
	return 0;
#endif
}

static const struct of_device_id batt_parallel_match[] = {
	{.compatible = "oplus,batt-parallel"},
	{},
};

static struct platform_driver batt_parallel_driver = {
	.driver = {
		.name = "oplus-batt-parallel",
		.of_match_table = of_match_ptr(batt_parallel_match),
	},
	.probe = batt_parallel_probe,
	.remove = batt_parallel_remove,
};

static __init int batt_parallel_init(void)
{
	return platform_driver_register(&batt_parallel_driver);
}

static __exit void batt_parallel_exit(void)
{
	platform_driver_unregister(&batt_parallel_driver);
}

#if !IS_ENABLED(CONFIG_OPLUS_CHG_PARALLEL)
/* voocphy / chglib use this for dual-path curr_spec limiting via batt_parallel. */
int oplus_chg_parallel_support(void)
{
	return PARALLEL_SWITCH_IC;
}
#endif

oplus_chg_module_register(batt_parallel);
