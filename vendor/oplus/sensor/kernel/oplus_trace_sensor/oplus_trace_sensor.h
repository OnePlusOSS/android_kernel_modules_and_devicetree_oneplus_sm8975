#ifndef __OPLUS_TRACE_SENSOR_H__
#define __OPLUS_TRACE_SENSOR_H__

#include "sensor_fb_event_id.h"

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

#define SENSOR_FAULT_APP_ID         20120
#define SENSOR_FAULT_LOG_TAG        "PSW_BSP_SENSOR"

int oplus_trace_sensor_fault_report(uint16_t event_id, char* fb_event_id, char* fb_field, uint32_t error_count);
int oplus_trace_sensor_crash_report(char* subsys);

#endif

