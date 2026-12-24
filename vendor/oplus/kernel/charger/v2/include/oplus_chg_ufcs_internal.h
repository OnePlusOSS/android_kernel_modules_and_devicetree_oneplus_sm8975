// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2023-2026 Oplus. All rights reserved.
 * UFCS driver internal shared definitions.
 */

#ifndef __OPLUS_CHG_UFCS_INTERNAL_H__
#define __OPLUS_CHG_UFCS_INTERNAL_H__

#include <linux/completion.h>
#include <linux/delay.h>
#include <linux/mutex.h>
#include <linux/workqueue.h>
#include <linux/miscdevice.h>
#include <linux/pm_qos.h>

#include <oplus_chg.h>
#include <oplus_chg_ic.h>
#include <oplus_mms.h>
#include <oplus_chg_voter.h>
#include <oplus_strategy.h>
#include <oplus_chg_comm.h>
#include <oplus_chg_cpa.h>
#include <oplus_impedance_check.h>
#include <oplus_chg_monitor.h>
#include <oplus_chg_ufcs.h>
#include <oplus_parallel.h>
#include <ufcs_class.h>
#include <oplus_chg_state_retention.h>
#include <oplus_chg_plc.h>

#if IS_ENABLED(CONFIG_OPLUS_DYNAMIC_CONFIG_CHARGER)
#include "oplus_cfg.h"
#endif

#if IS_ENABLED(CONFIG_OPLUS_OCPB)
#include "oplus_ocpb.h"
#endif

/* ---- powerbank specific defines ---- */
#define UFCS_POWERBANK_ABNORMAL_RECORD_MAX		10
#define UFCS_POWERBANK_REFRESH_MS			(60 * 1000)
#define UFCS_POWERBANK_REFRESH_IGNORE_HW_RESET_MS	500
#define UFCS_POWERBANK_NONRESIDENT_SWITCH_SKIP_MS	(10 * 1000)
#define UFCS_POWERBANK_MSG_BUF_SIZE			1024
#define UFCS_POWERBANK_BATTERY_CODE_MAX			UFCS_POWERBANK_REALTIME_INFO_CELL_MAX
#define UFCS_POWERBANK_SOC_MAX				100
#define UFCS_POWERBANK_SOH_MAX				100
#define UFCS_POWERBANK_CYCLE_COUNT_MAX			3000

enum oplus_ufcs_powerbank_type {
	OPLUS_UFCS_POWERBANK_TYPE_DISCONNECT = 0,
	OPLUS_UFCS_POWERBANK_TYPE_OPLUS = 1,
	OPLUS_UFCS_POWERBANK_TYPE_OTHER = 2,
};

enum oplus_ufcs_powerbank_call_name {
	OPLUS_UFCS_POWERBANK_CALL_NONRESIDENT = 1,
	OPLUS_UFCS_POWERBANK_CALL_RESIDENT = 2,
};

struct oplus_ufcs_powerbank_insert_state {
	bool basic_fetched;
	bool oplus_info_fetched;
	bool fixed_msg_updated;
	bool abnormal_fetched;
};

/* ---- temperature enums ---- */
enum {
	UFCS_BAT_TEMP_NATURAL = 0,
	UFCS_BAT_TEMP_HIGH0,
	UFCS_BAT_TEMP_HIGH1,
	UFCS_BAT_TEMP_HIGH2,
	UFCS_BAT_TEMP_HIGH3,
	UFCS_BAT_TEMP_HIGH4,
	UFCS_BAT_TEMP_HIGH5,
	UFCS_BAT_TEMP_LOW0,
	UFCS_BAT_TEMP_LOW1,
	UFCS_BAT_TEMP_LOW2,
	UFCS_BAT_TEMP_LITTLE_COOL,
	UFCS_BAT_TEMP_LITTLE_COOL_HIGH,
	UFCS_BAT_TEMP_COOL,
	UFCS_BAT_TEMP_NORMAL_LOW_PRE,
	UFCS_BAT_TEMP_NORMAL_LOW,
	UFCS_BAT_TEMP_NORMAL_HIGH,
	UFCS_BAT_TEMP_LITTLE_COLD,
	UFCS_BAT_TEMP_WARM,
	UFCS_BAT_TEMP_EXIT,
	UFCS_BAT_TEMP_SWITCH_CURVE,
};

