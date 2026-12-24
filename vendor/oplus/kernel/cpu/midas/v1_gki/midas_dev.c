/*
 * SPDX-License-Identifier: GPL-2.0-only
 *
 * Copyright (C) 2019-2020 Oplus. All rights reserved.
 */
#define pr_fmt(fmt) KBUILD_MODNAME " %s: " fmt, __func__

#include <linux/kernel.h>
#include <linux/fs.h>
#include <linux/module.h>
#include <linux/version.h>
#include <linux/uaccess.h>
#include <linux/errno.h>
#include <linux/slab.h>
#include <linux/mm.h>
#include <linux/vmalloc.h>
#include <linux/spinlock.h>
#include <linux/sched/task.h>
#include <linux/platform_device.h>
#include <linux/of.h>
#include <linux/pm.h>
#include <linux/device.h>
#include <linux/kdev_t.h>
#include <linux/time.h>
#include <linux/timex.h>
#include <linux/rtc.h>
#include <linux/seq_file.h>
#include <linux/energy_model.h>
#include <trace/events/vmscan.h>
#include "midas_dev.h"

#include <linux/timekeeping.h>

#define MIDAS_MAX_DEVS		1
#define MAX_RASMEVENT_PARAM	7

static char *rasm_env[MAX_RASMEVENT_PARAM];
static struct proc_dir_entry *g_energy_model_proc_dir;

enum midas_em_leaf_type {
	MIDAS_EM_LEAF_CPUS = 0,
	MIDAS_EM_LEAF_FLAGS,
	MIDAS_EM_LEAF_FREQ,
	MIDAS_EM_LEAF_POWER,
	MIDAS_EM_LEAF_COST,
	MIDAS_EM_LEAF_PERFORMANCE,
	MIDAS_EM_LEAF_INEFFICIENT,
};

struct midas_em_leaf_data {
	struct list_head node;
	struct em_perf_domain *pd;
	int ps_idx;
	enum midas_em_leaf_type leaf_type;
};

static LIST_HEAD(g_energy_model_leaf_data_list);
static void midas_energy_model_proc_exit(void);

static int midas_energy_model_leaf_show(struct seq_file *m, void *v)
{
	struct midas_em_leaf_data *leaf = m->private;
	struct em_perf_state *table;

	if (!leaf || !leaf->pd)
		return -EINVAL;

	switch (leaf->leaf_type) {
	case MIDAS_EM_LEAF_CPUS:
		seq_printf(m, "%*pbl\n", cpumask_pr_args(em_span_cpus(leaf->pd)));
		return 0;
	case MIDAS_EM_LEAF_FLAGS:
		seq_printf(m, "%#lx\n", leaf->pd->flags);
		return 0;
	default:
		break;
	}

	rcu_read_lock();
	table = em_perf_state_from_pd(leaf->pd);
	switch (leaf->leaf_type) {
	case MIDAS_EM_LEAF_FREQ:
		seq_printf(m, "%lu\n", table[leaf->ps_idx].frequency);
		break;
	case MIDAS_EM_LEAF_POWER:
		seq_printf(m, "%lu\n", table[leaf->ps_idx].power);
		break;
	case MIDAS_EM_LEAF_COST:
		seq_printf(m, "%lu\n", table[leaf->ps_idx].cost);
		break;
	case MIDAS_EM_LEAF_PERFORMANCE:
		seq_printf(m, "%lu\n", table[leaf->ps_idx].performance);
		break;
	case MIDAS_EM_LEAF_INEFFICIENT:
		seq_printf(m, "%lu\n", table[leaf->ps_idx].flags);
		break;
	default:
		rcu_read_unlock();
		return -EINVAL;
	}
	rcu_read_unlock();

	return 0;
}

static int midas_energy_model_leaf_open(struct inode *inode, struct file *file)
{
	return single_open(file, midas_energy_model_leaf_show, pde_data(inode));
}

