/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (C) 2020-2026 Oplus. All rights reserved.
 */

#ifndef __OPLUS_CHG_SMART_REPLENISH_H__
#define __OPLUS_CHG_SMART_REPLENISH_H__

#include <linux/device.h>
#include <linux/of.h>
#include <linux/proc_fs.h>
#include <oplus_chg_comm.h>

enum oplus_smart_replenish_state {
	OPLUS_REPLENISH_STATE_IDLE = 0,
	OPLUS_REPLENISH_STATE_WAIT_IDLE,
	OPLUS_REPLENISH_STATE_WAIT_THERMAL,
	OPLUS_REPLENISH_STATE_ACTIVE,
};

struct oplus_smart_replenish;

struct oplus_smart_replenish *
oplus_smart_replenish_attach(struct oplus_mms *comm_topic,
			     struct device *dev,
			     struct device_node *node);
void oplus_smart_replenish_detach(struct oplus_smart_replenish *replenish);
void oplus_smart_replenish_on_batt_full(struct oplus_smart_replenish *replenish);
void oplus_smart_replenish_on_temp_region_changed(struct oplus_smart_replenish *replenish,
						  enum oplus_temp_region prev,
						  enum oplus_temp_region curr);
void oplus_smart_replenish_on_charger_offline(struct oplus_smart_replenish *replenish);
void oplus_smart_replenish_on_rechg_start(struct oplus_smart_replenish *replenish);
bool oplus_smart_replenish_is_active(struct oplus_smart_replenish *replenish);
enum oplus_smart_replenish_state
oplus_smart_replenish_get_state(struct oplus_smart_replenish *replenish);
int oplus_smart_replenish_debug_proc_init(struct proc_dir_entry *parent,
					  struct oplus_smart_replenish *replenish);
void oplus_smart_replenish_debug_proc_remove(struct oplus_smart_replenish *replenish);

#endif /* __OPLUS_CHG_SMART_REPLENISH_H__ */
