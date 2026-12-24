/***********************************************************
** Copyright (C), 2026-2026, OPLUS Mobile Comm Corp., Ltd.
** File: oplus_hal_fuel_gauge.c
** Description: FUEL gauge driver.
** Version: 1.0
** Date : 2026/04/20
**
** ---------------------Revision History: ---------------------
** <author> <date> <desc>
** lizhijie 2026/04/20 initial version
****************************************************************/

#define pr_fmt(fmt) "[FUEL_GAUGE]([%s][%d]): " fmt, __func__, __LINE__

#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/of.h>
#include <linux/of_device.h>
#include <linux/slab.h>
#include <linux/version.h>
#include <linux/atomic.h>
#include <linux/ktime.h>
#include <linux/power_supply.h>
#include <linux/fs.h>
#include <linux/miscdevice.h>
#include <linux/uaccess.h>
#include <linux/ioctl.h>
#include <linux/string.h>

#include <oplus_chg_ic.h>
#include <oplus_chg_module.h>
#include <oplus_chg_comm.h>
#include <oplus_mms_wired.h>
#include <oplus_mms_gauge.h>
#include <oplus_chg_wls.h>
#include <oplus_chg_mutual.h>
#include <oplus_chg_voter.h>

#define FUEL_GAUGE_UPDATE_MAGIC		0x08119214
#define FUEL_READ_WAIT_TIME_MS		350
#define FUEL_ALG_WAIT_TIME_MS		300
#define FUEL_BROTHER_VOLT_SHIFT		16

#define FG_SOH_MIN			0
#define FG_SOH_MAX			100
#define FG_RM_MIN			0
#define FG_RM_MAX			12000
#define FG_CC_MIN			0
#define FG_CC_MAX			5000
#define FG_QMAX_MIN			10
#define FG_QMAX_MAX			12000
#define FG_SOC_MIN			0
#define FG_SOC_MAX			100
#define FG_DEFAULT_SOC			50

/*
 * Reserved CMD_FG_ACTION AIDL token for the RUS kill switch; do not reuse it
 * as a generic/debug/error response. Any future CMD_FG_ACTION protocol change
 * is jointly owned by AIDL and kernel and must stay backward compatible with
 * this token; if the contract evolves, both sides update in lockstep.
 */
#define FG_DISABLE_RSP			"disable"
#define FG_DISABLE_RSP_LEN		(sizeof(FG_DISABLE_RSP) - 1)

enum fuel_batt_index {
	BATT_INDEX_INVALID = 0,
	BATT_INDEX_MAIN = 1,
	BATT_INDEX_SUB = 2,
	BATT_INDEX_MAX,
};

enum fuel_mutual_sub_cmd {
	MUTUAL_SUB_CMD_GET_ALL_INFO = 1,
	MUTUAL_SUB_CMD_UPDATE_SRC_BATT_INFO = 2,
	MUTUAL_SUB_CMD_SET_RECORD_BATT_INFO = 3,

	MUTUAL_SUB_CMD_MAX,
};

struct fuel_mutual_head {
	int cmd;
	int magic;
	int index;
}__attribute__((aligned(4)));

struct fuel_record_all_data {
	int batt_soc;
	int batt_soh;
	int batt_qmax;
	int batt_cc;
	int batt_rm;
}__attribute__((aligned(4)));

struct fuel_mutual_get_all_data {
	struct fuel_mutual_head head;
	struct fuel_record_all_data record_all_data;
}__attribute__((aligned(4)));

#define FUEL_GAUGE_MISC_IOC_MAGIC		'B'
#define FUEL_GAUGE_IOC_SET_RECORD		_IOW(FUEL_GAUGE_MISC_IOC_MAGIC, 0x20, struct fuel_mutual_get_all_data)

struct fuel_mutual_update_src_data {
	struct fuel_mutual_head head;
	int batt_vol;
	int batt_curr;
	int batt_temp;
	int dec_volt;
	int cv_curr;
	int term_volt;
	int passed_q;
	u32 timestamp_ns_lo;
	u32 timestamp_ns_hi; /* CLOCK_BOOTTIME ns, lo/hi for stable 32/64-bit ABI */
	int chg_full_vote; /* CHG_FULL_VOTER on WIRED/WLS_CHARGING_DISABLE; >0 full-stop */
}__attribute__((aligned(4)));

struct chip_fuel_gauge {
	struct device *dev;
	struct oplus_chg_ic_dev *ic_dev;

	struct mutex update_mutex;
	atomic_t suspended;
	atomic_t updating;
	atomic_t can_update;
	atomic_t enable;
	int batt_index;

	u32 dec_volt_curr;

	struct votable *gauge_term_voltage_votable;
	struct votable *wired_charging_disable_votable;
	struct votable *wls_charging_disable_votable;
	struct oplus_mms *comm_topic;
	struct mms_subscribe *comm_subs;

	struct oplus_mms *gauge_topic;
	struct mms_subscribe *gauge_subs;

	struct oplus_mms *main_gauge_topic;
	struct oplus_mms *sub_gauge_topic;
	struct oplus_mms *wired_topic;
	struct oplus_mms *wls_topic;

	struct work_struct gauge_info_update_work;
	struct work_struct gauge_init_update_work;
	struct fuel_record_all_data record_all_data;
	struct completion data_completed_ack;
	struct completion alg_completed_ack;
	struct oplus_chg_mutual_notifier fuel_gauge_action_nb;

	struct miscdevice misc_dev;
	struct workqueue_struct *update_wq;
};

static bool is_gauge_term_voltage_votable_available(struct chip_fuel_gauge *chip)
{
	if (!chip->gauge_term_voltage_votable)
		chip->gauge_term_voltage_votable = find_votable("GAUGE_TERM_VOLTAGE");
	return !!chip->gauge_term_voltage_votable;
}

static bool is_wired_charging_disable_votable_available(struct chip_fuel_gauge *chip)
{
	if (!chip->wired_charging_disable_votable)
		chip->wired_charging_disable_votable =
			find_votable("WIRED_CHARGING_DISABLE");
	return !!chip->wired_charging_disable_votable;
}

static bool is_wls_charging_disable_votable_available(struct chip_fuel_gauge *chip)
{
	if (!chip->wls_charging_disable_votable)
		chip->wls_charging_disable_votable =
			find_votable("WLS_CHARGING_DISABLE");
	return !!chip->wls_charging_disable_votable;
}

