/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (C) 2018-2020 Oplus. All rights reserved.
 *
 * Health report string macros for chips directory
 * This file contains all macro definitions used in hbp_healthinfo_report
 * and hbp_dev_healthinfo_report functions within chips directory
 */

#ifndef _CHIPS_HEALTHINFO_REPORT_H_
#define _CHIPS_HEALTHINFO_REPORT_H_

#include "../hbp_healthinfo.h"

#define CHIPS_REPORT_FP_AREA_NOT_MATCH                "fingerprint_area_not_match_count"
#define CHIPS_REPORT_FP_ANOTHER_ON_NON_FP             "another_finger_on_non-fingerprint_zone_count"
#define CHIPS_REPORT_FP_DOWN_BEFORE_ENABLE            "fingerprint_down_before_fp_enable_count"
#define CHIPS_REPORT_FP_XY_NOT_MATCH                  "fingerprint_x_y_not_match_count"
#define CHIPS_REPORT_FP_OUT_MOVE_IN                   "fingerprint_out_move_in_count"

/* Vendor-neutral chip driver health reports (shared THP frame / SPI path) */
#define CHIPS_REPORT_SPI_READ_FAIL                    "chips_spi_read_fail"
#define CHIPS_REPORT_SPI_WRITE_FAIL                   "chips_spi_write_fail"
#define CHIPS_REPORT_GESTURE_INVALID_HEAD             "chips_gesture_invalid_head"
#define CHIPS_REPORT_GESTURE_CHECKSUM_FAIL            "chips_gesture_checksum_fail"
#define CHIPS_REPORT_GESTURE_UNKNOWN_TYPE             "chips_gesture_unknown_type"
#define CHIPS_REPORT_FRAME_INVALID_HEAD               "chips_frame_invalid_head"
#define CHIPS_REPORT_FRAME_CHECKSUM_FAIL              "chips_frame_checksum_fail"
#define CHIPS_REPORT_FRAME_INVALID_LEN                "chips_frame_invalid_len"
#define CHIPS_REPORT_UNKNOWN_IC_NAME                  "chips_unknown_ic_name"
#define CHIPS_REPORT_PROBE_ALLOC_FAIL                 "chips_probe_alloc_fail"
#define CHIPS_REPORT_PROBE_REGISTER_FAIL              "chips_probe_register_fail"
#define CHIPS_REPORT_RESET_ERROR_FAIL                 "chips_reset_error_fail"
#define CHIPS_REPORT_RESET_WATCHDOG_FAIL              "chips_reset_watchdog_fail"

/* Health report string macros - used in chips/goodix/gt99x6/gt99x6_core.c */
#define CHIPS_REPORT_GOODIX_SPI_READ_FAIL              "chips_goodix_spi_read_fail"
#define CHIPS_REPORT_GOODIX_SPI_WRITE_FAIL             "chips_goodix_spi_write_fail"
#define CHIPS_REPORT_GOODIX_GESTURE_INVALID_HEAD       "chips_goodix_gesture_invalid_head"
#define CHIPS_REPORT_GOODIX_GESTURE_CHECKSUM_FAIL      "chips_goodix_gesture_checksum_fail"
#define CHIPS_REPORT_GOODIX_GESTURE_UNKNOWN_TYPE       "chips_goodix_gesture_unknown_type"
#define CHIPS_REPORT_GOODIX_FRAME_INVALID_HEAD         "chips_goodix_frame_invalid_head"
#define CHIPS_REPORT_GOODIX_FRAME_CHECKSUM_FAIL       "chips_goodix_frame_checksum_fail"
#define CHIPS_REPORT_GOODIX_FRAME_INVALID_LEN         "chips_goodix_frame_invalid_len"
#define CHIPS_REPORT_GOODIX_UNKNOWN_IC_NAME            "chips_goodix_unknown_ic_name"
#define CHIPS_REPORT_GOODIX_PROBE_ALLOC_FAIL          "chips_goodix_probe_alloc_fail"
#define CHIPS_REPORT_GOODIX_PROBE_REGISTER_FAIL       "chips_goodix_probe_register_fail"
#define CHIPS_REPORT_GOODIX_RESET_ERROR_FAIL          "chips_goodix_reset_error_fail"
#define CHIPS_REPORT_GOODIX_RESET_WATCHDOG_FAIL       "chips_goodix_reset_watchdog_fail"

