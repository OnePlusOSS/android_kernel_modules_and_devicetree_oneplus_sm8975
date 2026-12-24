// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2023-2030 Oplus. All rights reserved.
 *
 * workqueue record: use kprobe on __queue_work to record when work is queued.
 * All queue APIs eventually call __queue_work. Records work address, function address and name.
 * Modes: enum wq_record_run_mode — OFF / ALWAYS / SUSPEND_WINDOW (proc still uses 0/1/2).
 * Default WQ_RECORD_MODE_ALWAYS. On load, buffer + kprobe enabled when mode != WQ_RECORD_MODE_OFF.
 * SUSPEND_WINDOW only records during suspend (PM_SUSPEND_PREPARE until resume_stop_sec after resume); echo 2 for proc.
 * Default address filter: (work_addr & 0x1ff) == 0xb0; echo mode,0,0 to record all (mask 0 disables).
 * Panic/die ring export (minidump blob, platform-specific registration only):
 * - MTK + CONFIG_MTK_AEE_IPANIC: mrdump_mini_add_extra_file ("WQ_RECORD"); ko_deps on mrdump if out-of-tree.
 * - QCOM + CONFIG_QCOM_MINIDUMP: msm_minidump_add_region; see ko_deps for exporting module.
 * Use __get_free_pages (phys-contiguous), not vmalloc.
 * Panic notifier priority WQ_RECORD_PANIC_PRIO (max) so we run before disp_ipanic / LCM poweroff if they fault early.
 */

#include <linux/kernel.h>
#include <linux/notifier.h>
#include <linux/kdebug.h>
#include <linux/panic_notifier.h>
#include <linux/kprobes.h>
#include <linux/string.h>
#include <linux/module.h>
#include <linux/init.h>
#include <linux/version.h>
#include <linux/workqueue.h>
#include <linux/kallsyms.h>
#include <linux/atomic.h>
#include <linux/time.h>
#include <linux/seq_file.h>
#include <linux/proc_fs.h>
#include <linux/uaccess.h>
#include <linux/suspend.h>
#include <linux/timer.h>
#include <linux/vmalloc.h>
#include <linux/of.h>
#include <linux/mm.h>
#include <linux/mmzone.h>

/*
 * Buddy order limits (linux/mmzone.h) differ by era:
 * - Legacy: MAX_ORDER is an exclusive upper bound; legal orders are 0 .. MAX_ORDER - 1.
 * - 6.3+ mm: maximum legal order is inclusive (still called MAX_ORDER until 6.8).
 * - 6.8+: renamed to MAX_PAGE_ORDER; same inclusive meaning as post-6.3 MAX_ORDER.
 */
#if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 8, 0)
#define WQ_RECORD_BUDDY_ORDER_INVALID(order)	((unsigned int)(order) > MAX_PAGE_ORDER)
#define WQ_RECORD_BUDDY_ORDER_MAX_VALID()	(MAX_PAGE_ORDER)
#elif LINUX_VERSION_CODE >= KERNEL_VERSION(6, 3, 0)
#define WQ_RECORD_BUDDY_ORDER_INVALID(order)	((unsigned int)(order) > MAX_ORDER)
#define WQ_RECORD_BUDDY_ORDER_MAX_VALID()	(MAX_ORDER)
#else
#define WQ_RECORD_BUDDY_ORDER_INVALID(order)	((unsigned int)(order) >= MAX_ORDER)
#define WQ_RECORD_BUDDY_ORDER_MAX_VALID()	(MAX_ORDER - 1)
#endif

/* Minidump: shared blob + panic snapshot; registration differs per SoC. */
#if defined(CONFIG_ARCH_QCOM) && IS_ENABLED(CONFIG_QCOM_MINIDUMP)
#define OPLUS_WQ_RECORD_MINIDUMP 1
#endif

#if defined(CONFIG_ARCH_QCOM) && IS_ENABLED(CONFIG_QCOM_MINIDUMP)
#include <soc/qcom/minidump.h>
extern int msm_minidump_add_region(const struct md_region *entry);
#endif

/* Renamed in mainline; map old name so code keeps calling del_timer_sync(). */
#if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 1, 84)
#define del_timer_sync timer_delete_sync
#endif

#define WORKQUEUE_RECORD_LOG_TAG "[workqueue_record]"
/* panic_notifier: higher runs first; max int so we precede typical platform hooks (e.g. disp_ipanic). */
#define WQ_RECORD_PANIC_PRIO 0x7fffffff
#define WQ_RECORD_ENTRIES 1024
#define WQ_RESUME_STOP_SEC_MIN 1
#define WQ_RESUME_STOP_SEC_MAX 300