enum {
	UFCS_TEMP_RANGE_INIT = 0,
	UFCS_TEMP_RANGE_LITTLE_COLD, /* 0 ~ 5 */
	UFCS_TEMP_RANGE_COOL, /* 5 ~ 12 */
	UFCS_TEMP_RANGE_LITTLE_COOL, /* 12~20 */
	UFCS_TEMP_RANGE_LITTLE_COOL_HIGH,
	UFCS_TEMP_RANGE_NORMAL_LOW_PRE,
	UFCS_TEMP_RANGE_NORMAL_LOW, /* 20~35 */
	UFCS_TEMP_RANGE_NORMAL_HIGH, /* 35~44 */
	UFCS_TEMP_RANGE_WARM, /* 44-52 */
	UFCS_TEMP_RANGE_NORMAL,
};

enum {
	UFCS_LOW_CURR_FULL_CURVE_TEMP_LITTLE_COOL,
	UFCS_LOW_CURR_FULL_CURVE_TEMP_NORMAL_LOW,
	UFCS_LOW_CURR_FULL_CURVE_TEMP_NORMAL_HIGH,
	UFCS_LOW_CURR_FULL_CURVE_TEMP_MAX,
};

/* ---- emark / power enums ---- */
enum ufcs_emark_power {
	UFCS_EMARK_POWER_DEFAULT = 4000,
	UFCS_EMARK_POWER_THIRD = 5000,
	UFCS_EMARK_POWER_V0 = 6500,
	UFCS_EMARK_POWER_V1 = 10000,
	UFCS_EMARK_POWER_V2 = 12000,
	UFCS_EMARK_POWER_V3 = 13700,
	UFCS_EMARK_POWER_V4 = 15000,
	UFCS_EMARK_POWER_V5 = 20000,
	UFCS_EMARK_POWER_V6 = 24000,
	UFCS_EMARK_POWER_MAX = 30000,
};

enum ufcs_power_imax {
	UFCS_CURR_MAX_V0 = 3000,
	UFCS_CURR_MAX_V1 = 4100,
	UFCS_CURR_MAX_V2 = 5000,
	UFCS_CURR_MAX_V3 = 6100,
	UFCS_CURR_MAX_V4 = 7300,
	UFCS_CURR_MAX_V5 = 8300,
	UFCS_CURR_MAX_V6 = 10000,
	UFCS_CURR_MAX_V7 = 12000,
	UFCS_CURR_MAX_V8 = 15000,
	UFCS_CURR_MAX_V9 = 20000,
	UFCS_CURR_MAX_V10 = 4000,
	UFCS_CURR_MAX_OTHER = 24000,
};

enum ufcs_power_vmax {
	UFCS_VOL_MAX_V0 = 5000,
	UFCS_VOL_MAX_V1 = 11000,
	UFCS_VOL_MAX_V2 = 20000,
	UFCS_VOL_MAX_V3 = 30000,
	UFCS_VOL_MAX_OTHER = 40000,
};

struct ufcs_power_param {
	enum ufcs_power_vmax vmax;
	enum ufcs_power_imax imax;
	enum ufcs_power_type power;
};

enum ufcs_emark_id {
	UFCS_EMARK_ID_V0,
	UFCS_EMARK_ID_V1 = 6,
	UFCS_EMARK_ID_V2 = 7,
	UFCS_EMARK_ID_V3 = 8,
	UFCS_EMARK_ID_V4 = 9,
	UFCS_EMARK_ID_V5 = 0x0A,
	UFCS_EMARK_ID_V6 = 0x0B,
	UFCS_EMARK_ID_VA = 0xAA,
	UFCS_EMARK_ID_MAX = 0xFF,
};

struct ufcs_abnormal_adapter_struct {
	u16 sw_ver;
	u16 hw_ver;
	u16 ic_vendor;
	u16 dev_vendor;
};

