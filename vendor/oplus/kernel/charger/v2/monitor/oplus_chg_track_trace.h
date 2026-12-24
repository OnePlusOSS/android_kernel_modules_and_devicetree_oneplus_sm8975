/***********************************************************
** SPDX-License-Identifier: GPL-2.0-only
** Copyright (C), 2026-2026 Oplus. All rights reserved.
** File: oplus_chg_track_trace.h
** Description: charger track tracepoint
****************************************************************/

#undef TRACE_SYSTEM
#define TRACE_SYSTEM oplus_chg_track

#if !defined(_OPLUS_CHG_TRACK_TRACE_H) || defined(TRACE_HEADER_MULTI_READ)
#define _OPLUS_CHG_TRACK_TRACE_H

#include <linux/tracepoint.h>
#include <linux/version.h>

#if (LINUX_VERSION_CODE < KERNEL_VERSION(6, 10, 0))
#define OPLUS_CHG_ASSIGN_STR(name, src) __assign_str(name, src)
#else
#define OPLUS_CHG_ASSIGN_STR(name, src) __assign_str(name)
#endif

#ifndef _OPLUS_CHG_TRACK_TRACE_STRUCT_DEFINED
#define _OPLUS_CHG_TRACK_TRACE_STRUCT_DEFINED
struct chg_adapter_stat_info {
	const char *battery_type;
	const char *power_mode;
	const char *adapter_t;
	const char *last_adapter_t;
	int adapter_id;
	int power;
	int emark_power;
	int match_power;
	const char *dock_type;
	const char *ufcs_emark;
	const char *pps_adapter_info;
};
struct chg_battery_stat_info {
	int soc;
	int smooth_soc;
	int uisoc;
	int batt_temp;
	int shell_temp;
	int batt_vol;
	int batt_curr;
	int batt_rm;
	int batt_fcc;
	int batt_soh;
	int batt_cc;
	int vbatt_max;
	int vbatt_min;
};
struct chg_plugout_stat_info {
	const char *chg_type;
	const char *chg_flag;
	int end_soc;
	int end_temp;
	int soc50_time;
	int max_temp;
	int batt_max_temp;
	int batt_max_vol;
	int batt_max_curr;
	int chg_max_vol;
	int ledon_time;
	int ledoff_time;
	int ledon_ave_speed;
	int ledoff_ave_speed;
	int chg_five_mins_cap;
	int chg_ten_mins_cap;
	int chg_twenty_mins_cap;
	int chg_thirty_mins_cap;
	int chg_average_speed;
	const char *full_reason;
	int chg_warm_once;
	int rechg_counts;
	const char *chg_abnormal;
	const char *ledon_app;
	int plugout_utc_t;
	const char *ffc_cv_status;
	const char *aging_ffc;
	int aging_ffc_t;
	const char *fcl;
	int chg_cycle_status;
	int vbatt_ovp;
	int total_chg_time;
	const char *dual_chan_status;
	s64 nrr;
	const char *pps_adapter_max;
	int cpa_power;
	int adapter_power;
	int fcc_comp;
	int soh_comp;
	const char *v_dec;
	int chg_cap;
	int nochgtime_last;
	const char *device_name;
	const char *cp_err_reason;
	const char *ufcs_err;
	const char *h_tmp_vol_chg;
	int start_vol;
	int start_cur;
	int boost_mode;
	int abnormal_boot_total_cnt;
	const char *other;
};
struct chg_wls_tx_info_stat_info {
	const char *wls_chg_mode;
	int total_time;
	int wired_online;
	int wired_type;
	int otg_online;
	const char *wls_general_info;
};
struct chg_wls_rx_session_stat_info {
	s64 aud_t;
	s64 cam_t;
	s64 quiet_t;
	s64 wls_t;
	int ocar;
	int camera;
	const char *wls_general_info;
};
struct chg_wls_abnormal_stat_info {
	const char *err_scene;
	const char *err_reason;
	const char *device_id;
	int err_type;
	const char *ic_msg;
	const char *wls_general_info;
};
struct chg_wls_rx_break_stat_info {
	const char *first_adapter_t;
	unsigned long long delta_time_ms;
	int break_cnt_total;
	int break_cnt_1min;
	int ui_online;
	int first_tx_manu_id;
	int first_vendor_id;
	int first_product_id;
	int fastchg_break;
	const char *wls_general_info;
};
struct chg_wls_powerbank_stat_info {
	const char *product_name;
	const char *dock_brand;
	int dock_soh;
	int cycle_count;
	int temp_c;
	int temp_level;
	int soc;
	int first_recv_mask;
	int dock_id;
};
struct chg_parallelchg_foldmode_stat_info {
	const char *battery_type;
	const char *parachgfold_mode;
	int parafoldchg_elapsedsec;
	int paraunfoldchg_elapsedsec;
	const char *other;
};
struct chg_ttf_stat_info {
	const char *battery_type;
	const char *ttf_info;
	const char *exit_fastchg_info;
};
struct chg_ufcs_powerbank_stat_info {
	const char *pb_product_model;
	const char *pb_sn;
	int pb_soh;
	const char *pb_temp_status;
	int pb_abnormal_count;
	const char *pb_msg_fetch_status;
};
struct chg_uisoh_stat_info {
	const char *battery_type;
	const char *err_scene;
	const char *curx_info;
	int ori_fcc;
	int ori_soh;
	int design_capacity;
};
struct chg_up_limit_stat_info {
	const char *battery_type;
	const char *err_scene;
	const char *curx_info;
};
struct chg_batt_damage_detect_stat_info {
	const char *battery_type;
	const char *err_scene;
	const char *curx_info;
};
struct chg_anti_expansion_stat_info {
	const char *battery_type;
	const char *err_scene;
	const char *curx_info;
};
struct chg_bcc_si_stat_info {
	const char *battery_type;
	const char *bcc;
	const char *bsl;
	const char *bdc;
	const char *err_reason;
};
struct chg_eis_stat_info {
	const char *battery_type;
	const char *soc_tem;
	const char *vol;
	const char *cur;
	const char *res;
	const char *soh_cc;
	int interval;
	int trigger;
	int soh_last;
};
struct chg_lpd_stat_info {
	const char *battery_type;
	const char *lpd_status;
	const char *lpd_info;
	const char *lpd_d_info;
};
struct chg_pre_chg_batt_r_stat_info {
	const char *battery_type;
	const char *r_data;
};
struct chg_cycle_info_stat_info {
	const char *battery_type;
	const char *chg_cycle;
	int status;
};
struct chg_low_batt_monitor_stat_info {
	const char *battery_type;
	const char *device_id;
	const char *err_scene;
	int batt_temp;
	int vbat_mv;
	int batt_soc;
	int ui_soc;
	int ibat_ma;
};
struct chg_gauge_info_stat_info {
	const char *battery_type;
	const char *device_id;
	const char *err_scene;
	const char *err_reason;
	const char *calib_t;
	int delta_time;
	const char *reg_info;
};
struct chg_gauge_sili_application_stat_info {
	const char *battery_type;
	const char *device_id;
	const char *err_scene;
	const char *sys_term_volt;
	const char *cc;
	const char *reg_info;
	const char *err_reason;
	const char *batt_temp;
	const char *cc_term_volt_ref;
	const char *term_vol_maximum;
};
struct chg_gauge_sili_monitor_stat_info {
	const char *battery_type;
	const char *device_id;
	const char *err_scene;
	const char *err_reason;
	const char *batt_temp;
	const char *cc_term_volt_ref;
	const char *sys_term_volt;
	const char *term_vol_maximum;
};
struct chg_gauge_sili_lifetime_stat_info {
	const char *battery_type;
	const char *device_id;
	const char *err_scene;
	const char *err_reason;
	const char *reg_info;
};
struct chg_deep_dischg_stat_info {
	const char *battery_type;
	const char *track_reason;
	int trange;
	int temp_p;
	int temp_n;
	int ratio_p;
	int ratio_n;
	int vstep;
	int vterm_final;
	int term_now;
	int index;
	int dischg_counts;
	int count_thr;
	int count_cali;
	int cc;
	int ratio;
	int vbat_uv;
	int vterm;
	int vbat_min;
	int tbat;
	int ui_soc;
	int ibat_ma;
	int bybid;
	int batt_id;
	int sili_err;
	int main_dischg_counts;
	int sub_dischg_counts;
	int main_cc;
	int sub_cc;
	int main_ratio;
	int sub_ratio;
	const char *maingaugeinfo;
	const char *subgaugeinfo;
};
struct chg_deep_dischg_profile_stat_info {
	const char *battery_type;
	int voltage_10per;
	int voltage_5per;
	int voltage_avg;
	int vmin;
	int vmax;
	int tbat_max;
	int tbat_min;
	int tbat_avg;
	int tbat_now;
	int current_max;
	int current_min;
	int current_avg;
	int tsub_max;
	int tsub_min;
	int tsub_avg;
	int tsub_now;
	int tshell_max;
	int tshell_min;
	int tshell_avg;
	int tshell_now;
	int gaugesoc_final;
	int uisoc_final;
	int term_voltage;
	int term_dod1;
	int term_dod2;
	int dischg_counts;
	int cc;
	int ratio;
	int time_lowbat;
	int vmin0;
	int vmax0;
	int tsoc0;
	int sicc;
};
struct chg_plc_info_stat_info {
	const char *battery_type;
	const char *protocol_n;
	const char *time_n;
	const char *start_soc_n;
	const char *exit_soc_n;
	const char *start_sm_soc_n;
	const char *exit_sm_soc_n;
	const char *start_ui_soc_n;
	const char *exit_ui_soc_n;
	const char *start_temp_n;
	const char *exit_temp_n;
	int plc_buck;
	int init_sm_soc;
	int init_ui_soc;
	int init_soc;
	int vbat_min;
	int tbat;
	int ibat_ma;
	int exit_type;
	const char *smooth_soc_t;
	const char *soc_now_t;
	const char *vbat_t;
	const char *tbat_t;
	const char *ibat_t;
	const char *avg_ibus_t;
	const char *avg_ibat_t;
	const char *curr_vote_t;
	int enable_cnts;
	int exit_soc;
	int exit_sm_soc;
	int exit_ui_soc;
	int exit_temp;
	int exit_vbat;
	int exit_ibat;
};
struct chg_dec_cv_info_stat_info {
	const char *battery_type;
	int spec_dec_cv_mv;
	int dec_delta;
	int dec_vol;
	int cc;
	int fcc;
	int soh;
	int rm;
	int dec_type;
	int last_cc;
	int dbg_soh;
	int fact;
	int dec_soh;
	int index;
	int vol_dec;
	int vct_dec;
	int dec_step;
	int bk_cc;
	int bk_vol;
	int bk_vct;
	int reg_vct;
	int n_vol;
	int n_vct;
	int qmax1;
	int qmax2;
};
struct chg_usbtemp_stat_info {
	const char *battery_type;
	const char *reason;
	int batt_temp;
	int usb_temp_l;
	int usb_temp_r;
	int last_usb_temp_l;
	int last_usb_temp_r;
	int batt_current;
	const char *pps_adapter_max;
	int cpa_power;
	int adapter_power;
};
struct chg_uisoc_keep_1_t_stat_info {
	const char *battery_type;
	int uisoc_keep_1_t;
	int pre_vbatt_max;
	int pre_vbatt_min;
	int curr_vbatt_max;
	int curr_vbatt_min;
	int soc;
	int smooth_soc;
	int uisoc;
	int start_batt_rm;
	int curr_batt_rm;
	int batt_curr;
};
struct chg_rechg_soc_stat_info {
	const char *battery_type;
	int rechging;
	int rechg_soc_en;
	int rechg_soc_thld;
	int uisoc;
	int soc;
	int vbatt_max;
	int charge_status;
};
struct chg_endurance_stat_info {
	const char *battery_type;
	int start_soc;
	int end_soc;
	int start_uisoc;
	int end_uisoc;
	int start_vol_max;
	int end_vol_max;
	int start_vol_min;
	int end_vol_min;
	int start_batt_temp;
	int end_batt_temp;
	int start_batt_rm;
	int end_batt_rm;
	int start_batt_fcc;
	int end_batt_fcc;
	int duration_time;
	int count;
	const char *exit_reason;
	const char *main_reg_info;
};
struct chg_cycle_tier_derate_stat_info {
	int curve_ibus;
	int derated_ibus;
	int derated_ratio;
	int vbat_delta_mv;
};
struct chg_mul_break_stat_info {
	const char *battery_type;
	const char *power_mode;
	const char *adapter_t;
	int adapter_id;
	int power;
	const char *last_adapter_t;
	int break_cnt_total;
	int break_cnt_1min;
	int ui_online;
	const char *reason;
	const char *device_name;
	const char *cp_err_reason;
	const char *pps_adapter_max;
	int cpa_power;
	int adapter_power;
	const char *other;
};
struct chg_single_break_stat_info {
	const char *battery_type;
	const char *power_mode;
	const char *adapter_t;
	int adapter_id;
	int power;
	int emark_power;
	int match_power;
	const char *voocphy_name;
	const char *reason;
	const char *crux_info;
	const char *pps_adapter_max;
	int cpa_power;
	int adapter_power;
	const char *other;
};
struct chg_uisoc_load_soc_jump_stat_info {
	const char *battery_type;
	int curr_uisoc;
	int curr_soc;
	int load_uisoc_soc_gap;
	int pre_vbatt;
	int curr_vbatt;
	int pre_time_utc;
	int curr_time_utc;
	int charger_exist;
	int curr_smooth_soc;
	int curr_fcc;
	int curr_rm;
	int batt_current;
	int soc_load;
	int judge_curr_soc;
};
struct chg_soc_jump_stat_info {
	const char *battery_type;
	int curr_soc;
	int pre_soc;
	int curr_soc_pre_soc_gap;
	int pre_vbatt;
	int curr_vbatt;
	int pre_time_utc;
	int curr_time_utc;
	int kernel_diff_t;
	int charger_exist;
	int avg_current;
	int batt_current;
	int pre_fcc;
	int pre_rm;
	int curr_fcc;
	int curr_rm;
	int pre_batt_temp;
	int curr_batt_temp;
};
struct chg_uisoc_jump_stat_info {
	const char *battery_type;
	int curr_uisoc;
	int pre_uisoc;
	int curr_uisoc_pre_uisoc_gap;
	int pre_vbatt;
	int curr_vbatt;
	int pre_time_utc;
	int curr_time_utc;
	int kernel_diff_t;
	int charger_exist;
	int avg_current;
	int batt_current;
	int pre_fcc;
	int pre_rm;
	int curr_fcc;
	int curr_rm;
};
struct chg_uisoc_to_soc_jump_stat_info {
	const char *battery_type;
	int curr_uisoc;
	int curr_soc;
	int curr_uisoc_curr_soc_gap;
	int pre_vbatt;
	int curr_vbatt;
	int pre_time_utc;
	int curr_time_utc;
	int kernel_diff_t;
	int charger_exist;
	int curr_smooth_soc;
	int avg_current;
	int batt_current;
	int pre_fcc;
	int pre_rm;
	int curr_fcc;
	int curr_rm;
};
struct chg_grid_snap_info {
	int time_utc;
	int ui_soc;
	int batt_soc;
	int batt_soh;
	int dod0;
	int vbat_mv;
	int vbat_min_mv;
	int ibat_ma;
	int rm;
	int fcc;
	int gauge_car_c;
	int batt_temp;
	int charger_online;
};
struct chg_ui_grid_jump_stat_info {
	const char *battery_type;
	const char *err_reason;
	int ui_soc1;
	int ui_soc2;
	int ui_soc_jump;
	struct chg_grid_snap_info s1;
	struct chg_grid_snap_info s2;
};
struct chg_ui_grid_still_stat_info {
	const char *battery_type;
	const char *err_reason;
	int delta_car_c;
	int c_nom_mah;
	struct chg_grid_snap_info snap;
};

