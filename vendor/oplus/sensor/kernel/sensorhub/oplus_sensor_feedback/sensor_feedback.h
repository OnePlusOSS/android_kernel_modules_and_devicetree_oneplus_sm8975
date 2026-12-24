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

#define THREAD_WAKEUP  0
#define THREAD_SLEEP   1

#undef	SUBSYS_COUNTS
#define	SUBSYS_COUNTS	(3)

struct sensor_fb_conf {
	uint16_t event_id;
	char *fb_field;
	char *fb_event_id;
};

#include "sensor_fb_event_id/sensor_fb_event_id.h"

struct fd_data {
	int data_x;
	int data_y;
	int data_z;
};

#define EVNET_DATA_LEN 3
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

struct sensor_fb_cxt {
	/*struct miscdevice sensor_fb_dev;*/
	struct platform_device *sensor_fb_dev;
	spinlock_t   rw_lock;
	spinlock_t   rw_lock_log;
	wait_queue_head_t wq;
	struct task_struct *report_task; /*kernel thread*/
        struct task_struct *poll_task;
	uint16_t adsp_event_counts;
	struct fb_event_smem fb_smem;
	uint16_t node_type;
	unsigned long wakeup_flag;
	uint32_t sensor_list[2];
	struct proc_dir_entry  *proc_sns;
        struct delayed_work enable_sensor_work;
        struct hf_client *client;
	bool enable_trace_sensor_err;
};

int scp_notify_store(uint16_t node_type, uint16_t adsp_event_counts);
int procce_special_event_id(unsigned short event_id, int count,
			    struct sensor_fb_cxt *sensor_fb_cxt);

typedef enum {
	LOG_OFF = 0,
	FATAL = 1,
	ERROR = 2,
	INFO = 3,
	DEBUG = 4,
	MAX_LOG_LEVEL
} log_level_t;

typedef struct {
	log_level_t log_level;
} sensor_log_module_t;

typedef struct {
	sensor_log_module_t sensors[SENSOR_TYPE_SENSOR_MAX];
} log_center_t;

#endif /*__SENSOR_FEEDBACK_H__*/
