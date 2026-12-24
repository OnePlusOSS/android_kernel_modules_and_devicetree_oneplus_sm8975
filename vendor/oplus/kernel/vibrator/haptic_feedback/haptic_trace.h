/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (C) 2022-2026 Oplus. All rights reserved.
 *
 * Trace event format matches StatsdWriter::hapticErrRecordToStatsd /
 * OplusHapticErr (atom 101609) field layout.
 */

#if !defined(_TRACE_HAPTICS_H) || defined(TRACE_HEADER_MULTI_READ)
#define _TRACE_HAPTICS_H

#include <linux/tracepoint.h>
#include <linux/version.h>

#undef TRACE_SYSTEM
#define TRACE_SYSTEM oplus_haptic

TRACE_EVENT(oplus_haptic_err,
	TP_PROTO(const char *reverse_domain_name, long time_ms, int app_id,
		 const char *log_tag, const char *event_id,
		 const char *log_type, const char *payload),

	TP_ARGS(reverse_domain_name, time_ms, app_id, log_tag, event_id,
		log_type, payload),

	TP_STRUCT__entry(
		__string(reverse_domain_name, reverse_domain_name)
		__field(long, time_ms)
		__field(int, app_id)
		__string(log_tag, log_tag)
		__string(event_id, event_id)
		__string(log_type, log_type)
		__string(payload, payload)
	),

	TP_fast_assign(
#if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 12, 0)
		__assign_str(reverse_domain_name);
#else
		__assign_str(reverse_domain_name, reverse_domain_name);
#endif
		__entry->time_ms = time_ms;
		__entry->app_id = app_id;
#if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 12, 0)
		__assign_str(log_tag);
		__assign_str(event_id);
		__assign_str(log_type);
		__assign_str(payload);
#else
		__assign_str(log_tag, log_tag);
		__assign_str(event_id, event_id);
		__assign_str(log_type, log_type);
		__assign_str(payload, payload);
#endif
	),

	TP_printk("reverse_domain_name:%s time_ms:%ld app_id:%d log_tag:%s event_id:%s log_type:%s payload:%s",
		  __get_str(reverse_domain_name), __entry->time_ms, __entry->app_id,
		  __get_str(log_tag), __get_str(event_id),
		  __get_str(log_type), __get_str(payload))
);

#endif /* _TRACE_HAPTICS_H */

#undef TRACE_INCLUDE_PATH
#define TRACE_INCLUDE_PATH .

#undef TRACE_INCLUDE_FILE
#define TRACE_INCLUDE_FILE haptic_trace

/* This part must be outside protection */
#include <trace/define_trace.h>