static bool is_main_gauge_topic_available(struct chip_fuel_gauge *chip)
{
	if (!chip->main_gauge_topic)
		chip->main_gauge_topic = oplus_mms_get_by_name("gauge:0");

	return !!chip->main_gauge_topic;
}

static bool is_sub_gauge_topic_available(struct chip_fuel_gauge *chip)
{
	if (!chip->sub_gauge_topic)
		chip->sub_gauge_topic = oplus_mms_get_by_name("gauge:1");

	return !!chip->sub_gauge_topic;
}

static bool is_wired_topic_available(struct chip_fuel_gauge *chip)
{
	if (!chip->wired_topic)
		chip->wired_topic = oplus_mms_get_by_name("wired");

	return !!chip->wired_topic;
}

static bool is_wls_topic_available(struct chip_fuel_gauge *chip)
{
	if (!chip->wls_topic)
		chip->wls_topic = oplus_mms_get_by_name("wireless");

	return !!chip->wls_topic;
}

static int fuel_gauge_mutual_get_all_data(struct chip_fuel_gauge *chip)
{
	struct fuel_mutual_get_all_data all_data = { 0 };

	all_data.head.magic = FUEL_GAUGE_UPDATE_MAGIC;
	all_data.head.index = chip->batt_index;
	all_data.head.cmd = MUTUAL_SUB_CMD_GET_ALL_INFO;

	mutex_lock(&chip->update_mutex);
	all_data.record_all_data = chip->record_all_data;
	mutex_unlock(&chip->update_mutex);

	oplus_chg_set_mutual_cmd(CMD_FG_ACTION, sizeof(all_data), &all_data);

	return NOTIFY_OK;
}

static bool fuel_gauge_update_work_precheck(struct chip_fuel_gauge *chip)
{
	if (atomic_read(&chip->suspended))
		return false;

	if (!atomic_read(&chip->enable)) {
		/* RUS disabled during in-flight request: skip computation but
		 * still clear updating and complete data_completed_ack so
		 * any pending waiter is not stuck. alg_completed_ack was
		 * already completed by notify_call early_exit.
		 */
		chg_info("FG algorithm is disabled, skip update\n");
		return false;
	}

	return true;
}

static bool fuel_gauge_info_update_work_precheck(struct chip_fuel_gauge *chip)
{
	if (!fuel_gauge_update_work_precheck(chip))
		return false;

	if (chip->gauge_topic == NULL)
		return false;

	return true;
}

static void fuel_gauge_init_update_work(struct work_struct *work)
{
	struct chip_fuel_gauge *chip = container_of(work, struct chip_fuel_gauge, gauge_init_update_work);

	if (!fuel_gauge_update_work_precheck(chip))
		goto out;

	reinit_completion(&chip->alg_completed_ack);
	reinit_completion(&chip->data_completed_ack);

	if (atomic_read(&chip->suspended))
		goto out;

	/* RUS disable is delivered only by notify_call after this work issues
	 * CMD_FG_ACTION, so enable stays 1 from precheck until the mutual cmd
	 * below is sent. If disable arrives while waiting for AIDL, notify_call
	 * early_exit completes alg_completed_ack and out still clears waiters.
	 */
	fuel_gauge_mutual_get_all_data(chip);

	if (atomic_read(&chip->updating) == 1) {
		if (atomic_read(&chip->suspended))
			goto out;

		wait_for_completion_timeout(&chip->alg_completed_ack,  msecs_to_jiffies(FUEL_ALG_WAIT_TIME_MS));
	}

out:
	atomic_set(&chip->updating, 0);
	complete_all(&chip->data_completed_ack);
}

static void fuel_gauge_start_update(struct chip_fuel_gauge *chip, int cmd)
{
	/* Fast-path filter. RUS disable is reported on an in-flight request,
	 * so updating serializes concurrent queues; work re-checks enable and
	 * out still clears updating/completes data_completed_ack for waiters.
	 */
	if (!atomic_read(&chip->enable))
		return;

	if (atomic_read(&chip->suspended))
		return;

	if (!atomic_read(&chip->can_update))
		return;

	if (atomic_cmpxchg(&chip->updating, 0, 1) != 0)
		return;

	if (cmd == MUTUAL_SUB_CMD_GET_ALL_INFO)
		queue_work(chip->update_wq, &chip->gauge_init_update_work);
	else
		queue_work(chip->update_wq, &chip->gauge_info_update_work);
}

static void fuel_gauge_subs_comm_callback(
	struct mms_subscribe *subs, enum mms_msg_type type, u32 id, bool sync)
{
	struct chip_fuel_gauge *chip = subs->priv_data;
	union mms_msg_data data = { 0 };

	switch (type) {
	case MSG_TYPE_ITEM:
		switch (id) {
		case COMM_ITEM_DEC_VOLT_CURR:
			oplus_mms_get_item_data(chip->comm_topic, id, &data, false);
			chip->dec_volt_curr = data.intval;
			break;
		case COMM_ITEM_BOOT_COMPLETED:
			/* Telemetry mode skips oplus_fuel_gauge_init, ic_dev->online stays false.
			 * Enable mutual updates after boot completed (timer/MMS will drive start_update). */
			if (chip->ic_dev && !chip->ic_dev->online)
				atomic_set(&chip->can_update, 1);
			break;
		default:
			break;
		}
		break;
	default:
		break;
	}
}

static void fuel_gauge_subscribe_comm_topic(struct oplus_mms *topic, void *prv_data)
{
	struct chip_fuel_gauge *chip = prv_data;
	union mms_msg_data data = { 0 };


	chip->comm_topic = topic;
	chip->comm_subs = oplus_mms_subscribe(chip->comm_topic, chip,
					      fuel_gauge_subs_comm_callback,
					      chip->ic_dev->manu_name);
	if (IS_ERR_OR_NULL(chip->comm_subs)) {
		chg_err("subscribe common topic error, rc=%ld\n", PTR_ERR(chip->comm_subs));
		chip->comm_subs = NULL;
		return;
	}

	oplus_mms_get_item_data(chip->comm_topic, COMM_ITEM_DEC_VOLT_CURR, &data, true);
	chip->dec_volt_curr = data.intval;
}