/* ---- config / timer / limits structs ---- */
struct oplus_ufcs_config {
	unsigned int target_vbus_mv;
	int curr_max_ma;
	bool user_encrypt_support;
	bool adsp_ufcs_project;
	bool ufcs_need_reset_adapter;
	bool ufcs_wd_separate_work;
	bool ufcs_iot_info_interaction_support;
	bool low_power_encrypt_support;
	int ufcs_boot_time_retry;
	uint8_t *curve_strategy_name;
	unsigned int high_imp_compensation_setting_mv;
	unsigned int upper_compensation_mv;
	int curr_max_ma_percent_75;
	int curr_max_ma_percent_85;
	int ufcs_watt_third;
	int ufcs_full_recheck_temp;
	bool enable_cpu_qos;
};

struct oplus_ufcs_timer {
	struct timespec pdo_timer;
	struct timespec fastchg_timer;
	struct timespec temp_timer;
	unsigned long ibat_jiffies;
	int ufcs_max_time_ms;
	unsigned long monitor_jiffies;
	unsigned long monitor_last_run_jiffies;
};

struct ufcs_protection_counts {
	int cool_fw;
	int warm_fw;
	int sw_full;
	int hw_full;
	int low_curr_full;
	int ibat_low;
	int ibat_high;
	int btb_high;
	int tbatt_over;
	int tfg_over;
	int output_low;
	int ibus_over;
	int cool_full_fw;
};

struct oplus_ufcs_limits {
	int default_ufcs_normal_high_temp;
	int default_ufcs_little_cool_temp;
	int default_ufcs_little_cool_high_temp;
	int default_ufcs_cool_temp;
	int default_ufcs_little_cold_temp;
	int default_ufcs_normal_low_pre_temp;
	int default_ufcs_normal_low_temp;
	int ufcs_warm_allow_vol;
	int ufcs_warm_allow_soc;

	int ufcs_batt_over_low_temp;
	int ufcs_little_cold_temp;
	int ufcs_cool_temp;
	int ufcs_little_cool_temp;
	int ufcs_little_cool_high_temp;
	int ufcs_normal_low_pre_temp;
	int ufcs_normal_low_temp;
	int ufcs_normal_high_temp;
	int ufcs_batt_over_high_temp;
	int ufcs_strategy_temp_num;

	int ufcs_strategy_normal_current;
	int ufcs_strategy_batt_high_temp0;
	int ufcs_strategy_batt_high_temp1;
	int ufcs_strategy_batt_high_temp2;
	int ufcs_strategy_batt_low_temp2;
	int ufcs_strategy_batt_low_temp1;
	int ufcs_strategy_batt_low_temp0;
	int ufcs_strategy_high_current0;
	int ufcs_strategy_high_current1;
	int ufcs_strategy_high_current2;
	int ufcs_strategy_low_current2;
	int ufcs_strategy_low_current1;
	int ufcs_strategy_low_current0;

	int ufcs_low_curr_full_cool_temp;
	int ufcs_low_curr_full_little_cool_temp;
	int ufcs_low_curr_full_normal_low_temp;
	int ufcs_low_curr_full_normal_high_temp;

	int ufcs_over_high_or_low_current;
	int ufcs_strategy_change_count;
	int ufcs_full_cool_sw_vbat;
	int ufcs_full_normal_sw_vbat;
	int ufcs_full_normal_hw_vbat;
	int ufcs_full_warm_vbat;
	int ufcs_full_cool_sw_vbat_third;
	int ufcs_full_normal_sw_vbat_third;
	int ufcs_full_normal_hw_vbat_third;
	int ufcs_timeout_third;
	int ufcs_timeout_oplus;
	int ufcs_ibat_over_third;
	int ufcs_ibat_over_oplus;
	int ufcs_ibus_over_oplus;

	int ufcs_low_temp;
	int ufcs_high_temp;
	int ufcs_low_soc;
	int ufcs_high_soc;
	int ufcs_high_soc_third;
	int ufcs_removed_bat_decidegc;
};

struct ufcs_full_curve {
	unsigned int iterm;
	unsigned int vterm;
	bool exit;
};

#define FULL_UFCS_SYS_MAX		6

struct ufcs_full_curves_temp {
	struct ufcs_full_curve full_curves[FULL_UFCS_SYS_MAX];
	int full_curve_num;
};

