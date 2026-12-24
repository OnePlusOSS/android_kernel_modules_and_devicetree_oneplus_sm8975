// SPDX-License-Identifier: GPL-2.0-only
/*
 * Smart replenish comm bridge entry points.
 *
 * This file intentionally treats struct oplus_chg_comm as opaque.  Field
 * access remains in oplus_chg_comm.c through the narrow accessor interface.
 */
#define pr_fmt(fmt) "[CHG_COMM_RPL]([%s][%d]): " fmt, __func__, __LINE__

#include <linux/of.h>

#include <oplus_chg.h>
#include <oplus_chg_smart_replenish.h>
#include <oplus_mms_gauge.h>

#include "oplus_chg_comm_replenish_bridge.h"

void oplus_comm_smart_replenish_on_chg_stopped_full(struct oplus_chg_comm *chip)
{
	oplus_smart_replenish_on_batt_full(
		oplus_comm_replenish_get_policy(chip));
}

void oplus_comm_smart_replenish_notify_rechg_start(struct oplus_chg_comm *chip)
{
	oplus_smart_replenish_on_rechg_start(oplus_comm_replenish_get_policy(chip));
}

void oplus_comm_smart_replenish_init(struct oplus_chg_comm *chip)
{
	struct oplus_smart_replenish *replenish;
	struct proc_dir_entry *charger_proc;
	struct oplus_mms *comm_topic;
	struct device *dev;
	struct device_node *node;

	dev = oplus_comm_replenish_get_dev(chip);
	comm_topic = oplus_comm_replenish_get_comm_topic(chip);
	if (!chip || !dev || !comm_topic)
		return;

	oplus_comm_replenish_set_policy(chip, NULL);
	node = oplus_get_node_by_type(dev->of_node);
	if (!node) {
		chg_info("smart replenish: not support, no comm dts node\n");
		return;
	}

	replenish = oplus_smart_replenish_attach(comm_topic, dev, node);
	oplus_comm_replenish_set_policy(chip, replenish);
	if (!replenish)
		return;

	charger_proc = oplus_comm_replenish_get_charger_proc(chip);
	if (charger_proc)
		oplus_smart_replenish_debug_proc_init(charger_proc, replenish);
}
