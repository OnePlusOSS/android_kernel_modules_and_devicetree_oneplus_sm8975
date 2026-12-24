/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Opaque comm-side hooks used by the smart replenish bridge.
 *
 * Keep struct oplus_chg_comm private to oplus_chg_comm.c.  This header only
 * exposes the narrow accessors needed by oplus_chg_comm_replenish_bridge.c.
 */
#ifndef __OPLUS_CHG_COMM_REPLENISH_BRIDGE_H__
#define __OPLUS_CHG_COMM_REPLENISH_BRIDGE_H__

#include <linux/device.h>
#include <linux/proc_fs.h>
#include <oplus_mms.h>

struct oplus_chg_comm;
struct oplus_smart_replenish;

void oplus_comm_smart_replenish_init(struct oplus_chg_comm *chip);
void oplus_comm_smart_replenish_on_chg_stopped_full(struct oplus_chg_comm *chip);
void oplus_comm_smart_replenish_notify_rechg_start(struct oplus_chg_comm *chip);

struct device *oplus_comm_replenish_get_dev(struct oplus_chg_comm *chip);
struct oplus_mms *oplus_comm_replenish_get_comm_topic(struct oplus_chg_comm *chip);
struct proc_dir_entry *oplus_comm_replenish_get_charger_proc(struct oplus_chg_comm *chip);
struct oplus_smart_replenish *
oplus_comm_replenish_get_policy(struct oplus_chg_comm *chip);
void oplus_comm_replenish_set_policy(struct oplus_chg_comm *chip,
				     struct oplus_smart_replenish *replenish);

#endif /* __OPLUS_CHG_COMM_REPLENISH_BRIDGE_H__ */
