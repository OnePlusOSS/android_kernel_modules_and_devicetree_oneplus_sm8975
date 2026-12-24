/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (c) 2017-2019, 2021 The Linux Foundation. All rights reserved.
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 */

#ifndef _CAM_SENSOR_DEV_H_
#define _CAM_SENSOR_DEV_H_

#include <linux/delay.h>
#include <linux/io.h>
#include <linux/of.h>
#include <linux/module.h>
#include <linux/irqreturn.h>
#include <linux/iommu.h>
#include <linux/timer.h>
#include <linux/kernel.h>
#include <linux/platform_device.h>
#include <linux/hrtimer.h>
#include <media/v4l2-event.h>
#include <media/v4l2-ioctl.h>
#include <media/v4l2-subdev.h>
#include <cam_cci_dev.h>
#include <cam_sensor_cmn_header.h>
#include <cam_subdev.h>
#include <cam_sensor_io.h>
#include "cam_debug_util.h"
#include "cam_context.h"

#define NUM_MASTERS 2
#define NUM_QUEUES 2
#define SENSOR_DRIVER_I2C                          "cam-i2c-sensor"
#define CAMX_SENSOR_DEV_NAME                       "cam-sensor-driver"
#define SENSOR_DRIVER_I3C                          "i3c_camera_sensor"
#define CAM_SENSOR_STREAMON_WORKER_NUM_TASK        1

/* Maximum allowed deferred stream-on time in nanoseconds (200 ms) */
#define CAM_SENSOR_MAX_DEFERRED_STREAM_ON_TIME     200000000

enum cam_sensor_state_t {
	CAM_SENSOR_INIT,
	CAM_SENSOR_HW_STANDBY,
	CAM_SENSOR_ACQUIRE,
	CAM_SENSOR_SW_STANDBY,
	CAM_SENSOR_CONFIG,
	CAM_SENSOR_START,
};

#ifdef OPLUS_FEATURE_CAMERA_COMMON
struct cam_sensor_qsc_setting {
	uint32_t                          qsc_reg_addr;
	uint32_t                          eeprom_slave_addr;
	uint32_t                          qsc_data_size;
	uint32_t                          enable_qsc_write_in_advance;
	uint32_t                          write_qsc_addr;
	bool                              read_qsc_success;
	struct cam_sensor_i2c_reg_setting qsc_setting;
	enum cam_sensor_setting_state     qscsetting_state;
};
#endif

#ifdef OPLUS_FEATURE_CAMERA_COMMON
struct sensor_vsync_info {
	uint32_t                          vsync_enable_reg_addr;
	uint32_t                          vsync_enable;
	uint32_t                          vsync_disable;
};
#endif
/**
 * struct sensor_intf_params
 * @device_hdl: Device Handle
 * @session_hdl: Session Handle
 * @link_hdl: Link Handle
 * @ops: KMD operations
 * @crm_cb: Callback API pointers
 */
struct sensor_intf_params {
	int32_t device_hdl;
	int32_t session_hdl;
	int32_t link_hdl;
	struct cam_req_mgr_kmd_ops ops;
	struct cam_req_mgr_crm_cb *crm_cb;
};

/**
 * struct cam_sensor_dev_res_info
 *
 * @res_index        : The resolution index that gets updated
 *                     during a mode switch
 * @feature_mask     : Feature mask
 * @vc_index         : CSI Virtual Channel (VC) index for this resolution mode
 * @fps              : Frame rate
 * @width            : Pixel width to output to csiphy
 * @height           : Pixel height to output to csiphy
 * request_id        : Request Id
 * @caps             : Specifies capability sensor is configured
 *                     for, (eg, XCFA, HFR), num_exposures and
 *                     PDAF type
 * is_mode_switch    : Flag to indicate if this req is mode switch req
 */
struct cam_sensor_dev_res_info {
	uint16_t   res_index;
	uint16_t   feature_mask;
	uint16_t   vc_index;
	uint32_t   fps;
	uint32_t   width;
	uint32_t   height;
	int64_t    request_id;
	char       caps[64];
	bool       is_mode_switch;
};