static void fuel_gauge_subs_gauge_callback(struct mms_subscribe *subs,
	enum mms_msg_type type, u32 id, bool sync)
{
	struct chip_fuel_gauge *chip = subs->priv_data;

	switch (type) {
	case MSG_TYPE_TIMER:
		fuel_gauge_start_update(chip, MUTUAL_SUB_CMD_UPDATE_SRC_BATT_INFO);
		break;
	case MSG_TYPE_ITEM:
		switch (id) {
		case GAUGE_ITEM_RESUME:
			fuel_gauge_start_update(chip, MUTUAL_SUB_CMD_UPDATE_SRC_BATT_INFO);
			break;
		default:
			break;
		}
		break;
	default:
		break;
	}
}

static void fuel_gauge_subscribe_gauge_topic(struct oplus_mms *topic, void *prv_data)
{
	struct chip_fuel_gauge *chip = prv_data;
	union mms_msg_data data = { 0 };

	chip->gauge_topic = topic;
	chip->gauge_subs = oplus_mms_subscribe(chip->gauge_topic, chip,
					       fuel_gauge_subs_gauge_callback, "fuel_gauge");
	if (IS_ERR_OR_NULL(chip->gauge_subs)) {
		chg_err("subscribe gauge topic error, rc=%ld\n", PTR_ERR(chip->gauge_subs));
		return;
	}

	oplus_mms_get_item_data(chip->gauge_topic, GAUGE_ITEM_CAR_C, &data, true);

	/* Non-telemetry mode only: can_update is set in init before subscribe; telemetry
	 * waits for COMM_ITEM_BOOT_COMPLETED and returns here with can_update still 0. */
	fuel_gauge_start_update(chip, MUTUAL_SUB_CMD_UPDATE_SRC_BATT_INFO);
}

static bool fuel_gauge_is_in_range(int value, int min, int max)
{
	return value >= min && value <= max;
}

static bool fuel_gauge_validate_record_all_data(struct fuel_record_all_data *record_all_data)
{
	return fuel_gauge_is_in_range(record_all_data->batt_soc, FG_SOC_MIN, FG_SOC_MAX) &&
		fuel_gauge_is_in_range(record_all_data->batt_soh, FG_SOH_MIN, FG_SOH_MAX) &&
		fuel_gauge_is_in_range(record_all_data->batt_qmax, FG_QMAX_MIN, FG_QMAX_MAX) &&
		fuel_gauge_is_in_range(record_all_data->batt_rm, FG_RM_MIN, FG_RM_MAX) &&
		fuel_gauge_is_in_range(record_all_data->batt_cc, FG_CC_MIN, FG_CC_MAX);
}

static void fuel_gauge_read_topic_batt_info(
	struct oplus_mms *topic, bool sync, struct fuel_mutual_update_src_data *update_info)
{
	union mms_msg_data data = { 0 };

	oplus_mms_get_item_data(topic, GAUGE_ITEM_VOL_MAX, &data, sync);
	update_info->batt_vol = data.intval;
	oplus_mms_get_item_data(topic, GAUGE_ITEM_CURR, &data, sync);
	update_info->batt_curr = data.intval;
	oplus_mms_get_item_data(topic, GAUGE_ITEM_TEMP, &data, sync);
	update_info->batt_temp = data.intval;
}

static void fuel_gauge_update_record_all_data(
	struct chip_fuel_gauge *chip, struct fuel_record_all_data *record_all_data)
{
	mutex_lock(&chip->update_mutex);
	if (fuel_gauge_validate_record_all_data(record_all_data))
		memmove(&chip->record_all_data, record_all_data,
			sizeof(struct fuel_record_all_data));
	mutex_unlock(&chip->update_mutex);
}

static int fuel_gauge_dispatch_mutual_cmd(
	struct chip_fuel_gauge *chip, struct fuel_mutual_get_all_data *all_data)
{
	if (all_data->head.magic != FUEL_GAUGE_UPDATE_MAGIC) {
		chg_err("magic is invalid\n");
		return NOTIFY_DONE;
	}

	if (all_data->head.index != chip->batt_index) {
		chg_err("index is invalid\n");
		return NOTIFY_DONE;
	}

	switch (all_data->head.cmd) {
	case MUTUAL_SUB_CMD_SET_RECORD_BATT_INFO:
		fuel_gauge_update_record_all_data(chip, &all_data->record_all_data);
		atomic_set(&chip->updating, 0);
		complete_all(&chip->alg_completed_ack);
		chg_info("batt_soc = %d, batt_soh = %d, batt_qmax = %d, batt_cc = %d, batt_rm = %d\n",
			chip->record_all_data.batt_soc,
			chip->record_all_data.batt_soh,
			chip->record_all_data.batt_qmax,
			chip->record_all_data.batt_cc,
			chip->record_all_data.batt_rm);
		break;
	default:
		chg_err("cmd is invalid\n");
		return NOTIFY_DONE;
	}

	return NOTIFY_OK;
}

static bool fuel_gauge_handle_disable_rsp(
	struct chip_fuel_gauge *chip, u16 data_size, const void *data)
{
	/* For now this is only a tracking hook, not a commercial feature.
	 * If upper AIDL returns "disable", RUS has disabled the FG algorithm,
	 * so stop the whole feature and avoid further kernel requests to AIDL.
	 * This disable state is intentionally persistent. The FG calculation
	 * parameters handled here are telemetry-only and are not used for user
	 * visible SOC/SOH display or other charging protection decisions, so
	 * disabling this path does not affect user-facing battery behavior.
	 * This RUS switch is only an emergency mitigation for AIDL/algorithm
	 * crash or stability issues; normal operation must not send it. Keeping
	 * the feature disabled until reboot/re-probe or a fixed version update
	 * avoids repeatedly re-entering a known unstable telemetry path.
	 * Do not add a runtime re-enable path unless this telemetry-only design
	 * changes; reboot/re-probe recovery is acceptable for this kill switch.
	 * If this feature becomes commercial or feeds user-facing decisions, the
	 * enable policy must be redesigned, for example by deciding whether to
	 * load this fuel_gauge driver at bootloader/boot time instead of relying
	 * on this telemetry-stage runtime disable response.
	 * data_size is the 16-bit length encoded in mutual notifier param; this
	 * path only matches the fixed 7-byte FG disable response.
	 * Under the current CMD_FG_ACTION AIDL contract, this exact 7-byte
	 * "disable" payload is reserved for the RUS kill switch and this command
	 * does not return other free-form 7-byte text responses, so a payload
	 * collision is not possible. Future protocol extensions are jointly
	 * updated by AIDL and kernel in lockstep and must remain backward
	 * compatible with this reserved token.
	 * The comparison relies on the mutual framework passing matching
	 * data_buf/data_size from the same response payload.
	 */
	if (data_size != FG_DISABLE_RSP_LEN || !data ||
	    memcmp(data, FG_DISABLE_RSP, FG_DISABLE_RSP_LEN))
		return false;

