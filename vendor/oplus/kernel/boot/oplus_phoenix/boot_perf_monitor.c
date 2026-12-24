#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/cpufreq.h>
#include <linux/sched.h>
#include <linux/topology.h>
#include <linux/mm.h>
#include <linux/vmstat.h>

#define MODULE_NAME "boot_perf_monitor"

void boot_perf_monitor(void);

static void log_cpu_status(void)
{
    struct cpufreq_policy *policy;
    unsigned int freq;
    int cpu;

    pr_info("[%s] === CPU boot Status ===\n", MODULE_NAME);

    for_each_online_cpu(cpu) {
        policy = cpufreq_cpu_get(cpu);
        if (!policy)
            continue;

        freq = cpufreq_get(cpu);

        pr_info("[%s] CPU%d:%uKHz, governor:%s max_freq[%s]\n", 
                MODULE_NAME, cpu, freq, 
                policy->governor ? policy->governor->name : "N/A",
                (policy->max < policy->cpuinfo.max_freq) ? "LIMITED" : "MAX");

        cpufreq_cpu_put(policy);
    }
}

static void log_memory_status(void)
{
    struct sysinfo si;
    unsigned long used_mem, total_mem;
    unsigned int usage_percent;

    si_meminfo(&si);

    total_mem = si.totalram * si.mem_unit / (1024 * 1024); // MB
    used_mem = (si.totalram - si.freeram) * si.mem_unit / (1024 * 1024); // MB
    usage_percent = (used_mem * 100) / total_mem;

    pr_info("[%s] Memory: %u%% used (%lu MB total)\n", 
            MODULE_NAME, usage_percent, total_mem);
}

//Primary performance monitoring functions
void boot_perf_monitor(void)
{
    log_cpu_status();
    log_memory_status();
}