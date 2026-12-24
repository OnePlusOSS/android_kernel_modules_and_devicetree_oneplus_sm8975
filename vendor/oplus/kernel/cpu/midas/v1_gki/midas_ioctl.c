/*
 * SPDX-License-Identifier: GPL-2.0-only
 *
 * Copyright (C) 2019-2020 Oplus. All rights reserved.
 */

#define pr_fmt(fmt) KBUILD_MODNAME " %s: " fmt, __func__

#include <linux/kernel.h>
#include <linux/version.h>
#include <linux/uaccess.h>
#include <linux/fs.h>
#include <linux/jiffies.h>
#include <linux/slab.h>
#include <linux/workqueue.h>
#include <linux/sched.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/cpufreq.h>

#if (LINUX_VERSION_CODE >= KERNEL_VERSION(5, 10, 0)) && defined(CONFIG_ENERGY_MODEL)
#include <linux/energy_model.h>
#endif

#include "midas_dev.h"
#include "sa_common.h"

#define MIDAS_DEV_VERSION		0x100

#define MIDAS_IOCTL_DEF(ioctl, _func) \
	[MIDAS_IOCTL_NR(ioctl)] = { \
		.cmd = ioctl, \
		.func = _func, \
	}

#define MIDAS_IOCTL_BASE		'm'
#define MIDAS_IO(nr)			_IO(MIDAS_IOCTL_BASE, nr)
#define MIDAS_IOR(nr, type)		_IOR(MIDAS_IOCTL_BASE, nr, type)
#define MIDAS_IOW(nr, type)		_IOW(MIDAS_IOCTL_BASE, nr, type)
#define MIDAS_IOWR(nr, type)		_IOWR(MIDAS_IOCTL_BASE, nr, type)
#define MIDAS_IOCTL_NR(n)		_IOC_NR(n)
#define MIDAS_CORE_IOCTL_CNT		ARRAY_SIZE(midas_ioctls)

#define MIDAS_IOCTL_GET_TIME_IN_STATE	MIDAS_IOR(0x1, unsigned int)
#define MIDAS_IOCTL_SET_TRACK_UID	MIDAS_IOR(0x2, unsigned int)
#define MIDAS_IOCTL_REMOVE_TRACK_UID	MIDAS_IOR(0x3, unsigned int)
#define MIDAS_IOCTL_CLEAR_TRACK_UID	MIDAS_IOR(0x4, unsigned int)
#define MIDAS_IOCTL_GET_VERSION		MIDAS_IOR(0x5, int)

#define SYS_UID				1000
#define ROOT_UID			0
#define WQ_NAME_LEN			24
#define TRACK_UID_NUM			10
#define MIDAS_MAX_PID			32768
#define MIDAS_DIRECT_RECLAIM_VTASK_PID	(MIDAS_MAX_PID + 1)
#define MIDAS_DIRECT_RECLAIM_VTASK_NAME	"direct_reclaim"
enum {
        TYPE_NONE = 0,
        TYPE_PROCESS,
        TYPE_APP,
        TYPE_TOTAL,
};

static struct midas_mmap_data midas_mmap_buf;
static DEFINE_SPINLOCK(midas_data_lock);
static unsigned int g_track_uid[TRACK_UID_NUM] = {0};
static int g_direct_reclaim_vtask_idx = -1;
static u64 direct_reclaim_time_in_state[STATE_MAX];
static u64 tis_snapshot[STATE_MAX];
static struct proc_dir_entry *g_direct_reclaim_tis_proc;
struct midas_cpu_freqs {
	unsigned int offset;
	unsigned int max_state;
	unsigned int freq_table[];
};
static struct midas_cpu_freqs *midas_all_freqs[NR_CPUS];
static unsigned int midas_next_offset;

static int midas_build_all_freqs_locked(void)
{
	unsigned int cpu;

	for_each_possible_cpu(cpu) {
		struct cpufreq_policy *policy = cpufreq_cpu_get(cpu);
		struct cpufreq_frequency_table *pos, *table;
		struct midas_cpu_freqs *freqs;
		unsigned int first_cpu;
		unsigned int count = 0;
		unsigned int idx = 0;

		if (!policy)
			continue;

		first_cpu = cpumask_first(policy->related_cpus);
		if (cpu != first_cpu)
			goto put_policy;

		if (midas_all_freqs[cpu])
			goto put_policy;

		table = policy->freq_table;
		if (!table)
			goto put_policy;

		cpufreq_for_each_valid_entry(pos, table)
			count++;
		if (!count)
			goto put_policy;

		if (midas_next_offset + count > STATE_MAX) {
			cpufreq_cpu_put(policy);
			return -E2BIG;
		}

		freqs = kzalloc(struct_size(freqs, freq_table, count), GFP_KERNEL);
		if (!freqs) {
			cpufreq_cpu_put(policy);
			return -ENOMEM;
		}

		freqs->offset = midas_next_offset;
		freqs->max_state = count;
		cpufreq_for_each_valid_entry(pos, table)
			freqs->freq_table[idx++] = pos->frequency;

		midas_next_offset += count;
		for_each_cpu(idx, policy->related_cpus)
			midas_all_freqs[idx] = freqs;

put_policy:
		cpufreq_cpu_put(policy);
	}

	return 0;
}