/* ---- cmd / bcc / misc structs ---- */
#define UFCS_CMD_BUF_SIZE		128
#define UFCS_GET_AUTH_DATA_TIMEOUT_MS	3000000 /* wait for the daemon to start */

enum ufcs_dev_cmd_type {
	UFCS_DEV_CMD_EXIT,
	UFCS_DEV_CMD_GET_AUTH_DATA,
	UFCS_DEV_CMD_GET_USER_ENCRYPT_DATA,
};

enum exit_ufcs_flag_status {
	EXIT_UFCS_FALSE,
	EXIT_HIGH_UFCS,
	EXIT_THIRD_UFCS,
};

struct ufcs_dev_cmd {
	unsigned int cmd;
	unsigned int data_size;
	unsigned char data_buf[UFCS_CMD_BUF_SIZE];
};

struct ufcs_bcc_info {
	int bcc_min_curr;
	int bcc_max_curr;
	int bcc_exit_curr;
};

/* ---- PR structs ---- */
#define UFCS_PR_RBAT_PACK_MAX		2
#define UFCS_PR_RBAT_SAMPLE_CNT		10

struct ufcs_pr_rbat_sample {
	int vbat_mv;
	int ibat_ma;
	int rbat_mohm;
	int soc;
	int shell_temp;
	int batt_temp;
	unsigned long span_ms;
	unsigned long ts_jiffies;
};

#define UFCS_PR_START_DELAY_MS		200

enum ufcs_pr_state {
	UFCS_PR_INIT,
	UFCS_PR_IDLE,
	UFCS_PR_RISING,
	UFCS_PR_FALLING,
	UFCS_PR_CC,
	UFCS_PR_CV,
	UFCS_PR_FULL,
	UFCS_PR_PDO_ERR,
	UFCS_PR_WAIT,
	UFCS_PR_MAX,
};

struct ufcs_pr_config {
	bool support_pr;
	int pr_r_input_mohm;
	int pr_r_btb_mohm;
};

struct ufcs_pr_data {
	enum ufcs_pr_state curr_state;

	struct puc_strategy_temp_curves curve;

	bool adjust;
	int adjust_rising_cnt;
	int adjust_rising_adapter_vbus_mv;
	int adjust_rising_req_vbus_mv;
	unsigned long adapter_limit_jiffies;
	unsigned long adjust_jiffies;

	int emark_current_ma;
	int adapter_current_ma;
	int pdo_current_ma;
	int curve_current_ma;
	int plc_current_ma;
	int falling_current_ma;
	int err_current_ma;
	int max_current_ma;

	int request_voltage_mv;
	int request_current_ma;

	int target_current_ma;

	int adapter_vbus_mv;
	int used_vbus_mv;
	int adapter_ibus_ma;
	int ibat_ma;
	int vbat_mv;
	int pmic_vbat_mv;
	int iterm_ma;
	int pmic_vbus_mv;

	int vbat_full_mv;
	int vbat_full_comp_mv;
	int vbat_target_mv;
	int vbat_target_mv_by_ibus;
	int curve_index_by_ibus;
	int curve_level_index;
	int curve_index_vbat_target;
	unsigned long curve_index_update_jiffies;
	int ibat_target_ma;
	int bcc_target_ma;
	unsigned long bcc_target_update_jiffies;
	int ibus_target_ma;
	int ibus_to_ibat_ratio;
	int vbus_to_vbat_ratio;
	int next_ibus_target_ma;

	int falling_cc_adjust;

	int vbus_max_mv;
	int req_vbus_max_mv;

	int cc_cnt;

	bool cv_curve;
	bool last_curve;
	bool last_cv_curve;
	int cv_full_cnt;
	int cv_iterm_cnt;
	int cv_target_cnt;
	int cv_delta_cnt;
	int cv_ibus_cnt;
	bool full;
	unsigned long entry_cv_jiffies;
	unsigned long cv_rising_jiffies;
	unsigned long cv_ibus_larget_jiffies;

	bool pdo_err;
	int pdo_err_high;
	int pdo_err_low;

	bool ibus_src_check_done;
	bool use_phone_vbus;
	bool use_phone_ibus;

	int vstep2_mv;

