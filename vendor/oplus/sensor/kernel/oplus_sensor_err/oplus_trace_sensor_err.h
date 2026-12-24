/** Copyright (C), 2018-2024, OPLUS Mobile Comm Corp., Ltd.
* Description: This header file defines the sensor error trace API and event ID enumeration.
*              It provides the interface for reporting sensor error information to the kernel
*              trace system. The trace event format matches oplusSensorErrToStatsd function.
* Create: 2025-11-19
*/

#ifndef __OPLUS_TRACE_SENSOR_ERR_H__
#define __OPLUS_TRACE_SENSOR_ERR_H__

#include "sensor_fb_event_id/sensor_fb_event_id.h"

#ifndef SENSOR_DEVICE_TYPE
#define SENSOR_DEVICE_TYPE	  "10002"
#endif
#ifndef SENSOR_POWER_TYPE
#define SENSOR_POWER_TYPE	   "10003"
#endif
#ifndef SENSOR_STABILITY_TYPE
#define SENSOR_STABILITY_TYPE   "10004"
#endif
#ifndef SENSOR_PFMC_TYPE
#define SENSOR_PFMC_TYPE		"10005"
#endif
#ifndef SENSOR_MEMORY_TYPE
#define SENSOR_MEMORY_TYPE	  "10006"
#endif

#define SENSOR_ERR_APP_ID         20120
#define SENSOR_ERR_LOG_TAG        "PSW_BSP_SENSOR"

/**
 * oplus_trace_sensor_err_report - Report sensor error to trace
 * @event_id: Event ID number for filtering (must be in allowed list)
 * @fb_event_id: Event ID string
 * @fb_field: Log type string
 * @payload: Payload string
 *
 * This function reports sensor error information to the kernel trace system.
 * The trace event will be named "sensor_err" and can be viewed via ftrace.
 * The field order matches sensorErrRecordToStatsd function expectations.
 * Only events with event_id in the allowed list will be reported.
 * Uses SENSOR_ERR_APP_ID and SENSOR_ERR_LOG_TAG macros for app_id and log_tag.
 *
 * Returns: 0 on success, negative error code on failure
 */
int oplus_trace_sensor_err_report(uint16_t event_id, char* fb_event_id, char* fb_field, const char* payload);

#endif