static void midas_free_all_freqs_locked(void)
{
	unsigned int cpu;
	struct midas_cpu_freqs *last = NULL;

	for_each_possible_cpu(cpu) {
		struct midas_cpu_freqs *freqs = midas_all_freqs[cpu];

		if (!freqs || freqs == last)
			continue;
		last = freqs;
		kfree(freqs);
	}

	memset(midas_all_freqs, 0, sizeof(midas_all_freqs));
	midas_next_offset = 0;
}

static int direct_reclaim_time_in_state_show(struct seq_file *m, void *v)
{
	unsigned int cpu;
	struct midas_cpu_freqs *last = NULL;
	unsigned long flags;

	spin_lock_irqsave(&midas_data_lock, flags);
	memcpy(tis_snapshot, direct_reclaim_time_in_state, sizeof(tis_snapshot));
	spin_unlock_irqrestore(&midas_data_lock, flags);

	for_each_possible_cpu(cpu) {
		struct midas_cpu_freqs *freqs = midas_all_freqs[cpu];
		unsigned int idx = 0;

		if (!freqs || freqs == last)
			continue;
		last = freqs;

		seq_printf(m, "cpu%u\n", cpu);

		for (idx = 0; idx < freqs->max_state; idx++) {
			u64 cputime = 0;
			unsigned int state = freqs->offset + idx;

			if (state >= STATE_MAX)
				break;

			cputime = tis_snapshot[state];

			seq_printf(m, "%u %lu\n", freqs->freq_table[idx],
				   (unsigned long)nsec_to_clock_t(cputime));
		}
	}

	return 0;
}

static int direct_reclaim_time_in_state_open(struct inode *inode, struct file *file)
{
	return single_open(file, direct_reclaim_time_in_state_show, NULL);
}

static const struct proc_ops direct_reclaim_time_in_state_proc_ops = {
	.proc_open = direct_reclaim_time_in_state_open,
	.proc_read = seq_read,
	.proc_lseek = seq_lseek,
	.proc_release = single_release,
};

int __init midas_direct_reclaim_proc_init(void)
{
	int ret;
	struct proc_dir_entry *root_dir_entry;

	ret = midas_build_all_freqs_locked();
	if (ret < 0) {
		midas_free_all_freqs_locked();
		return ret;
	}

	root_dir_entry = proc_mkdir("oplus_mem", NULL);

	g_direct_reclaim_tis_proc = proc_create(root_dir_entry ?
						"direct_reclaim_time_in_state" : "oplus_mem/direct_reclaim_time_in_state", 0444, NULL,
						&direct_reclaim_time_in_state_proc_ops);
	if (!g_direct_reclaim_tis_proc) {
		midas_free_all_freqs_locked();
		return -ENOMEM;
	}

	return 0;
}

void midas_direct_reclaim_proc_exit(void)
{
	if (g_direct_reclaim_tis_proc) {
		proc_remove(g_direct_reclaim_tis_proc);
		g_direct_reclaim_tis_proc = NULL;
	}

	midas_free_all_freqs_locked();
}

static int check_track_uid(int uid)
{
	int i;

	if (uid == ROOT_UID || uid == SYS_UID)
		return 0;

	for (i = 0; i < TRACK_UID_NUM; i++) {
		if (uid == g_track_uid[i])
			return 0;
	}

	return -1;
}

static void query_pid_name(struct task_struct *p, char *pid_name)
{
#if (LINUX_VERSION_CODE >= KERNEL_VERSION(5, 10, 0))
	strscpy_pad(pid_name, p->comm, TASK_COMM_LEN);
#else
	char buf[WQ_NAME_LEN] = {0};

	if (!(p->flags & PF_WQ_WORKER)) {
		strscpy_pad(pid_name, p->comm, TASK_COMM_LEN);
	} else {
		get_worker_info(p, buf);
		if (buf[0]) {
			strscpy_pad(pid_name, buf, TASK_COMM_LEN);
		} else {
			strscpy_pad(pid_name, p->comm, TASK_COMM_LEN);
		}
	}
#endif
}