/* Health report string macros - used in chips/focal/ft3683g/fhp_core.c and chips/focal/ft3685g/fhp_core.c */
/* Common macros for same exception branches - used by both ft3683g and ft3685g */
#define CHIPS_REPORT_FOCAL_CHIP_WRITE_FAIL            "chips_focal_chip_write_fail"
#define CHIPS_REPORT_FOCAL_CHIP_READ_FAIL             "chips_focal_chip_read_fail"
#define CHIPS_REPORT_FOCAL_GESTURE_READ_FAIL          "chips_focal_gesture_read_fail"
#define CHIPS_REPORT_FOCAL_FOD_INFO_READ_FAIL         "chips_focal_fod_info_read_fail"
#define CHIPS_REPORT_FOCAL_FOD_ERROR_READ_FAIL        "chips_focal_fod_error_read_fail"
#define CHIPS_REPORT_FOCAL_AOD_INFO_READ_FAIL         "chips_focal_aod_info_read_fail"
#define CHIPS_REPORT_FOCAL_IRQ_REASON_READ_FAIL       "chips_focal_irq_reason_read_fail"
#define CHIPS_REPORT_FOCAL_TOUCH_POINTS_READ_FAIL     "chips_focal_touch_points_read_fail"
#define CHIPS_REPORT_FOCAL_TOUCH_INVALID_POINT_NUM    "chips_focal_touch_invalid_point_num"
#define CHIPS_REPORT_FOCAL_TOUCH_INVALID_ID           "chips_focal_touch_invalid_id"
#define CHIPS_REPORT_FOCAL_TOUCH_ABNORMAL_DATA        "chips_focal_touch_abnormal_data"
#define CHIPS_REPORT_FOCAL_TOUCH_NO_POINT_INFO        "chips_focal_touch_no_point_info"
#define CHIPS_REPORT_FOCAL_TOUCH_INVALID_EVENT_NUM    "chips_focal_touch_invalid_event_num"
#define CHIPS_REPORT_FOCAL_PROBE_ALLOC_FAIL           "chips_focal_probe_alloc_fail"
#define CHIPS_REPORT_FOCAL_PROBE_REGISTER_FAIL        "chips_focal_probe_register_fail"

/* Health report string macros - used in chips/synaptics/s3910 */
#define CHIPS_REPORT_SYNA_SPI_SYNC_FAIL               "chips_syna_spi_sync_fail"
#define CHIPS_REPORT_SYNA_SPI_READ_FAIL               "chips_syna_spi_read_fail"
#define CHIPS_REPORT_SYNA_SPI_WRITE_FAIL              "chips_syna_spi_write_fail"
#define CHIPS_REPORT_SYNA_GET_EVENT_DATA_FAIL         "chips_syna_get_event_data_fail"
#define CHIPS_REPORT_SYNA_TOUCH_REPORT_PARSE_FAIL     "chips_syna_touch_report_parse_fail"
#define CHIPS_REPORT_SYNA_FRAME_COPY_FAIL             "chips_syna_frame_copy_fail"
#define CHIPS_REPORT_SYNA_GESTURE_UNSUPPORTED         "chips_syna_gesture_unsupported"
#define CHIPS_REPORT_SYNA_GESTURE_GOT_HBP_FRAME       "chips_syna_gesture_got_hbp_frame"
#define CHIPS_REPORT_SYNA_FINGERPRINT_ERR_UNKNOWN     "chips_syna_fingerprint_err_unknown"
#define CHIPS_REPORT_SYNA_PROBE_REGISTER_FAIL         "chips_syna_probe_register_fail"
#define CHIPS_REPORT_SYNA_PROBE_SYSFS_FAIL            "chips_syna_probe_sysfs_fail"
#define CHIPS_REPORT_SYNA_DETECT_FAIL                 "chips_syna_detect_fail"
#define CHIPS_REPORT_SYNA_ENABLE_HBP_DC_FAIL          "chips_syna_enable_hbp_dc_fail"
#define CHIPS_REPORT_SYNA_ENABLE_HBP_LOG_REPORT_FAIL  "chips_syna_enable_hbp_log_report_fail"
#define CHIPS_REPORT_SYNA_ENABLE_HBP_PROBE_WAIT_TIMEOUT "chips_syna_enable_hbp_probe_wait_timeout"
#define CHIPS_REPORT_SYNA_TCM2_PACKET_CORRUPTED       "chips_syna_tcm2_packet_corrupted"
#define CHIPS_REPORT_SYNA_TCM2_CMD_RESPONSE_TIMEOUT   "chips_syna_tcm2_cmd_response_timeout"
#define CHIPS_REPORT_SYNA_FIRMWARE_MODE_BL_STUCK      "firmware mode = 0x0b"
#endif /* _CHIPS_HEALTHINFO_REPORT_H_ */