	atomic_set(&chip->enable, 0);
	chg_info("RUS has disabled the FG algorithm\n");
	return true;
}

static int fuel_gauge_action_mutual_notify_call(
	struct notifier_block *nb, unsigned long param, void *v)
{
	struct oplus_chg_mutual_notifier *notifier;
	struct chip_fuel_gauge *chip;
	u16 data_size;

	notifier = container_of(nb, struct oplus_chg_mutual_notifier, nb);
	chip = container_of(notifier, struct chip_fuel_gauge, fuel_gauge_action_nb);

	if (mutual_info_to_cmd(param) != CMD_FG_ACTION)
		return NOTIFY_OK;

	data_size = mutual_info_to_data_size(param);
	/* Per oplus_chg_mutual contract, v points to mutual_cmd->data_buf[256]. */
	if (data_size)
		fuel_gauge_handle_disable_rsp(chip, data_size, v);

	/* data size is zero means AIDL is busy; enable=false means RUS has disabled this feature.
	 * If fuel_gauge_handle_disable_rsp() just set enable=0, the following atomic_read()
	 * is in the same notify_call context and does not need an extra lock.
	 */
	if (!data_size) {
		chg_err("device is busy\n");
		goto early_exit;
	} else if (!atomic_read(&chip->enable)) {
		chg_err("feature is disabled by RUS\n");
		goto early_exit;
	}

	/* data size > 0 only means that the bottom layer receives ack of aidl processing command,
	and then ioctl processes the real data sent by aidl. So we don't need to do anything.
	we not need check alg completed ack at here, it will be cleared by ioctl process, and at info_update_work
	we will check ioctl process is completed, if not, we will wait for it max 50ms */

	return NOTIFY_OK;

early_exit:
	atomic_set(&chip->updating, 0);
	/* only clear alg completed ack , data completed ack will be cleared by work*/
	complete_all(&chip->alg_completed_ack);
	return NOTIFY_OK;
}

static int fuel_gauge_action_mutual_notify_reg(struct chip_fuel_gauge *chip)
{
	int rc = 0;

	chip->fuel_gauge_action_nb.name = "fuel_gauge_action";
	chip->fuel_gauge_action_nb.cmd = CMD_FG_ACTION;
	chip->fuel_gauge_action_nb.nb.notifier_call = fuel_gauge_action_mutual_notify_call;
	rc = oplus_chg_reg_mutual_notifier(&chip->fuel_gauge_action_nb);
	if (rc < 0) {
		chg_err("register fuel gauge action event notifier error, rc=%d\n", rc);
		return rc;
	}

	return 0;
}

static void fuel_gauge_get_brother_volt(
	struct chip_fuel_gauge *chip, struct fuel_mutual_update_src_data *update_info)
{
	int batt_num;
	union mms_msg_data data = { 0 };

	batt_num = oplus_gauge_get_batt_num();
	if (batt_num == 2 && is_support_parallel_battery(chip->gauge_topic) == DEFAULT_CONNECT_TYPE) {
		oplus_mms_get_item_data(chip->gauge_topic, GAUGE_ITEM_VOL_MIN, &data, false);
		update_info->batt_vol |= data.intval << FUEL_BROTHER_VOLT_SHIFT;
	}
}

static int fuel_gauge_get_passed_q(struct chip_fuel_gauge *chip, int index)
{
	int passed_q = 0;
	int batt_num;
	union mms_msg_data data = { 0 };

	batt_num = oplus_gauge_get_batt_num();
	if (batt_num == 2 && is_support_parallel_battery(chip->gauge_topic) == DEFAULT_CONNECT_TYPE) {
		oplus_mms_get_item_data(chip->gauge_topic, GAUGE_ITEM_CAR_C, &data, false);
		passed_q = data.intval;
		passed_q /= 2;
	} else {
		oplus_gauge_get_car_c(chip->gauge_topic, index, &passed_q);
	}

	return passed_q;
}

static int fuel_gauge_fill_batt_info(
	struct chip_fuel_gauge *chip, struct fuel_mutual_update_src_data *update_info)
{
	if (chip->batt_index == BATT_INDEX_SUB && is_sub_gauge_topic_available(chip)) {
		fuel_gauge_read_topic_batt_info(chip->sub_gauge_topic, true, update_info);
		return fuel_gauge_get_passed_q(chip, 1);
	}

	if (chip->batt_index == BATT_INDEX_MAIN && is_main_gauge_topic_available(chip)) {
		fuel_gauge_read_topic_batt_info(chip->main_gauge_topic, true, update_info);
		return fuel_gauge_get_passed_q(chip, 0);
	}

	fuel_gauge_read_topic_batt_info(chip->gauge_topic, false, update_info);
	fuel_gauge_get_brother_volt(chip, update_info);

	return fuel_gauge_get_passed_q(chip, 0);
}

static void fuel_gauge_fill_term_info(
	struct chip_fuel_gauge *chip, struct fuel_mutual_update_src_data *update_info)
{
	int term_voltage = 0;

	if (is_gauge_term_voltage_votable_available(chip))
		term_voltage = get_effective_result(chip->gauge_term_voltage_votable);

	update_info->term_volt = term_voltage > 0 ? term_voltage : 3300;
}

static void fuel_gauge_fill_dec_info(
	struct chip_fuel_gauge *chip, struct fuel_mutual_update_src_data *update_info)
{
	u32 dec_volt_curr;

	/* Single source: COMM_ITEM_DEC_VOLT_CURR packs dec_vol/iterm/sub_iterm.
	 * High-16bit volt is dec_cv.dec_vol (mV derate), not absolute FV.
	 */
	dec_volt_curr = chip->dec_volt_curr;

	/* Zero window: cleared/unpublished dec_volt_curr => dec_volt/cv_curr report 0. */
	if (dec_volt_curr == 0) {
		update_info->dec_volt = 0;
		update_info->cv_curr = 0;
		return;
	}