static const struct proc_ops midas_energy_model_leaf_proc_ops = {
	.proc_open = midas_energy_model_leaf_open,
	.proc_read = seq_read,
	.proc_lseek = seq_lseek,
	.proc_release = single_release,
};

static int midas_energy_model_create_leaf(struct proc_dir_entry *parent,
					  const char *name,
					  struct em_perf_domain *pd,
					  int ps_idx,
					  enum midas_em_leaf_type leaf_type)
{
	struct midas_em_leaf_data *leaf;
	struct proc_dir_entry *entry;

	leaf = kzalloc(sizeof(*leaf), GFP_KERNEL);
	if (!leaf)
		return -ENOMEM;

	leaf->pd = pd;
	leaf->ps_idx = ps_idx;
	leaf->leaf_type = leaf_type;

	entry = proc_create_data(name, 0444, parent,
				 &midas_energy_model_leaf_proc_ops, leaf);
	if (!entry) {
		kfree(leaf);
		return -ENOMEM;
	}

	list_add_tail(&leaf->node, &g_energy_model_leaf_data_list);
	return 0;
}

static int __init midas_energy_model_proc_init(void)
{
	struct em_perf_domain *seen_pds[NR_CPUS];
	int seen_cnt = 0;
	int cpu, i, j;
	int ret = 0;
	struct proc_dir_entry *root_dir_entry;

	root_dir_entry = proc_mkdir("oplus_mem", NULL);
	g_energy_model_proc_dir = proc_mkdir(root_dir_entry ? "energy_model" : "oplus_mem/energy_model", NULL);
	if (!g_energy_model_proc_dir)
		return -ENOMEM;

	for_each_possible_cpu(cpu) {
		struct em_perf_domain *pd = em_cpu_get(cpu);
		struct em_perf_state *table;
		bool is_known = false;
		int base_cpu;
		char cpu_dir_name[16];
		struct proc_dir_entry *cpu_dir;
		unsigned long *freq_copy;

		if (!pd)
			continue;

		for (j = 0; j < seen_cnt; j++) {
			if (seen_pds[j] == pd) {
				is_known = true;
				break;
			}
		}
		if (is_known)
			continue;

		if (seen_cnt < NR_CPUS)
			seen_pds[seen_cnt++] = pd;

		base_cpu = cpumask_first(em_span_cpus(pd));
		if (base_cpu >= nr_cpu_ids)
			base_cpu = cpu;

		snprintf(cpu_dir_name, sizeof(cpu_dir_name), "cpu%d", base_cpu);
		cpu_dir = proc_mkdir(cpu_dir_name, g_energy_model_proc_dir);
		if (!cpu_dir) {
			ret = -ENOMEM;
			goto err_out;
		}

		ret = midas_energy_model_create_leaf(cpu_dir, "cpus", pd, -1,
						     MIDAS_EM_LEAF_CPUS);
		if (ret)
			goto err_out;

		ret = midas_energy_model_create_leaf(cpu_dir, "flags", pd, -1,
						     MIDAS_EM_LEAF_FLAGS);
		if (ret)
			goto err_out;

		freq_copy = kmalloc_array(pd->nr_perf_states, sizeof(*freq_copy), GFP_KERNEL);
		if (!freq_copy) {
			ret = -ENOMEM;
			goto err_out;
		}

		rcu_read_lock();
		table = em_perf_state_from_pd(pd);
		for (i = 0; i < pd->nr_perf_states; i++)
			freq_copy[i] = table[i].frequency;
		rcu_read_unlock();

		for (i = 0; i < pd->nr_perf_states; i++) {
			char ps_dir_name[32];
			struct proc_dir_entry *ps_dir;

			snprintf(ps_dir_name, sizeof(ps_dir_name), "ps:%lu",
				 freq_copy[i]);
			ps_dir = proc_mkdir(ps_dir_name, cpu_dir);
			if (!ps_dir) {
				ret = -ENOMEM;
				break;
			}

			ret = midas_energy_model_create_leaf(ps_dir, "frequency", pd, i,
							     MIDAS_EM_LEAF_FREQ);
			if (ret)
				break;
			ret = midas_energy_model_create_leaf(ps_dir, "power", pd, i,
							     MIDAS_EM_LEAF_POWER);
			if (ret)
				break;
			ret = midas_energy_model_create_leaf(ps_dir, "cost", pd, i,
							     MIDAS_EM_LEAF_COST);
			if (ret)
				break;
			ret = midas_energy_model_create_leaf(ps_dir, "performance", pd, i,
							     MIDAS_EM_LEAF_PERFORMANCE);
			if (ret)
				break;
			ret = midas_energy_model_create_leaf(ps_dir, "inefficient", pd, i,
							     MIDAS_EM_LEAF_INEFFICIENT);
			if (ret)
				break;
		}

		kfree(freq_copy);
		if (ret)
			goto err_out;
	}

	return 0;

err_out:
	midas_energy_model_proc_exit();
	return ret;
}