enum wq_record_run_mode {
	WQ_RECORD_MODE_OFF = 0,
	WQ_RECORD_MODE_ALWAYS = 1,
	WQ_RECORD_MODE_SUSPEND_WINDOW = 2,
};

struct wq_record_entry {
	unsigned long work_addr;
	unsigned long func_addr;
	char func_name[KSYM_SYMBOL_LEN];
	u64 timestamp_ns;
};

static atomic_t wq_record_mode = ATOMIC_INIT(WQ_RECORD_MODE_OFF);
static atomic_t is_kprobe_registered = ATOMIC_INIT(0);
static atomic_t wq_window_active = ATOMIC_INIT(0);
static struct timer_list wq_stop_timer;
static bool wq_stop_timer_inited;
static struct kprobe kp___queue_work;
static int wq_pm_notifier_registered;

/* work address filter: only record when (work_addr & filter_mask) == filter_value; filter_mask=0 means no filter */
static unsigned long wq_filter_mask = 0x1ff;
static unsigned long wq_filter_value = 0xb0;

/* WQ_RECORD_MODE_SUSPEND_WINDOW: seconds to keep recording after resume (1~300) */
static unsigned int wq_resume_stop_sec = 30;

static DEFINE_SPINLOCK(wq_record_lock);
static struct wq_record_entry *wq_record_log;
static unsigned int wq_record_head;
static unsigned int wq_record_count;

#ifdef OPLUS_WQ_RECORD_MINIDUMP
/*
 * Minidump blob: contiguous memory for offline parsers (magic/version in hdr).
 * entries[] mirrors ring order — same as panic log dump when ring is full (oldest at head).
 */
#define WQ_RECORD_MD_MAGIC   0x57515272u /* WRQr little-endian marker */
#define WQ_RECORD_MD_VERSION 1

struct wq_record_minidump_hdr {
	u32 magic;
	u32 version;
	u32 entry_size;
	u32 max_entries;
	u32 valid_count;
	u32 ring_head;
	s32 mode;
	u32 resume_sec;
	unsigned long filter_mask;
	unsigned long filter_value;
	char reason[32];
};

struct wq_record_minidump {
	struct wq_record_minidump_hdr hdr;
	struct wq_record_entry entries[WQ_RECORD_ENTRIES];
};

static struct wq_record_minidump *wq_record_minidump_buf;
static unsigned int wq_md_pages_order;

static void wq_record_minidump_free(void)
{
	if (!wq_record_minidump_buf)
		return;
	free_pages((unsigned long)wq_record_minidump_buf, wq_md_pages_order);
	wq_record_minidump_buf = NULL;
	wq_md_pages_order = 0;
}

static void wq_record_minidump_register(void)
{
	size_t blob_sz = PAGE_ALIGN(sizeof(struct wq_record_minidump));
	unsigned int order = get_order(blob_sz);
	void *p;

	if (unlikely(WQ_RECORD_BUDDY_ORDER_INVALID(order))) {
		pr_warn(WORKQUEUE_RECORD_LOG_TAG
			"minidump: blob order %u exceeds buddy max valid (%u), skip region\n",
			order, WQ_RECORD_BUDDY_ORDER_MAX_VALID());
		return;
	}

	p = (void *)__get_free_pages(GFP_KERNEL | __GFP_NOWARN, order);
	if (!p) {
		pr_warn(WORKQUEUE_RECORD_LOG_TAG
			"minidump: __get_free_pages failed, skip region\n");
		return;
	}

	memset(p, 0, blob_sz);
	wq_record_minidump_buf = p;
	wq_md_pages_order = order;

#if defined(CONFIG_ARCH_QCOM) && IS_ENABLED(CONFIG_QCOM_MINIDUMP)
	{
		struct md_region entry;

		memset(&entry, 0, sizeof(entry));
		strscpy(entry.name, "WQ_RECORD", sizeof(entry.name));
		entry.virt_addr = (uintptr_t)p;
		entry.phys_addr = virt_to_phys(p);
		entry.size = blob_sz;
		if (msm_minidump_add_region(&entry) < 0) {
			pr_warn(WORKQUEUE_RECORD_LOG_TAG
				"minidump: msm_minidump_add_region failed, free blob\n");
			free_pages((unsigned long)p, order);
			wq_record_minidump_buf = NULL;
			wq_md_pages_order = 0;
			return;
		}
		pr_info(WORKQUEUE_RECORD_LOG_TAG
			"minidump (QCOM): region 'WQ_RECORD' size=%zu order=%u phys=0x%llx\n",
			blob_sz, order, (unsigned long long)virt_to_phys(p));
	}
#endif
}
#endif