	update_info->dec_volt = (dec_volt_curr >> CUTOFF_DATA_SHIFT) & CUTOFF_DATA_MASK;
	if (chip->batt_index == BATT_INDEX_MAIN)
		update_info->cv_curr = (dec_volt_curr >> CUTOFF_ITERM_SHIFT) & CUTOFF_ITERM_MASK;
	else
		update_info->cv_curr = dec_volt_curr & CUTOFF_ITERM_MASK;
}

static void fuel_gauge_fill_chg_full_vote(
	struct chip_fuel_gauge *chip, struct fuel_mutual_update_src_data *update_info)
{
	union mms_msg_data data = { 0 };
	int vote_val;
	bool wired_online = false;
	bool wls_online = false;

	update_info->chg_full_vote = 0;

	if (is_wired_topic_available(chip)) {
		oplus_mms_get_item_data(chip->wired_topic, WIRED_ITEM_ONLINE, &data, false);
		wired_online = !!data.intval;
	}
	if (is_wls_topic_available(chip)) {
		oplus_mms_get_item_data(chip->wls_topic, WLS_ITEM_ONLINE, &data, false);
		wls_online = !!data.intval;
	}

	if (wls_online) {
		if (is_wls_charging_disable_votable_available(chip)) {
			vote_val = get_client_vote(chip->wls_charging_disable_votable, CHG_FULL_VOTER);
			if (vote_val > 0)
				update_info->chg_full_vote = vote_val;
		}
	}
	if (wired_online) {
		if (is_wired_charging_disable_votable_available(chip)) {
			vote_val = get_client_vote(chip->wired_charging_disable_votable, CHG_FULL_VOTER);
			if (vote_val > 0 && update_info->chg_full_vote == 0)
				update_info->chg_full_vote = vote_val;
		}
	}
}

static void fuel_gauge_fill_update_info(
	struct chip_fuel_gauge *chip, struct fuel_mutual_update_src_data *update_info)
{
	int passed_q;
	u64 timestamp_ns;

	if (atomic_read(&chip->suspended))
		return;

	passed_q = fuel_gauge_fill_batt_info(chip, update_info);
	timestamp_ns = ktime_get_boottime_ns();

	update_info->timestamp_ns_lo = lower_32_bits(timestamp_ns);
	update_info->timestamp_ns_hi = upper_32_bits(timestamp_ns);

	update_info->head.magic = FUEL_GAUGE_UPDATE_MAGIC;
	update_info->head.index = chip->batt_index;
	update_info->head.cmd = MUTUAL_SUB_CMD_UPDATE_SRC_BATT_INFO;
	update_info->passed_q = passed_q;

	fuel_gauge_fill_term_info(chip, update_info);
	fuel_gauge_fill_dec_info(chip, update_info);
	fuel_gauge_fill_chg_full_vote(chip, update_info);
}

static void fuel_gauge_info_update_work(struct work_struct *work)
{
	u64 timestamp_ns;
	struct fuel_mutual_update_src_data update_info = { 0 };
	struct chip_fuel_gauge *chip = container_of(work, struct chip_fuel_gauge, gauge_info_update_work);

	if (!fuel_gauge_info_update_work_precheck(chip))
		goto out;

	reinit_completion(&chip->alg_completed_ack);
	reinit_completion(&chip->data_completed_ack);

	fuel_gauge_fill_update_info(chip, &update_info);

	if (atomic_read(&chip->suspended))
		goto out;

	/* RUS disable is delivered only by notify_call after this work issues
	 * CMD_FG_ACTION, so enable stays 1 from precheck until the mutual cmd
	 * below is sent. If disable arrives while waiting for AIDL, notify_call
	 * early_exit completes alg_completed_ack and out still clears waiters.
	 */

	/* In oplus_chg_set_mutual_cmd, the wait_for_completion_timeout of up to 3 seconds is intentional.
	AIDL-side computation takes time, but it is typically on the order of milliseconds,
	so this is normally fine. Even if something goes wrong and the 3-second timeout fires,
	it has no impact on the slow-changing gauge parameters such as SOC, SOH, Qmax, CC, and FCC.
	Therefore, calling oplus_chg_set_mutual_cmd directly from update_wq is acceptable. */
	oplus_chg_set_mutual_cmd(CMD_FG_ACTION, sizeof(update_info), &update_info);

	if (atomic_read(&chip->updating) == 1) {
		if (atomic_read(&chip->suspended))
			goto out;

		wait_for_completion_timeout(&chip->alg_completed_ack,  msecs_to_jiffies(FUEL_ALG_WAIT_TIME_MS));
	}

out:
	atomic_set(&chip->updating, 0);
	complete_all(&chip->data_completed_ack);

	timestamp_ns = ((u64)update_info.timestamp_ns_hi << 32) | update_info.timestamp_ns_lo;
	chg_info("batt_index=%d, batt_vol=%d, batt_curr=%d, batt_temp=%d, dec_volt=%d, "
		"cv_curr=%d, term_volt=%d, passed_q=%d, chg_full_vote=%d, ts=%llu.%03llus\n",
		chip->batt_index, update_info.batt_vol, update_info.batt_curr,
		update_info.batt_temp, update_info.dec_volt, update_info.cv_curr,
		update_info.term_volt, update_info.passed_q, update_info.chg_full_vote,
		timestamp_ns / NSEC_PER_SEC,
		(timestamp_ns % NSEC_PER_SEC) / NSEC_PER_MSEC);
}

static int oplus_fuel_gauge_init(struct oplus_chg_ic_dev *ic_dev)
{
	struct chip_fuel_gauge *chip;

	if (!ic_dev)
		return -EINVAL;

	chip = oplus_chg_ic_get_drvdata(ic_dev);
	if (!chip)
		return -EAGAIN;

	if (!oplus_chg_get_mutual_user_ready()) {
		chg_err("mutual user is not ready\n");
		ic_dev->online = false;
		return -EAGAIN;
	}

	ic_dev->online = true;

	atomic_set(&chip->can_update, 1);
	fuel_gauge_start_update(chip, MUTUAL_SUB_CMD_GET_ALL_INFO);

	return 0;
}

