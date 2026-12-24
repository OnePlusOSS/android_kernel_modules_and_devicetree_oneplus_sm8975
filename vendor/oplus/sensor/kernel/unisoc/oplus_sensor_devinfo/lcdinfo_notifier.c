/* SPDX-License-Identifier: GPL-2.0-only  */
/*
 * LCD info notifier for Unisoc platform
 * This file implements the LCD info notification chain
 */
#include <linux/notifier.h>
#include <linux/export.h>
#include <linux/module.h>

static BLOCKING_NOTIFIER_HEAD(lcdinfo_notifier_list);

int register_lcdinfo_notifier(struct notifier_block *nb)
{
	if (!nb) {
		return -EINVAL;
	}
	return blocking_notifier_chain_register(&lcdinfo_notifier_list, nb);
}
EXPORT_SYMBOL(register_lcdinfo_notifier);

int unregister_lcdinfo_notifier(struct notifier_block *nb)
{
	if (!nb) {
		return -EINVAL;
	}
	return blocking_notifier_chain_unregister(&lcdinfo_notifier_list, nb);
}
EXPORT_SYMBOL(unregister_lcdinfo_notifier);

/* Notification function (needs to be called by LCD driver or other modules) */
int notify_lcdinfo_change(unsigned long event, void *data)
{
	return blocking_notifier_call_chain(&lcdinfo_notifier_list, event, data);
}
EXPORT_SYMBOL(notify_lcdinfo_change);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("LCD info notifier for Unisoc platform");