static bool wq_record_escape_mode_active(void)
{
	struct device_node *of_chosen;
	const char *bootargs;
	bool enabled = false;

	of_chosen = of_find_node_by_path("/chosen");
	if (!of_chosen)
		return false;

	bootargs = of_get_property(of_chosen, "bootargs", NULL);
	if (bootargs && strstr(bootargs, "escape_mode=1"))
		enabled = true;

	of_node_put(of_chosen);
	return enabled;
}

#ifdef OPLUS_WQ_RECORD_MINIDUMP
static void wq_record_snapshot_minidump(const char *reason)
{
	struct wq_record_entry *log;
	unsigned int cnt, head, i, idx;

	if (!wq_record_minidump_buf)
		return;

	memset(&wq_record_minidump_buf->hdr, 0, sizeof(wq_record_minidump_buf->hdr));
	log = READ_ONCE(wq_record_log);

	wq_record_minidump_buf->hdr.magic = WQ_RECORD_MD_MAGIC;
	wq_record_minidump_buf->hdr.version = WQ_RECORD_MD_VERSION;
	wq_record_minidump_buf->hdr.entry_size = sizeof(struct wq_record_entry);
	wq_record_minidump_buf->hdr.max_entries = WQ_RECORD_ENTRIES;
	strscpy(wq_record_minidump_buf->hdr.reason, reason ? reason : "unknown",
		sizeof(wq_record_minidump_buf->hdr.reason));
	wq_record_minidump_buf->hdr.mode = atomic_read(&wq_record_mode);
	wq_record_minidump_buf->hdr.resume_sec = wq_resume_stop_sec;
	wq_record_minidump_buf->hdr.filter_mask = wq_filter_mask;
	wq_record_minidump_buf->hdr.filter_value = wq_filter_value;

	if (!log)
		return;

	cnt = READ_ONCE(wq_record_count);
	head = READ_ONCE(wq_record_head);
	if (cnt > WQ_RECORD_ENTRIES)
		cnt = WQ_RECORD_ENTRIES;

	wq_record_minidump_buf->hdr.valid_count = cnt;
	wq_record_minidump_buf->hdr.ring_head = head;

	if (cnt == 0)
		return;

	if (cnt < WQ_RECORD_ENTRIES) {
		memcpy(wq_record_minidump_buf->entries, log,
		       (size_t)cnt * sizeof(struct wq_record_entry));
	} else {
		idx = head;
		for (i = 0; i < WQ_RECORD_ENTRIES; i++) {
			memcpy(&wq_record_minidump_buf->entries[i], &log[idx],
			       sizeof(struct wq_record_entry));
			idx = (idx + 1) % WQ_RECORD_ENTRIES;
		}
	}
}
#else
/*
 * Panic / die: no spinlocks. READ_ONCE snapshot may be slightly stale vs proc.
 */
static void wq_record_emit_log_dump(const char *reason)
{
	struct wq_record_entry *log;
	unsigned int cnt, head, i, idx, n;

	log = READ_ONCE(wq_record_log);
	if (!log) {
		pr_emerg(WORKQUEUE_RECORD_LOG_TAG " dump (%s): no buffer\n", reason);
		return;
	}

	cnt = READ_ONCE(wq_record_count);
	head = READ_ONCE(wq_record_head);

	if (cnt > WQ_RECORD_ENTRIES)
		cnt = WQ_RECORD_ENTRIES;

	pr_emerg(WORKQUEUE_RECORD_LOG_TAG
		 " dump (%s): count=%u head=%u run_mode=%d\n",
		 reason, cnt, head, atomic_read(&wq_record_mode));

	if (cnt == 0) {
		pr_emerg(WORKQUEUE_RECORD_LOG_TAG " dump (%s): empty ring\n", reason);
		return;
	}

	pr_emerg(WORKQUEUE_RECORD_LOG_TAG
		 " fmt: timestamp_ns work_addr func_addr func_name\n");

	if (cnt < WQ_RECORD_ENTRIES) {
		for (i = 0; i < cnt; i++) {
			struct wq_record_entry *e = &log[i];

			pr_emerg(WORKQUEUE_RECORD_LOG_TAG " %llu 0x%lx 0x%lx %s\n",
				 e->timestamp_ns, e->work_addr, e->func_addr, e->func_name);
		}
	} else {
		idx = head;
		for (n = 0; n < WQ_RECORD_ENTRIES; n++) {
			struct wq_record_entry *e = &log[idx];

			pr_emerg(WORKQUEUE_RECORD_LOG_TAG " %llu 0x%lx 0x%lx %s\n",
				 e->timestamp_ns, e->work_addr, e->func_addr, e->func_name);
			idx = (idx + 1) % WQ_RECORD_ENTRIES;
		}
	}
}
#endif /* !OPLUS_WQ_RECORD_MINIDUMP */