	bool rbat_calc_ok;
	int rbat_mohm[UFCS_PR_RBAT_PACK_MAX];
	int rbat_max_mohm;
	int rbat_ibat_record_ma;
	u8 rbat_sample_cnt;
	struct ufcs_pr_rbat_sample rbat_sample[UFCS_PR_RBAT_PACK_MAX][UFCS_PR_RBAT_SAMPLE_CNT];
};

/* ---- main chip struct ---- */
struct oplus_ufcs {
	struct device *dev;
	struct oplus_mms *ufcs_topic;
	struct oplus_mms *cpa_topic;
	struct mms_subscribe *cpa_subs;
	struct oplus_mms *wired_topic;
	struct mms_subscribe *wired_subs;
	struct oplus_mms *comm_topic;
	struct mms_subscribe *comm_subs;
	struct oplus_mms *gauge_topic;
	struct oplus_mms *gauge_topic_parallel[UFCS_PR_RBAT_PACK_MAX];
	struct mms_subscribe *gauge_subs;
	struct oplus_mms *batt_bal_topic;
	struct mms_subscribe *batt_bal_subs;
	struct oplus_mms *parallel_topic;
	struct mms_subscribe *parallel_subs;
	struct oplus_mms *err_topic;
	struct oplus_mms *retention_topic;
	struct mms_subscribe *retention_subs;
	struct oplus_mms *plc_topic;
	struct mms_subscribe *plc_subs;
	struct oplus_mms *keep_topic;
	struct mms_subscribe *keep_subs;
	struct oplus_chg_ic_dev *ufcs_ic;
	struct oplus_chg_ic_dev *cp_ic;
	struct oplus_chg_ic_dev *dpdm_switch;

	struct notifier_block nb;

	struct votable *ufcs_curr_votable;
	struct votable *ufcs_disable_votable;
	struct votable *ufcs_not_allow_votable;
	struct votable *ufcs_boot_votable;
	struct votable *wired_suspend_votable;
	struct votable *wired_icl_votable;
	struct votable *chg_disable_votable;

	struct delayed_work switch_check_work;
	struct delayed_work pb_refresh_work;
	struct delayed_work pb_refresh_ignore_hw_reset_work;
	struct work_struct pb_clear_work;
	struct delayed_work monitor_work;
	struct delayed_work current_work;
	struct delayed_work imp_uint_init_work;
	struct delayed_work wait_auth_data_work;
	struct delayed_work ufcs_restart_timeout_work;
	struct delayed_work ufcs_eis_work;
	struct delayed_work send_authdata_to_adsp_work;
	struct delayed_work switch_end_recheck_work;
	struct delayed_work ufcs_subsys_reset_work;
	struct delayed_work watchdog_work;

	struct work_struct user_encrypt_get_data_work;
	struct work_struct user_encrypt_set_data_work;
	struct work_struct wired_online_work;
	struct work_struct force_exit_work;
	struct work_struct soft_exit_work;
	struct work_struct gauge_update_work;
	struct work_struct err_flag_push_work;
	struct work_struct fifo_overflow_push_work;
	struct work_struct plat_notify_exit_work;
	struct work_struct ufcs_restart_work;
	struct work_struct retention_disconnect_work;
	struct work_struct handshake_error_work;
	struct work_struct fgreset_ufcs_retry_work;
	struct work_struct cp_err_handler_work;
	struct work_struct cp_online_handler_work;
	struct work_struct cp_offline_handler_work;
	struct work_struct power_change_work;
	struct work_struct set_fcs_icl_work;

	wait_queue_head_t read_wq;
	struct miscdevice misc_dev;
	struct mutex read_lock;
	struct mutex cmd_data_lock;
	struct completion cmd_ack;
	struct ufcs_dev_cmd cmd;
	bool cmd_data_ok;
	char auth_data[UFCS_VERIFY_AUTH_DATA_SIZE];
	bool auth_data_ok;
	bool wait_auth_data_done;
	char user_encrypt_random_data[UFCS_USER_ENCRYPT_RANDOM_DATA_SIZE];
	char user_encrypt_auth_data[UFCS_USER_ENCRYPT_AUTH_DATA_SIZE];