#define OPLUS_CHG_GRID_SNAP__ENTRY(pfx)		\
	__field(int, pfx##_time_utc)		\
	__field(int, pfx##_ui_soc)		\
	__field(int, pfx##_batt_soc)		\
	__field(int, pfx##_batt_soh)		\
	__field(int, pfx##_dod0)		\
	__field(int, pfx##_vbat_mv)		\
	__field(int, pfx##_vbat_min_mv)		\
	__field(int, pfx##_ibat_ma)		\
	__field(int, pfx##_rm)			\
	__field(int, pfx##_fcc)			\
	__field(int, pfx##_gauge_car_c)		\
	__field(int, pfx##_batt_temp)		\
	__field(int, pfx##_charger_online)

#define OPLUS_CHG_GRID_SNAP_ASSIGN(pfx, src)				\
	__entry->pfx##_time_utc = (src).time_utc;			\
	__entry->pfx##_ui_soc = (src).ui_soc;				\
	__entry->pfx##_batt_soc = (src).batt_soc;			\
	__entry->pfx##_batt_soh = (src).batt_soh;			\
	__entry->pfx##_dod0 = (src).dod0;				\
	__entry->pfx##_vbat_mv = (src).vbat_mv;				\
	__entry->pfx##_vbat_min_mv = (src).vbat_min_mv;			\
	__entry->pfx##_ibat_ma = (src).ibat_ma;				\
	__entry->pfx##_rm = (src).rm;					\
	__entry->pfx##_fcc = (src).fcc;					\
	__entry->pfx##_gauge_car_c = (src).gauge_car_c;			\
	__entry->pfx##_batt_temp = (src).batt_temp;			\
	__entry->pfx##_charger_online = (src).charger_online

#define OPLUS_CHG_GRID_SNAP_FMT(pfx)					\
	" " pfx "_time_utc:%d " pfx "_ui_soc:%d " pfx "_batt_soc:%d "	\
	pfx "_batt_soh:%d " pfx "_dod0:%d "				\
	pfx "_vbat_mv:%d " pfx "_vbat_min_mv:%d " pfx "_ibat_ma:%d "	\
	pfx "_rm:%d " pfx "_fcc:%d " pfx "_gauge_car_c:%d "		\
	pfx "_batt_temp:%d " pfx "_charger_online:%d"

#define OPLUS_CHG_GRID_SNAP_ARGS(pfx)					\
	__entry->pfx##_time_utc, __entry->pfx##_ui_soc,			\
	__entry->pfx##_batt_soc, __entry->pfx##_batt_soh,		\
	__entry->pfx##_dod0,						\
	__entry->pfx##_vbat_mv, __entry->pfx##_vbat_min_mv,		\
	__entry->pfx##_ibat_ma, __entry->pfx##_rm, __entry->pfx##_fcc,	\
	__entry->pfx##_gauge_car_c, __entry->pfx##_batt_temp,		\
	__entry->pfx##_charger_online

struct chg_smart_replenish_session_stat_info {
	const char *battery_type;
	s64 repl_start_ts;
	s64 repl_end_ts;
	int repl_total_car_c_mah;
	int repl_total_cap_mah;
	int idle_cnt;
	int thermal_cnt;
	int idle_cap_mah;
	int thermal_cap_mah;
};
#endif

TRACE_EVENT(chg_adapter_stat,
	TP_PROTO(const char *type_reason, const char *flag_reason,
		 s64 chg_session_id, s64 event_ts_ms,
		 const struct chg_adapter_stat_info *stat),
	TP_ARGS(type_reason, flag_reason, chg_session_id, event_ts_ms, stat),
	TP_STRUCT__entry(
		__string(type_reason, type_reason)
		__string(flag_reason, flag_reason)
		__field(s64, chg_session_id)
		__field(s64, event_ts_ms)
		__string(battery_type, stat->battery_type ? stat->battery_type : "")
		__string(power_mode, stat->power_mode)
		__string(adapter_t, stat->adapter_t)
		__string(last_adapter_t, stat->last_adapter_t)
		__field(int, adapter_id)
		__field(int, power)
		__field(int, emark_power)
		__field(int, match_power)
		__string(dock_type, stat->dock_type)
		__string(ufcs_emark, stat->ufcs_emark)
		__string(pps_adapter_info, stat->pps_adapter_info)
	),
	TP_fast_assign(
		OPLUS_CHG_ASSIGN_STR(type_reason, type_reason);
		OPLUS_CHG_ASSIGN_STR(flag_reason, flag_reason);
		__entry->chg_session_id = chg_session_id;
		__entry->event_ts_ms = event_ts_ms;
		OPLUS_CHG_ASSIGN_STR(battery_type,
				     stat->battery_type ? stat->battery_type : "");
		OPLUS_CHG_ASSIGN_STR(power_mode, stat->power_mode);
		OPLUS_CHG_ASSIGN_STR(adapter_t, stat->adapter_t);
		OPLUS_CHG_ASSIGN_STR(last_adapter_t, stat->last_adapter_t);
		__entry->adapter_id = stat->adapter_id;
		__entry->power = stat->power;
		__entry->emark_power = stat->emark_power;
		__entry->match_power = stat->match_power;
		OPLUS_CHG_ASSIGN_STR(dock_type, stat->dock_type);
		OPLUS_CHG_ASSIGN_STR(ufcs_emark, stat->ufcs_emark);
		OPLUS_CHG_ASSIGN_STR(pps_adapter_info, stat->pps_adapter_info);
	),
	TP_printk("type_reason:%s flag_reason:%s chg_session_id:%lld event_ts_ms:%lld battery_type:%s power_mode:%s adapter_t:%s last_adapter_t:%s adapter_id:0x%x power:%d emark_power:%d match_power:%d dock_type:%s ufcs_emark:%s pps_adapter_info:%s",
		__get_str(type_reason), __get_str(flag_reason),
		(long long)__entry->chg_session_id,
		(long long)__entry->event_ts_ms,
		__get_str(battery_type), __get_str(power_mode), __get_str(adapter_t),
		__get_str(last_adapter_t),
		__entry->adapter_id, __entry->power,
		__entry->emark_power, __entry->match_power,
		__get_str(dock_type), __get_str(ufcs_emark),
		__get_str(pps_adapter_info))
);

TRACE_EVENT(chg_battery_stat,
	TP_PROTO(const char *type_reason, const char *flag_reason,
		 s64 chg_session_id, s64 event_ts_ms,
		 const struct chg_battery_stat_info *stat),
	TP_ARGS(type_reason, flag_reason, chg_session_id, event_ts_ms, stat),
	TP_STRUCT__entry(
		__string(type_reason, type_reason)
		__string(flag_reason, flag_reason)
		__field(s64, chg_session_id)
		__field(s64, event_ts_ms)
		__field(int, soc)
		__field(int, smooth_soc)
		__field(int, uisoc)
		__field(int, batt_temp)
		__field(int, shell_temp)
		__field(int, batt_vol)
		__field(int, batt_curr)
		__field(int, batt_rm)
		__field(int, batt_fcc)
		__field(int, batt_soh)
		__field(int, batt_cc)
		__field(int, vbatt_max)
		__field(int, vbatt_min)
	),
	TP_fast_assign(
		OPLUS_CHG_ASSIGN_STR(type_reason, type_reason);
		OPLUS_CHG_ASSIGN_STR(flag_reason, flag_reason);
		__entry->chg_session_id = chg_session_id;
		__entry->event_ts_ms = event_ts_ms;
		__entry->soc = stat->soc;
		__entry->smooth_soc = stat->smooth_soc;
		__entry->uisoc = stat->uisoc;
		__entry->batt_temp = stat->batt_temp;
		__entry->shell_temp = stat->shell_temp;
		__entry->batt_vol = stat->batt_vol;
		__entry->batt_curr = stat->batt_curr;
		__entry->batt_rm = stat->batt_rm;
		__entry->batt_fcc = stat->batt_fcc;
		__entry->batt_soh = stat->batt_soh;
		__entry->batt_cc = stat->batt_cc;
		__entry->vbatt_max = stat->vbatt_max;
		__entry->vbatt_min = stat->vbatt_min;
	),
	TP_printk("type_reason:%s flag_reason:%s chg_session_id:%lld event_ts_ms:%lld soc:%d smooth_soc:%d uisoc:%d batt_temp:%d shell_temp:%d batt_vol:%d batt_curr:%d batt_rm:%d batt_fcc:%d batt_soh:%d batt_cc:%d vbatt_max:%d vbatt_min:%d",
		__get_str(type_reason), __get_str(flag_reason),
		(long long)__entry->chg_session_id,
		(long long)__entry->event_ts_ms,
		__entry->soc, __entry->smooth_soc, __entry->uisoc,
		__entry->batt_temp, __entry->shell_temp,
		__entry->batt_vol, __entry->batt_curr, __entry->batt_rm,
		__entry->batt_fcc, __entry->batt_soh, __entry->batt_cc,
		__entry->vbatt_max,
		__entry->vbatt_min)
);

TRACE_EVENT(chg_plugin_stat,
	TP_PROTO(const char *type_reason, const char *flag_reason,
		 s64 chg_session_id, s64 event_ts_ms, const char *battery_type,
		 int start_soc, int start_temp, int batt_start_temp, int plugin_utc_t),
	TP_ARGS(type_reason, flag_reason, chg_session_id, event_ts_ms, battery_type,
		start_soc, start_temp, batt_start_temp, plugin_utc_t),
	TP_STRUCT__entry(
		__string(type_reason, type_reason)
		__string(flag_reason, flag_reason)
		__field(s64, chg_session_id)
		__field(s64, event_ts_ms)
		__string(battery_type, battery_type)
		__field(int, start_soc)
		__field(int, start_temp)
		__field(int, batt_start_temp)
		__field(int, plugin_utc_t)
	),
	TP_fast_assign(
		OPLUS_CHG_ASSIGN_STR(type_reason, type_reason);
		OPLUS_CHG_ASSIGN_STR(flag_reason, flag_reason);
		__entry->chg_session_id = chg_session_id;
		__entry->event_ts_ms = event_ts_ms;
		OPLUS_CHG_ASSIGN_STR(battery_type, battery_type);
		__entry->start_soc = start_soc;
		__entry->start_temp = start_temp;
		__entry->batt_start_temp = batt_start_temp;
		__entry->plugin_utc_t = plugin_utc_t;
	),
	TP_printk("type_reason:%s flag_reason:%s chg_session_id:%lld event_ts_ms:%lld battery_type:%s start_soc:%d start_temp:%d batt_start_temp:%d plugin_utc_t:%d",
		__get_str(type_reason), __get_str(flag_reason),
		(long long)__entry->chg_session_id,
		(long long)__entry->event_ts_ms,
		__get_str(battery_type),
		__entry->start_soc, __entry->start_temp,
		__entry->batt_start_temp, __entry->plugin_utc_t)
);

TRACE_EVENT(chg_bcc_stat,
	TP_PROTO(const char *type_reason, const char *flag_reason,
		 s64 chg_session_id, s64 event_ts_ms, const char *battery_type,
		 const char *bcc_trig_sta, int bcc_code),
	TP_ARGS(type_reason, flag_reason, chg_session_id, event_ts_ms, battery_type,
		bcc_trig_sta, bcc_code),
	TP_STRUCT__entry(
		__string(type_reason, type_reason)
		__string(flag_reason, flag_reason)
		__field(s64, chg_session_id)
		__field(s64, event_ts_ms)
		__string(battery_type, battery_type)
		__string(bcc_trig_sta, bcc_trig_sta)
		__field(int, bcc_code)
	),
	TP_fast_assign(
		OPLUS_CHG_ASSIGN_STR(type_reason, type_reason);
		OPLUS_CHG_ASSIGN_STR(flag_reason, flag_reason);
		__entry->chg_session_id = chg_session_id;
		__entry->event_ts_ms = event_ts_ms;
		OPLUS_CHG_ASSIGN_STR(battery_type, battery_type);
		OPLUS_CHG_ASSIGN_STR(bcc_trig_sta, bcc_trig_sta);
		__entry->bcc_code = bcc_code;
	),
	TP_printk("type_reason:%s flag_reason:%s chg_session_id:%lld event_ts_ms:%lld battery_type:%s bcc_trig_sta:%s bcc_code:0x%x",
		__get_str(type_reason), __get_str(flag_reason),
		(long long)__entry->chg_session_id,
		(long long)__entry->event_ts_ms,
		__get_str(battery_type), __get_str(bcc_trig_sta), __entry->bcc_code)
);

TRACE_EVENT(chg_full_stat,
	TP_PROTO(const char *type_reason, const char *flag_reason,
		 s64 chg_session_id, s64 event_ts_ms, const char *battery_type,
		 int fast_full_time, int report_full_time, int normal_full_time,
		 const char *full_reason),
	TP_ARGS(type_reason, flag_reason, chg_session_id, event_ts_ms, battery_type,
		fast_full_time, report_full_time, normal_full_time, full_reason),
	TP_STRUCT__entry(
		__string(type_reason, type_reason)
		__string(flag_reason, flag_reason)
		__field(s64, chg_session_id)
		__field(s64, event_ts_ms)
		__string(battery_type, battery_type)
		__field(int, fast_full_time)
		__field(int, report_full_time)
		__field(int, normal_full_time)
		__string(full_reason, full_reason)
	),
	TP_fast_assign(
		OPLUS_CHG_ASSIGN_STR(type_reason, type_reason);
		OPLUS_CHG_ASSIGN_STR(flag_reason, flag_reason);
		__entry->chg_session_id = chg_session_id;
		__entry->event_ts_ms = event_ts_ms;
		OPLUS_CHG_ASSIGN_STR(battery_type, battery_type);
		__entry->fast_full_time = fast_full_time;
		__entry->report_full_time = report_full_time;
		__entry->normal_full_time = normal_full_time;
		OPLUS_CHG_ASSIGN_STR(full_reason, full_reason);
	),
	TP_printk("type_reason:%s flag_reason:%s chg_session_id:%lld event_ts_ms:%lld battery_type:%s fast_full_time:%d report_full_time:%d normal_full_time:%d full_reason:%s",
		__get_str(type_reason), __get_str(flag_reason),
		(long long)__entry->chg_session_id,
		(long long)__entry->event_ts_ms,
		__get_str(battery_type),
		__entry->fast_full_time, __entry->report_full_time,
		__entry->normal_full_time, __get_str(full_reason))
);

TRACE_EVENT(chg_mmi_chg_stat,
	TP_PROTO(const char *type_reason, const char *flag_reason,
		 s64 chg_session_id, s64 event_ts_ms, const char *battery_type,
		 int mmi_chg, const char *mmi_sta),
	TP_ARGS(type_reason, flag_reason, chg_session_id, event_ts_ms, battery_type,
		mmi_chg, mmi_sta),
	TP_STRUCT__entry(
		__string(type_reason, type_reason)
		__string(flag_reason, flag_reason)
		__field(s64, chg_session_id)
		__field(s64, event_ts_ms)
		__string(battery_type, battery_type)
		__field(int, mmi_chg)
		__string(mmi_sta, mmi_sta)
	),
	TP_fast_assign(
		OPLUS_CHG_ASSIGN_STR(type_reason, type_reason);
		OPLUS_CHG_ASSIGN_STR(flag_reason, flag_reason);
		__entry->chg_session_id = chg_session_id;
		__entry->event_ts_ms = event_ts_ms;
		OPLUS_CHG_ASSIGN_STR(battery_type, battery_type);
		__entry->mmi_chg = mmi_chg;
		OPLUS_CHG_ASSIGN_STR(mmi_sta, mmi_sta);
	),
	TP_printk("type_reason:%s flag_reason:%s chg_session_id:%lld event_ts_ms:%lld battery_type:%s mmi_chg:%d mmi_sta:%s",
		__get_str(type_reason), __get_str(flag_reason),
		(long long)__entry->chg_session_id,
		(long long)__entry->event_ts_ms,
		__get_str(battery_type),
		__entry->mmi_chg, __get_str(mmi_sta))
);

TRACE_EVENT(chg_hyper_stat,
	TP_PROTO(const char *type_reason, const char *flag_reason,
		 s64 chg_session_id, s64 event_ts_ms, const char *battery_type,
		 const char *hyper_sta),
	TP_ARGS(type_reason, flag_reason, chg_session_id, event_ts_ms, battery_type,
		hyper_sta),
	TP_STRUCT__entry(
		__string(type_reason, type_reason)
		__string(flag_reason, flag_reason)
		__field(s64, chg_session_id)
		__field(s64, event_ts_ms)
		__string(battery_type, battery_type)
		__string(hyper_sta, hyper_sta)
	),
	TP_fast_assign(
		OPLUS_CHG_ASSIGN_STR(type_reason, type_reason);
		OPLUS_CHG_ASSIGN_STR(flag_reason, flag_reason);
		__entry->chg_session_id = chg_session_id;
		__entry->event_ts_ms = event_ts_ms;
		OPLUS_CHG_ASSIGN_STR(battery_type, battery_type);
		OPLUS_CHG_ASSIGN_STR(hyper_sta, hyper_sta);
	),
	TP_printk("type_reason:%s flag_reason:%s chg_session_id:%lld event_ts_ms:%lld battery_type:%s hyper_sta:%s",
		__get_str(type_reason), __get_str(flag_reason),
		(long long)__entry->chg_session_id,
		(long long)__entry->event_ts_ms,
		__get_str(battery_type), __get_str(hyper_sta))
);

TRACE_EVENT(chg_cooldown_stat,
	TP_PROTO(const char *type_reason, const char *flag_reason,
		 s64 chg_session_id, s64 event_ts_ms, const char *battery_type,
		 const char *cool_down_sta),
	TP_ARGS(type_reason, flag_reason, chg_session_id, event_ts_ms, battery_type,
		cool_down_sta),
	TP_STRUCT__entry(
		__string(type_reason, type_reason)
		__string(flag_reason, flag_reason)
		__field(s64, chg_session_id)
		__field(s64, event_ts_ms)
		__string(battery_type, battery_type)
		__string(cool_down_sta, cool_down_sta)
	),
	TP_fast_assign(
		OPLUS_CHG_ASSIGN_STR(type_reason, type_reason);
		OPLUS_CHG_ASSIGN_STR(flag_reason, flag_reason);
		__entry->chg_session_id = chg_session_id;
		__entry->event_ts_ms = event_ts_ms;
		OPLUS_CHG_ASSIGN_STR(battery_type, battery_type);
		OPLUS_CHG_ASSIGN_STR(cool_down_sta, cool_down_sta);
	),
	TP_printk("type_reason:%s flag_reason:%s chg_session_id:%lld event_ts_ms:%lld battery_type:%s cool_down_sta:%s",
		__get_str(type_reason), __get_str(flag_reason),
		(long long)__entry->chg_session_id,
		(long long)__entry->event_ts_ms,
		__get_str(battery_type), __get_str(cool_down_sta))
);

TRACE_EVENT(chg_slow_chg_stat,
	TP_PROTO(const char *type_reason, const char *flag_reason,
		 s64 chg_session_id, s64 event_ts_ms, const char *battery_type,
		 const char *slow_chg),
	TP_ARGS(type_reason, flag_reason, chg_session_id, event_ts_ms, battery_type,
		slow_chg),
	TP_STRUCT__entry(
		__string(type_reason, type_reason)
		__string(flag_reason, flag_reason)
		__field(s64, chg_session_id)
		__field(s64, event_ts_ms)
		__string(battery_type, battery_type)
		__string(slow_chg, slow_chg)
	),
	TP_fast_assign(
		OPLUS_CHG_ASSIGN_STR(type_reason, type_reason);
		OPLUS_CHG_ASSIGN_STR(flag_reason, flag_reason);
		__entry->chg_session_id = chg_session_id;
		__entry->event_ts_ms = event_ts_ms;
		OPLUS_CHG_ASSIGN_STR(battery_type, battery_type);
		OPLUS_CHG_ASSIGN_STR(slow_chg, slow_chg);
	),
	TP_printk("type_reason:%s flag_reason:%s chg_session_id:%lld event_ts_ms:%lld battery_type:%s slow_chg:%s",
		__get_str(type_reason), __get_str(flag_reason),
		(long long)__entry->chg_session_id,
		(long long)__entry->event_ts_ms,
		__get_str(battery_type), __get_str(slow_chg))
);

TRACE_EVENT(chg_ultra_cold_stat,
	TP_PROTO(const char *type_reason, const char *flag_reason,
		 s64 chg_session_id, s64 event_ts_ms, const char *battery_type,
		 const char *bms_sta),
	TP_ARGS(type_reason, flag_reason, chg_session_id, event_ts_ms, battery_type,
		bms_sta),
	TP_STRUCT__entry(
		__string(type_reason, type_reason)
		__string(flag_reason, flag_reason)
		__field(s64, chg_session_id)
		__field(s64, event_ts_ms)
		__string(battery_type, battery_type)
		__string(bms_sta, bms_sta)
	),
	TP_fast_assign(
		OPLUS_CHG_ASSIGN_STR(type_reason, type_reason);
		OPLUS_CHG_ASSIGN_STR(flag_reason, flag_reason);
		__entry->chg_session_id = chg_session_id;
		__entry->event_ts_ms = event_ts_ms;
		OPLUS_CHG_ASSIGN_STR(battery_type, battery_type);
		OPLUS_CHG_ASSIGN_STR(bms_sta, bms_sta);
	),
	TP_printk("type_reason:%s flag_reason:%s chg_session_id:%lld event_ts_ms:%lld battery_type:%s bms_sta:%s",
		__get_str(type_reason), __get_str(flag_reason),
		(long long)__entry->chg_session_id,
		(long long)__entry->event_ts_ms,
		__get_str(battery_type), __get_str(bms_sta))
);

TRACE_EVENT(chg_ttf_stat,
	TP_PROTO(const char *type_reason, const char *flag_reason,
		 s64 chg_session_id, s64 event_ts_ms,
		 const struct chg_ttf_stat_info *stat),
	TP_ARGS(type_reason, flag_reason, chg_session_id, event_ts_ms, stat),
	TP_STRUCT__entry(
		__string(type_reason, type_reason)
		__string(flag_reason, flag_reason)
		__field(s64, chg_session_id)
		__field(s64, event_ts_ms)
		__string(battery_type, stat->battery_type ? stat->battery_type : "")
		__string(ttf_info, stat->ttf_info ? stat->ttf_info : "")
		__string(exit_fastchg_info, stat->exit_fastchg_info ? stat->exit_fastchg_info : "")
	),
	TP_fast_assign(
		OPLUS_CHG_ASSIGN_STR(type_reason, type_reason);
		OPLUS_CHG_ASSIGN_STR(flag_reason, flag_reason);
		__entry->chg_session_id = chg_session_id;
		__entry->event_ts_ms = event_ts_ms;
		OPLUS_CHG_ASSIGN_STR(battery_type,
				     stat->battery_type ? stat->battery_type : "");
		OPLUS_CHG_ASSIGN_STR(ttf_info, stat->ttf_info ? stat->ttf_info : "");
		OPLUS_CHG_ASSIGN_STR(exit_fastchg_info,
				     stat->exit_fastchg_info ? stat->exit_fastchg_info : "");
	),
	TP_printk("type_reason:%s flag_reason:%s chg_session_id:%lld event_ts_ms:%lld battery_type:%s ttf_info:%s exit_fastchg_info:%s",
		__get_str(type_reason), __get_str(flag_reason),
		(long long)__entry->chg_session_id,
		(long long)__entry->event_ts_ms,
		__get_str(battery_type), __get_str(ttf_info),
		__get_str(exit_fastchg_info))
);

TRACE_EVENT(chg_wls_tx_info_stat,
	TP_PROTO(const char *type_reason, const char *flag_reason,
		 s64 chg_session_id, s64 event_ts_ms,
		 const struct chg_wls_tx_info_stat_info *stat),
	TP_ARGS(type_reason, flag_reason, chg_session_id, event_ts_ms, stat),
	TP_STRUCT__entry(
		__string(type_reason, type_reason)
		__string(flag_reason, flag_reason)
		__field(s64, chg_session_id)
		__field(s64, event_ts_ms)
		__string(wls_chg_mode, stat->wls_chg_mode ? stat->wls_chg_mode : "")
		__field(int, total_time)
		__field(int, wired_online)
		__field(int, wired_type)
		__field(int, otg_online)
		__string(wls_general_info, stat->wls_general_info ? stat->wls_general_info : "")
	),
	TP_fast_assign(
		OPLUS_CHG_ASSIGN_STR(type_reason, type_reason);
		OPLUS_CHG_ASSIGN_STR(flag_reason, flag_reason);
		__entry->chg_session_id = chg_session_id;
		__entry->event_ts_ms = event_ts_ms;
		OPLUS_CHG_ASSIGN_STR(wls_chg_mode, stat->wls_chg_mode ? stat->wls_chg_mode : "");
		__entry->total_time = stat->total_time;
		__entry->wired_online = stat->wired_online;
		__entry->wired_type = stat->wired_type;
		__entry->otg_online = stat->otg_online;
		OPLUS_CHG_ASSIGN_STR(wls_general_info,
				     stat->wls_general_info ? stat->wls_general_info : "");
	),
	TP_printk("type_reason:%s flag_reason:%s chg_session_id:%lld event_ts_ms:%lld wls_chg_mode:%s total_time:%d wired_online:%d wired_type:%d otg_online:%d wls_general_info:%s",
		__get_str(type_reason), __get_str(flag_reason),
		(long long)__entry->chg_session_id,
		(long long)__entry->event_ts_ms,
		__get_str(wls_chg_mode), __entry->total_time,
		__entry->wired_online, __entry->wired_type,
		__entry->otg_online, __get_str(wls_general_info))
);

TRACE_EVENT(chg_wls_rx_session_stat,
	TP_PROTO(const char *type_reason, const char *flag_reason,
		 s64 chg_session_id, s64 event_ts_ms,
		 const struct chg_wls_rx_session_stat_info *stat),
	TP_ARGS(type_reason, flag_reason, chg_session_id, event_ts_ms, stat),
	TP_STRUCT__entry(
		__string(type_reason, type_reason)
		__string(flag_reason, flag_reason)
		__field(s64, chg_session_id)
		__field(s64, event_ts_ms)
		__field(s64, aud_t)
		__field(s64, cam_t)
		__field(s64, quiet_t)
		__field(s64, wls_t)
		__field(int, ocar)
		__field(int, camera)
		__string(wls_general_info, stat->wls_general_info ? stat->wls_general_info : "")
	),
	TP_fast_assign(
		OPLUS_CHG_ASSIGN_STR(type_reason, type_reason);
		OPLUS_CHG_ASSIGN_STR(flag_reason, flag_reason);
		__entry->chg_session_id = chg_session_id;
		__entry->event_ts_ms = event_ts_ms;
		__entry->aud_t = stat->aud_t;
		__entry->cam_t = stat->cam_t;
		__entry->quiet_t = stat->quiet_t;
		__entry->wls_t = stat->wls_t;
		__entry->ocar = stat->ocar;
		__entry->camera = stat->camera;
		OPLUS_CHG_ASSIGN_STR(wls_general_info,
				     stat->wls_general_info ? stat->wls_general_info : "");
	),
	TP_printk("type_reason:%s flag_reason:%s chg_session_id:%lld event_ts_ms:%lld aud_t:%lld cam_t:%lld quiet_t:%lld wls_t:%lld ocar:%d camera:%d wls_general_info:%s",
		__get_str(type_reason), __get_str(flag_reason),
		(long long)__entry->chg_session_id,
		(long long)__entry->event_ts_ms,
		(long long)__entry->aud_t, (long long)__entry->cam_t,
		(long long)__entry->quiet_t, (long long)__entry->wls_t,
		__entry->ocar, __entry->camera,
		__get_str(wls_general_info))
);

TRACE_EVENT(chg_wls_abnormal_stat,
	TP_PROTO(const char *type_reason, const char *flag_reason,
		 s64 chg_session_id, s64 event_ts_ms,
		 const struct chg_wls_abnormal_stat_info *stat),
	TP_ARGS(type_reason, flag_reason, chg_session_id, event_ts_ms, stat),
	TP_STRUCT__entry(
		__string(type_reason, type_reason)
		__string(flag_reason, flag_reason)
		__field(s64, chg_session_id)
		__field(s64, event_ts_ms)
		__string(err_scene, stat->err_scene ? stat->err_scene : "")
		__string(err_reason, stat->err_reason ? stat->err_reason : "")
		__string(device_id, stat->device_id ? stat->device_id : "")
		__field(int, err_type)
		__string(ic_msg, stat->ic_msg ? stat->ic_msg : "")
		__string(wls_general_info, stat->wls_general_info ? stat->wls_general_info : "")
	),
	TP_fast_assign(
		OPLUS_CHG_ASSIGN_STR(type_reason, type_reason);
		OPLUS_CHG_ASSIGN_STR(flag_reason, flag_reason);
		__entry->chg_session_id = chg_session_id;
		__entry->event_ts_ms = event_ts_ms;
		OPLUS_CHG_ASSIGN_STR(err_scene, stat->err_scene ? stat->err_scene : "");
		OPLUS_CHG_ASSIGN_STR(err_reason, stat->err_reason ? stat->err_reason : "");
		OPLUS_CHG_ASSIGN_STR(device_id, stat->device_id ? stat->device_id : "");
		__entry->err_type = stat->err_type;
		OPLUS_CHG_ASSIGN_STR(ic_msg, stat->ic_msg ? stat->ic_msg : "");
		OPLUS_CHG_ASSIGN_STR(wls_general_info,
				     stat->wls_general_info ? stat->wls_general_info : "");
	),
	TP_printk("type_reason:%s flag_reason:%s chg_session_id:%lld event_ts_ms:%lld err_scene:%s err_reason:%s device_id:%s err_type:%d ic_msg:%s wls_general_info:%s",
		__get_str(type_reason), __get_str(flag_reason),
		(long long)__entry->chg_session_id,
		(long long)__entry->event_ts_ms,
		__get_str(err_scene), __get_str(err_reason),
		__get_str(device_id), __entry->err_type, __get_str(ic_msg),
		__get_str(wls_general_info))
);

TRACE_EVENT(chg_wls_rx_break_stat,
	TP_PROTO(const char *type_reason, const char *flag_reason,
		 s64 chg_session_id, s64 event_ts_ms,
		 const struct chg_wls_rx_break_stat_info *stat),
	TP_ARGS(type_reason, flag_reason, chg_session_id, event_ts_ms, stat),
	TP_STRUCT__entry(
		__string(type_reason, type_reason)
		__string(flag_reason, flag_reason)
		__field(s64, chg_session_id)
		__field(s64, event_ts_ms)
		__string(first_adapter_t, stat->first_adapter_t ? stat->first_adapter_t : "")
		__field(unsigned long long, delta_time_ms)
		__field(int, break_cnt_total)
		__field(int, break_cnt_1min)
		__field(int, ui_online)
		__field(int, first_tx_manu_id)
		__field(int, first_vendor_id)
		__field(int, first_product_id)
		__field(int, fastchg_break)
		__string(wls_general_info, stat->wls_general_info ? stat->wls_general_info : "")
	),
	TP_fast_assign(
		OPLUS_CHG_ASSIGN_STR(type_reason, type_reason);
		OPLUS_CHG_ASSIGN_STR(flag_reason, flag_reason);
		__entry->chg_session_id = chg_session_id;
		__entry->event_ts_ms = event_ts_ms;
		OPLUS_CHG_ASSIGN_STR(first_adapter_t,
				     stat->first_adapter_t ? stat->first_adapter_t : "");
		__entry->delta_time_ms = stat->delta_time_ms;
		__entry->break_cnt_total = stat->break_cnt_total;
		__entry->break_cnt_1min = stat->break_cnt_1min;
		__entry->ui_online = stat->ui_online;
		__entry->first_tx_manu_id = stat->first_tx_manu_id;
		__entry->first_vendor_id = stat->first_vendor_id;
		__entry->first_product_id = stat->first_product_id;
		__entry->fastchg_break = stat->fastchg_break;
		OPLUS_CHG_ASSIGN_STR(wls_general_info,
				     stat->wls_general_info ? stat->wls_general_info : "");
	),
	TP_printk("type_reason:%s flag_reason:%s chg_session_id:%lld event_ts_ms:%lld first_adapter_t:%s delta_time_ms:%llu break_cnt_total:%d break_cnt_1min:%d ui_online:%d first_tx_manu_id:0x%x first_vendor_id:0x%x first_product_id:0x%x fastchg_break:%d wls_general_info:%s",
		__get_str(type_reason), __get_str(flag_reason),
		(long long)__entry->chg_session_id,
		(long long)__entry->event_ts_ms,
		__get_str(first_adapter_t), __entry->delta_time_ms,
		__entry->break_cnt_total,
		__entry->break_cnt_1min, __entry->ui_online,
		__entry->first_tx_manu_id, __entry->first_vendor_id,
		__entry->first_product_id, __entry->fastchg_break,
		__get_str(wls_general_info))
);

TRACE_EVENT(chg_wls_powerbank_stat,
	TP_PROTO(const char *type_reason, const char *flag_reason,
		 s64 chg_session_id, s64 event_ts_ms,
		 const struct chg_wls_powerbank_stat_info *stat),
	TP_ARGS(type_reason, flag_reason, chg_session_id, event_ts_ms, stat),
	TP_STRUCT__entry(
		__string(type_reason, type_reason)
		__string(flag_reason, flag_reason)
		__field(s64, chg_session_id)
		__field(s64, event_ts_ms)
		__string(product_name, stat->product_name ? stat->product_name : "")
		__string(dock_brand, stat->dock_brand ? stat->dock_brand : "")
		__field(int, dock_soh)
		__field(int, cycle_count)
		__field(int, temp_c)
		__field(int, temp_level)
		__field(int, soc)
		__field(int, first_recv_mask)
		__field(int, dock_id)
	),
	TP_fast_assign(
		OPLUS_CHG_ASSIGN_STR(type_reason, type_reason);
		OPLUS_CHG_ASSIGN_STR(flag_reason, flag_reason);
		__entry->chg_session_id = chg_session_id;
		__entry->event_ts_ms = event_ts_ms;
		OPLUS_CHG_ASSIGN_STR(product_name,
				     stat->product_name ? stat->product_name : "");
		OPLUS_CHG_ASSIGN_STR(dock_brand,
				     stat->dock_brand ? stat->dock_brand : "");
		__entry->dock_soh = stat->dock_soh;
		__entry->cycle_count = stat->cycle_count;
		__entry->temp_c = stat->temp_c;
		__entry->temp_level = stat->temp_level;
		__entry->soc = stat->soc;
		__entry->first_recv_mask = stat->first_recv_mask;
		__entry->dock_id = stat->dock_id;
	),
	TP_printk("type_reason:%s flag_reason:%s chg_session_id:%lld event_ts_ms:%lld product_name:%s dock_brand:%s dock_soh:%d cycle_count:%d temp_c:%d temp_level:%d soc:%d first_recv_mask:0x%x dock_id:0x%x",
		__get_str(type_reason), __get_str(flag_reason),
		(long long)__entry->chg_session_id,
		(long long)__entry->event_ts_ms,
		__get_str(product_name), __get_str(dock_brand),
		__entry->dock_soh, __entry->cycle_count,
		__entry->temp_c, __entry->temp_level, __entry->soc,
		__entry->first_recv_mask, __entry->dock_id)
);

TRACE_EVENT(chg_plugout_stat,
	TP_PROTO(const char *type_reason, const char *flag_reason,
		 s64 chg_session_id, s64 event_ts_ms,
		 const struct chg_plugout_stat_info *stat),
	TP_ARGS(type_reason, flag_reason, chg_session_id, event_ts_ms, stat),
	TP_STRUCT__entry(
		__string(type_reason, type_reason)
		__string(flag_reason, flag_reason)
		__field(s64, chg_session_id)
		__field(s64, event_ts_ms)
		__string(chg_type, stat->chg_type ? stat->chg_type : "")
		__string(chg_flag, stat->chg_flag ? stat->chg_flag : "")
		__field(int, end_soc)
		__field(int, end_temp)
		__field(int, soc50_time)
		__field(int, max_temp)
		__field(int, batt_max_temp)
		__field(int, batt_max_vol)
		__field(int, batt_max_curr)
		__field(int, chg_max_vol)
		__field(int, ledon_time)
		__field(int, ledoff_time)
		__field(int, ledon_ave_speed)
		__field(int, ledoff_ave_speed)
		__field(int, chg_five_mins_cap)
		__field(int, chg_ten_mins_cap)
		__field(int, chg_twenty_mins_cap)
		__field(int, chg_thirty_mins_cap)
		__field(int, chg_average_speed)
		__string(full_reason, stat->full_reason)
		__field(int, chg_warm_once)
		__field(int, rechg_counts)
		__string(chg_abnormal, stat->chg_abnormal)
		__string(ledon_app, stat->ledon_app)
		__field(int, plugout_utc_t)
		__string(ffc_cv_status, stat->ffc_cv_status)
		__string(aging_ffc, stat->aging_ffc)
		__field(int, aging_ffc_t)
		__string(fcl, stat->fcl)
		__field(int, chg_cycle_status)
		__field(int, vbatt_ovp)
		__field(int, total_chg_time)
		__string(dual_chan_status, stat->dual_chan_status)
		__field(s64, nrr)
		__string(pps_adapter_max, stat->pps_adapter_max)
		__field(int, cpa_power)
		__field(int, adapter_power)
		__field(int, fcc_comp)
		__field(int, soh_comp)
		__string(v_dec, stat->v_dec)
		__field(int, chg_cap)
		__field(int, nochgtime_last)
		__string(device_name, stat->device_name)
		__string(cp_err_reason, stat->cp_err_reason)
		__string(ufcs_err, stat->ufcs_err)
		__string(h_tmp_vol_chg, stat->h_tmp_vol_chg)
		__field(int, start_vol)
		__field(int, start_cur)
		__field(int, boost_mode)
		__field(int, abnormal_boot_total_cnt)
		__string(other, stat->other)
	),
	TP_fast_assign(
		OPLUS_CHG_ASSIGN_STR(type_reason, type_reason);
		OPLUS_CHG_ASSIGN_STR(flag_reason, flag_reason);
		__entry->chg_session_id = chg_session_id;
		__entry->event_ts_ms = event_ts_ms;
		OPLUS_CHG_ASSIGN_STR(chg_type, stat->chg_type ? stat->chg_type : "");
		OPLUS_CHG_ASSIGN_STR(chg_flag, stat->chg_flag ? stat->chg_flag : "");
		__entry->end_soc = stat->end_soc;
		__entry->end_temp = stat->end_temp;
		__entry->soc50_time = stat->soc50_time;
		__entry->max_temp = stat->max_temp;
		__entry->batt_max_temp = stat->batt_max_temp;
		__entry->batt_max_vol = stat->batt_max_vol;
		__entry->batt_max_curr = stat->batt_max_curr;
		__entry->chg_max_vol = stat->chg_max_vol;
		__entry->ledon_time = stat->ledon_time;
		__entry->ledoff_time = stat->ledoff_time;
		__entry->ledon_ave_speed = stat->ledon_ave_speed;
		__entry->ledoff_ave_speed = stat->ledoff_ave_speed;
		__entry->chg_five_mins_cap = stat->chg_five_mins_cap;
		__entry->chg_ten_mins_cap = stat->chg_ten_mins_cap;
		__entry->chg_twenty_mins_cap = stat->chg_twenty_mins_cap;
		__entry->chg_thirty_mins_cap = stat->chg_thirty_mins_cap;
		__entry->chg_average_speed = stat->chg_average_speed;
		OPLUS_CHG_ASSIGN_STR(full_reason, stat->full_reason);
		__entry->chg_warm_once = stat->chg_warm_once;
		__entry->rechg_counts = stat->rechg_counts;
		OPLUS_CHG_ASSIGN_STR(chg_abnormal, stat->chg_abnormal);
		OPLUS_CHG_ASSIGN_STR(ledon_app, stat->ledon_app);
		__entry->plugout_utc_t = stat->plugout_utc_t;
		OPLUS_CHG_ASSIGN_STR(ffc_cv_status, stat->ffc_cv_status);
		OPLUS_CHG_ASSIGN_STR(aging_ffc, stat->aging_ffc);
		__entry->aging_ffc_t = stat->aging_ffc_t;
		OPLUS_CHG_ASSIGN_STR(fcl, stat->fcl);
		__entry->chg_cycle_status = stat->chg_cycle_status;
		__entry->vbatt_ovp = stat->vbatt_ovp;
		__entry->total_chg_time = stat->total_chg_time;
		OPLUS_CHG_ASSIGN_STR(dual_chan_status, stat->dual_chan_status);
		__entry->nrr = stat->nrr;
		OPLUS_CHG_ASSIGN_STR(pps_adapter_max, stat->pps_adapter_max);
		__entry->cpa_power = stat->cpa_power;
		__entry->adapter_power = stat->adapter_power;
		__entry->fcc_comp = stat->fcc_comp;
		__entry->soh_comp = stat->soh_comp;
		OPLUS_CHG_ASSIGN_STR(v_dec, stat->v_dec);
		__entry->chg_cap = stat->chg_cap;
		__entry->nochgtime_last = stat->nochgtime_last;
		OPLUS_CHG_ASSIGN_STR(device_name, stat->device_name);
		OPLUS_CHG_ASSIGN_STR(cp_err_reason, stat->cp_err_reason);
		OPLUS_CHG_ASSIGN_STR(ufcs_err, stat->ufcs_err);
		OPLUS_CHG_ASSIGN_STR(h_tmp_vol_chg, stat->h_tmp_vol_chg);
		__entry->start_vol = stat->start_vol;
		__entry->start_cur = stat->start_cur;
		__entry->boost_mode = stat->boost_mode;
		__entry->abnormal_boot_total_cnt = stat->abnormal_boot_total_cnt;
		OPLUS_CHG_ASSIGN_STR(other, stat->other);
	),
	TP_printk("type_reason:%s flag_reason:%s chg_session_id:%lld event_ts_ms:%lld chg_type:%s chg_flag:%s end_soc:%d end_temp:%d soc50_time:%d max_temp:%d batt_max_temp:%d batt_max_vol:%d batt_max_curr:%d chg_max_vol:%d ledon_time:%d ledoff_time:%d ledon_ave_speed:%d ledoff_ave_speed:%d chg_five_mins_cap:%d chg_ten_mins_cap:%d 20mins_cap:%d 30mins_cap:%d chg_average_speed:%d full_reason:%s chg_warm_once:%d rechg_counts:%d chg_abnormal:%s ledon_app:%s plugout_utc_t:%d ffc_cv_status:%s aging_ffc:%s aging_ffc_t:%d fcl:%s chg_cycle_status:%d vbatt_ovp:%d total_chg_time:%d dual_chan_status:%s nrr:%lld pps_adapter_max:%s cpa_power:%d adapter_power:%d fcc_comp:%d soh_comp:%d v_dec:%s chg_cap:%d nochgtime_last:%d device_name:%s cp_err_reason:%s ufcs_err:%s h_tmp_vol_chg:%s start_vol:%d start_cur:%d boost_mode:%d abnormal_boot_total_cnt:%d other:%s",
		__get_str(type_reason), __get_str(flag_reason),
		(long long)__entry->chg_session_id,
		(long long)__entry->event_ts_ms,
		__get_str(chg_type), __get_str(chg_flag),
		__entry->end_soc, __entry->end_temp, __entry->soc50_time,
		__entry->max_temp, __entry->batt_max_temp,
		__entry->batt_max_vol, __entry->batt_max_curr,
		__entry->chg_max_vol, __entry->ledon_time,
		__entry->ledoff_time, __entry->ledon_ave_speed,
		__entry->ledoff_ave_speed, __entry->chg_five_mins_cap,
		__entry->chg_ten_mins_cap, __entry->chg_twenty_mins_cap,
		__entry->chg_thirty_mins_cap, __entry->chg_average_speed,
		__get_str(full_reason), __entry->chg_warm_once,
		__entry->rechg_counts, __get_str(chg_abnormal),
		__get_str(ledon_app), __entry->plugout_utc_t,
		__get_str(ffc_cv_status), __get_str(aging_ffc),
		__entry->aging_ffc_t, __get_str(fcl),
		__entry->chg_cycle_status, __entry->vbatt_ovp,
		__entry->total_chg_time,
		__get_str(dual_chan_status), (long long)__entry->nrr,
		__get_str(pps_adapter_max), __entry->cpa_power,
		__entry->adapter_power, __entry->fcc_comp,
		__entry->soh_comp, __get_str(v_dec), __entry->chg_cap,
		__entry->nochgtime_last, __get_str(device_name),
		__get_str(cp_err_reason), __get_str(ufcs_err),
		__get_str(h_tmp_vol_chg), __entry->start_vol,
		__entry->start_cur, __entry->boost_mode,
		__entry->abnormal_boot_total_cnt, __get_str(other))
);

TRACE_EVENT(chg_parallelchg_foldmode_stat,
	TP_PROTO(const char *type_reason, const char *flag_reason,
		 s64 chg_session_id, s64 event_ts_ms,
		 const struct chg_parallelchg_foldmode_stat_info *stat),
	TP_ARGS(type_reason, flag_reason, chg_session_id, event_ts_ms, stat),
	TP_STRUCT__entry(
		__string(type_reason, type_reason)
		__string(flag_reason, flag_reason)
		__field(s64, chg_session_id)
		__field(s64, event_ts_ms)
		__string(battery_type, stat->battery_type ? stat->battery_type : "")
		__string(parachgfold_mode, stat->parachgfold_mode ? stat->parachgfold_mode : "")
		__field(int, parafoldchg_elapsedsec)
		__field(int, paraunfoldchg_elapsedsec)
		__string(other, stat->other ? stat->other : "")
	),
	TP_fast_assign(
		OPLUS_CHG_ASSIGN_STR(type_reason, type_reason);
		OPLUS_CHG_ASSIGN_STR(flag_reason, flag_reason);
		__entry->chg_session_id = chg_session_id;
		__entry->event_ts_ms = event_ts_ms;
		OPLUS_CHG_ASSIGN_STR(battery_type,
				     stat->battery_type ? stat->battery_type : "");
		OPLUS_CHG_ASSIGN_STR(parachgfold_mode,
				     stat->parachgfold_mode ? stat->parachgfold_mode : "");
		__entry->parafoldchg_elapsedsec = stat->parafoldchg_elapsedsec;
		__entry->paraunfoldchg_elapsedsec = stat->paraunfoldchg_elapsedsec;
		OPLUS_CHG_ASSIGN_STR(other, stat->other ? stat->other : "");
	),
	TP_printk("type_reason:%s flag_reason:%s chg_session_id:%lld event_ts_ms:%lld battery_type:%s parachgfold_mode:%s parafoldchg_elapsedsec:%d paraunfoldchg_elapsedsec:%d other:%s",
		__get_str(type_reason), __get_str(flag_reason),
		(long long)__entry->chg_session_id,
		(long long)__entry->event_ts_ms,
		__get_str(battery_type), __get_str(parachgfold_mode),
		__entry->parafoldchg_elapsedsec, __entry->paraunfoldchg_elapsedsec,
		__get_str(other))
);

TRACE_EVENT(chg_uisoh_stat,
	TP_PROTO(const char *type_reason, const char *flag_reason,
		 s64 chg_session_id, s64 event_ts_ms,
		 const struct chg_uisoh_stat_info *stat),
	TP_ARGS(type_reason, flag_reason, chg_session_id, event_ts_ms, stat),
	TP_STRUCT__entry(
		__string(type_reason, type_reason)
		__string(flag_reason, flag_reason)
		__field(s64, chg_session_id)
		__field(s64, event_ts_ms)
		__string(battery_type, stat->battery_type ? stat->battery_type : "")
		__string(err_scene, stat->err_scene ? stat->err_scene : "")
		__string(curx_info, stat->curx_info ? stat->curx_info : "")
		__field(int, ori_fcc)
		__field(int, ori_soh)
		__field(int, design_capacity)
	),
	TP_fast_assign(
		OPLUS_CHG_ASSIGN_STR(type_reason, type_reason);
		OPLUS_CHG_ASSIGN_STR(flag_reason, flag_reason);
		__entry->chg_session_id = chg_session_id;
		__entry->event_ts_ms = event_ts_ms;
		OPLUS_CHG_ASSIGN_STR(battery_type,
				     stat->battery_type ? stat->battery_type : "");
		OPLUS_CHG_ASSIGN_STR(err_scene,
				     stat->err_scene ? stat->err_scene : "");
		OPLUS_CHG_ASSIGN_STR(curx_info,
				     stat->curx_info ? stat->curx_info : "");
		__entry->ori_fcc = stat->ori_fcc;
		__entry->ori_soh = stat->ori_soh;
		__entry->design_capacity = stat->design_capacity;
	),
	TP_printk("type_reason:%s flag_reason:%s chg_session_id:%lld event_ts_ms:%lld battery_type:%s err_scene:%s curx_info:%s ori_fcc:%d ori_soh:%d design_capacity:%d",
		__get_str(type_reason), __get_str(flag_reason),
		(long long)__entry->chg_session_id,
		(long long)__entry->event_ts_ms,
		__get_str(battery_type), __get_str(err_scene),
		__get_str(curx_info), __entry->ori_fcc,
		__entry->ori_soh, __entry->design_capacity)
);

TRACE_EVENT(chg_up_limit_stat,
	TP_PROTO(const char *type_reason, const char *flag_reason,
		 s64 chg_session_id, s64 event_ts_ms,
		 const struct chg_up_limit_stat_info *stat),
	TP_ARGS(type_reason, flag_reason, chg_session_id, event_ts_ms, stat),
	TP_STRUCT__entry(
		__string(type_reason, type_reason)
		__string(flag_reason, flag_reason)
		__field(s64, chg_session_id)
		__field(s64, event_ts_ms)
		__string(battery_type, stat->battery_type ? stat->battery_type : "")
		__string(err_scene, stat->err_scene ? stat->err_scene : "")
		__string(curx_info, stat->curx_info ? stat->curx_info : "")
	),
	TP_fast_assign(
		OPLUS_CHG_ASSIGN_STR(type_reason, type_reason);
		OPLUS_CHG_ASSIGN_STR(flag_reason, flag_reason);
		__entry->chg_session_id = chg_session_id;
		__entry->event_ts_ms = event_ts_ms;
		OPLUS_CHG_ASSIGN_STR(battery_type,
				     stat->battery_type ? stat->battery_type : "");
		OPLUS_CHG_ASSIGN_STR(err_scene,
				     stat->err_scene ? stat->err_scene : "");
		OPLUS_CHG_ASSIGN_STR(curx_info,
				     stat->curx_info ? stat->curx_info : "");
	),
	TP_printk("type_reason:%s flag_reason:%s chg_session_id:%lld event_ts_ms:%lld battery_type:%s err_scene:%s curx_info:%s",
		__get_str(type_reason), __get_str(flag_reason),
		(long long)__entry->chg_session_id,
		(long long)__entry->event_ts_ms,
		__get_str(battery_type), __get_str(err_scene),
		__get_str(curx_info))
);

TRACE_EVENT(chg_batt_damage_detect_stat,
	TP_PROTO(const char *type_reason, const char *flag_reason,
		 s64 chg_session_id, s64 event_ts_ms,
		 const struct chg_batt_damage_detect_stat_info *stat),
	TP_ARGS(type_reason, flag_reason, chg_session_id, event_ts_ms, stat),
	TP_STRUCT__entry(
		__string(type_reason, type_reason)
		__string(flag_reason, flag_reason)
		__field(s64, chg_session_id)
		__field(s64, event_ts_ms)
		__string(battery_type, stat->battery_type ? stat->battery_type : "")
		__string(err_scene, stat->err_scene ? stat->err_scene : "")
		__string(curx_info, stat->curx_info ? stat->curx_info : "")
	),
	TP_fast_assign(
		OPLUS_CHG_ASSIGN_STR(type_reason, type_reason);
		OPLUS_CHG_ASSIGN_STR(flag_reason, flag_reason);
		__entry->chg_session_id = chg_session_id;
		__entry->event_ts_ms = event_ts_ms;
		OPLUS_CHG_ASSIGN_STR(battery_type,
				     stat->battery_type ? stat->battery_type : "");
		OPLUS_CHG_ASSIGN_STR(err_scene,
				     stat->err_scene ? stat->err_scene : "");
		OPLUS_CHG_ASSIGN_STR(curx_info,
				     stat->curx_info ? stat->curx_info : "");
	),
	TP_printk("type_reason:%s flag_reason:%s chg_session_id:%lld event_ts_ms:%lld battery_type:%s err_scene:%s curx_info:%s",
		__get_str(type_reason), __get_str(flag_reason),
		(long long)__entry->chg_session_id,
		(long long)__entry->event_ts_ms,
		__get_str(battery_type), __get_str(err_scene),
		__get_str(curx_info))
);

TRACE_EVENT(chg_anti_expansion_stat,
	TP_PROTO(const char *type_reason, const char *flag_reason,
		 s64 chg_session_id, s64 event_ts_ms,
		 const struct chg_anti_expansion_stat_info *stat),
	TP_ARGS(type_reason, flag_reason, chg_session_id, event_ts_ms, stat),
	TP_STRUCT__entry(
		__string(type_reason, type_reason)
		__string(flag_reason, flag_reason)
		__field(s64, chg_session_id)
		__field(s64, event_ts_ms)
		__string(battery_type, stat->battery_type ? stat->battery_type : "")
		__string(err_scene, stat->err_scene ? stat->err_scene : "")
		__string(curx_info, stat->curx_info ? stat->curx_info : "")
	),
	TP_fast_assign(
		OPLUS_CHG_ASSIGN_STR(type_reason, type_reason);
		OPLUS_CHG_ASSIGN_STR(flag_reason, flag_reason);
		__entry->chg_session_id = chg_session_id;
		__entry->event_ts_ms = event_ts_ms;
		OPLUS_CHG_ASSIGN_STR(battery_type,
				     stat->battery_type ? stat->battery_type : "");
		OPLUS_CHG_ASSIGN_STR(err_scene,
				     stat->err_scene ? stat->err_scene : "");
		OPLUS_CHG_ASSIGN_STR(curx_info,
				     stat->curx_info ? stat->curx_info : "");
	),
	TP_printk("type_reason:%s flag_reason:%s chg_session_id:%lld event_ts_ms:%lld battery_type:%s err_scene:%s curx_info:%s",
		__get_str(type_reason), __get_str(flag_reason),
		(long long)__entry->chg_session_id,
		(long long)__entry->event_ts_ms,
		__get_str(battery_type), __get_str(err_scene),
		__get_str(curx_info))
);

TRACE_EVENT(chg_bcc_si_stat,
	TP_PROTO(const char *type_reason, const char *flag_reason,
		 s64 chg_session_id, s64 event_ts_ms,
		 const struct chg_bcc_si_stat_info *stat),
	TP_ARGS(type_reason, flag_reason, chg_session_id, event_ts_ms, stat),
	TP_STRUCT__entry(
		__string(type_reason, type_reason)
		__string(flag_reason, flag_reason)
		__field(s64, chg_session_id)
		__field(s64, event_ts_ms)
		__string(battery_type, stat->battery_type ? stat->battery_type : "")
		__string(bcc, stat->bcc ? stat->bcc : "")
		__string(bsl, stat->bsl ? stat->bsl : "")
		__string(bdc, stat->bdc ? stat->bdc : "")
		__string(err_reason, stat->err_reason ? stat->err_reason : "")
	),
	TP_fast_assign(
		OPLUS_CHG_ASSIGN_STR(type_reason, type_reason);
		OPLUS_CHG_ASSIGN_STR(flag_reason, flag_reason);
		__entry->chg_session_id = chg_session_id;
		__entry->event_ts_ms = event_ts_ms;
		OPLUS_CHG_ASSIGN_STR(battery_type,
				     stat->battery_type ? stat->battery_type : "");
		OPLUS_CHG_ASSIGN_STR(bcc, stat->bcc ? stat->bcc : "");
		OPLUS_CHG_ASSIGN_STR(bsl, stat->bsl ? stat->bsl : "");
		OPLUS_CHG_ASSIGN_STR(bdc, stat->bdc ? stat->bdc : "");
		OPLUS_CHG_ASSIGN_STR(err_reason,
				     stat->err_reason ? stat->err_reason : "");
	),
	TP_printk("type_reason:%s flag_reason:%s chg_session_id:%lld event_ts_ms:%lld battery_type:%s bcc:%s bsl:%s bdc:%s err_reason:%s",
		__get_str(type_reason), __get_str(flag_reason),
		(long long)__entry->chg_session_id,
		(long long)__entry->event_ts_ms,
		__get_str(battery_type), __get_str(bcc),
		__get_str(bsl), __get_str(bdc), __get_str(err_reason))
);

TRACE_EVENT(chg_eis_stat,
	TP_PROTO(const char *type_reason, const char *flag_reason,
		 s64 chg_session_id, s64 event_ts_ms,
		 const struct chg_eis_stat_info *stat),
	TP_ARGS(type_reason, flag_reason, chg_session_id, event_ts_ms, stat),
	TP_STRUCT__entry(
		__string(type_reason, type_reason)
		__string(flag_reason, flag_reason)
		__field(s64, chg_session_id)
		__field(s64, event_ts_ms)
		__string(battery_type, stat->battery_type ? stat->battery_type : "")
		__string(soc_tem, stat->soc_tem ? stat->soc_tem : "")
		__string(vol, stat->vol ? stat->vol : "")
		__string(cur, stat->cur ? stat->cur : "")
		__string(res, stat->res ? stat->res : "")
		__string(soh_cc, stat->soh_cc ? stat->soh_cc : "")
		__field(int, interval)
		__field(int, trigger)
		__field(int, soh_last)
	),
	TP_fast_assign(
		OPLUS_CHG_ASSIGN_STR(type_reason, type_reason);
		OPLUS_CHG_ASSIGN_STR(flag_reason, flag_reason);
		__entry->chg_session_id = chg_session_id;
		__entry->event_ts_ms = event_ts_ms;
		OPLUS_CHG_ASSIGN_STR(battery_type,
				     stat->battery_type ? stat->battery_type : "");
		OPLUS_CHG_ASSIGN_STR(soc_tem, stat->soc_tem ? stat->soc_tem : "");
		OPLUS_CHG_ASSIGN_STR(vol, stat->vol ? stat->vol : "");
		OPLUS_CHG_ASSIGN_STR(cur, stat->cur ? stat->cur : "");
		OPLUS_CHG_ASSIGN_STR(res, stat->res ? stat->res : "");
		OPLUS_CHG_ASSIGN_STR(soh_cc, stat->soh_cc ? stat->soh_cc : "");
		__entry->interval = stat->interval;
		__entry->trigger = stat->trigger;
		__entry->soh_last = stat->soh_last;
	),
	TP_printk("type_reason:%s flag_reason:%s chg_session_id:%lld event_ts_ms:%lld battery_type:%s soc_tem:%s vol:%s cur:%s res:%s soh_cc:%s interval:%d trigger:%d soh_last:%d",
		__get_str(type_reason), __get_str(flag_reason),
		(long long)__entry->chg_session_id,
		(long long)__entry->event_ts_ms,
		__get_str(battery_type), __get_str(soc_tem),
		__get_str(vol), __get_str(cur), __get_str(res),
		__get_str(soh_cc), __entry->interval,
		__entry->trigger, __entry->soh_last)
);

TRACE_EVENT(chg_endurance_stat,
	TP_PROTO(const char *type_reason, const char *flag_reason,
		 s64 chg_session_id, s64 event_ts_ms,
		 const struct chg_endurance_stat_info *stat),
	TP_ARGS(type_reason, flag_reason, chg_session_id, event_ts_ms, stat),
	TP_STRUCT__entry(
		__string(type_reason, type_reason)
		__string(flag_reason, flag_reason)
		__field(s64, chg_session_id)
		__field(s64, event_ts_ms)
		__string(battery_type, stat->battery_type ? stat->battery_type : "")
		__field(int, start_soc)
		__field(int, end_soc)
		__field(int, start_uisoc)
		__field(int, end_uisoc)
		__field(int, start_vol_max)
		__field(int, end_vol_max)
		__field(int, start_vol_min)
		__field(int, end_vol_min)
		__field(int, start_batt_temp)
		__field(int, end_batt_temp)
		__field(int, start_batt_rm)
		__field(int, end_batt_rm)
		__field(int, start_batt_fcc)
		__field(int, end_batt_fcc)
		__field(int, duration_time)
		__field(int, count)
		__string(exit_reason, stat->exit_reason ? stat->exit_reason : "")
		__string(main_reg_info, stat->main_reg_info ? stat->main_reg_info : "")
	),
	TP_fast_assign(
		OPLUS_CHG_ASSIGN_STR(type_reason, type_reason);
		OPLUS_CHG_ASSIGN_STR(flag_reason, flag_reason);
		__entry->chg_session_id = chg_session_id;
		__entry->event_ts_ms = event_ts_ms;
		OPLUS_CHG_ASSIGN_STR(battery_type,
				     stat->battery_type ? stat->battery_type : "");
		__entry->start_soc = stat->start_soc;
		__entry->end_soc = stat->end_soc;
		__entry->start_uisoc = stat->start_uisoc;
		__entry->end_uisoc = stat->end_uisoc;
		__entry->start_vol_max = stat->start_vol_max;
		__entry->end_vol_max = stat->end_vol_max;
		__entry->start_vol_min = stat->start_vol_min;
		__entry->end_vol_min = stat->end_vol_min;
		__entry->start_batt_temp = stat->start_batt_temp;
		__entry->end_batt_temp = stat->end_batt_temp;
		__entry->start_batt_rm = stat->start_batt_rm;
		__entry->end_batt_rm = stat->end_batt_rm;
		__entry->start_batt_fcc = stat->start_batt_fcc;
		__entry->end_batt_fcc = stat->end_batt_fcc;
		__entry->duration_time = stat->duration_time;
		__entry->count = stat->count;
		OPLUS_CHG_ASSIGN_STR(exit_reason,
				     stat->exit_reason ? stat->exit_reason : "");
		OPLUS_CHG_ASSIGN_STR(main_reg_info,
				     stat->main_reg_info ? stat->main_reg_info : "");
	),
	TP_printk("type_reason:%s flag_reason:%s chg_session_id:%lld event_ts_ms:%lld battery_type:%s start_soc:%d end_soc:%d start_uisoc:%d end_uisoc:%d start_vol_max:%d end_vol_max:%d start_vol_min:%d end_vol_min:%d start_batt_temp:%d end_batt_temp:%d start_batt_rm:%d end_batt_rm:%d start_batt_fcc:%d end_batt_fcc:%d duration_time:%d count:%d exit_reason:%s main_reg_info:%s",
		__get_str(type_reason), __get_str(flag_reason),
		(long long)__entry->chg_session_id,
		(long long)__entry->event_ts_ms,
		__get_str(battery_type), __entry->start_soc, __entry->end_soc,
		__entry->start_uisoc, __entry->end_uisoc,
		__entry->start_vol_max, __entry->end_vol_max,
		__entry->start_vol_min, __entry->end_vol_min,
		__entry->start_batt_temp, __entry->end_batt_temp,
		__entry->start_batt_rm, __entry->end_batt_rm,
		__entry->start_batt_fcc, __entry->end_batt_fcc,
		__entry->duration_time, __entry->count,
		__get_str(exit_reason), __get_str(main_reg_info))
);

TRACE_EVENT(chg_rechg_soc_stat,
	TP_PROTO(const char *type_reason, const char *flag_reason,
		 s64 chg_session_id, s64 event_ts_ms,
		 const struct chg_rechg_soc_stat_info *stat),
	TP_ARGS(type_reason, flag_reason, chg_session_id, event_ts_ms, stat),
	TP_STRUCT__entry(
		__string(type_reason, type_reason)
		__string(flag_reason, flag_reason)
		__field(s64, chg_session_id)
		__field(s64, event_ts_ms)
		__string(battery_type, stat->battery_type ? stat->battery_type : "")
		__field(int, rechging)
		__field(int, rechg_soc_en)
		__field(int, rechg_soc_thld)
		__field(int, uisoc)
		__field(int, soc)
		__field(int, vbatt_max)
		__field(int, charge_status)
	),
	TP_fast_assign(
		OPLUS_CHG_ASSIGN_STR(type_reason, type_reason);
		OPLUS_CHG_ASSIGN_STR(flag_reason, flag_reason);
		__entry->chg_session_id = chg_session_id;
		__entry->event_ts_ms = event_ts_ms;
		OPLUS_CHG_ASSIGN_STR(battery_type,
				     stat->battery_type ? stat->battery_type : "");
		__entry->rechging = stat->rechging;
		__entry->rechg_soc_en = stat->rechg_soc_en;
		__entry->rechg_soc_thld = stat->rechg_soc_thld;
		__entry->uisoc = stat->uisoc;
		__entry->soc = stat->soc;
		__entry->vbatt_max = stat->vbatt_max;
		__entry->charge_status = stat->charge_status;
	),
	TP_printk("type_reason:%s flag_reason:%s chg_session_id:%lld event_ts_ms:%lld battery_type:%s rechging:%d rechg_soc_en:%d rechg_soc_thld:%d uisoc:%d soc:%d vbatt_max:%d charge_status:%d",
		__get_str(type_reason), __get_str(flag_reason),
		(long long)__entry->chg_session_id,
		(long long)__entry->event_ts_ms,
		__get_str(battery_type), __entry->rechging,
		__entry->rechg_soc_en, __entry->rechg_soc_thld,
		__entry->uisoc, __entry->soc, __entry->vbatt_max,
		__entry->charge_status)
);

TRACE_EVENT(chg_uisoc_keep_1_t_stat,
	TP_PROTO(const char *type_reason, const char *flag_reason,
		 s64 chg_session_id, s64 event_ts_ms,
		 const struct chg_uisoc_keep_1_t_stat_info *stat),
	TP_ARGS(type_reason, flag_reason, chg_session_id, event_ts_ms, stat),
	TP_STRUCT__entry(
		__string(type_reason, type_reason)
		__string(flag_reason, flag_reason)
		__field(s64, chg_session_id)
		__field(s64, event_ts_ms)
		__string(battery_type, stat->battery_type ? stat->battery_type : "")
		__field(int, uisoc_keep_1_t)
		__field(int, pre_vbatt_max)
		__field(int, pre_vbatt_min)
		__field(int, curr_vbatt_max)
		__field(int, curr_vbatt_min)
		__field(int, soc)
		__field(int, smooth_soc)
		__field(int, uisoc)
		__field(int, start_batt_rm)
		__field(int, curr_batt_rm)
		__field(int, batt_curr)
	),
	TP_fast_assign(
		OPLUS_CHG_ASSIGN_STR(type_reason, type_reason);
		OPLUS_CHG_ASSIGN_STR(flag_reason, flag_reason);
		__entry->chg_session_id = chg_session_id;
		__entry->event_ts_ms = event_ts_ms;
		OPLUS_CHG_ASSIGN_STR(battery_type,
				     stat->battery_type ? stat->battery_type : "");
		__entry->uisoc_keep_1_t = stat->uisoc_keep_1_t;
		__entry->pre_vbatt_max = stat->pre_vbatt_max;
		__entry->pre_vbatt_min = stat->pre_vbatt_min;
		__entry->curr_vbatt_max = stat->curr_vbatt_max;
		__entry->curr_vbatt_min = stat->curr_vbatt_min;
		__entry->soc = stat->soc;
		__entry->smooth_soc = stat->smooth_soc;
		__entry->uisoc = stat->uisoc;
		__entry->start_batt_rm = stat->start_batt_rm;
		__entry->curr_batt_rm = stat->curr_batt_rm;
		__entry->batt_curr = stat->batt_curr;
	),
	TP_printk("type_reason:%s flag_reason:%s chg_session_id:%lld event_ts_ms:%lld battery_type:%s uisoc_keep_1_t:%d pre_vbatt_max:%d pre_vbatt_min:%d curr_vbatt_max:%d curr_vbatt_min:%d soc:%d smooth_soc:%d uisoc:%d start_batt_rm:%d curr_batt_rm:%d batt_curr:%d",
		__get_str(type_reason), __get_str(flag_reason),
		(long long)__entry->chg_session_id,
		(long long)__entry->event_ts_ms,
		__get_str(battery_type), __entry->uisoc_keep_1_t,
		__entry->pre_vbatt_max, __entry->pre_vbatt_min,
		__entry->curr_vbatt_max, __entry->curr_vbatt_min,
		__entry->soc, __entry->smooth_soc, __entry->uisoc,
		__entry->start_batt_rm, __entry->curr_batt_rm,
		__entry->batt_curr)
);

TRACE_EVENT(chg_ufcs_powerbank_stat,
	TP_PROTO(const char *type_reason, const char *flag_reason,
		 s64 chg_session_id, s64 event_ts_ms,
		 const struct chg_ufcs_powerbank_stat_info *stat),
	TP_ARGS(type_reason, flag_reason, chg_session_id, event_ts_ms, stat),
	TP_STRUCT__entry(
		__string(type_reason, type_reason)
		__string(flag_reason, flag_reason)
		__field(s64, chg_session_id)
		__field(s64, event_ts_ms)
		__string(pb_product_model, stat->pb_product_model ? stat->pb_product_model : "")
		__string(pb_sn, stat->pb_sn ? stat->pb_sn : "")
		__field(int, pb_soh)
		__string(pb_temp_status, stat->pb_temp_status ? stat->pb_temp_status : "")
		__field(int, pb_abnormal_count)
		__string(pb_msg_fetch_status, stat->pb_msg_fetch_status ? stat->pb_msg_fetch_status : "")
	),
	TP_fast_assign(
		OPLUS_CHG_ASSIGN_STR(type_reason, type_reason);
		OPLUS_CHG_ASSIGN_STR(flag_reason, flag_reason);
		__entry->chg_session_id = chg_session_id;
		__entry->event_ts_ms = event_ts_ms;
		OPLUS_CHG_ASSIGN_STR(pb_product_model,
				     stat->pb_product_model ? stat->pb_product_model : "");
		OPLUS_CHG_ASSIGN_STR(pb_sn, stat->pb_sn ? stat->pb_sn : "");
		__entry->pb_soh = stat->pb_soh;
		OPLUS_CHG_ASSIGN_STR(pb_temp_status,
				     stat->pb_temp_status ? stat->pb_temp_status : "");
		__entry->pb_abnormal_count = stat->pb_abnormal_count;
		OPLUS_CHG_ASSIGN_STR(pb_msg_fetch_status,
				     stat->pb_msg_fetch_status ? stat->pb_msg_fetch_status : "");
	),
	TP_printk("type_reason:%s flag_reason:%s chg_session_id:%lld event_ts_ms:%lld pb_product_model:%s pb_sn:%s pb_soh:%d pb_temp_status:%s pb_abnormal_count:%d pb_msg_fetch_status:%s",
		__get_str(type_reason), __get_str(flag_reason),
		(long long)__entry->chg_session_id,
		(long long)__entry->event_ts_ms,
		__get_str(pb_product_model),
		__get_str(pb_sn), __entry->pb_soh, __get_str(pb_temp_status),
		__entry->pb_abnormal_count, __get_str(pb_msg_fetch_status))
);

TRACE_EVENT(chg_usbtemp_stat,
	TP_PROTO(const char *type_reason, const char *flag_reason,
		 s64 chg_session_id, s64 event_ts_ms,
		 const struct chg_usbtemp_stat_info *stat),
	TP_ARGS(type_reason, flag_reason, chg_session_id, event_ts_ms, stat),
	TP_STRUCT__entry(
		__string(type_reason, type_reason)
		__string(flag_reason, flag_reason)
		__field(s64, chg_session_id)
		__field(s64, event_ts_ms)
		__string(battery_type, stat->battery_type ? stat->battery_type : "")
		__string(reason, stat->reason ? stat->reason : "")
		__field(int, batt_temp)
		__field(int, usb_temp_l)
		__field(int, usb_temp_r)
		__field(int, last_usb_temp_l)
		__field(int, last_usb_temp_r)
		__field(int, batt_current)
		__string(pps_adapter_max, stat->pps_adapter_max ? stat->pps_adapter_max : "")
		__field(int, cpa_power)
		__field(int, adapter_power)
	),
	TP_fast_assign(
		OPLUS_CHG_ASSIGN_STR(type_reason, type_reason);
		OPLUS_CHG_ASSIGN_STR(flag_reason, flag_reason);
		__entry->chg_session_id = chg_session_id;
		__entry->event_ts_ms = event_ts_ms;
		OPLUS_CHG_ASSIGN_STR(battery_type,
				     stat->battery_type ? stat->battery_type : "");
		OPLUS_CHG_ASSIGN_STR(reason, stat->reason ? stat->reason : "");
		__entry->batt_temp = stat->batt_temp;
		__entry->usb_temp_l = stat->usb_temp_l;
		__entry->usb_temp_r = stat->usb_temp_r;
		__entry->last_usb_temp_l = stat->last_usb_temp_l;
		__entry->last_usb_temp_r = stat->last_usb_temp_r;
		__entry->batt_current = stat->batt_current;
		OPLUS_CHG_ASSIGN_STR(pps_adapter_max,
				     stat->pps_adapter_max ? stat->pps_adapter_max : "");
		__entry->cpa_power = stat->cpa_power;
		__entry->adapter_power = stat->adapter_power;
	),
	TP_printk("type_reason:%s flag_reason:%s chg_session_id:%lld event_ts_ms:%lld battery_type:%s reason:%s batt_temp:%d usb_temp_l:%d usb_temp_r:%d last_usb_temp_l:%d last_usb_temp_r:%d batt_current:%d pps_adapter_max:%s cpa_power:%d adapter_power:%d",
		__get_str(type_reason), __get_str(flag_reason),
		(long long)__entry->chg_session_id,
		(long long)__entry->event_ts_ms,
		__get_str(battery_type), __get_str(reason),
		__entry->batt_temp, __entry->usb_temp_l, __entry->usb_temp_r,
		__entry->last_usb_temp_l, __entry->last_usb_temp_r,
		__entry->batt_current, __get_str(pps_adapter_max),
		__entry->cpa_power, __entry->adapter_power)
);

TRACE_EVENT(chg_lpd_stat,
	TP_PROTO(const char *type_reason, const char *flag_reason,
		 s64 chg_session_id, s64 event_ts_ms,
		 const struct chg_lpd_stat_info *stat),
	TP_ARGS(type_reason, flag_reason, chg_session_id, event_ts_ms, stat),
	TP_STRUCT__entry(
		__string(type_reason, type_reason)
		__string(flag_reason, flag_reason)
		__field(s64, chg_session_id)
		__field(s64, event_ts_ms)
		__string(battery_type, stat->battery_type ? stat->battery_type : "")
		__string(lpd_status, stat->lpd_status ? stat->lpd_status : "")
		__string(lpd_info, stat->lpd_info ? stat->lpd_info : "")
		__string(lpd_d_info, stat->lpd_d_info ? stat->lpd_d_info : "")
	),
	TP_fast_assign(
		OPLUS_CHG_ASSIGN_STR(type_reason, type_reason);
		OPLUS_CHG_ASSIGN_STR(flag_reason, flag_reason);
		__entry->chg_session_id = chg_session_id;
		__entry->event_ts_ms = event_ts_ms;
		OPLUS_CHG_ASSIGN_STR(battery_type,
				     stat->battery_type ? stat->battery_type : "");
		OPLUS_CHG_ASSIGN_STR(lpd_status,
				     stat->lpd_status ? stat->lpd_status : "");
		OPLUS_CHG_ASSIGN_STR(lpd_info,
				     stat->lpd_info ? stat->lpd_info : "");
		OPLUS_CHG_ASSIGN_STR(lpd_d_info,
				     stat->lpd_d_info ? stat->lpd_d_info : "");
	),
	TP_printk("type_reason:%s flag_reason:%s chg_session_id:%lld event_ts_ms:%lld battery_type:%s lpd_status:%s lpd_info:%s lpd_d_info:%s",
		__get_str(type_reason), __get_str(flag_reason),
		(long long)__entry->chg_session_id,
		(long long)__entry->event_ts_ms,
		__get_str(battery_type), __get_str(lpd_status),
		__get_str(lpd_info), __get_str(lpd_d_info))
);

TRACE_EVENT(chg_pre_chg_batt_r_stat,
	TP_PROTO(const char *type_reason, const char *flag_reason,
		 s64 chg_session_id, s64 event_ts_ms,
		 const struct chg_pre_chg_batt_r_stat_info *stat),
	TP_ARGS(type_reason, flag_reason, chg_session_id, event_ts_ms, stat),
	TP_STRUCT__entry(
		__string(type_reason, type_reason)
		__string(flag_reason, flag_reason)
		__field(s64, chg_session_id)
		__field(s64, event_ts_ms)
		__string(battery_type, stat->battery_type ? stat->battery_type : "")
		__string(r_data, stat->r_data ? stat->r_data : "")
	),
	TP_fast_assign(
		OPLUS_CHG_ASSIGN_STR(type_reason, type_reason);
		OPLUS_CHG_ASSIGN_STR(flag_reason, flag_reason);
		__entry->chg_session_id = chg_session_id;
		__entry->event_ts_ms = event_ts_ms;
		OPLUS_CHG_ASSIGN_STR(battery_type,
				     stat->battery_type ? stat->battery_type : "");
		OPLUS_CHG_ASSIGN_STR(r_data,
				     stat->r_data ? stat->r_data : "");
	),
	TP_printk("type_reason:%s flag_reason:%s chg_session_id:%lld event_ts_ms:%lld battery_type:%s r_data:%s",
		__get_str(type_reason), __get_str(flag_reason),
		(long long)__entry->chg_session_id,
		(long long)__entry->event_ts_ms,
		__get_str(battery_type), __get_str(r_data))
);

TRACE_EVENT(chg_cycle_info_stat,
	TP_PROTO(const char *type_reason, const char *flag_reason,
		 s64 chg_session_id, s64 event_ts_ms,
		 const struct chg_cycle_info_stat_info *stat),
	TP_ARGS(type_reason, flag_reason, chg_session_id, event_ts_ms, stat),
	TP_STRUCT__entry(
		__string(type_reason, type_reason)
		__string(flag_reason, flag_reason)
		__field(s64, chg_session_id)
		__field(s64, event_ts_ms)
		__string(battery_type, stat->battery_type ? stat->battery_type : "")
		__string(chg_cycle, stat->chg_cycle ? stat->chg_cycle : "")
		__field(int, status)
	),
	TP_fast_assign(
		OPLUS_CHG_ASSIGN_STR(type_reason, type_reason);
		OPLUS_CHG_ASSIGN_STR(flag_reason, flag_reason);
		__entry->chg_session_id = chg_session_id;
		__entry->event_ts_ms = event_ts_ms;
		OPLUS_CHG_ASSIGN_STR(battery_type,
				     stat->battery_type ? stat->battery_type : "");
		OPLUS_CHG_ASSIGN_STR(chg_cycle,
				     stat->chg_cycle ? stat->chg_cycle : "");
		__entry->status = stat->status;
	),
	TP_printk("type_reason:%s flag_reason:%s chg_session_id:%lld event_ts_ms:%lld battery_type:%s chg_cycle:%s status:%d",
		__get_str(type_reason), __get_str(flag_reason),
		(long long)__entry->chg_session_id,
		(long long)__entry->event_ts_ms,
		__get_str(battery_type), __get_str(chg_cycle),
		__entry->status)
);

TRACE_EVENT(chg_low_batt_monitor_stat,
	TP_PROTO(const char *type_reason, const char *flag_reason,
		 s64 chg_session_id, s64 event_ts_ms,
		 const struct chg_low_batt_monitor_stat_info *stat),
	TP_ARGS(type_reason, flag_reason, chg_session_id, event_ts_ms, stat),
	TP_STRUCT__entry(
		__string(type_reason, type_reason)
		__string(flag_reason, flag_reason)
		__field(s64, chg_session_id)
		__field(s64, event_ts_ms)
		__string(battery_type, stat->battery_type ? stat->battery_type : "")
		__string(device_id, stat->device_id ? stat->device_id : "")
		__string(err_scene, stat->err_scene ? stat->err_scene : "")
		__field(int, batt_temp)
		__field(int, vbat_mv)
		__field(int, batt_soc)
		__field(int, ui_soc)
		__field(int, ibat_ma)
	),
	TP_fast_assign(
		OPLUS_CHG_ASSIGN_STR(type_reason, type_reason);
		OPLUS_CHG_ASSIGN_STR(flag_reason, flag_reason);
		__entry->chg_session_id = chg_session_id;
		__entry->event_ts_ms = event_ts_ms;
		OPLUS_CHG_ASSIGN_STR(battery_type,
				     stat->battery_type ? stat->battery_type : "");
		OPLUS_CHG_ASSIGN_STR(device_id,
				     stat->device_id ? stat->device_id : "");
		OPLUS_CHG_ASSIGN_STR(err_scene,
				     stat->err_scene ? stat->err_scene : "");
		__entry->batt_temp = stat->batt_temp;
		__entry->vbat_mv = stat->vbat_mv;
		__entry->batt_soc = stat->batt_soc;
		__entry->ui_soc = stat->ui_soc;
		__entry->ibat_ma = stat->ibat_ma;
	),
	TP_printk("type_reason:%s flag_reason:%s chg_session_id:%lld event_ts_ms:%lld battery_type:%s device_id:%s err_scene:%s batt_temp:%d vbat_mv:%d batt_soc:%d ui_soc:%d ibat_ma:%d",
		__get_str(type_reason), __get_str(flag_reason),
		(long long)__entry->chg_session_id,
		(long long)__entry->event_ts_ms,
		__get_str(battery_type), __get_str(device_id), __get_str(err_scene),
		__entry->batt_temp, __entry->vbat_mv, __entry->batt_soc,
		__entry->ui_soc, __entry->ibat_ma)
);

TRACE_EVENT(chg_gauge_info_stat,
	TP_PROTO(const char *type_reason, const char *flag_reason,
		 s64 chg_session_id, s64 event_ts_ms,
		 const struct chg_gauge_info_stat_info *stat),
	TP_ARGS(type_reason, flag_reason, chg_session_id, event_ts_ms, stat),
	TP_STRUCT__entry(
		__string(type_reason, type_reason)
		__string(flag_reason, flag_reason)
		__field(s64, chg_session_id)
		__field(s64, event_ts_ms)
		__string(battery_type, stat->battery_type ? stat->battery_type : "")
		__string(device_id, stat->device_id ? stat->device_id : "")
		__string(err_scene, stat->err_scene ? stat->err_scene : "")
		__string(err_reason, stat->err_reason ? stat->err_reason : "")
		__string(calib_t, stat->calib_t ? stat->calib_t : "")
		__field(int, delta_time)
		__string(reg_info, stat->reg_info ? stat->reg_info : "")
	),
	TP_fast_assign(
		OPLUS_CHG_ASSIGN_STR(type_reason, type_reason);
		OPLUS_CHG_ASSIGN_STR(flag_reason, flag_reason);
		__entry->chg_session_id = chg_session_id;
		__entry->event_ts_ms = event_ts_ms;
		OPLUS_CHG_ASSIGN_STR(battery_type,
				     stat->battery_type ? stat->battery_type : "");
		OPLUS_CHG_ASSIGN_STR(device_id,
				     stat->device_id ? stat->device_id : "");
		OPLUS_CHG_ASSIGN_STR(err_scene,
				     stat->err_scene ? stat->err_scene : "");
		OPLUS_CHG_ASSIGN_STR(err_reason,
				     stat->err_reason ? stat->err_reason : "");
		OPLUS_CHG_ASSIGN_STR(calib_t,
				     stat->calib_t ? stat->calib_t : "");
		__entry->delta_time = stat->delta_time;
		OPLUS_CHG_ASSIGN_STR(reg_info,
				     stat->reg_info ? stat->reg_info : "");
	),
	TP_printk("type_reason:%s flag_reason:%s chg_session_id:%lld event_ts_ms:%lld battery_type:%s device_id:%s err_scene:%s err_reason:%s calib_t:%s delta_time:%d reg_info:%s",
		__get_str(type_reason), __get_str(flag_reason),
		(long long)__entry->chg_session_id,
		(long long)__entry->event_ts_ms,
		__get_str(battery_type), __get_str(device_id), __get_str(err_scene),
		__get_str(err_reason), __get_str(calib_t), __entry->delta_time,
		__get_str(reg_info))
);

TRACE_EVENT(chg_gauge_sili_application_stat,
	TP_PROTO(const char *type_reason, const char *flag_reason,
		 s64 chg_session_id, s64 event_ts_ms,
		 const struct chg_gauge_sili_application_stat_info *stat),
	TP_ARGS(type_reason, flag_reason, chg_session_id, event_ts_ms, stat),
	TP_STRUCT__entry(
		__string(type_reason, type_reason)
		__string(flag_reason, flag_reason)
		__field(s64, chg_session_id)
		__field(s64, event_ts_ms)
		__string(battery_type, stat->battery_type ? stat->battery_type : "")
		__string(device_id, stat->device_id ? stat->device_id : "")
		__string(err_scene, stat->err_scene ? stat->err_scene : "")
		__string(sys_term_volt, stat->sys_term_volt ? stat->sys_term_volt : "")
		__string(cc, stat->cc ? stat->cc : "")
		__string(reg_info, stat->reg_info ? stat->reg_info : "")
		__string(err_reason, stat->err_reason ? stat->err_reason : "")
		__string(batt_temp, stat->batt_temp ? stat->batt_temp : "")
		__string(cc_term_volt_ref, stat->cc_term_volt_ref ? stat->cc_term_volt_ref : "")
		__string(term_vol_maximum, stat->term_vol_maximum ? stat->term_vol_maximum : "")
	),
	TP_fast_assign(
		OPLUS_CHG_ASSIGN_STR(type_reason, type_reason);
		OPLUS_CHG_ASSIGN_STR(flag_reason, flag_reason);
		__entry->chg_session_id = chg_session_id;
		__entry->event_ts_ms = event_ts_ms;
		OPLUS_CHG_ASSIGN_STR(battery_type,
				     stat->battery_type ? stat->battery_type : "");
		OPLUS_CHG_ASSIGN_STR(device_id,
				     stat->device_id ? stat->device_id : "");
		OPLUS_CHG_ASSIGN_STR(err_scene,
				     stat->err_scene ? stat->err_scene : "");
		OPLUS_CHG_ASSIGN_STR(sys_term_volt,
				     stat->sys_term_volt ? stat->sys_term_volt : "");
		OPLUS_CHG_ASSIGN_STR(cc, stat->cc ? stat->cc : "");
		OPLUS_CHG_ASSIGN_STR(reg_info,
				     stat->reg_info ? stat->reg_info : "");
		OPLUS_CHG_ASSIGN_STR(err_reason,
				     stat->err_reason ? stat->err_reason : "");
		OPLUS_CHG_ASSIGN_STR(batt_temp,
				     stat->batt_temp ? stat->batt_temp : "");
		OPLUS_CHG_ASSIGN_STR(cc_term_volt_ref,
				     stat->cc_term_volt_ref ? stat->cc_term_volt_ref : "");
		OPLUS_CHG_ASSIGN_STR(term_vol_maximum,
				     stat->term_vol_maximum ? stat->term_vol_maximum : "");
	),
	TP_printk("type_reason:%s flag_reason:%s chg_session_id:%lld event_ts_ms:%lld battery_type:%s device_id:%s err_scene:%s sys_term_volt:%s cc:%s reg_info:%s err_reason:%s batt_temp:%s cc_term_volt_ref:%s term_vol_maximum:%s",
		__get_str(type_reason), __get_str(flag_reason),
		(long long)__entry->chg_session_id,
		(long long)__entry->event_ts_ms,
		__get_str(battery_type), __get_str(device_id), __get_str(err_scene),
		__get_str(sys_term_volt), __get_str(cc), __get_str(reg_info),
		__get_str(err_reason), __get_str(batt_temp),
		__get_str(cc_term_volt_ref), __get_str(term_vol_maximum))
);

TRACE_EVENT(chg_gauge_sili_monitor_stat,
	TP_PROTO(const char *type_reason, const char *flag_reason,
		 s64 chg_session_id, s64 event_ts_ms,
		 const struct chg_gauge_sili_monitor_stat_info *stat),
	TP_ARGS(type_reason, flag_reason, chg_session_id, event_ts_ms, stat),
	TP_STRUCT__entry(
		__string(type_reason, type_reason)
		__string(flag_reason, flag_reason)
		__field(s64, chg_session_id)
		__field(s64, event_ts_ms)
		__string(battery_type, stat->battery_type ? stat->battery_type : "")
		__string(device_id, stat->device_id ? stat->device_id : "")
		__string(err_scene, stat->err_scene ? stat->err_scene : "")
		__string(err_reason, stat->err_reason ? stat->err_reason : "")
		__string(batt_temp, stat->batt_temp ? stat->batt_temp : "")
		__string(cc_term_volt_ref, stat->cc_term_volt_ref ? stat->cc_term_volt_ref : "")
		__string(sys_term_volt, stat->sys_term_volt ? stat->sys_term_volt : "")
		__string(term_vol_maximum, stat->term_vol_maximum ? stat->term_vol_maximum : "")
	),
	TP_fast_assign(
		OPLUS_CHG_ASSIGN_STR(type_reason, type_reason);
		OPLUS_CHG_ASSIGN_STR(flag_reason, flag_reason);
		__entry->chg_session_id = chg_session_id;
		__entry->event_ts_ms = event_ts_ms;
		OPLUS_CHG_ASSIGN_STR(battery_type,
				     stat->battery_type ? stat->battery_type : "");
		OPLUS_CHG_ASSIGN_STR(device_id,
				     stat->device_id ? stat->device_id : "");
		OPLUS_CHG_ASSIGN_STR(err_scene,
				     stat->err_scene ? stat->err_scene : "");
		OPLUS_CHG_ASSIGN_STR(err_reason,
				     stat->err_reason ? stat->err_reason : "");
		OPLUS_CHG_ASSIGN_STR(batt_temp,
				     stat->batt_temp ? stat->batt_temp : "");
		OPLUS_CHG_ASSIGN_STR(cc_term_volt_ref,
				     stat->cc_term_volt_ref ? stat->cc_term_volt_ref : "");
		OPLUS_CHG_ASSIGN_STR(sys_term_volt,
				     stat->sys_term_volt ? stat->sys_term_volt : "");
		OPLUS_CHG_ASSIGN_STR(term_vol_maximum,
				     stat->term_vol_maximum ? stat->term_vol_maximum : "");
	),
	TP_printk("type_reason:%s flag_reason:%s chg_session_id:%lld event_ts_ms:%lld battery_type:%s device_id:%s err_scene:%s err_reason:%s batt_temp:%s cc_term_volt_ref:%s sys_term_volt:%s term_vol_maximum:%s",
		__get_str(type_reason), __get_str(flag_reason),
		(long long)__entry->chg_session_id,
		(long long)__entry->event_ts_ms,
		__get_str(battery_type), __get_str(device_id), __get_str(err_scene),
		__get_str(err_reason), __get_str(batt_temp),
		__get_str(cc_term_volt_ref), __get_str(sys_term_volt),
		__get_str(term_vol_maximum))
);

TRACE_EVENT(chg_gauge_sili_lifetime_stat,
	TP_PROTO(const char *type_reason, const char *flag_reason,
		 s64 chg_session_id, s64 event_ts_ms,
		 const struct chg_gauge_sili_lifetime_stat_info *stat),
	TP_ARGS(type_reason, flag_reason, chg_session_id, event_ts_ms, stat),
	TP_STRUCT__entry(
		__string(type_reason, type_reason)
		__string(flag_reason, flag_reason)
		__field(s64, chg_session_id)
		__field(s64, event_ts_ms)
		__string(battery_type, stat->battery_type ? stat->battery_type : "")
		__string(device_id, stat->device_id ? stat->device_id : "")
		__string(err_scene, stat->err_scene ? stat->err_scene : "")
		__string(err_reason, stat->err_reason ? stat->err_reason : "")
		__string(reg_info, stat->reg_info ? stat->reg_info : "")
	),
	TP_fast_assign(
		OPLUS_CHG_ASSIGN_STR(type_reason, type_reason);
		OPLUS_CHG_ASSIGN_STR(flag_reason, flag_reason);
		__entry->chg_session_id = chg_session_id;
		__entry->event_ts_ms = event_ts_ms;
		OPLUS_CHG_ASSIGN_STR(battery_type,
				     stat->battery_type ? stat->battery_type : "");
		OPLUS_CHG_ASSIGN_STR(device_id,
				     stat->device_id ? stat->device_id : "");
		OPLUS_CHG_ASSIGN_STR(err_scene,
				     stat->err_scene ? stat->err_scene : "");
		OPLUS_CHG_ASSIGN_STR(err_reason,
				     stat->err_reason ? stat->err_reason : "");
		OPLUS_CHG_ASSIGN_STR(reg_info,
				     stat->reg_info ? stat->reg_info : "");
	),
	TP_printk("type_reason:%s flag_reason:%s chg_session_id:%lld event_ts_ms:%lld battery_type:%s device_id:%s err_scene:%s err_reason:%s reg_info:%s",
		__get_str(type_reason), __get_str(flag_reason),
		(long long)__entry->chg_session_id,
		(long long)__entry->event_ts_ms,
		__get_str(battery_type), __get_str(device_id), __get_str(err_scene),
		__get_str(err_reason), __get_str(reg_info))
);

TRACE_EVENT(chg_deep_dischg_stat,
	TP_PROTO(const char *type_reason, const char *flag_reason,
		 s64 chg_session_id, s64 event_ts_ms,
		 const struct chg_deep_dischg_stat_info *stat),
	TP_ARGS(type_reason, flag_reason, chg_session_id, event_ts_ms, stat),
	TP_STRUCT__entry(
		__string(type_reason, type_reason)
		__string(flag_reason, flag_reason)
		__field(s64, chg_session_id)
		__field(s64, event_ts_ms)
		__string(battery_type, stat->battery_type ? stat->battery_type : "")
		__string(track_reason, stat->track_reason ? stat->track_reason : "")
		__field(int, trange)
		__field(int, temp_p)
		__field(int, temp_n)
		__field(int, ratio_p)
		__field(int, ratio_n)
		__field(int, vstep)
		__field(int, vterm_final)
		__field(int, term_now)
		__field(int, index)
		__field(int, dischg_counts)
		__field(int, count_thr)
		__field(int, count_cali)
		__field(int, cc)
		__field(int, ratio)
		__field(int, vbat_uv)
		__field(int, vterm)
		__field(int, vbat_min)
		__field(int, tbat)
		__field(int, ui_soc)
		__field(int, ibat_ma)
		__field(int, bybid)
		__field(int, batt_id)
		__field(int, sili_err)
		__field(int, main_dischg_counts)
		__field(int, sub_dischg_counts)
		__field(int, main_cc)
		__field(int, sub_cc)
		__field(int, main_ratio)
		__field(int, sub_ratio)
		__string(maingaugeinfo, stat->maingaugeinfo ? stat->maingaugeinfo : "")
		__string(subgaugeinfo, stat->subgaugeinfo ? stat->subgaugeinfo : "")
	),
	TP_fast_assign(
		OPLUS_CHG_ASSIGN_STR(type_reason, type_reason);
		OPLUS_CHG_ASSIGN_STR(flag_reason, flag_reason);
		__entry->chg_session_id = chg_session_id;
		__entry->event_ts_ms = event_ts_ms;
		OPLUS_CHG_ASSIGN_STR(battery_type,
				     stat->battery_type ? stat->battery_type : "");
		OPLUS_CHG_ASSIGN_STR(track_reason,
				     stat->track_reason ? stat->track_reason : "");
		__entry->trange = stat->trange;
		__entry->temp_p = stat->temp_p;
		__entry->temp_n = stat->temp_n;
		__entry->ratio_p = stat->ratio_p;
		__entry->ratio_n = stat->ratio_n;
		__entry->vstep = stat->vstep;
		__entry->vterm_final = stat->vterm_final;
		__entry->term_now = stat->term_now;
		__entry->index = stat->index;
		__entry->dischg_counts = stat->dischg_counts;
		__entry->count_thr = stat->count_thr;
		__entry->count_cali = stat->count_cali;
		__entry->cc = stat->cc;
		__entry->ratio = stat->ratio;
		__entry->vbat_uv = stat->vbat_uv;
		__entry->vterm = stat->vterm;
		__entry->vbat_min = stat->vbat_min;
		__entry->tbat = stat->tbat;
		__entry->ui_soc = stat->ui_soc;
		__entry->ibat_ma = stat->ibat_ma;
		__entry->bybid = stat->bybid;
		__entry->batt_id = stat->batt_id;
		__entry->sili_err = stat->sili_err;
		__entry->main_dischg_counts = stat->main_dischg_counts;
		__entry->sub_dischg_counts = stat->sub_dischg_counts;
		__entry->main_cc = stat->main_cc;
		__entry->sub_cc = stat->sub_cc;
		__entry->main_ratio = stat->main_ratio;
		__entry->sub_ratio = stat->sub_ratio;
		OPLUS_CHG_ASSIGN_STR(maingaugeinfo,
				     stat->maingaugeinfo ? stat->maingaugeinfo : "");
		OPLUS_CHG_ASSIGN_STR(subgaugeinfo,
				     stat->subgaugeinfo ? stat->subgaugeinfo : "");
	),
	TP_printk("type_reason:%s flag_reason:%s chg_session_id:%lld event_ts_ms:%lld battery_type:%s track_reason:%s trange:%d temp_p:%d temp_n:%d ratio_p:%d ratio_n:%d vstep:%d vterm_final:%d term_now:%d index:%d dischg_counts:%d count_thr:%d count_cali:%d cc:%d ratio:%d vbat_uv:%d vterm:%d vbat_min:%d tbat:%d ui_soc:%d ibat_ma:%d bybid:%d batt_id:%d sili_err:%d main_dischg_counts:%d sub_dischg_counts:%d main_cc:%d sub_cc:%d main_ratio:%d sub_ratio:%d maingaugeinfo:%s subgaugeinfo:%s",
		__get_str(type_reason), __get_str(flag_reason),
		(long long)__entry->chg_session_id,
		(long long)__entry->event_ts_ms,
		__get_str(battery_type), __get_str(track_reason),
		__entry->trange, __entry->temp_p, __entry->temp_n,
		__entry->ratio_p, __entry->ratio_n, __entry->vstep,
		__entry->vterm_final, __entry->term_now, __entry->index,
		__entry->dischg_counts, __entry->count_thr, __entry->count_cali,
		__entry->cc, __entry->ratio, __entry->vbat_uv, __entry->vterm,
		__entry->vbat_min, __entry->tbat, __entry->ui_soc, __entry->ibat_ma,
		__entry->bybid, __entry->batt_id, __entry->sili_err,
		__entry->main_dischg_counts, __entry->sub_dischg_counts,
		__entry->main_cc, __entry->sub_cc, __entry->main_ratio,
		__entry->sub_ratio, __get_str(maingaugeinfo), __get_str(subgaugeinfo))
);

TRACE_EVENT(chg_deep_dischg_profile_stat,
	TP_PROTO(const char *type_reason, const char *flag_reason,
		 s64 chg_session_id, s64 event_ts_ms,
		 const struct chg_deep_dischg_profile_stat_info *stat),
	TP_ARGS(type_reason, flag_reason, chg_session_id, event_ts_ms, stat),
	TP_STRUCT__entry(
		__string(type_reason, type_reason)
		__string(flag_reason, flag_reason)
		__field(s64, chg_session_id)
		__field(s64, event_ts_ms)
		__string(battery_type, stat->battery_type ? stat->battery_type : "")
		__field(int, voltage_10per)
		__field(int, voltage_5per)
		__field(int, voltage_avg)
		__field(int, vmin)
		__field(int, vmax)
		__field(int, tbat_max)
		__field(int, tbat_min)
		__field(int, tbat_avg)
		__field(int, tbat_now)
		__field(int, current_max)
		__field(int, current_min)
		__field(int, current_avg)
		__field(int, tsub_max)
		__field(int, tsub_min)
		__field(int, tsub_avg)
		__field(int, tsub_now)
		__field(int, tshell_max)
		__field(int, tshell_min)
		__field(int, tshell_avg)
		__field(int, tshell_now)
		__field(int, gaugesoc_final)
		__field(int, uisoc_final)
		__field(int, term_voltage)
		__field(int, term_dod1)
		__field(int, term_dod2)
		__field(int, dischg_counts)
		__field(int, cc)
		__field(int, ratio)
		__field(int, time_lowbat)
		__field(int, vmin0)
		__field(int, vmax0)
		__field(int, tsoc0)
		__field(int, sicc)
	),
	TP_fast_assign(
		OPLUS_CHG_ASSIGN_STR(type_reason, type_reason);
		OPLUS_CHG_ASSIGN_STR(flag_reason, flag_reason);
		__entry->chg_session_id = chg_session_id;
		__entry->event_ts_ms = event_ts_ms;
		OPLUS_CHG_ASSIGN_STR(battery_type,
				     stat->battery_type ? stat->battery_type : "");
		__entry->voltage_10per = stat->voltage_10per;
		__entry->voltage_5per = stat->voltage_5per;
		__entry->voltage_avg = stat->voltage_avg;
		__entry->vmin = stat->vmin;
		__entry->vmax = stat->vmax;
		__entry->tbat_max = stat->tbat_max;
		__entry->tbat_min = stat->tbat_min;
		__entry->tbat_avg = stat->tbat_avg;
		__entry->tbat_now = stat->tbat_now;
		__entry->current_max = stat->current_max;
		__entry->current_min = stat->current_min;
		__entry->current_avg = stat->current_avg;
		__entry->tsub_max = stat->tsub_max;
		__entry->tsub_min = stat->tsub_min;
		__entry->tsub_avg = stat->tsub_avg;
		__entry->tsub_now = stat->tsub_now;
		__entry->tshell_max = stat->tshell_max;
		__entry->tshell_min = stat->tshell_min;
		__entry->tshell_avg = stat->tshell_avg;
		__entry->tshell_now = stat->tshell_now;
		__entry->gaugesoc_final = stat->gaugesoc_final;
		__entry->uisoc_final = stat->uisoc_final;
		__entry->term_voltage = stat->term_voltage;
		__entry->term_dod1 = stat->term_dod1;
		__entry->term_dod2 = stat->term_dod2;
		__entry->dischg_counts = stat->dischg_counts;
		__entry->cc = stat->cc;
		__entry->ratio = stat->ratio;
		__entry->time_lowbat = stat->time_lowbat;
		__entry->vmin0 = stat->vmin0;
		__entry->vmax0 = stat->vmax0;
		__entry->tsoc0 = stat->tsoc0;
		__entry->sicc = stat->sicc;
	),
	TP_printk("type_reason:%s flag_reason:%s chg_session_id:%lld event_ts_ms:%lld battery_type:%s voltage_10per:%d voltage_5per:%d voltage_avg:%d vmin:%d vmax:%d tbat_max:%d tbat_min:%d tbat_avg:%d tbat_now:%d current_max:%d current_min:%d current_avg:%d tsub_max:%d tsub_min:%d tsub_avg:%d tsub_now:%d tshell_max:%d tshell_min:%d tshell_avg:%d tshell_now:%d gaugesoc_final:%d uisoc_final:%d term_voltage:%d term_dod1:%d term_dod2:%d dischg_counts:%d cc:%d ratio:%d time_lowbat:%d vmin0:%d vmax0:%d tsoc0:%d sicc:%d",
		__get_str(type_reason), __get_str(flag_reason),
		(long long)__entry->chg_session_id,
		(long long)__entry->event_ts_ms,
		__get_str(battery_type),
		__entry->voltage_10per, __entry->voltage_5per, __entry->voltage_avg,
		__entry->vmin, __entry->vmax, __entry->tbat_max, __entry->tbat_min,
		__entry->tbat_avg, __entry->tbat_now, __entry->current_max,
		__entry->current_min, __entry->current_avg, __entry->tsub_max,
		__entry->tsub_min, __entry->tsub_avg, __entry->tsub_now,
		__entry->tshell_max, __entry->tshell_min, __entry->tshell_avg,
		__entry->tshell_now, __entry->gaugesoc_final, __entry->uisoc_final,
		__entry->term_voltage, __entry->term_dod1, __entry->term_dod2,
		__entry->dischg_counts, __entry->cc, __entry->ratio,
		__entry->time_lowbat, __entry->vmin0, __entry->vmax0,
		__entry->tsoc0, __entry->sicc)
);

TRACE_EVENT(chg_plc_info_stat,
	TP_PROTO(const char *type_reason, const char *flag_reason,
		 s64 chg_session_id, s64 event_ts_ms,
		 const struct chg_plc_info_stat_info *stat),
	TP_ARGS(type_reason, flag_reason, chg_session_id, event_ts_ms, stat),
	TP_STRUCT__entry(
		__string(type_reason, type_reason)
		__string(flag_reason, flag_reason)
		__field(s64, chg_session_id)
		__field(s64, event_ts_ms)
		__string(battery_type, stat->battery_type ? stat->battery_type : "")
		__string(protocol_n, stat->protocol_n ? stat->protocol_n : "")
		__string(time_n, stat->time_n ? stat->time_n : "")
		__string(start_soc_n, stat->start_soc_n ? stat->start_soc_n : "")
		__string(exit_soc_n, stat->exit_soc_n ? stat->exit_soc_n : "")
		__string(start_sm_soc_n, stat->start_sm_soc_n ? stat->start_sm_soc_n : "")
		__string(exit_sm_soc_n, stat->exit_sm_soc_n ? stat->exit_sm_soc_n : "")
		__string(start_ui_soc_n, stat->start_ui_soc_n ? stat->start_ui_soc_n : "")
		__string(exit_ui_soc_n, stat->exit_ui_soc_n ? stat->exit_ui_soc_n : "")
		__string(start_temp_n, stat->start_temp_n ? stat->start_temp_n : "")
		__string(exit_temp_n, stat->exit_temp_n ? stat->exit_temp_n : "")
		__field(int, plc_buck)
		__field(int, init_sm_soc)
		__field(int, init_ui_soc)
		__field(int, init_soc)
		__field(int, vbat_min)
		__field(int, tbat)
		__field(int, ibat_ma)
		__field(int, exit_type)
		__string(smooth_soc_t, stat->smooth_soc_t ? stat->smooth_soc_t : "")
		__string(soc_now_t, stat->soc_now_t ? stat->soc_now_t : "")
		__string(vbat_t, stat->vbat_t ? stat->vbat_t : "")
		__string(tbat_t, stat->tbat_t ? stat->tbat_t : "")
		__string(ibat_t, stat->ibat_t ? stat->ibat_t : "")
		__string(avg_ibus_t, stat->avg_ibus_t ? stat->avg_ibus_t : "")
		__string(avg_ibat_t, stat->avg_ibat_t ? stat->avg_ibat_t : "")
		__string(curr_vote_t, stat->curr_vote_t ? stat->curr_vote_t : "")
		__field(int, enable_cnts)
		__field(int, exit_soc)
		__field(int, exit_sm_soc)
		__field(int, exit_ui_soc)
		__field(int, exit_temp)
		__field(int, exit_vbat)
		__field(int, exit_ibat)
	),
	TP_fast_assign(
		OPLUS_CHG_ASSIGN_STR(type_reason, type_reason);
		OPLUS_CHG_ASSIGN_STR(flag_reason, flag_reason);
		__entry->chg_session_id = chg_session_id;
		__entry->event_ts_ms = event_ts_ms;
		OPLUS_CHG_ASSIGN_STR(battery_type,
				     stat->battery_type ? stat->battery_type : "");
		OPLUS_CHG_ASSIGN_STR(protocol_n,
				     stat->protocol_n ? stat->protocol_n : "");
		OPLUS_CHG_ASSIGN_STR(time_n, stat->time_n ? stat->time_n : "");
		OPLUS_CHG_ASSIGN_STR(start_soc_n,
				     stat->start_soc_n ? stat->start_soc_n : "");
		OPLUS_CHG_ASSIGN_STR(exit_soc_n,
				     stat->exit_soc_n ? stat->exit_soc_n : "");
		OPLUS_CHG_ASSIGN_STR(start_sm_soc_n,
				     stat->start_sm_soc_n ? stat->start_sm_soc_n : "");
		OPLUS_CHG_ASSIGN_STR(exit_sm_soc_n,
				     stat->exit_sm_soc_n ? stat->exit_sm_soc_n : "");
		OPLUS_CHG_ASSIGN_STR(start_ui_soc_n,
				     stat->start_ui_soc_n ? stat->start_ui_soc_n : "");
		OPLUS_CHG_ASSIGN_STR(exit_ui_soc_n,
				     stat->exit_ui_soc_n ? stat->exit_ui_soc_n : "");
		OPLUS_CHG_ASSIGN_STR(start_temp_n,
				     stat->start_temp_n ? stat->start_temp_n : "");
		OPLUS_CHG_ASSIGN_STR(exit_temp_n,
				     stat->exit_temp_n ? stat->exit_temp_n : "");
		__entry->plc_buck = stat->plc_buck;
		__entry->init_sm_soc = stat->init_sm_soc;
		__entry->init_ui_soc = stat->init_ui_soc;
		__entry->init_soc = stat->init_soc;
		__entry->vbat_min = stat->vbat_min;
		__entry->tbat = stat->tbat;
		__entry->ibat_ma = stat->ibat_ma;
		__entry->exit_type = stat->exit_type;
		OPLUS_CHG_ASSIGN_STR(smooth_soc_t,
				     stat->smooth_soc_t ? stat->smooth_soc_t : "");
		OPLUS_CHG_ASSIGN_STR(soc_now_t,
				     stat->soc_now_t ? stat->soc_now_t : "");
		OPLUS_CHG_ASSIGN_STR(vbat_t, stat->vbat_t ? stat->vbat_t : "");
		OPLUS_CHG_ASSIGN_STR(tbat_t, stat->tbat_t ? stat->tbat_t : "");
		OPLUS_CHG_ASSIGN_STR(ibat_t, stat->ibat_t ? stat->ibat_t : "");
		OPLUS_CHG_ASSIGN_STR(avg_ibus_t,
				     stat->avg_ibus_t ? stat->avg_ibus_t : "");
		OPLUS_CHG_ASSIGN_STR(avg_ibat_t,
				     stat->avg_ibat_t ? stat->avg_ibat_t : "");
		OPLUS_CHG_ASSIGN_STR(curr_vote_t,
				     stat->curr_vote_t ? stat->curr_vote_t : "");
		__entry->enable_cnts = stat->enable_cnts;
		__entry->exit_soc = stat->exit_soc;
		__entry->exit_sm_soc = stat->exit_sm_soc;
		__entry->exit_ui_soc = stat->exit_ui_soc;
		__entry->exit_temp = stat->exit_temp;
		__entry->exit_vbat = stat->exit_vbat;
		__entry->exit_ibat = stat->exit_ibat;
	),
	TP_printk("type_reason:%s flag_reason:%s chg_session_id:%lld event_ts_ms:%lld battery_type:%s protocol_n:%s time_n:%s start_soc_n:%s exit_soc_n:%s start_sm_soc_n:%s exit_sm_soc_n:%s start_ui_soc_n:%s exit_ui_soc_n:%s start_temp_n:%s exit_temp_n:%s plc_buck:%d init_sm_soc:%d init_ui_soc:%d init_soc:%d vbat_min:%d tbat:%d ibat_ma:%d exit_type:%d smooth_soc_t:%s soc_now_t:%s vbat_t:%s tbat_t:%s ibat_t:%s avg_ibus_t:%s avg_ibat_t:%s curr_vote_t:%s enable_cnts:%d exit_soc:%d exit_sm_soc:%d exit_ui_soc:%d exit_temp:%d exit_vbat:%d exit_ibat:%d",
		__get_str(type_reason), __get_str(flag_reason),
		(long long)__entry->chg_session_id,
		(long long)__entry->event_ts_ms,
		__get_str(battery_type), __get_str(protocol_n), __get_str(time_n),
		__get_str(start_soc_n), __get_str(exit_soc_n),
		__get_str(start_sm_soc_n), __get_str(exit_sm_soc_n),
		__get_str(start_ui_soc_n), __get_str(exit_ui_soc_n),
		__get_str(start_temp_n), __get_str(exit_temp_n),
		__entry->plc_buck, __entry->init_sm_soc, __entry->init_ui_soc,
		__entry->init_soc, __entry->vbat_min, __entry->tbat, __entry->ibat_ma,
		__entry->exit_type, __get_str(smooth_soc_t), __get_str(soc_now_t),
		__get_str(vbat_t), __get_str(tbat_t), __get_str(ibat_t),
		__get_str(avg_ibus_t), __get_str(avg_ibat_t), __get_str(curr_vote_t),
		__entry->enable_cnts, __entry->exit_soc, __entry->exit_sm_soc,
		__entry->exit_ui_soc, __entry->exit_temp, __entry->exit_vbat,
		__entry->exit_ibat)
);

TRACE_EVENT(chg_dec_cv_info_stat,
	TP_PROTO(const char *type_reason, const char *flag_reason,
		 s64 chg_session_id, s64 event_ts_ms,
		 const struct chg_dec_cv_info_stat_info *stat),
	TP_ARGS(type_reason, flag_reason, chg_session_id, event_ts_ms, stat),
	TP_STRUCT__entry(
		__string(type_reason, type_reason)
		__string(flag_reason, flag_reason)
		__field(s64, chg_session_id)
		__field(s64, event_ts_ms)
		__string(battery_type, stat->battery_type ? stat->battery_type : "")
		__field(int, spec_dec_cv_mv)
		__field(int, dec_delta)
		__field(int, dec_vol)
		__field(int, cc)
		__field(int, fcc)
		__field(int, soh)
		__field(int, rm)
		__field(int, dec_type)
		__field(int, last_cc)
		__field(int, dbg_soh)
		__field(int, fact)
		__field(int, dec_soh)
		__field(int, index)
		__field(int, vol_dec)
		__field(int, vct_dec)
		__field(int, dec_step)
		__field(int, bk_cc)
		__field(int, bk_vol)
		__field(int, bk_vct)
		__field(int, reg_vct)
		__field(int, n_vol)
		__field(int, n_vct)
		__field(int, qmax1)
		__field(int, qmax2)
	),
	TP_fast_assign(
		OPLUS_CHG_ASSIGN_STR(type_reason, type_reason);
		OPLUS_CHG_ASSIGN_STR(flag_reason, flag_reason);
		__entry->chg_session_id = chg_session_id;
		__entry->event_ts_ms = event_ts_ms;
		OPLUS_CHG_ASSIGN_STR(battery_type,
				     stat->battery_type ? stat->battery_type : "");
		__entry->spec_dec_cv_mv = stat->spec_dec_cv_mv;
		__entry->dec_delta = stat->dec_delta;
		__entry->dec_vol = stat->dec_vol;
		__entry->cc = stat->cc;
		__entry->fcc = stat->fcc;
		__entry->soh = stat->soh;
		__entry->rm = stat->rm;
		__entry->dec_type = stat->dec_type;
		__entry->last_cc = stat->last_cc;
		__entry->dbg_soh = stat->dbg_soh;
		__entry->fact = stat->fact;
		__entry->dec_soh = stat->dec_soh;
		__entry->index = stat->index;
		__entry->vol_dec = stat->vol_dec;
		__entry->vct_dec = stat->vct_dec;
		__entry->dec_step = stat->dec_step;
		__entry->bk_cc = stat->bk_cc;
		__entry->bk_vol = stat->bk_vol;
		__entry->bk_vct = stat->bk_vct;
		__entry->reg_vct = stat->reg_vct;
		__entry->n_vol = stat->n_vol;
		__entry->n_vct = stat->n_vct;
		__entry->qmax1 = stat->qmax1;
		__entry->qmax2 = stat->qmax2;
	),
	TP_printk("type_reason:%s flag_reason:%s chg_session_id:%lld event_ts_ms:%lld battery_type:%s spec_dec_cv_mv:%d dec_delta:%d dec_vol:%d cc:%d fcc:%d soh:%d rm:%d dec_type:%d last_cc:%d dbg_soh:%d fact:%d dec_soh:%d index:%d vol_dec:%d vct_dec:%d dec_step:%d bk_cc:%d bk_vol:%d bk_vct:%d reg_vct:%d n_vol:%d n_vct:%d qmax1:%d qmax2:%d",
		__get_str(type_reason), __get_str(flag_reason),
		(long long)__entry->chg_session_id,
		(long long)__entry->event_ts_ms,
		__get_str(battery_type), __entry->spec_dec_cv_mv, __entry->dec_delta,
		__entry->dec_vol, __entry->cc, __entry->fcc, __entry->soh, __entry->rm,
		__entry->dec_type, __entry->last_cc, __entry->dbg_soh, __entry->fact,
		__entry->dec_soh, __entry->index, __entry->vol_dec, __entry->vct_dec,
		__entry->dec_step, __entry->bk_cc, __entry->bk_vol, __entry->bk_vct,
		__entry->reg_vct, __entry->n_vol, __entry->n_vct, __entry->qmax1,
		__entry->qmax2)
);

TRACE_EVENT(chg_cpabnormal_stat,
	TP_PROTO(const char *type_reason, const char *flag_reason,
		 s64 chg_session_id, s64 event_ts_ms, const char *device_id,
		 const char *err_scene, const char *err_reason,
		 const char *chg_scene, const char *reg_info),
	TP_ARGS(type_reason, flag_reason, chg_session_id, event_ts_ms, device_id,
		err_scene, err_reason, chg_scene, reg_info),
	TP_STRUCT__entry(
		__string(type_reason, type_reason)
		__string(flag_reason, flag_reason)
		__field(s64, chg_session_id)
		__field(s64, event_ts_ms)
		__string(device_id, device_id)
		__string(err_scene, err_scene)
		__string(err_reason, err_reason)
		__string(chg_scene, chg_scene)
		__string(reg_info, reg_info)
	),
	TP_fast_assign(
		OPLUS_CHG_ASSIGN_STR(type_reason, type_reason);
		OPLUS_CHG_ASSIGN_STR(flag_reason, flag_reason);
		__entry->chg_session_id = chg_session_id;
		__entry->event_ts_ms = event_ts_ms;
		OPLUS_CHG_ASSIGN_STR(device_id, device_id);
		OPLUS_CHG_ASSIGN_STR(err_scene, err_scene);
		OPLUS_CHG_ASSIGN_STR(err_reason, err_reason);
		OPLUS_CHG_ASSIGN_STR(chg_scene, chg_scene);
		OPLUS_CHG_ASSIGN_STR(reg_info, reg_info);
	),
	TP_printk("type_reason:%s flag_reason:%s chg_session_id:%lld event_ts_ms:%lld device_id:%s err_scene:%s err_reason:%s chg_scene:%s reg_info:%s",
		__get_str(type_reason), __get_str(flag_reason),
		(long long)__entry->chg_session_id,
		(long long)__entry->event_ts_ms,
		__get_str(device_id),
		__get_str(err_scene), __get_str(err_reason), __get_str(chg_scene),
		__get_str(reg_info))
);

TRACE_EVENT(chg_cycle_tier_derate_stat,
	TP_PROTO(const char *type_reason, const char *flag_reason,
		 s64 chg_session_id, s64 event_ts_ms,
		 const struct chg_cycle_tier_derate_stat_info *stat),
	TP_ARGS(type_reason, flag_reason, chg_session_id, event_ts_ms, stat),
	TP_STRUCT__entry(
		__string(type_reason, type_reason)
		__string(flag_reason, flag_reason)
		__field(s64, chg_session_id)
		__field(s64, event_ts_ms)
		__field(int, curve_ibus)
		__field(int, derated_ibus)
		__field(int, derated_ratio)
		__field(int, vbat_delta_mv)
	),
	TP_fast_assign(
		OPLUS_CHG_ASSIGN_STR(type_reason, type_reason);
		OPLUS_CHG_ASSIGN_STR(flag_reason, flag_reason);
		__entry->chg_session_id = chg_session_id;
		__entry->event_ts_ms = event_ts_ms;
		__entry->curve_ibus = stat->curve_ibus;
		__entry->derated_ibus = stat->derated_ibus;
		__entry->derated_ratio = stat->derated_ratio;
		__entry->vbat_delta_mv = stat->vbat_delta_mv;
	),
	TP_printk("type_reason:%s flag_reason:%s chg_session_id:%lld event_ts_ms:%lld curve_ibus:%d derated_ibus:%d derated_ratio:%d vbat_delta_mv:%d",
		__get_str(type_reason), __get_str(flag_reason),
		(long long)__entry->chg_session_id,
		(long long)__entry->event_ts_ms,
		__entry->curve_ibus, __entry->derated_ibus,
		__entry->derated_ratio, __entry->vbat_delta_mv)
);

TRACE_EVENT(chg_mul_break_stat,
	TP_PROTO(const char *type_reason, const char *flag_reason,
		 s64 chg_session_id, s64 event_ts_ms,
		 const struct chg_mul_break_stat_info *stat),
	TP_ARGS(type_reason, flag_reason, chg_session_id, event_ts_ms, stat),
	TP_STRUCT__entry(
		__string(type_reason, type_reason)
		__string(flag_reason, flag_reason)
		__field(s64, chg_session_id)
		__field(s64, event_ts_ms)
		__string(battery_type, stat->battery_type ? stat->battery_type : "")
		__string(power_mode, stat->power_mode ? stat->power_mode : "")
		__string(adapter_t, stat->adapter_t ? stat->adapter_t : "")
		__field(int, adapter_id)
		__field(int, power)
		__string(last_adapter_t, stat->last_adapter_t ? stat->last_adapter_t : "")
		__field(int, break_cnt_total)
		__field(int, break_cnt_1min)
		__field(int, ui_online)
		__string(reason, stat->reason ? stat->reason : "")
		__string(device_name, stat->device_name ? stat->device_name : "")
		__string(cp_err_reason, stat->cp_err_reason ? stat->cp_err_reason : "")
		__string(pps_adapter_max, stat->pps_adapter_max ? stat->pps_adapter_max : "")
		__field(int, cpa_power)
		__field(int, adapter_power)
		__string(other, stat->other ? stat->other : "")
	),
	TP_fast_assign(
		OPLUS_CHG_ASSIGN_STR(type_reason, type_reason);
		OPLUS_CHG_ASSIGN_STR(flag_reason, flag_reason);
		__entry->chg_session_id = chg_session_id;
		__entry->event_ts_ms = event_ts_ms;
		OPLUS_CHG_ASSIGN_STR(battery_type,
				     stat->battery_type ? stat->battery_type : "");
		OPLUS_CHG_ASSIGN_STR(power_mode,
				     stat->power_mode ? stat->power_mode : "");
		OPLUS_CHG_ASSIGN_STR(adapter_t,
				     stat->adapter_t ? stat->adapter_t : "");
		__entry->adapter_id = stat->adapter_id;
		__entry->power = stat->power;
		OPLUS_CHG_ASSIGN_STR(last_adapter_t,
				     stat->last_adapter_t ? stat->last_adapter_t : "");
		__entry->break_cnt_total = stat->break_cnt_total;
		__entry->break_cnt_1min = stat->break_cnt_1min;
		__entry->ui_online = stat->ui_online;
		OPLUS_CHG_ASSIGN_STR(reason, stat->reason ? stat->reason : "");
		OPLUS_CHG_ASSIGN_STR(device_name,
				     stat->device_name ? stat->device_name : "");
		OPLUS_CHG_ASSIGN_STR(cp_err_reason,
				     stat->cp_err_reason ? stat->cp_err_reason : "");
		OPLUS_CHG_ASSIGN_STR(pps_adapter_max,
				     stat->pps_adapter_max ? stat->pps_adapter_max : "");
		__entry->cpa_power = stat->cpa_power;
		__entry->adapter_power = stat->adapter_power;
		OPLUS_CHG_ASSIGN_STR(other, stat->other ? stat->other : "");
	),
	TP_printk("type_reason:%s flag_reason:%s chg_session_id:%lld event_ts_ms:%lld battery_type:%s power_mode:%s adapter_t:%s adapter_id:%d power:%d last_adapter_t:%s break_cnt_total:%d break_cnt_1min:%d ui_online:%d reason:%s device_name:%s cp_err_reason:%s pps_adapter_max:%s cpa_power:%d adapter_power:%d other:%s",
		__get_str(type_reason), __get_str(flag_reason),
		(long long)__entry->chg_session_id,
		(long long)__entry->event_ts_ms,
		__get_str(battery_type), __get_str(power_mode),
		__get_str(adapter_t), __entry->adapter_id, __entry->power,
		__get_str(last_adapter_t), __entry->break_cnt_total,
		__entry->break_cnt_1min, __entry->ui_online,
		__get_str(reason), __get_str(device_name),
		__get_str(cp_err_reason), __get_str(pps_adapter_max),
		__entry->cpa_power, __entry->adapter_power, __get_str(other))
);

TRACE_EVENT(chg_single_break_stat,
	TP_PROTO(const char *type_reason, const char *flag_reason,
		 s64 chg_session_id, s64 event_ts_ms,
		 const struct chg_single_break_stat_info *stat),
	TP_ARGS(type_reason, flag_reason, chg_session_id, event_ts_ms, stat),
	TP_STRUCT__entry(
		__string(type_reason, type_reason)
		__string(flag_reason, flag_reason)
		__field(s64, chg_session_id)
		__field(s64, event_ts_ms)
		__string(battery_type, stat->battery_type ? stat->battery_type : "")
		__string(power_mode, stat->power_mode ? stat->power_mode : "")
		__string(adapter_t, stat->adapter_t ? stat->adapter_t : "")
		__field(int, adapter_id)
		__field(int, power)
		__field(int, emark_power)
		__field(int, match_power)
		__string(voocphy_name, stat->voocphy_name ? stat->voocphy_name : "")
		__string(reason, stat->reason ? stat->reason : "")
		__string(crux_info, stat->crux_info ? stat->crux_info : "")
		__string(pps_adapter_max, stat->pps_adapter_max ? stat->pps_adapter_max : "")
		__field(int, cpa_power)
		__field(int, adapter_power)
		__string(other, stat->other ? stat->other : "")
	),
	TP_fast_assign(
		OPLUS_CHG_ASSIGN_STR(type_reason, type_reason);
		OPLUS_CHG_ASSIGN_STR(flag_reason, flag_reason);
		__entry->chg_session_id = chg_session_id;
		__entry->event_ts_ms = event_ts_ms;
		OPLUS_CHG_ASSIGN_STR(battery_type,
				     stat->battery_type ? stat->battery_type : "");
		OPLUS_CHG_ASSIGN_STR(power_mode,
				     stat->power_mode ? stat->power_mode : "");
		OPLUS_CHG_ASSIGN_STR(adapter_t,
				     stat->adapter_t ? stat->adapter_t : "");
		__entry->adapter_id = stat->adapter_id;
		__entry->power = stat->power;
		__entry->emark_power = stat->emark_power;
		__entry->match_power = stat->match_power;
		OPLUS_CHG_ASSIGN_STR(voocphy_name,
				     stat->voocphy_name ? stat->voocphy_name : "");
		OPLUS_CHG_ASSIGN_STR(reason, stat->reason ? stat->reason : "");
		OPLUS_CHG_ASSIGN_STR(crux_info,
				     stat->crux_info ? stat->crux_info : "");
		OPLUS_CHG_ASSIGN_STR(pps_adapter_max,
				     stat->pps_adapter_max ? stat->pps_adapter_max : "");
		__entry->cpa_power = stat->cpa_power;
		__entry->adapter_power = stat->adapter_power;
		OPLUS_CHG_ASSIGN_STR(other, stat->other ? stat->other : "");
	),
	TP_printk("type_reason:%s flag_reason:%s chg_session_id:%lld event_ts_ms:%lld battery_type:%s power_mode:%s adapter_t:%s adapter_id:%d power:%d emark_power:%d match_power:%d voocphy_name:%s reason:%s crux_info:%s pps_adapter_max:%s cpa_power:%d adapter_power:%d other:%s",
		__get_str(type_reason), __get_str(flag_reason),
		(long long)__entry->chg_session_id,
		(long long)__entry->event_ts_ms,
		__get_str(battery_type), __get_str(power_mode),
		__get_str(adapter_t), __entry->adapter_id, __entry->power,
		__entry->emark_power, __entry->match_power,
		__get_str(voocphy_name), __get_str(reason),
		__get_str(crux_info), __get_str(pps_adapter_max),
		__entry->cpa_power, __entry->adapter_power, __get_str(other))
);

TRACE_EVENT(chg_uisoc_load_soc_jump_stat,
	TP_PROTO(const char *type_reason, const char *flag_reason,
		 s64 chg_session_id, s64 event_ts_ms,
		 const struct chg_uisoc_load_soc_jump_stat_info *stat),
	TP_ARGS(type_reason, flag_reason, chg_session_id, event_ts_ms, stat),
	TP_STRUCT__entry(
		__string(type_reason, type_reason)
		__string(flag_reason, flag_reason)
		__field(s64, chg_session_id)
		__field(s64, event_ts_ms)
		__string(battery_type, stat->battery_type ? stat->battery_type : "")
		__field(int, curr_uisoc)
		__field(int, curr_soc)
		__field(int, load_uisoc_soc_gap)
		__field(int, pre_vbatt)
		__field(int, curr_vbatt)
		__field(int, pre_time_utc)
		__field(int, curr_time_utc)
		__field(int, charger_exist)
		__field(int, curr_smooth_soc)
		__field(int, curr_fcc)
		__field(int, curr_rm)
		__field(int, batt_current)
		__field(int, soc_load)
		__field(int, judge_curr_soc)
	),
	TP_fast_assign(
		OPLUS_CHG_ASSIGN_STR(type_reason, type_reason);
		OPLUS_CHG_ASSIGN_STR(flag_reason, flag_reason);
		__entry->chg_session_id = chg_session_id;
		__entry->event_ts_ms = event_ts_ms;
		OPLUS_CHG_ASSIGN_STR(battery_type,
				     stat->battery_type ? stat->battery_type : "");
		__entry->curr_uisoc = stat->curr_uisoc;
		__entry->curr_soc = stat->curr_soc;
		__entry->load_uisoc_soc_gap = stat->load_uisoc_soc_gap;
		__entry->pre_vbatt = stat->pre_vbatt;
		__entry->curr_vbatt = stat->curr_vbatt;
		__entry->pre_time_utc = stat->pre_time_utc;
		__entry->curr_time_utc = stat->curr_time_utc;
		__entry->charger_exist = stat->charger_exist;
		__entry->curr_smooth_soc = stat->curr_smooth_soc;
		__entry->curr_fcc = stat->curr_fcc;
		__entry->curr_rm = stat->curr_rm;
		__entry->batt_current = stat->batt_current;
		__entry->soc_load = stat->soc_load;
		__entry->judge_curr_soc = stat->judge_curr_soc;
	),
	TP_printk("type_reason:%s flag_reason:%s chg_session_id:%lld event_ts_ms:%lld battery_type:%s curr_uisoc:%d curr_soc:%d load_uisoc_soc_gap:%d pre_vbatt:%d curr_vbatt:%d pre_time_utc:%d curr_time_utc:%d charger_exist:%d curr_smooth_soc:%d curr_fcc:%d curr_rm:%d current:%d soc_load:%d judge_curr_soc:%d",
		__get_str(type_reason), __get_str(flag_reason),
		(long long)__entry->chg_session_id,
		(long long)__entry->event_ts_ms,
		__get_str(battery_type), __entry->curr_uisoc, __entry->curr_soc,
		__entry->load_uisoc_soc_gap, __entry->pre_vbatt, __entry->curr_vbatt,
		__entry->pre_time_utc, __entry->curr_time_utc, __entry->charger_exist,
		__entry->curr_smooth_soc, __entry->curr_fcc, __entry->curr_rm,
		__entry->batt_current, __entry->soc_load, __entry->judge_curr_soc)
);

TRACE_EVENT(chg_soc_jump_stat,
	TP_PROTO(const char *type_reason, const char *flag_reason,
		 s64 chg_session_id, s64 event_ts_ms,
		 const struct chg_soc_jump_stat_info *stat),
	TP_ARGS(type_reason, flag_reason, chg_session_id, event_ts_ms, stat),
	TP_STRUCT__entry(
		__string(type_reason, type_reason)
		__string(flag_reason, flag_reason)
		__field(s64, chg_session_id)
		__field(s64, event_ts_ms)
		__string(battery_type, stat->battery_type ? stat->battery_type : "")
		__field(int, curr_soc)
		__field(int, pre_soc)
		__field(int, curr_soc_pre_soc_gap)
		__field(int, pre_vbatt)
		__field(int, curr_vbatt)
		__field(int, pre_time_utc)
		__field(int, curr_time_utc)
		__field(int, kernel_diff_t)
		__field(int, charger_exist)
		__field(int, avg_current)
		__field(int, batt_current)
		__field(int, pre_fcc)
		__field(int, pre_rm)
		__field(int, curr_fcc)
		__field(int, curr_rm)
		__field(int, pre_batt_temp)
		__field(int, curr_batt_temp)
	),
	TP_fast_assign(
		OPLUS_CHG_ASSIGN_STR(type_reason, type_reason);
		OPLUS_CHG_ASSIGN_STR(flag_reason, flag_reason);
		__entry->chg_session_id = chg_session_id;
		__entry->event_ts_ms = event_ts_ms;
		OPLUS_CHG_ASSIGN_STR(battery_type,
				     stat->battery_type ? stat->battery_type : "");
		__entry->curr_soc = stat->curr_soc;
		__entry->pre_soc = stat->pre_soc;
		__entry->curr_soc_pre_soc_gap = stat->curr_soc_pre_soc_gap;
		__entry->pre_vbatt = stat->pre_vbatt;
		__entry->curr_vbatt = stat->curr_vbatt;
		__entry->pre_time_utc = stat->pre_time_utc;
		__entry->curr_time_utc = stat->curr_time_utc;
		__entry->kernel_diff_t = stat->kernel_diff_t;
		__entry->charger_exist = stat->charger_exist;
		__entry->avg_current = stat->avg_current;
		__entry->batt_current = stat->batt_current;
		__entry->pre_fcc = stat->pre_fcc;
		__entry->pre_rm = stat->pre_rm;
		__entry->curr_fcc = stat->curr_fcc;
		__entry->curr_rm = stat->curr_rm;
		__entry->pre_batt_temp = stat->pre_batt_temp;
		__entry->curr_batt_temp = stat->curr_batt_temp;
	),
	TP_printk("type_reason:%s flag_reason:%s chg_session_id:%lld event_ts_ms:%lld battery_type:%s curr_soc:%d pre_soc:%d curr_soc_pre_soc_gap:%d pre_vbatt:%d curr_vbatt:%d pre_time_utc:%d curr_time_utc:%d kernel_diff_t:%d charger_exist:%d avg_current:%d current:%d pre_fcc:%d pre_rm:%d curr_fcc:%d curr_rm:%d pre_batt_temp:%d curr_batt_temp:%d",
		__get_str(type_reason), __get_str(flag_reason),
		(long long)__entry->chg_session_id,
		(long long)__entry->event_ts_ms,
		__get_str(battery_type), __entry->curr_soc, __entry->pre_soc,
		__entry->curr_soc_pre_soc_gap, __entry->pre_vbatt, __entry->curr_vbatt,
		__entry->pre_time_utc, __entry->curr_time_utc, __entry->kernel_diff_t,
		__entry->charger_exist, __entry->avg_current, __entry->batt_current,
		__entry->pre_fcc, __entry->pre_rm, __entry->curr_fcc, __entry->curr_rm,
		__entry->pre_batt_temp, __entry->curr_batt_temp)
);

TRACE_EVENT(chg_uisoc_jump_stat,
	TP_PROTO(const char *type_reason, const char *flag_reason,
		 s64 chg_session_id, s64 event_ts_ms,
		 const struct chg_uisoc_jump_stat_info *stat),
	TP_ARGS(type_reason, flag_reason, chg_session_id, event_ts_ms, stat),
	TP_STRUCT__entry(
		__string(type_reason, type_reason)
		__string(flag_reason, flag_reason)
		__field(s64, chg_session_id)
		__field(s64, event_ts_ms)
		__string(battery_type, stat->battery_type ? stat->battery_type : "")
		__field(int, curr_uisoc)
		__field(int, pre_uisoc)
		__field(int, curr_uisoc_pre_uisoc_gap)
		__field(int, pre_vbatt)
		__field(int, curr_vbatt)
		__field(int, pre_time_utc)
		__field(int, curr_time_utc)
		__field(int, kernel_diff_t)
		__field(int, charger_exist)
		__field(int, avg_current)
		__field(int, batt_current)
		__field(int, pre_fcc)
		__field(int, pre_rm)
		__field(int, curr_fcc)
		__field(int, curr_rm)
	),
	TP_fast_assign(
		OPLUS_CHG_ASSIGN_STR(type_reason, type_reason);
		OPLUS_CHG_ASSIGN_STR(flag_reason, flag_reason);
		__entry->chg_session_id = chg_session_id;
		__entry->event_ts_ms = event_ts_ms;
		OPLUS_CHG_ASSIGN_STR(battery_type,
				     stat->battery_type ? stat->battery_type : "");
		__entry->curr_uisoc = stat->curr_uisoc;
		__entry->pre_uisoc = stat->pre_uisoc;
		__entry->curr_uisoc_pre_uisoc_gap = stat->curr_uisoc_pre_uisoc_gap;
		__entry->pre_vbatt = stat->pre_vbatt;
		__entry->curr_vbatt = stat->curr_vbatt;
		__entry->pre_time_utc = stat->pre_time_utc;
		__entry->curr_time_utc = stat->curr_time_utc;
		__entry->kernel_diff_t = stat->kernel_diff_t;
		__entry->charger_exist = stat->charger_exist;
		__entry->avg_current = stat->avg_current;
		__entry->batt_current = stat->batt_current;
		__entry->pre_fcc = stat->pre_fcc;
		__entry->pre_rm = stat->pre_rm;
		__entry->curr_fcc = stat->curr_fcc;
		__entry->curr_rm = stat->curr_rm;
	),
	TP_printk("type_reason:%s flag_reason:%s chg_session_id:%lld event_ts_ms:%lld battery_type:%s curr_uisoc:%d pre_uisoc:%d curr_uisoc_pre_uisoc_gap:%d pre_vbatt:%d curr_vbatt:%d pre_time_utc:%d curr_time_utc:%d kernel_diff_t:%d charger_exist:%d avg_current:%d current:%d pre_fcc:%d pre_rm:%d curr_fcc:%d curr_rm:%d",
		__get_str(type_reason), __get_str(flag_reason),
		(long long)__entry->chg_session_id,
		(long long)__entry->event_ts_ms,
		__get_str(battery_type), __entry->curr_uisoc, __entry->pre_uisoc,
		__entry->curr_uisoc_pre_uisoc_gap, __entry->pre_vbatt, __entry->curr_vbatt,
		__entry->pre_time_utc, __entry->curr_time_utc, __entry->kernel_diff_t,
		__entry->charger_exist, __entry->avg_current, __entry->batt_current,
		__entry->pre_fcc, __entry->pre_rm, __entry->curr_fcc, __entry->curr_rm)
);

TRACE_EVENT(chg_uisoc_to_soc_jump_stat,
	TP_PROTO(const char *type_reason, const char *flag_reason,
		 s64 chg_session_id, s64 event_ts_ms,
		 const struct chg_uisoc_to_soc_jump_stat_info *stat),
	TP_ARGS(type_reason, flag_reason, chg_session_id, event_ts_ms, stat),
	TP_STRUCT__entry(
		__string(type_reason, type_reason)
		__string(flag_reason, flag_reason)
		__field(s64, chg_session_id)
		__field(s64, event_ts_ms)
		__string(battery_type, stat->battery_type ? stat->battery_type : "")
		__field(int, curr_uisoc)
		__field(int, curr_soc)
		__field(int, curr_uisoc_curr_soc_gap)
		__field(int, pre_vbatt)
		__field(int, curr_vbatt)
		__field(int, pre_time_utc)
		__field(int, curr_time_utc)
		__field(int, kernel_diff_t)
		__field(int, charger_exist)
		__field(int, curr_smooth_soc)
		__field(int, avg_current)
		__field(int, batt_current)
		__field(int, pre_fcc)
		__field(int, pre_rm)
		__field(int, curr_fcc)
		__field(int, curr_rm)
	),
	TP_fast_assign(
		OPLUS_CHG_ASSIGN_STR(type_reason, type_reason);
		OPLUS_CHG_ASSIGN_STR(flag_reason, flag_reason);
		__entry->chg_session_id = chg_session_id;
		__entry->event_ts_ms = event_ts_ms;
		OPLUS_CHG_ASSIGN_STR(battery_type,
				     stat->battery_type ? stat->battery_type : "");
		__entry->curr_uisoc = stat->curr_uisoc;
		__entry->curr_soc = stat->curr_soc;
		__entry->curr_uisoc_curr_soc_gap = stat->curr_uisoc_curr_soc_gap;
		__entry->pre_vbatt = stat->pre_vbatt;
		__entry->curr_vbatt = stat->curr_vbatt;
		__entry->pre_time_utc = stat->pre_time_utc;
		__entry->curr_time_utc = stat->curr_time_utc;
		__entry->kernel_diff_t = stat->kernel_diff_t;
		__entry->charger_exist = stat->charger_exist;
		__entry->curr_smooth_soc = stat->curr_smooth_soc;
		__entry->avg_current = stat->avg_current;
		__entry->batt_current = stat->batt_current;
		__entry->pre_fcc = stat->pre_fcc;
		__entry->pre_rm = stat->pre_rm;
		__entry->curr_fcc = stat->curr_fcc;
		__entry->curr_rm = stat->curr_rm;
	),
	TP_printk("type_reason:%s flag_reason:%s chg_session_id:%lld event_ts_ms:%lld battery_type:%s curr_uisoc:%d curr_soc:%d curr_uisoc_curr_soc_gap:%d pre_vbatt:%d curr_vbatt:%d pre_time_utc:%d curr_time_utc:%d kernel_diff_t:%d charger_exist:%d curr_smooth_soc:%d avg_current:%d current:%d pre_fcc:%d pre_rm:%d curr_fcc:%d curr_rm:%d",
		__get_str(type_reason), __get_str(flag_reason),
		(long long)__entry->chg_session_id,
		(long long)__entry->event_ts_ms,
		__get_str(battery_type), __entry->curr_uisoc, __entry->curr_soc,
		__entry->curr_uisoc_curr_soc_gap, __entry->pre_vbatt, __entry->curr_vbatt,
		__entry->pre_time_utc, __entry->curr_time_utc, __entry->kernel_diff_t,
		__entry->charger_exist, __entry->curr_smooth_soc, __entry->avg_current,
		__entry->batt_current, __entry->pre_fcc, __entry->pre_rm,
		__entry->curr_fcc, __entry->curr_rm)
);

TRACE_EVENT(chg_ui_grid_jump_stat,
	TP_PROTO(const char *type_reason, const char *flag_reason,
		 s64 chg_session_id, s64 event_ts_ms,
		 const struct chg_ui_grid_jump_stat_info *stat),
	TP_ARGS(type_reason, flag_reason, chg_session_id, event_ts_ms, stat),
	TP_STRUCT__entry(
		__string(type_reason, type_reason)
		__string(flag_reason, flag_reason)
		__field(s64, chg_session_id)
		__field(s64, event_ts_ms)
		__string(battery_type, stat->battery_type ? stat->battery_type : "")
		__string(err_reason, stat->err_reason ? stat->err_reason : "")
		__field(int, ui_soc1)
		__field(int, ui_soc2)
		__field(int, ui_soc_jump)
		OPLUS_CHG_GRID_SNAP__ENTRY(s1)
		OPLUS_CHG_GRID_SNAP__ENTRY(s2)
	),
	TP_fast_assign(
		OPLUS_CHG_ASSIGN_STR(type_reason, type_reason);
		OPLUS_CHG_ASSIGN_STR(flag_reason, flag_reason);
		__entry->chg_session_id = chg_session_id;
		__entry->event_ts_ms = event_ts_ms;
		OPLUS_CHG_ASSIGN_STR(battery_type,
				     stat->battery_type ? stat->battery_type : "");
		OPLUS_CHG_ASSIGN_STR(err_reason,
				     stat->err_reason ? stat->err_reason : "");
		__entry->ui_soc1 = stat->ui_soc1;
		__entry->ui_soc2 = stat->ui_soc2;
		__entry->ui_soc_jump = stat->ui_soc_jump;
		OPLUS_CHG_GRID_SNAP_ASSIGN(s1, stat->s1);
		OPLUS_CHG_GRID_SNAP_ASSIGN(s2, stat->s2);
	),
	TP_printk("type_reason:%s flag_reason:%s chg_session_id:%lld event_ts_ms:%lld battery_type:%s err_reason:%s ui_soc1:%d ui_soc2:%d ui_soc_jump:%d"
		OPLUS_CHG_GRID_SNAP_FMT("s1") OPLUS_CHG_GRID_SNAP_FMT("s2"),
		__get_str(type_reason), __get_str(flag_reason),
		(long long)__entry->chg_session_id,
		(long long)__entry->event_ts_ms,
		__get_str(battery_type), __get_str(err_reason),
		__entry->ui_soc1, __entry->ui_soc2, __entry->ui_soc_jump,
		OPLUS_CHG_GRID_SNAP_ARGS(s1), OPLUS_CHG_GRID_SNAP_ARGS(s2))
);

TRACE_EVENT(chg_ui_grid_still_stat,
	TP_PROTO(const char *type_reason, const char *flag_reason,
		 s64 chg_session_id, s64 event_ts_ms,
		 const struct chg_ui_grid_still_stat_info *stat),
	TP_ARGS(type_reason, flag_reason, chg_session_id, event_ts_ms, stat),
	TP_STRUCT__entry(
		__string(type_reason, type_reason)
		__string(flag_reason, flag_reason)
		__field(s64, chg_session_id)
		__field(s64, event_ts_ms)
		__string(battery_type, stat->battery_type ? stat->battery_type : "")
		__string(err_reason, stat->err_reason ? stat->err_reason : "")
		__field(int, delta_car_c)
		__field(int, c_nom_mah)
		OPLUS_CHG_GRID_SNAP__ENTRY(snap)
	),
	TP_fast_assign(
		OPLUS_CHG_ASSIGN_STR(type_reason, type_reason);
		OPLUS_CHG_ASSIGN_STR(flag_reason, flag_reason);
		__entry->chg_session_id = chg_session_id;
		__entry->event_ts_ms = event_ts_ms;
		OPLUS_CHG_ASSIGN_STR(battery_type,
				     stat->battery_type ? stat->battery_type : "");
		OPLUS_CHG_ASSIGN_STR(err_reason,
				     stat->err_reason ? stat->err_reason : "");
		__entry->delta_car_c = stat->delta_car_c;
		__entry->c_nom_mah = stat->c_nom_mah;
		OPLUS_CHG_GRID_SNAP_ASSIGN(snap, stat->snap);
	),
	TP_printk("type_reason:%s flag_reason:%s chg_session_id:%lld event_ts_ms:%lld battery_type:%s err_reason:%s delta_car_c:%d c_nom_mah:%d"
		OPLUS_CHG_GRID_SNAP_FMT("snap"),
		__get_str(type_reason), __get_str(flag_reason),
		(long long)__entry->chg_session_id,
		(long long)__entry->event_ts_ms,
		__get_str(battery_type), __get_str(err_reason),
		__entry->delta_car_c, __entry->c_nom_mah,
		OPLUS_CHG_GRID_SNAP_ARGS(snap))
);

TRACE_EVENT(chg_smart_replenish_session_stat,
	TP_PROTO(const char *type_reason, const char *flag_reason,
		 s64 chg_session_id, s64 event_ts_ms,
		 const struct chg_smart_replenish_session_stat_info *stat),
	TP_ARGS(type_reason, flag_reason, chg_session_id, event_ts_ms, stat),
	TP_STRUCT__entry(
		__string(type_reason, type_reason)
		__string(flag_reason, flag_reason)
		__field(s64, chg_session_id)
		__field(s64, event_ts_ms)
		__string(battery_type, stat->battery_type ? stat->battery_type : "")
		__field(s64, repl_start_ts)
		__field(s64, repl_end_ts)
		__field(int, repl_total_car_c_mah)
		__field(int, repl_total_cap_mah)
		__field(int, idle_cnt)
		__field(int, thermal_cnt)
		__field(int, idle_cap_mah)
		__field(int, thermal_cap_mah)
	),
	TP_fast_assign(
		OPLUS_CHG_ASSIGN_STR(type_reason, type_reason);
		OPLUS_CHG_ASSIGN_STR(flag_reason, flag_reason);
		__entry->chg_session_id = chg_session_id;
		__entry->event_ts_ms = event_ts_ms;
		OPLUS_CHG_ASSIGN_STR(battery_type,
				     stat->battery_type ? stat->battery_type : "");
		__entry->repl_start_ts = stat->repl_start_ts;
		__entry->repl_end_ts = stat->repl_end_ts;
		__entry->repl_total_car_c_mah = stat->repl_total_car_c_mah;
		__entry->repl_total_cap_mah = stat->repl_total_cap_mah;
		__entry->idle_cnt = stat->idle_cnt;
		__entry->thermal_cnt = stat->thermal_cnt;
		__entry->idle_cap_mah = stat->idle_cap_mah;
		__entry->thermal_cap_mah = stat->thermal_cap_mah;
	),
	TP_printk("type_reason:%s flag_reason:%s chg_session_id:%lld event_ts_ms:%lld battery_type:%s repl_start_ts:%lld repl_end_ts:%lld repl_total_car_c_mah:%d repl_total_cap_mah:%d idle_cnt:%d thermal_cnt:%d idle_cap_mah:%d thermal_cap_mah:%d",
		__get_str(type_reason), __get_str(flag_reason),
		(long long)__entry->chg_session_id,
		(long long)__entry->event_ts_ms,
		__get_str(battery_type),
		(long long)__entry->repl_start_ts,
		(long long)__entry->repl_end_ts,
		__entry->repl_total_car_c_mah, __entry->repl_total_cap_mah,
		__entry->idle_cnt, __entry->thermal_cnt,
		__entry->idle_cap_mah, __entry->thermal_cap_mah)
);

#endif /* _OPLUS_CHG_TRACK_TRACE_H */

#undef TRACE_INCLUDE_PATH
#define TRACE_INCLUDE_PATH .
#undef TRACE_INCLUDE_FILE
#define TRACE_INCLUDE_FILE oplus_chg_track_trace

/* This part must be outside protection */
#include <trace/define_trace.h>