/**
 * struct cam_sensor_ctrl_t: Camera control structure
 *
 * @pdev                        : Platform device
 * @sensordata                  : Sensor board Information
 * @of_node                     : Of node ptr
 * @soc_info                    : Soc information
 * @cam_sensor_mutex            : Sensor mutex
 * @sensor_res                  : Sensor resolution index and other info
 *                                accompanying a mode index switch
 * @io_master_info              : Information about the communication master
 * @v4l2_dev_str                : V4L2 device structure
 * @i2c_data                    : Sensor I2C register settings
 * @sensor_info                 : Sensor query cap structure
 * @bridge_intf                 : Bridge interface structure
 * @read_buf_list               : Sensor register read cmd buffer handle list
 * @streamon_timer              : Stream on timer
 * @streamon_worker_ctx         : Stream on worker ctx
 * @expected_streamon_time      : Expected stream on time
 * @additional_defer_time       : Additional defer time
 * @startup_exp_time            : Sensor MIPI wakeup and initialization time before stream on
 * @streamon_boot_ts            : Stream-on boot timestamp (CLOCK_BOOTTIME, ns), captured right
 *                                after the stream-on settings are written, used together with the
 *                                ISP first SOF boot timestamp to measure the stream-on to first-SOF
 *                                latency
 * @latency_excl_startup_sum    : Running sum (ns) of the stream-on to first-SOF latency excluding
 *                                sensor startup, accumulated across camera open sessions to report
 *                                a running average. Reset together with the count on overflow.
 * @latency_excl_startup_cnt    : Number of samples accumulated into @latency_excl_startup_sum
 * @last_updated_req            : Last updated request id
 * @last_applied_req            : Last applied request id
 * @last_applied_done_timestamp : Last applied done timestamp value
 * @req_table                   : Sensor register read cmd buffer handle list
 * @sensor_state                : Sensor states
 * @id                          : Cell Index
 * @streamon_count              : Count to hold the number of times stream on called
 * @streamoff_count             : Count to hold the number of times stream off called
 * @bob_reg_index               : Hold to BoB regulator index
 * @last_flush_req              : Last request to flush
 * @probe_sensor_slave_addr     : Slave address used for probe if not zero
 * @aon_camera_id               : AON Camera ID associated with this sensor
 * @num_batched_frames          : Number batched frames
 * @req_table_wr_idx            : Sensor register read cmd buffer write index
 * @pipeline_delay              : Sensor pipeline delay
 * @modeswitch_delay            : Mode switch delay
 * @is_probe_succeed            : Probe succeeded or not
 * @sensor_probe_addr_type      : Sensor probe address type
 * @sensor_probe_data_type      : Sensor probe data type
 * @device_name                 : Sensor device name
 * @sensor_name                 : Sensor name
 * @bob_pwm_switch              : Boolean flag to switch into PWM mode for BoB regulator
 * @is_stopped_by_user          : Indicate if sensor has been stopped by userland
 * @stream_off_after_eof        : Indicates if sensor needs to stream off after eof
 * @stream_off_on_flush         : Streaming off sensor on flush all call
 * @is_res_info_updated         : Indicate if resolution info is updated
 * @i3c_dev_with_i2c_init       : Flag to indicate i3c device with i2c init
 * @hw_no_ops                   : To determine whether HW operations need to be disabled
 * @hw_no_probe_pw_ops          : To determine whether HW probe power operations need to be disabled
 * @hw_standby_enabled          : Flag to indicate if hw standby enabled
 * @en_req_dump                 : Flag to enable per frame i2c packet dump
 * @streamon_deferred_pending   : Deferred stream on timer/worker is pending
 */