	struct oplus_chg_strategy *oplus_curve_strategy;
	struct oplus_chg_strategy *third_curve_strategy;
	struct oplus_chg_strategy *strategy;
	struct oplus_chg_strategy *vfa_strategy;
	struct oplus_chg_strategy *ccd_strategy;
	struct mutex ccd_lock;

	struct oplus_chg_strategy **oplus_lcf_strategy;
	struct oplus_chg_strategy **third_lcf_strategy;
	int oplus_lcf_num;
	int third_lcf_num;

	struct oplus_chg_strategy *temperature_strategy;
	uint8_t *temperature_strategy_name;
	uint8_t *temperature_strategy_data;
	uint32_t temperature_strategy_data_size;

	struct oplus_impedance_node *input_imp_node;
	struct oplus_impedance_unit *imp_uint;

	struct oplus_plc_protocol *opp;

#if IS_ENABLED(CONFIG_OPLUS_DYNAMIC_CONFIG_CHARGER)
	struct oplus_cfg debug_cfg;
#endif

	struct oplus_ufcs_config config;
	struct oplus_ufcs_timer timer;
	struct ufcs_protection_counts count;
	struct oplus_ufcs_limits limits;
	struct ufcs_bcc_info bcc;

	struct ufcs_full_curves_temp low_curr_full_curves_temp[UFCS_LOW_CURR_FULL_CURVE_TEMP_MAX];

	u64 dev_info;
	u64 src_info;
	u8 cable_info[UFCS_CABLE_INFO_SIZE];
	u64 emark_info;
	u64 pdo[UFCS_OUTPUT_MODE_MAX];
	int pdo_num;
	u64 pie[UFCS_OPLUS_VND_POWER_INFO_MAX];
	int pie_num;
	struct ufcs_powerbank_basic_info pb_basic_info;
	struct ufcs_powerbank_realtime_info pb_realtime_info;
	bool pb_basic_info_valid;
	bool pb_realtime_info_valid;
	bool pb_oplus_info_valid;
	struct ufcs_powerbank_abnormal_info pb_abnormal_info[UFCS_POWERBANK_ABNORMAL_RECORD_MAX];
	int pb_abnormal_count;
	int pb_battery_code_count;
	struct oplus_ufcs_powerbank_insert_state pb_insert_state;
	int pb_type;
	u16 pb_fw_ver;
	unsigned long pb_update_jiffies;
	unsigned long pb_update_call_jiffies;
	bool pb_nonresident_active;
	bool pb_refresh_ignore_hw_reset;
	struct mutex pb_msg_lock;
	char pb_status_msg[16];
	char pb_fixed_msg[UFCS_POWERBANK_MSG_BUF_SIZE];
	char pb_dynamic_msg[UFCS_POWERBANK_MSG_BUF_SIZE];
	char pb_abnormal_msg[UFCS_POWERBANK_MSG_BUF_SIZE];
	char pb_track_msg[UFCS_POWERBANK_MSG_BUF_SIZE];
	bool pb_temp_abnormal_latched;
	int pb_track_latched_soh;
	u8 pb_track_latched_temp_level;
	bool pb_track_insert_published;
	int pb_abnormal_fetch_rc;
	char pb_sn[UFCS_OPLUS_VND_POWERBANK_PRODUCT_SN_SIZE + 1];
	char pb_brand[UFCS_OPLUS_VND_POWERBANK_PRODUCT_NAME_SIZE + 1];
	char pb_name[UFCS_OPLUS_VND_POWERBANK_PRODUCT_NAME_SIZE + 1];
	char pb_standard_power[UFCS_OPLUS_VND_POWERBANK_PRODUCT_NAME_SIZE + 1];
	char pb_nominal_capacity[UFCS_OPLUS_VND_POWERBANK_PRODUCT_NAME_SIZE + 1];
	char pb_cell_model[UFCS_OPLUS_VND_POWERBANK_CELL_MODEL_SIZE + 1];
	char pb_battery_code[UFCS_POWERBANK_BATTERY_CODE_MAX]
		[UFCS_OPLUS_VND_POWERBANK_BATTERY_CODE_SIZE + 1];
	unsigned int err_flag;
	bool ufcs_exiting;
	bool ufcs_online;
	bool ufcs_charging;
	bool handshake_ok;
	bool adapter_check_third_ufcs;
	int retention_ufcs_power;
	bool oplus_ufcs_adapter;
	bool ufcs_disable;
	bool ufcs_not_allow;
	enum oplus_cp_work_mode cp_work_mode;
	bool oplus_cp_ucp_disable;
	int emark_imax;
	int power_imax;
	int allow_check_soc;

