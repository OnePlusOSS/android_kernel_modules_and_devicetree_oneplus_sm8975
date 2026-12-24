/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Comm operations consumed by the smart replenish policy.
 *
 * This is a feature-private bridge header shared only by
 * oplus_chg_smart_replenish.c and oplus_chg_comm.c.
 */
#ifndef __OPLUS_CHG_SMART_REPLENISH_COMM_OPS_H__
#define __OPLUS_CHG_SMART_REPLENISH_COMM_OPS_H__

#include <oplus_chg_comm.h>

struct oplus_smart_replenish_status {
	bool wired_online;
	bool wls_online;
	enum oplus_temp_region temp_region;
	int batt_cc;
	int batt_temp;
	bool chging_over_time;
	bool anti_expansion_warning;
	bool anti_expansion_error;
	bool slow_chg_enable;
	bool sw_full;
	bool hw_full_by_sw;
	bool vooc_charging;
	bool vooc_by_normal_path;
	bool fastchg_full;
	bool mmi_allows_start;
	bool rechging;
	bool ufcs_charging;
	bool pps_charging;
	bool wls_fastchg;
};

int oplus_comm_replenish_get_eff_fv_mv(struct oplus_mms *topic,
				       enum oplus_temp_region region);
int oplus_comm_replenish_get_batt_rm(struct oplus_mms *topic);
int oplus_comm_replenish_get_car_c_mah(struct oplus_mms *topic);
bool oplus_comm_replenish_fill_status(struct oplus_mms *topic,
				      struct oplus_smart_replenish_status *st);
void oplus_comm_replenish_resume_charging(struct oplus_mms *topic,
					  enum oplus_temp_region fv_region);
void oplus_comm_replenish_finish_session(struct oplus_mms *topic);

#endif /* __OPLUS_CHG_SMART_REPLENISH_COMM_OPS_H__ */
