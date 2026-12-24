// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2023-2026 Oplus. All rights reserved.
 * UFCS powerbank message interface declarations.
 */

#ifndef __OPLUS_CHG_UFCS_POWERBANK_H__
#define __OPLUS_CHG_UFCS_POWERBANK_H__

#include <oplus_chg_ufcs_internal.h>

void oplus_ufcs_powerbank_clear(struct oplus_ufcs *chip);
void oplus_ufcs_powerbank_schedule_clear(struct oplus_ufcs *chip);
void oplus_ufcs_powerbank_clear_if_not_keep(struct oplus_ufcs *chip);

int oplus_ufcs_powerbank_fetch_basic_info(struct oplus_ufcs *chip);
int oplus_ufcs_powerbank_fetch_oplus_info(struct oplus_ufcs *chip);
int oplus_ufcs_powerbank_fetch_realtime_info(struct oplus_ufcs *chip);
void oplus_ufcs_powerbank_format_insert_fixed_msg(struct oplus_ufcs *chip);
int oplus_ufcs_powerbank_fetch_abnormal_info(struct oplus_ufcs *chip);

void oplus_ufcs_update_powerbank_status(struct oplus_ufcs *chip);
void oplus_ufcs_powerbank_cancel_refresh_work(struct oplus_ufcs *chip);
void oplus_ufcs_powerbank_work_init(struct oplus_ufcs *chip);

int oplus_ufcs_update_powerbank_status_item(struct oplus_mms *mms,
					     union mms_msg_data *data);
int oplus_ufcs_update_powerbank_fixed_msg(struct oplus_mms *mms,
					   union mms_msg_data *data);
int oplus_ufcs_update_powerbank_dynamic_msg(struct oplus_mms *mms,
					    union mms_msg_data *data);
int oplus_ufcs_update_powerbank_abnormal_msg(struct oplus_mms *mms,
					     union mms_msg_data *data);
int oplus_ufcs_update_powerbank_track_msg(struct oplus_mms *mms,
					  union mms_msg_data *data);

int oplus_ufcs_powerbank_update_action(struct oplus_mms *topic, int call_name);

#endif /* __OPLUS_CHG_UFCS_POWERBANK_H__ */