static void midas_energy_model_proc_exit(void)
{
	struct midas_em_leaf_data *leaf, *tmp;

	if (g_energy_model_proc_dir) {
		proc_remove(g_energy_model_proc_dir);
		g_energy_model_proc_dir = NULL;
	}

	list_for_each_entry_safe(leaf, tmp, &g_energy_model_leaf_data_list, node) {
		list_del(&leaf->node);
		kfree(leaf);
	}
}

#if (LINUX_VERSION_CODE >= KERNEL_VERSION(5, 10, 0))
#ifndef _STRUCT_TIMESPEC
struct timeval {
	long tv_sec;
	long tv_usec;
};
#endif
#endif

#if (LINUX_VERSION_CODE >= KERNEL_VERSION(4, 19, 0))
static void do_gettimeofday(struct timeval *tv)
{
	struct timespec64 now;

        ktime_get_real_ts64(&now);
        tv->tv_sec = now.tv_sec;
        tv->tv_usec = now.tv_nsec/1000;
}
#endif

static void do_getboottime(struct timeval *tv)
{
	struct timespec64 now;

#if (LINUX_VERSION_CODE >= KERNEL_VERSION(4, 19, 0))
        ktime_get_boottime_ts64(&now);
#else
	get_monotonic_boottime64(&now);
#endif
        tv->tv_sec = now.tv_sec;
        tv->tv_usec = now.tv_nsec/1000;
}

struct rasm_data {
	long last_suspend_time;
	long last_resume_time;
	long last_resume_boot_time;
	long last_suspend_millsec_time;
	long last_resume_millsec_time;
};

static int rasm_resume(struct device *dev) {
	struct timeval resume_time;
	struct timeval resume_boot_time;
	struct rasm_data *data;
	int index = 0;
	int i;

	data = dev->driver_data;
	if (!data) {
		pr_err("rasm_data is empty");
		return 0;
	}
	do_gettimeofday(&resume_time);
	data->last_resume_time = resume_time.tv_sec;
	data->last_resume_millsec_time = resume_time.tv_sec * 1000 + resume_time.tv_usec / 1000;
	do_getboottime(&resume_boot_time);
	data->last_resume_boot_time = resume_boot_time.tv_sec * 1000 + resume_boot_time.tv_usec / 1000;
	dev_dbg(dev, "Now it is %ld, system will resume.", data->last_resume_time);

	rasm_env[index++] = kasprintf(GFP_KERNEL, "NAME=rasm");
	rasm_env[index++] = kasprintf(GFP_KERNEL, "suspend=%ld", data->last_suspend_time);
	rasm_env[index++] = kasprintf(GFP_KERNEL, "resume=%ld", data->last_resume_time);
	rasm_env[index++] = kasprintf(GFP_KERNEL, "resume_boot=%ld", data->last_resume_boot_time);
	rasm_env[index++] = kasprintf(GFP_KERNEL, "resume_millsec=%ld", data->last_resume_millsec_time);
	rasm_env[index++] = kasprintf(GFP_KERNEL, "suspend_millsec=%ld", data->last_suspend_millsec_time);
	rasm_env[index++] = NULL;

        if (index > ARRAY_SIZE(rasm_env))
		BUG();

	kobject_uevent_env(&dev->kobj, KOBJ_CHANGE, rasm_env);
	for (i = 0; i < index - 1; ++i)
		kfree(rasm_env[i]);
	return 0;
}