static int oplus_fuel_gauge_wait_data_completed(struct chip_fuel_gauge *chip)
{
	int rc;

	if (atomic_read(&chip->updating) == 0)
		return 0;

	chg_info("wait data completed\n");
	rc = wait_for_completion_timeout(&chip->data_completed_ack,  msecs_to_jiffies(FUEL_READ_WAIT_TIME_MS));
	if (rc <= 0) {
		chg_err("wait data completed timeout\n");
		return -ETIMEDOUT;
	}

	return 0;
}

static int oplus_fuel_gauge_exit(struct oplus_chg_ic_dev *ic_dev)
{
	struct chip_fuel_gauge *chip;

	if (!ic_dev || !ic_dev->online)
		return 0;

	chip = oplus_chg_ic_get_drvdata(ic_dev);
	if (!chip)
		return 0;

	atomic_set(&chip->can_update, 0);
	cancel_work_sync(&chip->gauge_info_update_work);
	cancel_work_sync(&chip->gauge_init_update_work);
	complete_all(&chip->data_completed_ack);
	complete_all(&chip->alg_completed_ack);
	atomic_set(&chip->updating, 0);
	ic_dev->online = false;

	return 0;
}

static int oplus_fuel_gauge_get_batt_soc(struct oplus_chg_ic_dev *ic_dev, int *soc)
{
	int rc;
	struct chip_fuel_gauge *chip;

	if (!ic_dev || !soc) {
		chg_err("ic_dev or soc is NULL\n");
		return -EINVAL;
	}

	chip = oplus_chg_ic_get_drvdata(ic_dev);
	if (!chip)
		return -ENODEV;

	if (!atomic_read(&chip->suspended)) {
		rc = oplus_fuel_gauge_wait_data_completed(chip);
		if (rc < 0)
			return rc;
	}

	mutex_lock(&chip->update_mutex);
	*soc = chip->record_all_data.batt_soc;
	mutex_unlock(&chip->update_mutex);

	chg_info("get batt soc = %d\n", *soc);

	return 0;
}

static int oplus_fuel_gauge_get_batt_cc(struct oplus_chg_ic_dev *ic_dev, int *cc)
{
	int rc;
	struct chip_fuel_gauge *chip;

	if (!ic_dev || !cc) {
		chg_err("ic_dev or cc is NULL\n");
		return -EINVAL;
	}

	chip = oplus_chg_ic_get_drvdata(ic_dev);
	if (!chip)
		return -ENODEV;

	if (!atomic_read(&chip->suspended)) {
		rc = oplus_fuel_gauge_wait_data_completed(chip);
		if (rc < 0)
			return rc;
	}

	mutex_lock(&chip->update_mutex);
	*cc = chip->record_all_data.batt_cc;
	mutex_unlock(&chip->update_mutex);

	return 0;
}

static int oplus_fuel_gauge_get_batt_rm(struct oplus_chg_ic_dev *ic_dev, int *rm)
{
	int rc;
	struct chip_fuel_gauge *chip;

	if (!ic_dev || !rm) {
		chg_err("ic_dev or rm is NULL\n");
		return -EINVAL;
	}

	chip = oplus_chg_ic_get_drvdata(ic_dev);
	if (!chip)
		return -ENODEV;

	if (!atomic_read(&chip->suspended)) {
		rc = oplus_fuel_gauge_wait_data_completed(chip);
		if (rc < 0)
			return rc;
	}

	mutex_lock(&chip->update_mutex);
	*rm = chip->record_all_data.batt_rm;
	mutex_unlock(&chip->update_mutex);

	return 0;
}

static int oplus_fuel_gauge_get_batt_soh(struct oplus_chg_ic_dev *ic_dev, int *soh)
{
	int rc;
	struct chip_fuel_gauge *chip;

	if (!ic_dev || !soh) {
		chg_err("ic_dev or soh is NULL\n");
		return -EINVAL;
	}

	chip = oplus_chg_ic_get_drvdata(ic_dev);
	if (!chip)
		return -ENODEV;

	if (!atomic_read(&chip->suspended)) {
		rc = oplus_fuel_gauge_wait_data_completed(chip);
		if (rc < 0)
			return rc;
	}

	mutex_lock(&chip->update_mutex);
	*soh = chip->record_all_data.batt_soh;
	mutex_unlock(&chip->update_mutex);

	return 0;
}

static int oplus_fuel_gauge_get_batt_qmax(struct oplus_chg_ic_dev *ic_dev, int batt_id, int *qmax)
{
	int rc;
	struct chip_fuel_gauge *chip;

	if (!ic_dev || !qmax) {
		chg_err("ic_dev or qmax is NULL\n");
		return -EINVAL;
	}

	chip = oplus_chg_ic_get_drvdata(ic_dev);
	if (!chip)
		return -ENODEV;

	if (!atomic_read(&chip->suspended)) {
		rc = oplus_fuel_gauge_wait_data_completed(chip);
		if (rc < 0)
			return rc;
	}

	mutex_lock(&chip->update_mutex);
	*qmax = chip->record_all_data.batt_qmax;
	mutex_unlock(&chip->update_mutex);

	return 0;
}

static void *oplus_fuel_chg_get_gauge_func(enum oplus_chg_ic_func func_id)
{
	void *func = NULL;

	switch (func_id) {
	case OPLUS_IC_FUNC_GAUGE_GET_BATT_SOC:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_GET_BATT_SOC,
							oplus_fuel_gauge_get_batt_soc);
		break;
	case OPLUS_IC_FUNC_GAUGE_GET_BATT_CC:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_GET_BATT_CC,
							oplus_fuel_gauge_get_batt_cc);
		break;
	case OPLUS_IC_FUNC_GAUGE_GET_BATT_RM:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_GET_BATT_RM,
							oplus_fuel_gauge_get_batt_rm);
		break;
	case OPLUS_IC_FUNC_GAUGE_GET_BATT_SOH:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_GET_BATT_SOH,
							oplus_fuel_gauge_get_batt_soh);
		break;
	case OPLUS_IC_FUNC_GAUGE_GET_QMAX:
		func = OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_GAUGE_GET_QMAX,
					       oplus_fuel_gauge_get_batt_qmax);
		break;
	default:
		chg_err("this func_id(%d) is not supported\n", func_id);
		func = NULL;
		break;
	}

	return func;
}

