/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (C) 2018-2020 Oplus. All rights reserved.
 */
/*==============================================================================

FILE:      qcom_enhance_watchdog.h

DESCRIPTION:

=============================================================================*/
#ifndef __OPLUS_QCOM_ENHANCE_WATCHDOG_H__
#define __OPLUS_QCOM_ENHANCE_WATCHDOG_H__
#include <linux/module.h>
#include <linux/sched.h>
#include <linux/kernel_stat.h>
#include <linux/cpu.h>

void oplus_dump_cpu_online_smp_call(void);
void oplus_get_cpu_ping_mask(cpumask_t *pmask, int *cpu_idle_pc_state);
void oplus_dump_wdog_cpu(struct task_struct *w_task);
void oplus_show_utc_time(void);

#endif