static int wq_record_panic_handler(struct notifier_block *self, unsigned long v, void *ptr)
{
#ifdef OPLUS_WQ_RECORD_MINIDUMP
	wq_record_snapshot_minidump("panic");
#else
	wq_record_emit_log_dump("panic");
#endif
	return NOTIFY_DONE;
}

static int wq_record_die_handler(struct notifier_block *self, unsigned long val, void *data)
{
	if (val != DIE_OOPS)
		return NOTIFY_DONE;
#ifdef OPLUS_WQ_RECORD_MINIDUMP
	wq_record_snapshot_minidump("die_oops");
#else
	wq_record_emit_log_dump("die_oops");
#endif
	return NOTIFY_DONE;
}

static struct notifier_block wq_record_panic_nb = {
	.notifier_call = wq_record_panic_handler,
	.priority = WQ_RECORD_PANIC_PRIO,
};

static struct notifier_block wq_record_die_nb = {
	.notifier_call = wq_record_die_handler,
	.priority = WQ_RECORD_PANIC_PRIO,
};

/*
 * Resolve to a kallsyms string with sprint_symbol() (needs buf >= KSYM_SYMBOL_LEN).
 * If len is smaller, only a truncated hex fallback is written — do not call
 * sprint_symbol into an undersized buffer.
 */
static void get_func_name(unsigned long addr, char *buf, size_t len)
{
	if (!addr || !buf || len == 0) {
		if (buf && len > 0)
			buf[0] = '\0';
		return;
	}
	if (len < KSYM_SYMBOL_LEN) {
		scnprintf(buf, len, "0x%lx", addr);
		return;
	}
	sprint_symbol(buf, addr);
	if (buf[0] == '\0')
		scnprintf(buf, len, "0x%lx", addr);
}

static bool wq_record_mode_allows_sample(int mode)
{
	if (mode == WQ_RECORD_MODE_OFF)
		return false;
	if (mode == WQ_RECORD_MODE_SUSPEND_WINDOW && !atomic_read(&wq_window_active))
		return false;
	return true;
}

/* __queue_work(int cpu, wq, work) - 3rd arg is work; ARM64 only in this module */
static struct work_struct *wq_record_work_from_regs(struct pt_regs *regs)
{
#if defined(CONFIG_ARM64)
	return (struct work_struct *)regs->regs[2];
#else
	return NULL;
#endif
}

static bool wq_record_addr_allowed(unsigned long work_addr)
{
	if (wq_filter_mask == 0)
		return true;
	return (work_addr & wq_filter_mask) == wq_filter_value;
}

static bool wq_record_is_duplicate_addr(unsigned long addr)
{
	unsigned int i;
	unsigned int n = wq_record_count;
	bool dup = false;

	spin_lock(&wq_record_lock);
	for (i = 0; i < n; i++) {
		if (wq_record_log[i].work_addr == addr) {
			dup = true;
			break;
		}
	}
	spin_unlock(&wq_record_lock);
	return dup;
}

static int handler_pre_queue_work(struct kprobe *p, struct pt_regs *regs)
{
	struct work_struct *work;
	unsigned long func_addr;
	unsigned long waddr;
	char func_name_buf[KSYM_SYMBOL_LEN];
	int mode;

	mode = atomic_read(&wq_record_mode);
	if (!wq_record_mode_allows_sample(mode))
		return 0;

	work = wq_record_work_from_regs(regs);
	if (!work)
		return 0;
	if (!wq_record_log)
		return 0;

	waddr = (unsigned long)work;
	if (!wq_record_addr_allowed(waddr))
		return 0;
	if (wq_record_is_duplicate_addr(waddr))
		return 0;

	func_addr = (unsigned long)work->func;
	get_func_name(func_addr, func_name_buf, sizeof(func_name_buf));

	spin_lock(&wq_record_lock);
	wq_record_log[wq_record_head].work_addr = waddr;
	wq_record_log[wq_record_head].func_addr = func_addr;
	strscpy(wq_record_log[wq_record_head].func_name, func_name_buf, KSYM_SYMBOL_LEN);
	wq_record_log[wq_record_head].timestamp_ns = ktime_get_ns();
	wq_record_head = (wq_record_head + 1) % WQ_RECORD_ENTRIES;
	if (wq_record_count < WQ_RECORD_ENTRIES)
		wq_record_count++;
	spin_unlock(&wq_record_lock);

	return 0;
}