static int rasm_suspend(struct device *dev) {
	struct timeval suspend_time;
	struct rasm_data *data;

	data = dev->driver_data;
	if (!data) {
		pr_err("rasm_data is empty");
		return 0;
	}
	do_gettimeofday(&suspend_time);
	data->last_suspend_time = suspend_time.tv_sec;
	data->last_suspend_millsec_time = suspend_time.tv_sec * 1000 + suspend_time.tv_usec / 1000;
	dev_dbg(dev, "Now it is %ld, system will suspend.", data->last_suspend_time);
	return 0;
}
static const struct dev_pm_ops rasm_pm_ops = {
	.suspend = rasm_suspend,
	.resume = rasm_resume,
};
static int midas_dev_mmap(struct file *filp, struct vm_area_struct *vma)
{
	struct midas_priv_info *info = filp->private_data;
	if (!info)
		return -EINVAL;

	if (remap_vmalloc_range(vma, info->mmap_addr,
		  vma->vm_pgoff)) {
		pr_err("remap failed\n");
		return -EAGAIN;
	}

	return 0;
}

static int midas_dev_open(struct inode *inode, struct file *filp)
{
	int ret = 0;

	struct midas_priv_info *info = kzalloc(sizeof(struct midas_priv_info), GFP_KERNEL);
	if (!info)
		return -ENOMEM;

	info->mmap_addr = vmalloc_user(sizeof(struct midas_mmap_data));
	if (!info->mmap_addr) {
		pr_err("mmap_addr vmalloc failed!\n");
		ret = -ENOMEM;
		goto err_info_alloc;
	}

	filp->private_data = info;
	return 0;

err_info_alloc:
	kfree(info);
	return ret;
}

static int midas_dev_release(struct inode *inode, struct file *filp)
{
	struct midas_priv_info *info = filp->private_data;
	if (!info)
		return 0;

	if (info->mmap_addr != NULL)
		vfree(info->mmap_addr);

	kfree(info);
	return 0;
}

static const struct file_operations midas_dev_fops = {
	.open = midas_dev_open,
	.release = midas_dev_release,
	.mmap = midas_dev_mmap,
	.unlocked_ioctl = midas_dev_ioctl,
};

static int midas_pdev_probe(struct platform_device *pdev)
{
	int ret = 0;
	struct device *dev;
	struct midas_dev_info *dev_info;

	dev_info = kzalloc(sizeof(struct midas_dev_info), GFP_KERNEL);
	if (!dev_info) {
		pr_err("Fail to alloc dev info\n");
		ret = -ENOMEM;
		goto err_info_alloc;
	}

	ret = alloc_chrdev_region(&dev_info->devno, 0, MIDAS_MAX_DEVS, "midas_dev");
	if (ret) {
		pr_err("Fail to alloc devno, ret=%d\n", ret);
		goto err_cdev_alloc;
	}

	cdev_init(&dev_info->cdev, &midas_dev_fops);
	ret = cdev_add(&dev_info->cdev, dev_info->devno, MIDAS_MAX_DEVS);
	if (ret) {
		pr_err("Fail to add cdev, ret=%d\n", ret);
		goto err_cdev_add;
	}

#if (KERNEL_VERSION(6, 3, 0) <= LINUX_VERSION_CODE)
	dev_info->class = class_create("midas");
#else
	dev_info->class = class_create(THIS_MODULE, "midas");
#endif

	if (IS_ERR_OR_NULL(dev_info->class)) {
		pr_err("Fail to create class, ret=%d\n", ret);
		goto err_class_create;
	}

	dev = device_create(dev_info->class, NULL, dev_info->devno,
				dev_info, "midas_dev");

	if (IS_ERR_OR_NULL(dev)) {
		pr_err("Fail to create device, ret=%d\n", ret);
		goto err_device_create;
	}

	platform_set_drvdata(pdev, dev_info);

	return 0;

err_device_create:
	class_destroy(dev_info->class);
err_class_create:
	cdev_del(&dev_info->cdev);
err_cdev_add:
	unregister_chrdev_region(dev_info->devno, MIDAS_MAX_DEVS);
err_cdev_alloc:
	kfree(dev_info);
err_info_alloc:
	return ret;
}