	int last_target_curr_ma;
	int target_curr_ma;
	int target_vbus_mv;
	int curr_set_ma;
	int curr_cc;
	int vol_set_mv;
	int bcc_max_curr;
	int bcc_min_curr;
	int bcc_exit_curr;
	int rmos_mohm;
	int cool_down;
	int curr_table_type;
	u32 adapter_id;
	int start_retry_count;
	bool start_check;
	int cp_ratio;

	bool wired_online;
	bool batt_hmac;
	bool batt_auth;
	bool irq_plugin;
	bool disconnect_change;
	bool retention_state;
	bool retention_oplus_adapter;
	bool retention_state_ready;
	bool wired_keep;
	int connect_error_count;
	int connect_error_count_level;
	int ufcs_handshake_error_count;
	bool adapter_verify_fail_flag;
	enum exit_ufcs_flag_status retention_exit_ufcs_flag;
	enum oplus_chg_protocol_type cpa_current_type;

	int high_soc;
	int ui_soc;
	int shell_temp;
	enum oplus_temp_region batt_temp_region;
	bool shell_temp_ready;
	int adapter_max_curr;

	int ufcs_fastchg_batt_temp_status;
	int ufcs_temp_cur_range;
	int temp_region_cnt;
	int ufcs_cool_full_temp_range;
	int ufcs_low_curr_full_temp_status;
	int batt_bal_curr_limit;
	int parallel_curr_limit_ibat;
	int preliminary_imp_check_cnt;
	bool need_preliminary_imp_check;
	atomic_t temp_recover_debounce_thd;

	bool led_on;
	struct ufcs_pr_config pr_config;
	struct ufcs_pr_data pr_data;

	bool reset_adapter;
	struct completion reset_abnormal_ack;
	bool slow_chg_enable;
	int slow_chg_pct;
	int slow_chg_watt;
	int slow_chg_batt_limit;
	int startup_retry_times;
	bool chg_ctrl_by_sale_mode;
	int subboard_ntc_abnormal_current;
	bool prot_crash;
	bool subsys_reset_ufcs;
	int eis_status;
	bool lift_vbus_use_cpvout;
	bool ufcs_dispatch_key_ok;
	int plc_status;
	int plc_curr;
	u16 ufcs_vid;
	int batt_alarm;
	unsigned int usb_status;
	int ufcs_err_type;
	bool fcl_support;
	bool ss_check;
	bool fcl_trigger;
	int third_curve_target_vbus_mv;
	int third_curve_target_ibus_ma;
	atomic_t cp_offline;
	int last_chg_flashmode;
	bool ufcs_cpu_qos_active;
	struct mutex ufcs_cpu_qos_lock;
	struct pm_qos_request ufcs_cpu_qos;

#if IS_ENABLED(CONFIG_OPLUS_OCPB)
	struct work_struct ocpb_oplus_strategy_rebuild_work;
	struct ocpb_feature_ops ocpb_oplus_strategy_feature_ops;
#endif
};

#define UFCS_WATCHDOG_TIME_MS		3000

/* UFCS core helpers exported for powerbank refresh */
int oplus_ufcs_switch_to_normal(struct oplus_ufcs *chip);
int oplus_ufcs_switch_to_ufcs(struct oplus_ufcs *chip);
int oplus_ufcs_exit_ufcs_mode(struct oplus_ufcs *chip);
int oplus_ufcs_handshake(struct oplus_ufcs *chip);
int oplus_ufcs_config_wd(struct oplus_ufcs *chip, u16 time_ms);
int oplus_ufcs_reset_dpdm(struct oplus_ufcs *chip);

#endif /* __OPLUS_CHG_UFCS_INTERNAL_H__ */