static int register_workqueue_kprobe(void)
{
	int ret;

	/* Idempotent: proc re-write or init+proc must not fail with -EBUSY */
	if (atomic_cmpxchg(&is_kprobe_registered, 0, 1) != 0)
		return 0;

	kp___queue_work.pre_handler = handler_pre_queue_work;
	kp___queue_work.symbol_name = "__queue_work";

	ret = register_kprobe(&kp___queue_work);
	if (ret < 0) {
		pr_info(WORKQUEUE_RECORD_LOG_TAG "register kprobe failed: %d\n", ret);
		atomic_set(&is_kprobe_registered, 0);
		return ret;
	}

	pr_info(WORKQUEUE_RECORD_LOG_TAG "kprobe __queue_work registered\n");
	return 0;
}

static void unregister_workqueue_kprobe(void)
{
	if (atomic_cmpxchg(&is_kprobe_registered, 1, 0) == 1)
		unregister_kprobe(&kp___queue_work);
}

static void wq_stop_timer_fn(struct timer_list *t)
{
	atomic_set(&wq_window_active, 0);
	pr_info(WORKQUEUE_RECORD_LOG_TAG "suspend window closed (%us after resume)\n", wq_resume_stop_sec);
}

static int wq_record_pm_notifier(struct notifier_block *nb, unsigned long event, void *unused)
{
	switch (event) {
	case PM_SUSPEND_PREPARE:
		atomic_set(&wq_window_active, 1);
		pr_info(WORKQUEUE_RECORD_LOG_TAG "suspend window open (recording)\n");
		break;
	case PM_POST_SUSPEND:
		mod_timer(&wq_stop_timer, jiffies + msecs_to_jiffies((unsigned long)wq_resume_stop_sec * 1000));
		break;
	default:
		break;
	}
	return NOTIFY_DONE;
}

static struct notifier_block wq_record_pm_nb = {
	.notifier_call = wq_record_pm_notifier,
};

static int wq_record_alloc_ring_buffer(void)
{
	unsigned long bufsz;

	if (wq_record_log)
		return 0;

	bufsz = (size_t)WQ_RECORD_ENTRIES * sizeof(struct wq_record_entry);
	wq_record_log = vzalloc(bufsz);
	if (!wq_record_log)
		return -ENOMEM;
	wq_record_head = 0;
	wq_record_count = 0;
	return 0;
}

static int wq_record_suspend_window_attach(void)
{
	if (!wq_stop_timer_inited) {
		timer_setup(&wq_stop_timer, wq_stop_timer_fn, 0);
		wq_stop_timer_inited = true;
	}
	if (!wq_pm_notifier_registered) {
		if (register_pm_notifier(&wq_record_pm_nb) != 0)
			return -EFAULT;
		wq_pm_notifier_registered = 1;
	}
	return 0;
}

static void wq_record_suspend_window_detach(void)
{
	if (wq_pm_notifier_registered) {
		unregister_pm_notifier(&wq_record_pm_nb);
		wq_pm_notifier_registered = 0;
	}
	atomic_set(&wq_window_active, 0);
	if (wq_stop_timer_inited) {
		del_timer_sync(&wq_stop_timer);
		wq_stop_timer_inited = false;
	}
}

static void wq_record_kprobe_fail_cleanup(void)
{
	if (wq_pm_notifier_registered) {
		unregister_pm_notifier(&wq_record_pm_nb);
		wq_pm_notifier_registered = 0;
	}
	if (wq_stop_timer_inited) {
		del_timer_sync(&wq_stop_timer);
		wq_stop_timer_inited = false;
	}
}

/*
 * Allocate buffer + kprobe when mode != WQ_RECORD_MODE_OFF. PM notifier and resume-stop timer are
 * only used for WQ_RECORD_MODE_SUSPEND_WINDOW; WQ_RECORD_MODE_ALWAYS does not register wq_record_pm_nb.
 */