static void *oplus_fuel_chg_get_func(struct oplus_chg_ic_dev *ic_dev, enum oplus_chg_ic_func func_id)
{
	if (!ic_dev) {
		chg_err("ic_dev is NULL\n");
		return NULL;
	}

	if (!ic_dev->online && (func_id != OPLUS_IC_FUNC_INIT) && (func_id != OPLUS_IC_FUNC_EXIT)) {
		chg_err("%s is offline\n", ic_dev->name);
		return NULL;
	}

	switch (func_id) {
	case OPLUS_IC_FUNC_INIT:
		return OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_INIT, oplus_fuel_gauge_init);
	case OPLUS_IC_FUNC_EXIT:
		return OPLUS_CHG_IC_FUNC_CHECK(OPLUS_IC_FUNC_EXIT, oplus_fuel_gauge_exit);
	default:
		return oplus_fuel_chg_get_gauge_func(func_id);
	}
}

static struct oplus_chg_ic_virq fuel_gauge_virq_table[] = {
	{.virq_id = OPLUS_IC_VIRQ_ERR },
	{.virq_id = OPLUS_IC_VIRQ_OFFLINE },
	{.virq_id = OPLUS_IC_VIRQ_RESUME },
};

static void oplus_fuel_gauge_parse_dt(struct chip_fuel_gauge *chip)
{
	int rc;

	atomic_set(&chip->suspended, 0);
	atomic_set(&chip->updating, 0);
	atomic_set(&chip->can_update, 0);

	rc = of_property_read_u32(chip->dev->of_node, "oplus,batt_index", &chip->batt_index);
	if (rc < 0) {
		chg_err("can't get oplus,batt_index, rc=%d\n", rc);
		chip->batt_index = BATT_INDEX_MAIN;
	} else if (chip->batt_index != BATT_INDEX_MAIN && chip->batt_index != BATT_INDEX_SUB) {
		chg_err("invalid batt_index=%d, use main battery\n", chip->batt_index);
		chip->batt_index = BATT_INDEX_MAIN;
	}
}

static int oplus_fuel_gauge_ic_register(struct chip_fuel_gauge *chip)
{
	struct oplus_chg_ic_cfg ic_cfg = { 0 };
	enum oplus_chg_ic_type ic_type;
	int ic_index;
	int rc;

	rc = of_property_read_u32(chip->dev->of_node, "oplus,ic_type", &ic_type);
	if (rc < 0) {
		chg_err("can't get ic type, rc=%d\n", rc);
		return rc;
	}

	rc = of_property_read_u32(chip->dev->of_node, "oplus,ic_index", &ic_index);
	if (rc < 0) {
		chg_err("can't get ic index, rc=%d\n", rc);
		return rc;
	}

	ic_cfg.name = chip->dev->of_node->name;
	ic_cfg.index = ic_index;
	snprintf(ic_cfg.manu_name, OPLUS_CHG_IC_MANU_NAME_MAX - 1,
		 "gauge-fuel:%d", ic_index);
	ic_cfg.type = ic_type;
	ic_cfg.get_func = oplus_fuel_chg_get_func;
	ic_cfg.virq_data = fuel_gauge_virq_table;
	ic_cfg.virq_num = ARRAY_SIZE(fuel_gauge_virq_table);
	ic_cfg.of_node = chip->dev->of_node;

	chip->ic_dev = devm_oplus_chg_ic_register(chip->dev, &ic_cfg);
	if (!chip->ic_dev) {
		chg_err("register %s error\n", chip->dev->of_node->name);
		return -ENODEV;
	}

	chg_info("register %s success\n", chip->dev->of_node->name);

	return 0;
}

static int fuel_gauge_action_mutual_notify_unreg(struct chip_fuel_gauge *chip)
{
	return oplus_chg_unreg_mutual_notifier(&chip->fuel_gauge_action_nb);
}

static int fuel_gauge_misc_open(struct inode *ip, struct file *fp)
{
	return 0;
}

static int fuel_gauge_misc_release(struct inode *ip, struct file *fp)
{
	return 0;
}

static int fuel_gauge_misc_ioctl_state_check(struct chip_fuel_gauge *chip)
{
	if (!chip || !chip->ic_dev)
		return -ENODEV;

	if (atomic_read(&chip->suspended)) {
		chg_err("ioctl in suspended state\n");
		return -EBUSY;
	}

	/* Telemetry mode skips init, ic_dev->online stays false; use can_update, not online. */
	if (!atomic_read(&chip->can_update))
		return -EBUSY;

	if (!atomic_read(&chip->enable)) {
		chg_err("feature is disabled by RUS, reject ioctl\n");
		return -EPERM;
	}

	return 0;
}

static int fuel_gauge_misc_ioctl_precheck(
	struct chip_fuel_gauge *chip, unsigned int cmd, size_t payload_size)
{
	int ret;

	ret = fuel_gauge_misc_ioctl_state_check(chip);
	if (ret)
		return ret;

	if (_IOC_TYPE(cmd) != FUEL_GAUGE_MISC_IOC_MAGIC)
		return -ENOTTY;
	if (_IOC_NR(cmd) != _IOC_NR(FUEL_GAUGE_IOC_SET_RECORD))
		return -ENOTTY;
	if (_IOC_SIZE(cmd) != payload_size)
		return -ENOTTY;

	return 0;
}

static long fuel_gauge_misc_ioctl(struct file *fp, unsigned int cmd, unsigned long arg)
{
	struct chip_fuel_gauge *chip;
	struct fuel_mutual_get_all_data udata;
	int ret;

	chip = container_of(fp->private_data, struct chip_fuel_gauge, misc_dev);

	ret = fuel_gauge_misc_ioctl_precheck(chip, cmd, sizeof(udata));
	if (ret)
		return ret;

	switch (cmd) {
	case FUEL_GAUGE_IOC_SET_RECORD:
		if (copy_from_user(&udata, (void __user *)arg, sizeof(udata)))
			return -EFAULT;
		ret = fuel_gauge_dispatch_mutual_cmd(chip, &udata);
		if (ret == NOTIFY_OK)
			return 0;
		return -EINVAL;
	default:
		return -ENOTTY;
	}
}

static const struct file_operations fuel_gauge_misc_fops = {
	.owner = THIS_MODULE,
	.unlocked_ioctl = fuel_gauge_misc_ioctl,
	.open = fuel_gauge_misc_open,
	.release = fuel_gauge_misc_release,
};

