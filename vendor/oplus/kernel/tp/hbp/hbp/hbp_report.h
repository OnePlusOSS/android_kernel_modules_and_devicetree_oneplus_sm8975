#ifndef __HBP_REPORT_H__
#define __HBP_REPORT_H__


#define MAX_TOUCH_POINTS 10

enum hbp_data_type {
	HBP_REQUEST_SOURCE,
	HBP_REPORT_DATA,
};

enum hbp_source_type {
	HBP_POWER_AVDD,
	HBP_POWER_VDDI,
	HBP_POWER_RESET
};

enum hbp_report_type {
	HBP_REPORT_OBJS,
	HBP_REPORT_PEN,
	HBP_REPORT_DIFF,
	HBP_REPORT_RAW
};

enum touch_area {
	AREA_NOTOUCH,
	AREA_EDGE,
	AREA_CRITICAL,
	AREA_NORMAL,
	AREA_CORNER,
} ;

struct object_slot {
	uint16_t x;
	uint16_t y;
	uint16_t z;
	uint8_t  width_major;
	uint8_t  touch_major;
	uint8_t  tx_press;
	uint8_t  rx_press;
	uint8_t  tx_er;
	uint8_t  rx_er;
	uint8_t  status;
	enum touch_area type;
};

struct object_info {
	/*fingers on touch*/
	uint8_t slots;
	struct object_slot obj[MAX_TOUCH_POINTS];
};

/*
 * hbp_report_points_payload.flags (userspace ioctl; IRQ passes 0).
 * Parity with ReportChannel::sendAftInputEvent() LEGACY uinput order (one input_sync per ioctl):
 *   SUPPLEMENT_DOWN — tp_touch_down stops after X/Y (no width / touch_major / pressure / minor).
 *   SUPPLEMENT_UP — UP on obj slots only; without SUPPLEMENT_BTN_ALL_UP => LEGACY ACTION_FINGER_UP.
 *   SUPPLEMENT_BTN_ALL_UP — after slot pass, tp_touch_up (BTN×2); with obj bit + SUPPLEMENT_UP =>
 *     LEGACY ACTION_UP in one frame. obj_attention==0 + this flag => BTN-only (no slot pass).
 *   FORCE_ALL_TOUCH_UP — obj_attention==0: always tp_all_touch_up + input_sync (HAL releaseAllTouch;
 *     matches LEGACY every call, bypasses up_status shortcut).
 */
#define HBP_REPORT_POINTS_FLAG_NONE                    0u
#define HBP_REPORT_POINTS_FLAG_AFT_SUPPLEMENT_DOWN       (1u << 0)
#define HBP_REPORT_POINTS_FLAG_AFT_SUPPLEMENT_UP         (1u << 1)
#define HBP_REPORT_POINTS_FLAG_AFT_SUPPLEMENT_BTN_ALL_UP (1u << 2)
#define HBP_REPORT_POINTS_FLAG_FORCE_ALL_TOUCH_UP        (1u << 3)

/* Unified kernel reporting: timestamp is only in hbp_report_points_dual (ioctl). */
struct hbp_report_point {
	int32_t slot;
	int32_t pos_id;
	int32_t x;
	int32_t y;
	int32_t z;
	int32_t x_width;
	int32_t y_width;
	int32_t width_major;
	int32_t touch_major;
	int32_t touch_minor;
	int32_t touch_status;
	/* HAL-computed prev_status_check for this slot (same rules as ReportChannel::report). */
	int32_t prev_status_check;
};

struct hbp_report_points_payload {
	uint32_t obj_attention;
	uint32_t flags;
	struct hbp_report_point points[MAX_TOUCH_POINTS];
};

/*
 * HBP_IOCTRL_REPORT_POINTS on report dev: normal + optional insert frame in one ioctl.
 * - timestamp: nanoseconds (same domain as input_set_timestamp); primary report uses it;
 *   insert uses (timestamp + insert_delay_us * NSEC_PER_USEC) in kernel.
 * - insert_delay_us == 0: only primary; > 0: primary now, insert after delay (hrtimer + work).
 */
struct hbp_report_points_dual {
	int64_t timestamp;
	uint32_t insert_delay_us;
	struct hbp_report_points_payload primary;
	struct hbp_report_points_payload insert;
};

#endif