static void update_or_create_entry_locked(uid_t uid, struct task_struct *p, u64 cputime,
				unsigned int state, unsigned int type)
{
	unsigned int id_cnt = midas_mmap_buf.cnt;
	unsigned int index = (type == TYPE_PROCESS) ? ID_PID : ID_UID;
	unsigned int id = (type == TYPE_PROCESS) ? task_pid_nr(p) : uid;
	struct task_struct *task;
	int i;

	if (state >= STATE_MAX) {
		return;
	}
	for (i = 0; i < id_cnt; i++) {
		if (midas_mmap_buf.entrys[i].type == type
			&& midas_mmap_buf.entrys[i].id[index] == id) {
			/* the unit of time_in_state is ms */
			midas_mmap_buf.entrys[i].time_in_state[state] += DIV_ROUND_CLOSEST(cputime, NSEC_PER_MSEC);
			return;
		}
	}

	if (i >= CNT_MAX)
		return;

	/* We didn't find id_entry exsited, should create a new one */
	midas_mmap_buf.entrys[i].id[ID_UID] = uid;
	midas_mmap_buf.entrys[i].type = type;
	if (type == TYPE_PROCESS) {
		midas_mmap_buf.entrys[i].id[ID_PID] = task_pid_nr(p);
		midas_mmap_buf.entrys[i].id[ID_TGID] = task_tgid_nr(p);
		query_pid_name(p, midas_mmap_buf.entrys[i].pid_name);
		/* Get tgid name */
		rcu_read_lock();
		task = find_task_by_vpid(midas_mmap_buf.entrys[i].id[ID_TGID]);
		rcu_read_unlock();
		if (task != NULL) {
			strscpy_pad(midas_mmap_buf.entrys[i].tgid_name, task->comm, TASK_COMM_LEN);
		}
	}

	/* the unit of time_in_state is ms */
	midas_mmap_buf.entrys[i].time_in_state[state] += DIV_ROUND_CLOSEST(cputime, NSEC_PER_MSEC);
	midas_mmap_buf.cnt = ((id_cnt + 1) > CNT_MAX) ? CNT_MAX : (id_cnt + 1);
}

static void update_direct_reclaim_vtask_entry_locked(u64 cputime, unsigned int state)
{
	struct id_entry *entry;

	if (state >= STATE_MAX)
		return;

	if (g_direct_reclaim_vtask_idx >= 0) {
		entry = &midas_mmap_buf.entrys[g_direct_reclaim_vtask_idx];
		if (g_direct_reclaim_vtask_idx < midas_mmap_buf.cnt &&
		    entry->type == TYPE_PROCESS &&
		    entry->id[ID_PID] == MIDAS_DIRECT_RECLAIM_VTASK_PID) {
			entry->time_in_state[state] += DIV_ROUND_CLOSEST(cputime, NSEC_PER_MSEC);
			return;
		}
		/* Window has switched or cache is stale, fallback to recreate. */
		g_direct_reclaim_vtask_idx = -1;
	}

	if (midas_mmap_buf.cnt >= CNT_MAX)
		return;

	g_direct_reclaim_vtask_idx = midas_mmap_buf.cnt;
	entry = &midas_mmap_buf.entrys[g_direct_reclaim_vtask_idx];
	entry->type = TYPE_PROCESS;
	entry->id[ID_UID] = ROOT_UID;
	entry->id[ID_PID] = MIDAS_DIRECT_RECLAIM_VTASK_PID;
	entry->id[ID_TGID] = MIDAS_DIRECT_RECLAIM_VTASK_PID;
	strncpy(entry->pid_name, MIDAS_DIRECT_RECLAIM_VTASK_NAME, TASK_COMM_LEN);
	strncpy(entry->tgid_name, MIDAS_DIRECT_RECLAIM_VTASK_NAME, TASK_COMM_LEN);
	entry->time_in_state[state] += DIV_ROUND_CLOSEST(cputime, NSEC_PER_MSEC);
	midas_mmap_buf.cnt++;
}

void midas_record_task_times(void *data, u64 cputime, struct task_struct *p,
					unsigned int state) {
	unsigned long flags;
	uid_t uid;
	uid = from_kuid_munged(current_user_ns(), task_uid(p));

	spin_lock_irqsave(&midas_data_lock, flags);

	update_or_create_entry_locked(uid, p, cputime, state, TYPE_APP);

	if (!check_track_uid(uid))
		update_or_create_entry_locked(uid, p, cputime, state, TYPE_PROCESS);
	if (oplus_task_cs_flag_test(p, OPLUS_TASK_CS_FLAG_DIRECT_RECLAIM)) {
		if (state < STATE_MAX)
			direct_reclaim_time_in_state[state] += cputime;
		update_direct_reclaim_vtask_entry_locked(cputime, state);
	}

	spin_unlock_irqrestore(&midas_data_lock, flags);
}

