/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (c) 2019, The Linux Foundation. All rights reserved.
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 */

#ifndef __SYNX_DEBUGFS_H__
#define __SYNX_DEBUGFS_H__

#include <linux/debugfs.h>
#include <linux/delay.h>

#include "synx_compat_debug.h"
#include "synx_private.h"

#define STATE_NAME_SPACE (4)

u64 synx_qtimer_get_ticks(void);

enum synx_columns_level {
	NAME_COLUMN         = 0x00000001,
	ID_COLUMN           = 0x00000002,
	BOUND_COLUMN        = 0x00000004,
	STATUS_COLUMN       = 0x00000008,
	FENCE_COLUMN        = 0x00000010,
	COREDATA_COLUMN     = 0x00000020,
	GLOBAL_IDX_COLUMN   = 0x00000040,
	REL_CNT_COLUMN      = 0x00000080,
	MAP_CNT_COLUMN      = 0x00000100,
	REF_CNT_COLUMN      = 0x00000200,
	NUM_CHILD_COLUMN    = 0x00000400,
	SUBSCRIBERS_COLUMN  = 0x00000800,
	WAITERS_COLUMN      = 0x00001000,
	PARENTS_COLUMN      = 0x00002000,
	CLIENT_ID_COLUMN    = 0x00004000,

	LOCAL_HASHTABLE     = 0x00010000,
	GLOBAL_HASHTABLE    = 0x00020000,
	CLIENT_HASHTABLE    = 0x00040000,
	GLOBAL_SHARED_MEM   = 0x00080000,
	DMA_FENCE_MAP       = 0x00100000,
	CSL_FENCE_MAP       = 0x00200000,

	ERROR_CODES         = 0x00008000,
};

extern u32 lower_handle_id, upper_handle_id;
extern long synx_columns;

#define SYNX_CONSOLE_LOG(__cur, __end,                  \
		__fmt_string, arg...)                           \
	do {                                                \
		if ((__end - __cur) * (sizeof(char *))          \
			- strlen(__fmt_string) > STATE_NAME_SPACE) \
			__cur += scnprintf(__cur, __end - __cur,    \
			__fmt_string, ## arg);                      \
	} while (0)

#define SYNX_READ_CHAR(__buf, __num,                    \
		__base, __pos)                                  \
	do {                                                \
		if (__buf[__pos]  >= '0' &&                     \
		__buf[__pos] <= '9')                            \
			__num = __num * __base +                    \
			(__buf[__pos] - '0');                       \
		else if (__buf[__pos] >= 'a' &&                 \
		__buf[__pos] <= 'f')                            \
			__num = __num * __base +                    \
			(__buf[__pos] - 'a' + 10);                  \
		else if (__buf[__pos] >= 'A' &&                 \
		__buf[__pos] <= 'F')                            \
			__num = __num * __base +                    \
			(__buf[__pos] - 'A' + 10);                  \
		else                                            \
			invalid_val = true;                         \
	} while (0)

/**
 * synx_init_debugfs_dir - Initializes debugfs
 *
 * @param dev : Pointer to synx device structure
 */
struct dentry *synx_init_debugfs_dir(struct synx_implementation *dev);

/**
 * synx_remove_debugfs_dir - Remove debugfs directory
 *
 * @param dev : Pointer to synx implementation
 */
void synx_remove_debugfs_dir(struct synx_implementation *dev);

void populate_bound_rows(
	struct synx_coredata *row, char *cur, char *end);

#endif /* __SYNX_DEBUGFS_H__ */