struct cam_sensor_ctrl_t {
	struct platform_device        *pdev;
	struct cam_sensor_board_info  *sensordata;
	struct device_node            *of_node;
	struct cam_hw_soc_info         soc_info;
	struct mutex                   cam_sensor_mutex;
	struct cam_sensor_dev_res_info sensor_res[MAX_PER_FRAME_ARRAY];
	struct camera_io_master        io_master_info;
	struct cam_subdev              v4l2_dev_str;
	struct i2c_data_settings       i2c_data;
	struct  cam_sensor_query_cap   sensor_info;
	struct sensor_intf_params      bridge_intf;
	struct list_head               read_buf_list;
	struct hrtimer                 streamon_timer;
	void                          *streamon_worker_ctx;
	uint64_t                       expected_streamon_time;
	uint64_t                       additional_defer_time;
	uint64_t                       startup_exp_time;
	uint64_t                       streamon_boot_ts;
	uint64_t                       latency_excl_startup_sum;
	uint32_t                       latency_excl_startup_cnt;
	int64_t                        last_updated_req;
	int64_t                        last_applied_req;
	uint64_t                       last_applied_done_timestamp;
	uint64_t                       req_table[MAX_PER_FRAME_ARRAY];
	enum cam_sensor_state_t        sensor_state;
	uint32_t                       id;
	uint32_t                       streamon_count;
	uint32_t                       streamoff_count;
	int                            bob_reg_index;
	uint32_t                       last_flush_req;
	uint32_t                       probe_sensor_slave_addr;
	uint32_t                       aon_camera_id;
	uint32_t                       num_batched_frames;
	int32_t                        req_table_wr_idx;
	uint16_t                       pipeline_delay;
	uint16_t                       modeswitch_delay;
	uint8_t                        is_probe_succeed;
	uint8_t                        sensor_probe_addr_type;
	uint8_t                        sensor_probe_data_type;
	char                           device_name[CAM_CTX_DEV_NAME_MAX_LENGTH];
	char                           sensor_name[CAM_SENSOR_NAME_MAX_SIZE];
	bool                           bob_pwm_switch;
	bool                           is_stopped_by_user;
	bool                           stream_off_after_eof;
	bool                           stream_off_on_flush;
	bool                           is_res_info_updated;
	bool                           i3c_dev_with_i2c_init;
	bool                           hw_no_ops;
	bool                           hw_no_probe_pw_ops;
#ifdef OPLUS_FEATURE_CAMERA_COMMON
	int                            is_support_laser;
	int                            pid;
	struct mutex                   sensor_power_state_mutex;
	struct mutex                   sensor_initsetting_mutex;
	enum cam_oplus_sensor_power_state    sensor_power_state;
	enum cam_sensor_setting_state  sensor_initsetting_state;
	struct task_struct             *sensor_open_thread;
	struct cam_sensor_i2c_reg_setting sensor_init_setting;
	int                            is_support_advancedpowerup;
	struct cam_sensor_qsc_setting  sensor_qsc_setting;
	bool                           is_surpport_wr_continuous;
	uint32_t                       sensor_setting_id;
	bool                           cam_sensor_init_completed;
	uint8_t                        cam_sensor_reg_otp[CAM_OEM_OTP_DATA_MAX_LENGTH];
	uint32_t                       swremosaic_sensor_id;
	uint32_t                       is_need_framedrop;
        uint32_t                       is_need_clk_stretch;
	uint32_t                       streamon_num;
	bool                           need_write_probe_register;
	struct cam_sensor_i2c_reg_setting probe_reg_setting;
	bool                           is_in_high_level;
	struct sensor_vsync_info	   vsync_info;
	int                            rst_gpio;
	int                            is_io_extension_sensor;
#endif
	bool                           hw_standby_enabled;
	bool                           en_req_dump;
	bool                           streamon_deferred_pending;
};

/**
 * @brief : API to register SENSOR hw to platform framework.
 * @return struct platform_device pointer on on success, or ERR_PTR() on error.
 */
int cam_sensor_driver_init(void);

/**
 * @brief : API to remove SENSOR Hw from platform framework.
 */
void cam_sensor_driver_exit(void);

struct completion *cam_sensor_get_i3c_completion(uint32_t index);

#endif /* _CAM_SENSOR_DEV_H_ */