static int wq_record_enable_resources(void)
{
	int ret;

	if (wq_record_escape_mode_active())
		return -EPERM;

	ret = wq_record_alloc_ring_buffer();
	if (ret < 0)
		return ret;

	if (atomic_read(&wq_record_mode) == WQ_RECORD_MODE_SUSPEND_WINDOW)
		ret = wq_record_suspend_window_attach();
	else
		wq_record_suspend_window_detach();

	if (ret < 0)
		return ret;

	ret = register_workqueue_kprobe();
	if (ret < 0) {
		wq_record_kprobe_fail_cleanup();
		return ret;
	}
	return 0;
}

/*
 * Parse proc line into *mode; optionally updates wq_filter_* and wq_resume_stop_sec.
 * kbuf is NUL-terminated and writable.
 */
static bool wq_record_mode_valid(int mode)
{
	return mode >= WQ_RECORD_MODE_OFF &&
		mode <= WQ_RECORD_MODE_SUSPEND_WINDOW;
}

static void wq_record_set_resume_stop_sec(unsigned int resume_sec)
{
	if (resume_sec < WQ_RESUME_STOP_SEC_MIN)
		wq_resume_stop_sec = WQ_RESUME_STOP_SEC_MIN;
	else if (resume_sec > WQ_RESUME_STOP_SEC_MAX)
		wq_resume_stop_sec = WQ_RESUME_STOP_SEC_MAX;
	else
		wq_resume_stop_sec = resume_sec;
}

static int wq_record_parse_mode_only(const char *kbuf, int *mode)
{
	if (kstrtoint(kbuf, 0, mode) < 0 || !wq_record_mode_valid(*mode))
		return -EINVAL;
	return 0;
}

static void wq_record_update_proc_options(int n, unsigned long mask,
					  unsigned long value, unsigned int resume_sec)
{
	if (n >= 3) {
		wq_filter_mask = mask;
		wq_filter_value = value;
	}

	if (n >= 4)
		wq_record_set_resume_stop_sec(resume_sec);
}

static int wq_record_parse_proc_input(char *kbuf, int *mode)
{
	unsigned long mask = 0, value = 0;
	unsigned int resume_sec = 0;
	int n;

	n = sscanf(kbuf, "%d , %lx , %lx , %u", mode, &mask, &value, &resume_sec);
	if (n < 1)
		return wq_record_parse_mode_only(kbuf, mode);

	if (!wq_record_mode_valid(*mode))
		return -EINVAL;

	wq_record_update_proc_options(n, mask, value, resume_sec);

	return 0;
}

static int wq_record_apply_proc_mode(int mode)
{
	int ret;

	if (mode != WQ_RECORD_MODE_OFF && wq_record_escape_mode_active()) {
		pr_warn(WORKQUEUE_RECORD_LOG_TAG
			"escape_mode=1 active, reject enabling hook via /proc/workqueue_record\n");
		atomic_set(&wq_record_mode, WQ_RECORD_MODE_OFF);
		return -EPERM;
	}

	atomic_set(&wq_record_mode, mode);

	if (mode != WQ_RECORD_MODE_OFF) {
		ret = wq_record_enable_resources();
		return ret;
	}

	unregister_workqueue_kprobe();
	atomic_set(&wq_window_active, 0);
	del_timer_sync(&wq_stop_timer);
	wq_stop_timer_inited = false;
	if (wq_pm_notifier_registered) {
		unregister_pm_notifier(&wq_record_pm_nb);
		wq_pm_notifier_registered = 0;
	}
	/* Keep wq_record_log after disable so panic/die notifiers can still dump; clear indices only.
	 * Buffer is only allocated on first enable; acceptable to keep after disable. */
	wq_record_head = 0;
	wq_record_count = 0;
	return 0;
}

static ssize_t wq_record_proc_write(struct file *file, const char __user *buf,
				    size_t count, loff_t *ppos)
{
	char kbuf[64];
	int mode;
	int ret;

	if (count == 0 || count >= sizeof(kbuf))
		return -EINVAL;
	if (copy_from_user(kbuf, buf, count))
		return -EFAULT;
	kbuf[count] = '\0';
	if (count > 0 && kbuf[count - 1] == '\n')
		kbuf[count - 1] = '\0';

	ret = wq_record_parse_proc_input(kbuf, &mode);
	if (ret < 0)
		return ret;

	ret = wq_record_apply_proc_mode(mode);
	if (ret < 0)
		return ret;

	return count;
}

