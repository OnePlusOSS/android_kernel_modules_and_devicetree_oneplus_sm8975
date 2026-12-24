/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (c) 2017-2021, The Linux Foundation. All rights reserved.
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 */

#ifndef _CAM_REQ_MGR_DEV_H_
#define _CAM_REQ_MGR_DEV_H_

#include "media/cam_req_mgr.h"

/**
 * enum cam_req_mgr_dev_worker_task_type - task types for the device-level worker
 */
enum cam_req_mgr_dev_worker_task_type {
	CAM_REQ_MGR_DEV_WORKER_TASK_CAMERA_OPEN,
	CAM_REQ_MGR_DEV_WORKER_TASK_CAMERA_CLOSE,
	CAM_REQ_MGR_DEV_WORKER_TASK_INVALID,
};

/**
 * struct cam_req_mgr_dev_task_payload - payload for device-level worker tasks
 *
 * @type: task type (open or close)
 * @info: ioctl payload copied from userspace
 */
struct cam_req_mgr_dev_task_payload {
	enum cam_req_mgr_dev_worker_task_type type;
	struct cam_camera_open_close  info;
};

/**
 * struct cam_req_mgr_device - a camera request manager device
 *
 * @video: pointer to struct video device.
 * @v4l2_dev: pointer to struct v4l2 device.
 * @worker_ctx: device-level serial worker for camera open/close notifications
 * @task_data: pre-allocated payload pool bound to worker_ctx
 * @cam_eventq: event queue
 * @count: number of subdevices registered.
 * @open_cnt: open count of subdev
 * @camera_open_cnt: ref-count of camera open/close lifecycle events
 * @v4l2_sub_ids: bits representing v4l2 event ids subscribed or not
 * @dev_lock: lock for the subdevice count.
 * @cam_lock: per file handle lock; serializes the camera-open/close counter
 *            update with cam_req_mgr_open() and cam_req_mgr_close().
 * @cam_eventq_lock: lock for event queue
 * @state: state of the root device.
 * @shutdown_state: shutdown state
 */
struct cam_req_mgr_device {
	struct video_device                  *video;
	struct v4l2_device                   *v4l2_dev;
	void                                 *worker_ctx;
	struct cam_req_mgr_dev_task_payload  *task_data;
	struct v4l2_fh                       *cam_eventq;
	int                                   count;
	int32_t                               open_cnt;
	int                                   camera_open_cnt;
	uint32_t                              v4l2_sub_ids;
	struct mutex                          dev_lock;
	struct mutex                          cam_lock;
	spinlock_t                            cam_eventq_lock;
	bool                                  state;
	bool                                  shutdown_state;
};

#define CAM_REQ_MGR_GET_PAYLOAD_PTR(ev, type)        \
	(type *)((char *)ev.u.data)

int cam_req_mgr_notify_message(struct cam_req_mgr_message *msg,
	uint32_t id,
	uint32_t type);

/**
 * @brief : API to register REQ_MGR to platform framework.
 * @return struct platform_device pointer on on success, or ERR_PTR() on error.
 */
int cam_req_mgr_init(void);

/**
 * @brief : API to remove REQ_MGR from platform framework.
 */
void cam_req_mgr_exit(void);

/**
 * @brief : API to get V4L2 eventIDs subscribed by UMD.
 */
uint32_t cam_req_mgr_get_id_subscribed(void);

/**
 * @brief : API to record bind latency for each driver.
 */
void cam_record_bind_latency(const char *driver_name, unsigned long time_in_usec);
#endif /* _CAM_REQ_MGR_DEV_H_ */
