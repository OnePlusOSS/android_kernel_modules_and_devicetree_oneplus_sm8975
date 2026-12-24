// SPDX-License-Identifier: GPL-2.0-only
/*
* Copyright (C) 2018-2020 Oplus. All rights reserved.
*/
#ifndef __POWERKEY_MONITOR_H_
#define __POWERKEY_MONITOR_H_

#include <linux/module.h>
#include <linux/fb.h>
#include <linux/notifier.h>
#include <linux/timer.h>
#include <linux/version.h>
#if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 13, 0)
#define del_timer(t)		timer_delete(t)
#define from_timer(var, cb, member) timer_container_of(var, cb, member)
#endif
#include <linux/kthread.h>
#include <asm/uaccess.h>
#include <linux/proc_fs.h>
#include <linux/input.h>
#include <linux/miscdevice.h>
#include <linux/spinlock.h>
#ifdef CONFIG_ARM
#include <linux/sched.h>
#else
#include <linux/wait.h>
#endif
#include <linux/fs.h>
#include <linux/seq_file.h>
#include <linux/uaccess.h>
#include <linux/poll.h>
#include <linux/string.h>
#include <linux/delay.h>
#include <linux/sched/debug.h>
#include <linux/nmi.h>
#include <linux/version.h>
#if IS_MODULE(CONFIG_OPLUS_FEATURE_THEIA)
#include <linux/sysrq.h>
#endif
#include <linux/sched/signal.h>
#include <linux/types.h>
#if IS_ENABLED(CONFIG_DRM_PANEL_NOTIFY) || IS_ENABLED(CONFIG_QCOM_PANEL_EVENT_NOTIFIER)
#include <linux/soc/qcom/panel_event_notifier.h>
#include <drm/drm_panel.h>
#endif
#if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 12, 0)
#include "../../include/theia_send_event.h"
#else
#include <soc/oplus/dfr/theia_send_event.h>
#endif

/* Only CONFIG_DRM_PANEL_NOTIFY or CONFIG_QCOM_PANEL_EVENT_NOTIFIER seperates BLANK event and UNBLANK event */
/* CONFIG_DRM_PANEL_NOTIFY for msm-5.10
 * CONFIG_QCOM_PANEL_EVENT_NOTIFIER is for msm-5.15
 * CONFIG_DRM_MSM for msm-5.4 or early
 * the other for mtk before gki2.0
 */
#if IS_ENABLED(CONFIG_DRM_PANEL_NOTIFY) || IS_ENABLED(CONFIG_QCOM_PANEL_EVENT_NOTIFIER)
#define THEIA_PANEL_BLANK_EVENT              DRM_PANEL_EVENT_BLANK
#define THEIA_PANEL_EARLY_BLANK_EVENT        DRM_PANEL_EVENT_BLANK_LP
#define THEIA_PANEL_UNBLANK_EVENT            DRM_PANEL_EVENT_UNBLANK
#define THEIA_PANEL_UNBLANK_VALUE            DRM_PANEL_EVENT_UNBLANK
#define THEIA_PANEL_BLANK_VALUE              DRM_PANEL_EVENT_BLANK
#define THEIA_PANEL_BACKLIGHT_EVENT          DRM_PANEL_EVENT_BACKLIGHT
#endif

#define SYSTEM_ID 20120
#define PWKKEY_DCS_TAG                      "CriticalLog"
#define PWKKEY_DCS_EVENTID                  "Theia"
#define PWKKEY_BLACK_SCREEN_DCS_LOGTYPE     "black_screen_monitor"
#define PWKKEY_BRIGHT_SCREEN_DCS_LOGTYPE    "bright_screen_monitor"

#if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 18, 0)
#define theia_timer_delete(t) timer_delete(t)
#else
#define theia_timer_delete(t) del_timer(t)
#endif

#define BRIGHT_STATUS_INIT                1
#define BRIGHT_STATUS_INIT_FAIL           2
#define BRIGHT_STATUS_INIT_SUCCEES        3
#define BRIGHT_STATUS_CHECK_ENABLE        4
#define BRIGHT_STATUS_CHECK_DISABLE       5
#define BRIGHT_STATUS_CHECK_DEBUG         6

struct pwrkey_monitor_data {
	int is_panic;
	int status;
	int blank;
	int get_log;
	unsigned int timeout_ms;
	unsigned int error_count;
	struct timer_list timer;
	struct work_struct error_happen_work;
#if IS_ENABLED(CONFIG_DRM_PANEL_NOTIFY) || IS_ENABLED(CONFIG_QCOM_PANEL_EVENT_NOTIFIER)
	bool is_fold_dev;
	struct drm_panel *active_panel;
	struct drm_panel *active_panel_second;
	void *cookie;
	void *cookie_second;
#endif
	char error_id[64]; /*format: systemserver_pid:time_sec:time_usec*/
};

#define BLACK_STATUS_INIT                 1
#define BLACK_STATUS_INIT_FAIL            2
#define BLACK_STATUS_INIT_SUCCEES         3
#define BLACK_STATUS_CHECK_ENABLE         4
#define BLACK_STATUS_CHECK_DISABLE        5
#define BLACK_STATUS_CHECK_DEBUG          6

extern struct pwrkey_monitor_data g_bright_data;
extern struct pwrkey_monitor_data g_black_data;
extern struct pwrkey_monitor_data g_recovery_data;

void bright_screen_check_init(void);
void bright_screen_exit(void);
void black_screen_check_init(void);
void black_screen_exit(void);
void theia_pwk_stage_start(char *reason);
void theia_pwk_stage_end(char *reason);
void send_black_screen_dcs_msg(void);
ssize_t get_last_pwkey_stage(char *buf);
ssize_t get_pwkey_stages(char *buf);
void record_stage(const char *buf);
int get_systemserver_pid(void);
long get_timestamp_ms(void);
bool is_slowkernel_skip(void);
void set_timer_started(bool enable);
void doPanic(void);
void recovery_timer_func(struct timer_list *t);
void theia_send_event_init(void);
void theia_send_event_exit(void);
#if IS_ENABLED(CONFIG_DRM_PANEL_NOTIFY) || IS_ENABLED(CONFIG_QCOM_PANEL_EVENT_NOTIFIER)
int br_register_panel_event_notify(void);
int br_register_panel_second_event_notify(void);
#endif
bool is_system_boot_completed(void);
bool theia_lcdinfo_handler_debug_skip(void);
int theia_get_brightness(void);
void theia_update_brightness(int brightness);
void theia_bright_lcdinfo_handler(int brightness);
void theia_black_lcdinfo_handler(int brightness);
#endif /* __POWERKEY_MONITOR_H_ */
