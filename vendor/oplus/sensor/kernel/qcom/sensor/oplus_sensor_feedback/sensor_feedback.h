// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2018-2020 Oplus. All rights reserved.
 */
#ifndef __SENSOR_FEEDBACK_H__
#define __SENSOR_FEEDBACK_H__

#include <linux/miscdevice.h>
#ifdef CONFIG_ARM
#include <linux/sched.h>
#else
#include <linux/wait.h>
#endif
#include <linux/spinlock.h>
#include <linux/workqueue.h>
#include <linux/kobject.h>
#include <linux/sched.h>
#include <linux/types.h>
#include <linux/param.h>
#include <linux/proc_fs.h>
#include <linux/time.h>
#ifdef CONFIG_DRM_MSM
#include <linux/msm_drm_notify.h>
#endif

#ifdef CONFIG_FB
#include <linux/fb.h>
#include <linux/notifier.h>
#endif

#define THREAD_WAKEUP  0
#define THREAD_SLEEP   1

#undef	SUBSYS_COUNTS
#define	SUBSYS_COUNTS	(3)

#undef	SLEEP_INFO_CNT
#define	SLEEP_INFO_CNT	(48)

struct sensor_fb_conf {
	uint16_t event_id;
	char *fb_field;
	char *fb_event_id;
};

enum {
	REQ_SSR_HAL = 1,
	REQ_DEBUG_SLEEP_RATIO = 2,
	REQ_SSR_SLEEP_RATIO = 3,
	REQ_SSR_GLINK = 4,
	REQ_SSC_POWER_INFO = 5,
};

enum {
	SCREEN_INIT = 0,
	SCREEN_ON = 1,
	SCREEN_OFF = 2,
};

#include "sensor_fb_event_id/sensor_fb_event_id.h"

struct subsystem_desc {
	u64 subsys_sleep_time_s;  //ts
	u64 subsys_sleep_time_p;  //ts
	uint64_t ap_sleep_time_s; //ms
	uint64_t ap_sleep_time_p; //ms
	uint64_t subsys_sleep_ratio;
	char *subsys_name;
	int is_err;
};

struct fd_data {
	int data_x;
	int data_y;
	int data_z;
	int data_1;
	int data_2;
};

#define EVNET_DATA_LEN 5
struct sns_fb_event {
	unsigned short event_id;
	unsigned int count;
	unsigned int name;
	union {
		int buff[EVNET_DATA_LEN];
		struct fd_data data;
	};
};


#define EVNET_NUM_MAX 109
struct fb_event_smem {
	struct sns_fb_event event[EVNET_NUM_MAX];
};


enum {
	WAKE_UP,
	NO_WAKEUP,
	DELIVERY_TYPE_MAX,
};

enum {
	SSC,
	APSS,
	ADSP,
	MDSP,
	CDSP,
	NCS,
	PROC_TYPE_MAX,
};

enum {
	MSG_ID_513,
	MSG_ID_514,
	MSG_ID_OTHER,
	MSG_ID_MAX,
};

struct delivery_type {
	char *name;
	int type;
};

struct proc_type {
	char *name;
	int type;
};

struct req_msg_id {
	char *name;
	int type;
};

struct subsys_sleep_info {
	char *name;
	uint64_t arr[SLEEP_INFO_CNT];
	uint64_t max;
	uint64_t min;
	uint64_t avr;
};

struct subsys_sleep_stats {
	int count;
	struct subsys_sleep_info sleep_info[SUBSYS_COUNTS];
	uint64_t time_s;
};

struct sensor_fb_cxt {
	/*struct miscdevice sensor_fb_dev;*/
	struct platform_device *sensor_fb_dev;
	spinlock_t   rw_lock;
	wait_queue_head_t wq;
	struct notifier_block fb_notif;
	struct subsystem_desc subsystem_desc[SUBSYS_COUNTS];
	struct task_struct *report_task; /*kernel thread*/
	uint16_t adsp_event_counts;
	struct fb_event_smem fb_smem;
	uint16_t node_type;
	unsigned long wakeup_flag;
	uint32_t sensor_list[2];
	struct proc_dir_entry  *proc_sns;
	bool enable_trace_sensor_err;
};
#endif /*__SENSOR_FEEDBACK_H__*/

void send_uevent_to_fb(int monitor_info);
#if IS_ENABLED(CONFIG_OPLUS_SENSOR_DRM_PANEL_NOTIFY)
void ssc_fb_set_screen_status(int status);
#endif /*CONFIG_OPLUS_SENSOR_DRM_PANEL_NOTIFY*/