static int midas_ioctl_get_time_in_state(void *kdata, void *priv_info)
{
	unsigned long flags;
	struct midas_priv_info *info = priv_info;

	if (!info->mmap_addr)
		return -EINVAL;

	spin_lock_irqsave(&midas_data_lock, flags);

	memcpy(info->mmap_addr, &midas_mmap_buf, sizeof(struct midas_mmap_data));
	memset(&midas_mmap_buf, 0, sizeof(struct midas_mmap_data));
	g_direct_reclaim_vtask_idx = -1;

	spin_unlock_irqrestore(&midas_data_lock, flags);
	return 0;
}

static int midas_ioctl_remove_track_uid(void *kdata, void *priv_info)
{
	unsigned int *uid = kdata;
	int i;
	unsigned long flags;

	spin_lock_irqsave(&midas_data_lock, flags);

	for (i = 0; i < TRACK_UID_NUM; i++) {
		if (g_track_uid[i] == *uid) {
			g_track_uid[i] = 0;
			break;
		}
	}

	spin_unlock_irqrestore(&midas_data_lock, flags);
	return 0;
}

static int midas_ioctl_clear_track_uid(void *kdata, void *priv_info)
{
	int i;
	unsigned long flags;

	spin_lock_irqsave(&midas_data_lock, flags);

	for (i = 0; i < TRACK_UID_NUM; i++)
		g_track_uid[i] = 0;

	spin_unlock_irqrestore(&midas_data_lock, flags);
	return 0;
}

static int midas_ioctl_set_track_uid(void *kdata, void *priv_info)
{
	unsigned int *uid = kdata;
	int i;
	unsigned long flags;

	spin_lock_irqsave(&midas_data_lock, flags);

	for (i = 0; i < TRACK_UID_NUM; i++) {
		if (g_track_uid[i] == 0) {
			g_track_uid[i] = *uid;
			break;
		} else if (g_track_uid[i] == *uid) {
			break;
		}
	}

	spin_unlock_irqrestore(&midas_data_lock, flags);
	return 0;
}

static int midas_ioctl_get_version(void *kdata, void *priv_info)
{
	int *tmp = (int *)kdata;

	*tmp = MIDAS_DEV_VERSION;
	return 0;
}

/* Ioctl table */
static const struct midas_ioctl_desc midas_ioctls[] = {
	MIDAS_IOCTL_DEF(MIDAS_IOCTL_GET_TIME_IN_STATE, midas_ioctl_get_time_in_state),
	MIDAS_IOCTL_DEF(MIDAS_IOCTL_SET_TRACK_UID, midas_ioctl_set_track_uid),
	MIDAS_IOCTL_DEF(MIDAS_IOCTL_REMOVE_TRACK_UID, midas_ioctl_remove_track_uid),
	MIDAS_IOCTL_DEF(MIDAS_IOCTL_CLEAR_TRACK_UID, midas_ioctl_clear_track_uid),
	MIDAS_IOCTL_DEF(MIDAS_IOCTL_GET_VERSION, midas_ioctl_get_version),
};

#define KDATA_SIZE	512
long midas_dev_ioctl(struct file *filp,
		unsigned int cmd, unsigned long arg)
{
	struct midas_priv_info *info = filp->private_data;
	const struct midas_ioctl_desc *ioctl = NULL;
	midas_ioctl_t *func;
	unsigned int nr = MIDAS_IOCTL_NR(cmd);
	int ret = -EINVAL;
	char kdata[KDATA_SIZE] = { };
	unsigned int in_size, out_size;

	if (nr >=  MIDAS_CORE_IOCTL_CNT) {
		pr_err("out of array\n");
		return -EINVAL;
	}

	ioctl = &midas_ioctls[nr];

	out_size = in_size = _IOC_SIZE(cmd);
	if ((cmd & IOC_IN) == 0)
		in_size = 0;
	if ((cmd & IOC_OUT) == 0)
		out_size = 0;

	if (out_size > KDATA_SIZE || in_size > KDATA_SIZE) {
		pr_err("out of memory\n");
		ret = -EINVAL;
		goto err_out_of_mem;
	}

	func = ioctl->func;
	if (unlikely(!func)) {
		pr_err("no func\n");
		ret = -EINVAL;
		goto err_no_func;
	}

	if (copy_from_user(kdata, (void __user *)arg, in_size)) {
		pr_err("copy_from_user failed\n");
		ret = -EFAULT;
		goto err_fail_cp;
	}

	ret = func(kdata, info);

	if (copy_to_user((void __user *)arg, kdata, out_size)) {
		pr_err("copy_to_user failed\n");
		ret = -EFAULT;
	}

err_fail_cp:
err_no_func:
err_out_of_mem:
	return ret;
}