static void wq_record_seq_print_suspend_meta(struct seq_file *m)
{
	seq_printf(m, "window_active=%d\n", atomic_read(&wq_window_active));
	seq_printf(m, "resume_stop_sec=%u (1~300, seconds to record after resume)\n", wq_resume_stop_sec);
}

static void wq_record_seq_print_filter_line(struct seq_file *m)
{
	if (wq_filter_mask != 0)
		seq_printf(m, "filter: (work_addr & 0x%lx) == 0x%lx\n",
			   wq_filter_mask, wq_filter_value);
	else
		seq_puts(m, "filter: off (record all)\n");
}

static void wq_record_seq_print_empty_hint(struct seq_file *m, int mode)
{
	if (mode == WQ_RECORD_MODE_SUSPEND_WINDOW && !atomic_read(&wq_window_active))
		seq_puts(m,
			 "mode 2: window_active=0 — no samples until suspend starts (PM_SUSPEND_PREPARE). "
			 "Echo 1 for always-on to verify kprobe, or run a suspend/resume cycle.\n");
	else if (mode == WQ_RECORD_MODE_SUSPEND_WINDOW)
		seq_puts(m,
			 "mode 2: window active but no entries (rare); check filter or try mode 1.\n");
	else if (mode == WQ_RECORD_MODE_ALWAYS)
		seq_puts(m,
			 "mode 1: no entries yet (kprobe off? echo 1 again) or filter excludes all work addresses.\n");
	seq_puts(m, "(echo mode,mask,value[,resume_sec] — mask 0 disables filter, e.g. 2,0,0,60)\n");
}

static void wq_record_seq_print_escape_hint(struct seq_file *m)
{
	seq_puts(m,
		 "escape_mode=1 detected from bootargs: hook is force-disabled to avoid reboot loops.\n");
	seq_puts(m,
		 "In escape mode, writing mode 1/2 to /proc/workqueue_record is rejected.\n");
}

static void wq_record_seq_emit_table(struct seq_file *m, unsigned int cnt)
{
	unsigned int i, idx;
	struct wq_record_entry *log = wq_record_log;

	if (!log)
		return;

	if (cnt < WQ_RECORD_ENTRIES) {
		for (i = 0; i < cnt; i++) {
			struct wq_record_entry *e = &log[i];

			seq_printf(m, "%-20llu 0x%-16lx 0x%-16lx %s\n",
				   e->timestamp_ns, e->work_addr, e->func_addr, e->func_name);
		}
	} else {
		idx = wq_record_head;
		for (i = 0; i < WQ_RECORD_ENTRIES; i++) {
			struct wq_record_entry *e = &log[idx];

			seq_printf(m, "%-20llu 0x%-16lx 0x%-16lx %s\n",
				   e->timestamp_ns, e->work_addr, e->func_addr, e->func_name);
			idx = (idx + 1) % WQ_RECORD_ENTRIES;
		}
	}
}

static int wq_record_seq_show(struct seq_file *m, void *v)
{
	unsigned int cnt;
	int mode = atomic_read(&wq_record_mode);
	bool escape_active = wq_record_escape_mode_active();

	seq_printf(m,
		   "record_mode=%d (%d=off %d=always %d=suspend_window)\n",
		   mode, WQ_RECORD_MODE_OFF, WQ_RECORD_MODE_ALWAYS,
		   WQ_RECORD_MODE_SUSPEND_WINDOW);
	if (escape_active)
		wq_record_seq_print_escape_hint(m);

	if (!wq_record_log) {
		if (escape_active)
			seq_puts(m, "status: no buffer (escape mode keeps hook disabled)\n");
		else
			seq_puts(m, "status: no buffer (enable failed or module tearing down)\n");
		seq_puts(m, "(echo mode[,mask,value[,resume_sec]] to enable: e.g. 2,0,0,60)\n");
		return 0;
	}

	if (mode == WQ_RECORD_MODE_SUSPEND_WINDOW)
		wq_record_seq_print_suspend_meta(m);
	wq_record_seq_print_filter_line(m);

	spin_lock(&wq_record_lock);
	cnt = wq_record_count;
	spin_unlock(&wq_record_lock);

	if (cnt == 0) {
		wq_record_seq_print_empty_hint(m, mode);
		return 0;
	}

	seq_printf(m, "%-20s %-18s %-18s %s\n",
		   "timestamp_ns", "work_addr", "func_addr", "func_name");
	seq_puts(m, "--------------------------------------------------------------------------------\n");

	spin_lock(&wq_record_lock);
	if (!wq_record_log) {
		spin_unlock(&wq_record_lock);
		return 0;
	}
	wq_record_seq_emit_table(m, cnt);
	spin_unlock(&wq_record_lock);

	return 0;
}

