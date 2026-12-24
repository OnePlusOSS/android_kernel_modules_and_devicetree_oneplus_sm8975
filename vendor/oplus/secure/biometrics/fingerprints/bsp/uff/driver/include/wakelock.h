/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (C) 2018-2020 Oplus. All rights reserved.
 */

#ifndef _LINUX_WAKELOCK_H
#define _LINUX_WAKELOCK_H

#include <linux/ktime.h>
#include <linux/device.h>
#include <linux/pm_wakeup.h>
#include <linux/version.h>

/* A wake_lock prevents the system from entering suspend or other low power
 * states when active. If the type is set to WAKE_LOCK_SUSPEND, the wake_lock
 * prevents a full system suspend.
 */

enum {
    WAKE_LOCK_SUSPEND, /* Prevent suspend */
    WAKE_LOCK_TYPE_COUNT
};

struct wake_lock {
    struct wakeup_source ws;
#if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 18, 0)
    struct wakeup_source *ws_reg; /* used when add/remove not available */
#endif
};

#if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 18, 0)
static inline void wake_lock_platform_init(struct wake_lock *lock,
                    const char *name)
{
    lock->ws_reg = wakeup_source_register(NULL, name);
}

static inline void wake_lock_platform_destroy(struct wake_lock *lock)
{
    if (lock->ws_reg) {
        __pm_relax(lock->ws_reg);
        wakeup_source_unregister(lock->ws_reg);
        lock->ws_reg = NULL;
    }
}

static inline struct wakeup_source *wake_lock_platform_ws(struct wake_lock *lock)
{
    return lock->ws_reg;
}

static inline int wake_lock_platform_active(struct wake_lock *lock)
{
    return lock->ws_reg ? lock->ws_reg->active : 0;
}
#else
static inline void wake_lock_platform_init(struct wake_lock *lock,
                    const char *name)
{
    memset(&lock->ws, 0, sizeof(lock->ws));
    lock->ws.name = name;
    wakeup_source_add(&lock->ws);
}

static inline void wake_lock_platform_destroy(struct wake_lock *lock)
{
    wakeup_source_remove(&lock->ws);
    __pm_relax(&lock->ws);
}

static inline struct wakeup_source *wake_lock_platform_ws(struct wake_lock *lock)
{
    return &lock->ws;
}

static inline int wake_lock_platform_active(struct wake_lock *lock)
{
    return lock->ws.active;
}
#endif

static inline void wake_lock_init(struct wake_lock *lock, int type,
                    const char *name)
{
    if (!lock) {
        return;
    }
    (void)type;
    wake_lock_platform_init(lock, name);
}

static inline void wake_lock_destroy(struct wake_lock *lock)
{
    if (!lock) {
        return;
    }
    wake_lock_platform_destroy(lock);
}

static inline void wake_lock(struct wake_lock *lock)
{
    struct wakeup_source *ws;

    if (!lock) {
        return;
    }

    ws = wake_lock_platform_ws(lock);
    if (ws) {
        __pm_stay_awake(ws);
    }
}

static inline void wake_lock_timeout(struct wake_lock *lock, long timeout)
{
    struct wakeup_source *ws;

    if (!lock) {
        return;
    }

    ws = wake_lock_platform_ws(lock);
    if (ws) {
        __pm_wakeup_event(ws, jiffies_to_msecs(timeout));
    }
}

static inline void wake_unlock(struct wake_lock *lock)
{
    struct wakeup_source *ws;

    if (!lock) {
        return;
    }

    ws = wake_lock_platform_ws(lock);
    if (ws) {
        __pm_relax(ws);
    }
}

static inline int wake_lock_active(struct wake_lock *lock)
{
    if (!lock) {
        return 0;
    }

    return wake_lock_platform_active(lock);
}
#endif //_LINUX_WAKELOCK_H