static int fuel_gauge_misc_register(struct chip_fuel_gauge *chip)
{
	int rc;
	char *name;

	name = devm_kasprintf(chip->dev, GFP_KERNEL, "oplus_batt_%d_fg", chip->batt_index);
	if (!name)
		return -ENOMEM;

	chip->misc_dev.minor = MISC_DYNAMIC_MINOR;
	chip->misc_dev.name = name;
	chip->misc_dev.fops = &fuel_gauge_misc_fops;

	rc = misc_register(&chip->misc_dev);
	if (rc) {
		chg_err("misc_register %s failed, rc=%d\n", name, rc);
		return rc;
	}

	chg_info("misc dev /dev/%s registered\n", name);
	return 0;
}

static int fuel_gauge_driver_probe(struct platform_device *pdev)
{
	struct chip_fuel_gauge *chip;
	int rc;

	chip = devm_kzalloc(&pdev->dev, sizeof(*chip), GFP_KERNEL);
	if (!chip) {
		dev_err(&pdev->dev, "failed to allocate device info data\n");
		return -ENOMEM;
	}

	chip->dev = &pdev->dev;
	platform_set_drvdata(pdev, chip);

	mutex_init(&chip->update_mutex);
	init_completion(&chip->data_completed_ack);
	init_completion(&chip->alg_completed_ack);
	atomic_set(&chip->enable, 1);
	INIT_WORK(&chip->gauge_info_update_work, fuel_gauge_info_update_work);
	INIT_WORK(&chip->gauge_init_update_work, fuel_gauge_init_update_work);
	oplus_fuel_gauge_parse_dt(chip);

	/* Safe placeholder until AIDL ioctl updates record (avoid 0% on early suspend read). */
	chip->record_all_data.batt_soc = FG_DEFAULT_SOC;

	chip->update_wq = alloc_ordered_workqueue("update_wq", WQ_FREEZABLE | WQ_HIGHPRI);
	if (!chip->update_wq) {
		chg_err("alloc update work error\n");
		rc = -ENOMEM;
		goto alloc_update_work_err;
	}
	rc = fuel_gauge_misc_register(chip);
	if (rc < 0)
		goto misc_register_err;

	rc = fuel_gauge_action_mutual_notify_reg(chip);
	if (rc < 0)
		goto action_mutual_notify_reg_err;

	rc = oplus_fuel_gauge_ic_register(chip);
	if (rc < 0)
		goto ic_register_err;

	oplus_mms_wait_topic("common", fuel_gauge_subscribe_comm_topic, chip);
	oplus_mms_wait_topic("gauge", fuel_gauge_subscribe_gauge_topic, chip);

	return 0;

ic_register_err:
	fuel_gauge_action_mutual_notify_unreg(chip);
action_mutual_notify_reg_err:
	misc_deregister(&chip->misc_dev);
misc_register_err:
	destroy_workqueue(chip->update_wq);
	chip->update_wq = NULL;
alloc_update_work_err:
	platform_set_drvdata(pdev, NULL);
	return rc;
}

#if (LINUX_VERSION_CODE >= KERNEL_VERSION(6, 12, 0))
static void fuel_gauge_driver_remove(struct platform_device *pdev)
#else
static int fuel_gauge_driver_remove(struct platform_device *pdev)
#endif
{
	struct chip_fuel_gauge *chip = platform_get_drvdata(pdev);

	if (!chip)
#if (LINUX_VERSION_CODE >= KERNEL_VERSION(6, 12, 0))
	return;
#else
	return 0;
#endif

	atomic_set(&chip->can_update, 0);
	atomic_set(&chip->enable, 0);
	if (!IS_ERR_OR_NULL(chip->comm_subs)) {
		oplus_mms_unsubscribe(chip->comm_subs);
		chip->comm_subs = NULL;
	}
	if (!IS_ERR_OR_NULL(chip->gauge_subs)) {
		oplus_mms_unsubscribe(chip->gauge_subs);
		chip->gauge_subs = NULL;
	}
	cancel_work_sync(&chip->gauge_info_update_work);
	cancel_work_sync(&chip->gauge_init_update_work);
	destroy_workqueue(chip->update_wq);
	chip->update_wq = NULL;
	misc_deregister(&chip->misc_dev);
	fuel_gauge_action_mutual_notify_unreg(chip);
	if (chip->ic_dev)
		devm_oplus_chg_ic_unregister(&pdev->dev, chip->ic_dev);
	platform_set_drvdata(pdev, NULL);

#if (LINUX_VERSION_CODE < KERNEL_VERSION(6, 12, 0))
	return 0;
#endif
}

static int fuel_gauge_pm_suspend(struct device *dev)
{
	struct chip_fuel_gauge *chip = dev_get_drvdata(dev);

	if (!chip)
		return 0;

	atomic_set(&chip->suspended, 1);
	chg_info("suspend\n");

	return 0;
}

static int fuel_gauge_pm_resume(struct device *dev)
{
	struct chip_fuel_gauge *chip = dev_get_drvdata(dev);

	if (!chip)
		return 0;

	atomic_set(&chip->suspended, 0);
	chg_info("resume\n");

	return 0;
}

static const struct dev_pm_ops fuel_gauge_pm_ops = {
	.resume = fuel_gauge_pm_resume,
	.suspend = fuel_gauge_pm_suspend,
};

static const struct of_device_id fuel_gauge_match[] = {
	{.compatible = "oplus,hal_fuel_gauge" },
	{},
};

static struct platform_driver fuel_gauge_driver = {
	.driver = {
		.name = "oplus_fuel_gauge",
		.of_match_table = fuel_gauge_match,
		.pm = &fuel_gauge_pm_ops,
	},
	.probe = fuel_gauge_driver_probe,
	.remove = fuel_gauge_driver_remove,
};

static __init int oplus_fuel_gauge_driver_init(void)
{
	int rc;

	rc = platform_driver_register(&fuel_gauge_driver);
	if (rc < 0)
		chg_err("failed to register fuel gauge driver, rc=%d\n", rc);

	return rc;
}

static __exit void oplus_fuel_gauge_driver_exit(void)
{
	platform_driver_unregister(&fuel_gauge_driver);
}

oplus_chg_module_register(oplus_fuel_gauge_driver);

MODULE_DESCRIPTION("Driver for oplus fuel gauge");
MODULE_LICENSE("GPL v2");