static int wq_record_proc_open(struct inode *inode, struct file *file)
{
	return single_open(file, wq_record_seq_show, NULL);
}

#if (LINUX_VERSION_CODE >= KERNEL_VERSION(5, 17, 0))
static const struct proc_ops wq_record_proc_ops = {
	.proc_open = wq_record_proc_open,
	.proc_read = seq_read,
	.proc_write = wq_record_proc_write,
	.proc_lseek = seq_lseek,
	.proc_release = single_release,
};
#else
static const struct file_operations wq_record_proc_ops = {
	.open = wq_record_proc_open,
	.read = seq_read,
	.write = wq_record_proc_write,
	.llseek = seq_lseek,
	.release = single_release,
};
#endif

static int __init workqueue_record_init(void)
{
	int ret;

#ifdef OPLUS_WQ_RECORD_MINIDUMP
	wq_record_minidump_register();
#endif

	if (atomic_notifier_chain_register(&panic_notifier_list, &wq_record_panic_nb)) {
		pr_warn(WORKQUEUE_RECORD_LOG_TAG "panic_notifier register failed\n");
		ret = -EINVAL;
		goto err_unreg_minidump;
	}

	if (register_die_notifier(&wq_record_die_nb)) {
		pr_warn(WORKQUEUE_RECORD_LOG_TAG "die_notifier register failed\n");
		atomic_notifier_chain_unregister(&panic_notifier_list, &wq_record_panic_nb);
		ret = -EINVAL;
		goto err_unreg_minidump;
	}

	if (!proc_create("workqueue_record", 0644, NULL, &wq_record_proc_ops)) {
		unregister_die_notifier(&wq_record_die_nb);
		atomic_notifier_chain_unregister(&panic_notifier_list, &wq_record_panic_nb);
		ret = -ENOMEM;
		goto err_unreg_minidump;
	}

	if (atomic_read(&wq_record_mode) != WQ_RECORD_MODE_OFF) {
		if (wq_record_escape_mode_active()) {
			atomic_set(&wq_record_mode, WQ_RECORD_MODE_OFF);
			pr_warn(WORKQUEUE_RECORD_LOG_TAG
				"escape_mode=1 active, skip hook enable and force mode=0\n");
		} else {
			ret = wq_record_enable_resources();
			if (ret < 0) {
				pr_warn(WORKQUEUE_RECORD_LOG_TAG
					"default mode %d but enable failed (%d), use /proc/workqueue_record to retry\n",
					atomic_read(&wq_record_mode), ret);
			} else {
				pr_info(WORKQUEUE_RECORD_LOG_TAG
					"loaded, mode=%d active (kprobe + PM notifier)\n",
					atomic_read(&wq_record_mode));
			}
		}
	} else {
		pr_info(WORKQUEUE_RECORD_LOG_TAG "loaded, mode=0 off (echo 1/2 > /proc/workqueue_record to enable)\n");
	}
	return 0;

err_unreg_minidump:
#ifdef OPLUS_WQ_RECORD_MINIDUMP
	wq_record_minidump_free();
#endif
	return ret;
}

static void __exit workqueue_record_exit(void)
{
#ifdef OPLUS_WQ_RECORD_MINIDUMP
	wq_record_minidump_free();
#endif
	unregister_die_notifier(&wq_record_die_nb);
	atomic_notifier_chain_unregister(&panic_notifier_list, &wq_record_panic_nb);
	remove_proc_entry("workqueue_record", NULL);
	unregister_workqueue_kprobe();
	atomic_set(&wq_window_active, 0);
	del_timer_sync(&wq_stop_timer);
	wq_stop_timer_inited = false;
	if (wq_pm_notifier_registered) {
		unregister_pm_notifier(&wq_record_pm_nb);
		wq_pm_notifier_registered = 0;
	}
	if (wq_record_log) {
		vfree(wq_record_log);
		wq_record_log = NULL;
	}
	pr_info(WORKQUEUE_RECORD_LOG_TAG "workqueue_record exit\n");
}

module_init(workqueue_record_init);
module_exit(workqueue_record_exit);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Oplus workqueue __queue_work record via kprobe");