static void midas_pdev_remove(struct platform_device *pdev)
{
	struct midas_dev_info *dev_info = platform_get_drvdata(pdev);
	if (!dev_info)
		return;

	device_destroy(dev_info->class, dev_info->devno);
	class_destroy(dev_info->class);
	cdev_del(&dev_info->cdev);
	unregister_chrdev_region(dev_info->devno, MIDAS_MAX_DEVS);
	kfree(dev_info);

	return;
}

static void midas_pdev_release(struct device *dev)
{
	return;
}

static struct platform_device midas_pdev = {
	.id = -1,
	.name = "midas-pdev",
	.dev = {
		.release = midas_pdev_release,
	}
};

static const struct of_device_id midas_pdev_dt_ids[] = {
	{ .compatible = "oplus,midas-pdev", },
	{ }
};

static struct platform_driver midas_pdev_driver = {
	.driver = {
		.name = "midas-pdev",
		.of_match_table = midas_pdev_dt_ids,
		.pm   = &rasm_pm_ops,
	},
	.probe = midas_pdev_probe,
	.remove = midas_pdev_remove,
};

int __init midas_dev_init(void)
{
	int rc = 0;

	rc = register_trace_android_vh_cpufreq_acct_update_power(midas_record_task_times, NULL);
	if (rc < 0) {
		pr_err("register_trace_android_vh_midas_record_task_times failed! rc=%d\n", rc);
		goto err_trace_register;
	}

	rc = midas_direct_reclaim_proc_init();
	if (rc < 0) {
		pr_err("midas_direct_reclaim_proc_init failed! rc=%d\n", rc);
		goto err_proc_init;
	}

	rc = midas_energy_model_proc_init();
	if (rc < 0) {
		pr_err("midas_energy_model_proc_init failed! rc=%d\n", rc);
		goto err_energy_model_proc_init;
	}

	rc = platform_device_register(&midas_pdev);
	if (rc < 0) {
		pr_err("platform_device_register failed! rc=%d\n", rc);
		goto err_device_register;
	}

	rc = platform_driver_register(&midas_pdev_driver);
	if (rc < 0) {
		pr_err("platform_driver_register failed! rc=%d\n", rc);
		goto err_driver_register;
	}

	return 0;

err_driver_register:
	platform_device_unregister(&midas_pdev);
err_device_register:
	midas_energy_model_proc_exit();
err_energy_model_proc_init:
	midas_direct_reclaim_proc_exit();
err_proc_init:
	unregister_trace_android_vh_cpufreq_acct_update_power(midas_record_task_times, NULL);
err_trace_register:
	return rc;
}

void __exit midas_dev_exit(void)
{
	midas_energy_model_proc_exit();
	midas_direct_reclaim_proc_exit();
	unregister_trace_android_vh_cpufreq_acct_update_power(midas_record_task_times, NULL);
	platform_device_unregister(&midas_pdev);
	platform_driver_unregister(&midas_pdev_driver);
}

