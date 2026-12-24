#include <linux/cdev.h>
#include <linux/init.h>
#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/sysfs.h>
#include <linux/of.h>
#include <linux/io.h>

#ifdef CONFIG_OPLUS_RPMH_QCOM
// Qcom header file include.
#include <linux/soc/qcom/smem.h>
#endif

MODULE_LICENSE("GPL v2");
MODULE_AUTHOR("Faquan.Yao");
MODULE_DESCRIPTION("oplus rpmh statics module.");
MODULE_VERSION("1.0");


#ifdef CONFIG_OPLUS_RPMH_QCOM

#define RPM_DYNAMIC_ADDR	0x14
#define RPM_DYNAMIC_ADDR_MASK	0xFFFF

#define STAT_TYPE_OFFSET	0x0
#define COUNT_OFFSET		0x4
#define LAST_ENTERED_AT_OFFSET	0x8
#define LAST_EXITED_AT_OFFSET	0x10
#define ACCUMULATED_OFFSET	0x18
#define CLIENT_VOTES_OFFSET	0x20

#define DDR_STATS_MAGIC_KEY	0xA1157A75
#define DDR_STATS_MAX_NUM_MODES	0x14
#define MAX_DRV			28
#define MAX_MSG_LEN		64
#define DRV_ABSENT		0xdeaddead
#define DRV_INVALID		0xffffdead
#define VOTE_MASK		0x3fff
#define VOTE_X_SHIFT		14

#define DDR_STATS_MAGIC_KEY_ADDR	0x0
#define DDR_STATS_NUM_MODES_ADDR	0x4
#define DDR_STATS_ENTRY_ADDR		0x8
#define DDR_STATS_NAME_ADDR		0x0
#define DDR_STATS_COUNT_ADDR		0x4
#define DDR_STATS_DURATION_ADDR		0x8

#define MAX_ISLAND_STATS_NAME_LENGTH	16
#define MAX_ISLAND_STATS		6
#define ISLAND_STATS_PID		2 /* ADSP PID */
#define ISLAND_STATS_SMEM_ID		653
#define LLC_ISLAND_STATS_SMEM_ID		661

#define STATS_BASEMINOR				0
#define STATS_MAX_MINOR				1
#define STATS_DEVICE_NAME			"stats"
#define SUBSYSTEM_STATS_MAGIC_NUM		(0x9d)
#define SUBSYSTEM_STATS_OTHERS_NUM		(-2)


struct appended_stats {
	u32 client_votes;
	u32 reserved[3];
};

struct subsystem_data {
	const char *name;
	u32 smem_item;
	u32 pid;
	bool not_present;
};

struct sleep_stats {
	u32 stat_type;
	u32 count;
	u64 last_entered_at;
	u64 last_exited_at;
	u64 accumulated;
};

struct stats_config {
	size_t stats_offset;
	size_t ddr_stats_offset;
	size_t cx_vote_offset;
	size_t num_records;
	bool appended_stats_avail;
	bool dynamic_offset;
	bool subsystem_stats_in_smem;
	bool read_ddr_votes;
	bool read_ddr_his;
	bool read_cx_final_vote;
	bool ddr_freq_update;
	bool island_stats_avail;
	bool llc_island_stats_avail;
};

struct stats_data {
	bool appended_stats_avail;
	void __iomem *base;
};

struct stats_drvdata {
	void __iomem *base;
	const struct stats_config *config;
	struct stats_data *d;
	struct dentry *root;
	dev_t		dev_no;
	struct class	*stats_class;
	struct device	*stats_device;
	struct cdev	stats_cdev;
	struct mutex lock;
	struct qmp *qmp;
	ktime_t ddr_freqsync_msg_time;
};


static struct kobject *soc_sleep_kobj;
static struct kobject *master_stats_kobj;
static struct kobj_attribute ka_stat_oplus;
static struct kobj_attribute ka_master_oplus;


static struct subsystem_data subsystems[] = {
	{ "modem", 605, 1 },
	{ "wpss", 605, 13 },
	{ "adsp", 606, 2 },
	{ "cdsp", 607, 5 },
	{ "cdsp1", 607, 12 },
	{ "gpdsp0", 607, 17 },
	{ "gpdsp1", 607, 18 },
	{ "slpi", 608, 3 },
	{ "gpu", 609, 0 },
	{ "display", 610, 0 },
	{ "adsp_island", 613, 2 },
	{ "slpi_island", 613, 3 },
	{ "apss", 631, -1 },
	{ "soccp", 607, 19 },
	{ "dcp", 607, 22 },
};


static const struct stats_config rpm_data = {
	.stats_offset = 0,
	.num_records = 2,
	.appended_stats_avail = true,
	.dynamic_offset = true,
	.subsystem_stats_in_smem = false,
};

static const struct stats_config rpm_v2_data = {
	.stats_offset = 0,
	.num_records = 2,
	.appended_stats_avail = true,
	.dynamic_offset = true,
	.subsystem_stats_in_smem = true,
};

/* Older RPM firmwares have the stats at a fixed offset instead */
static const struct stats_config rpm_data_dba0 = {
	.stats_offset = 0xdba0,
	.num_records = 2,
	.appended_stats_avail = true,
	.dynamic_offset = false,
	.subsystem_stats_in_smem = false,
};

static const struct stats_config rpmh_data_sdm845 = {
	.stats_offset = 0x48,
	.num_records = 2,
	.appended_stats_avail = false,
	.dynamic_offset = false,
	.subsystem_stats_in_smem = true,
};

static const struct stats_config rpmh_data = {
	.stats_offset = 0x48,
	.ddr_stats_offset = 0xb8,
	.num_records = 3,
	.appended_stats_avail = false,
	.dynamic_offset = false,
	.subsystem_stats_in_smem = true,
};

static const struct stats_config rpmh_v2_data = {
	.stats_offset = 0x48,
	.ddr_stats_offset = 0xb8,
	.cx_vote_offset = 0xb8,
	.num_records = 3,
	.appended_stats_avail = false,
	.dynamic_offset = false,
	.subsystem_stats_in_smem = true,
	.read_ddr_votes = true,
};

static const struct stats_config rpmh_v3_data = {
	.stats_offset = 0x48,
	.ddr_stats_offset = 0xb8,
	.cx_vote_offset = 0xb8,
	.num_records = 3,
	.appended_stats_avail = false,
	.dynamic_offset = false,
	.subsystem_stats_in_smem = true,
	.read_ddr_votes = true,
	.ddr_freq_update = true,
};

static const struct stats_config rpmh_v4_data = {
	.stats_offset = 0x48,
	.ddr_stats_offset = 0xb8,
	.cx_vote_offset = 0xb8,
	.num_records = 3,
	.appended_stats_avail = false,
	.dynamic_offset = false,
	.subsystem_stats_in_smem = true,
	.read_ddr_votes = true,
	.read_ddr_his = true,
	.ddr_freq_update = true,
	.read_cx_final_vote = true,
	.island_stats_avail = true,
	.llc_island_stats_avail = true,
};

static const struct of_device_id qcom_stats_table[] = {
	{ .compatible = "qcom,apq8084-rpm-stats", .data = &rpm_data_dba0 },
	{ .compatible = "qcom,msm8226-rpm-stats", .data = &rpm_data_dba0 },
	{ .compatible = "qcom,msm8916-rpm-stats", .data = &rpm_data_dba0 },
	{ .compatible = "qcom,msm8974-rpm-stats", .data = &rpm_data_dba0 },
	{ .compatible = "qcom,rpm-stats", .data = &rpm_data },
	{ .compatible = "qcom,rpm-stats-v2", .data = &rpm_v2_data },
	{ .compatible = "qcom,rpmh-stats", .data = &rpmh_data },
	{ .compatible = "qcom,rpmh-stats-v2", .data = &rpmh_v2_data },
	{ .compatible = "qcom,rpmh-stats-v3", .data = &rpmh_v3_data },
	{ .compatible = "qcom,rpmh-stats-v4", .data = &rpmh_v4_data },
	{ .compatible = "qcom,sdm845-rpmh-stats", .data = &rpmh_data_sdm845 },
	{ }
};

static struct stats_drvdata *drv;
static struct device_node *rpmh_node;

#define MSM_ARCH_TIMER_FREQ 19200000

extern void *get_drvdata(void);

static inline u64 get_time_in_msec(u64 counter)
{
	do_div(counter, (MSM_ARCH_TIMER_FREQ/MSEC_PER_SEC));

	return counter;
}

/*
 * Decode sleep mode name from sleep_stats.stat_type (same as qcom_stats debugfs).
 * HAL historically expects "vlow"/"vmin"; map RPMh aosd/cxsd to those aliases.
 */
static void oplus_sleep_stat_name_from_type(u32 type, char *name, size_t name_len)
{
	char raw[sizeof(u32) + 1] = {0};
	int j;

	if (!name || name_len == 0)
		return;

	for (j = 0; j < sizeof(u32); j++) {
		raw[j] = type & 0xff;
		type >>= 8;
	}
	/* same as qcom_stats: trim whitespace padded in firmware name */
	strim(raw);

	/*
	 * rpm-sleep-stats: "vmin", "vlow"
	 * rpmh-sleep-stats: "aosd", "cxsd", "ddr", ...
	 * Keep HAL-facing aliases for aosd/cxsd used by vendor.oplus.hardware.rpmh.
	 */
	if (!strncmp(raw, "aosd", 4))
		snprintf(name, name_len, "%s", "vlow");
	else if (!strncmp(raw, "cxsd", 4))
		snprintf(name, name_len, "%s", "vmin");
	else
		snprintf(name, name_len, "%s", raw);
}

static inline ssize_t oplus_append_data_to_buf(const char *name, char *buf, int length,
					      struct sleep_stats *stat)
{
	if (!name || !name[0] || !stat)
		return 0;

	return scnprintf(buf, length, "%s:%x:%llx\n",
			 name, stat->count, stat->accumulated);
}

static ssize_t oplus_msm_rpmh_master_stats_print_data(char *prvbuf, ssize_t length,
				struct sleep_stats *stat,
				const char *name)
{
	uint64_t accumulated_duration = stat->accumulated;
	if (stat->last_entered_at > stat->last_exited_at)
		accumulated_duration +=
				(__arch_counter_get_cntvct()
				- stat->last_entered_at);

	return scnprintf(prvbuf, length, "%s:%x:%llx\n",
			name, stat->count,
			get_time_in_msec(accumulated_duration));
}

static ssize_t oplus_rpmh_master_stats_show(struct kobject *kobj,
						struct kobj_attribute *attr, char *buf)
{
	ssize_t length = 0;
	int i = 0, j, n_subsystems;
	struct sleep_stats *stat;
	const char *name;

	n_subsystems = of_property_count_strings(rpmh_node, "ss-name");
	if (n_subsystems < 0) {
		pr_info("%s n_subsystems = %d\n", __func__, n_subsystems);
		goto exit;
	}

	for (i = 0; i < n_subsystems; i++) {
		of_property_read_string_index(rpmh_node, "ss-name", i, &name);
		for (j = 0; j < ARRAY_SIZE(subsystems); j++) {
			if (!strcmp(subsystems[j].name, name)) {
				stat = qcom_smem_get(subsystems[j].pid,
						subsystems[j].smem_item, NULL);
				if (IS_ERR(stat)) {
					pr_info("%s qcom_smem_get(%s, %d, %d) error.\n",
								__func__, subsystems[j].name, subsystems[j].pid, subsystems[j].smem_item);
				} else {
					length += oplus_msm_rpmh_master_stats_print_data(
								buf + length, PAGE_SIZE - length,
								stat, subsystems[j].name);
				}
				break;
			}
		}
	}
exit:
	return length;
}

static ssize_t oplus_rpmh_stats_show(struct kobject *kobj,
						struct kobj_attribute *attr, char *buf)
{
	int i;
	ssize_t length = 0, op_length;
	size_t stats_offset;
	u32 rec_offset = 0;
	void __iomem *reg;
	struct sleep_stats stat;
	char name[sizeof(u32) + 1];
	u64 accumulated;

	if (!drv || !drv->config || !drv->base)
		return 0;

	stats_offset = drv->config->stats_offset;

	/*
	 * RPM targets expose a dynamic stats pointer at base+0x14 (low 16 bits).
	 * Without this, oplus_rpmh_stats reads wrong MMIO and reports garbage
	 * duration / mismatched counts vs /sys/kernel/debug/qcom_stats/{vlow,vmin}.
	 */
	if (drv->config->dynamic_offset) {
		stats_offset = readl_relaxed(drv->base + RPM_DYNAMIC_ADDR);
		stats_offset &= RPM_DYNAMIC_ADDR_MASK;
	}

	for (i = 0; i < drv->config->num_records; i++) {
		reg = drv->base + stats_offset + rec_offset;

		stat.stat_type = le32_to_cpu(readl_relaxed(reg + STAT_TYPE_OFFSET));
		stat.count = le32_to_cpu(readl_relaxed(reg + COUNT_OFFSET));
		stat.last_entered_at = le64_to_cpu(readq(reg + LAST_ENTERED_AT_OFFSET));
		stat.last_exited_at = le64_to_cpu(readq(reg + LAST_EXITED_AT_OFFSET));
		stat.accumulated = le64_to_cpu(readq(reg + ACCUMULATED_OFFSET));

		/* Align with qcom_stats: include in-sleep duration before unit convert. */
		accumulated = stat.accumulated;
		if (stat.last_entered_at > stat.last_exited_at)
			accumulated += (__arch_counter_get_cntvct() - stat.last_entered_at);

		stat.accumulated = get_time_in_msec(accumulated);

		oplus_sleep_stat_name_from_type(stat.stat_type, name, sizeof(name));
		op_length = oplus_append_data_to_buf(name, buf + length,
						     PAGE_SIZE - length, &stat);
		if (op_length <= 0)
			goto next_record;
		if (op_length >= PAGE_SIZE - length)
			goto exit;

		length += op_length;

next_record:
		rec_offset += sizeof(struct sleep_stats);
		if (drv->config->appended_stats_avail)
			rec_offset += sizeof(struct appended_stats);
	}
exit:
	return length;
}
#endif

static int __init oplus_rpmh_statics_init(void) {
	int res = 0;
	#ifdef CONFIG_OPLUS_RPMH_QCOM
	const struct of_device_id *match_ptr;
	#endif

	pr_info("%s oplus_rpmh_statics_init...\n", __func__);

	#ifdef CONFIG_OPLUS_RPMH_QCOM
	rpmh_node = of_find_matching_node_and_match(NULL, qcom_stats_table, &match_ptr);
	if (!rpmh_node) {
		pr_err("%s rpmh_node is null\n", __func__);
		return -ENODEV;
	}

	drv = (struct stats_drvdata *)get_drvdata();
	if (!drv) {
		pr_err("%s drv is null\n", __func__);
		of_node_put(rpmh_node);
		return -ENODEV;
	}

	soc_sleep_kobj = kobject_create_and_add("soc_sleep", &THIS_MODULE->mkobj.kobj);
	if (!soc_sleep_kobj) {
		pr_err("%s soc_sleep_kobj is null\n", __func__);
		of_node_put(rpmh_node);
		return -ENOMEM;
	}
	sysfs_attr_init(&ka_stat_oplus.attr);
	ka_stat_oplus.attr.name = "oplus_rpmh_stats";
	ka_stat_oplus.attr.mode = 0444;
	ka_stat_oplus.show = oplus_rpmh_stats_show;

	res = sysfs_create_file(soc_sleep_kobj, &ka_stat_oplus.attr);
	if (res) {
		pr_err("%s sysfs_create_file failed\n", __func__);
		of_node_put(rpmh_node);
		return res;
	}


	master_stats_kobj = kobject_create_and_add("rpmh_stats",  &THIS_MODULE->mkobj.kobj);
	if (!master_stats_kobj) {
		pr_err("%s master_stats_kobj is null\n", __func__);
		of_node_put(rpmh_node);
		return -ENOMEM;
	}
	sysfs_attr_init(&ka_master_oplus.attr);
	ka_master_oplus.attr.name = "oplus_rpmh_master_stats";
	ka_master_oplus.attr.mode = 0444;
	ka_master_oplus.show = oplus_rpmh_master_stats_show;

	res = sysfs_create_file(master_stats_kobj, &ka_master_oplus.attr);
	if (res) {
		pr_err("%s sysfs_create_file failed\n", __func__);
		of_node_put(rpmh_node);
		return res;
	}

	of_node_put(rpmh_node);
	#endif

	return res;
}

static void __exit oplus_rpmh_statics_exit(void) {
	#ifdef CONFIG_OPLUS_RPMH_QCOM
	sysfs_remove_file(soc_sleep_kobj, &ka_stat_oplus.attr);
	kobject_del(soc_sleep_kobj);

	sysfs_remove_file(master_stats_kobj, &ka_master_oplus.attr);
	kobject_del(master_stats_kobj);

	of_node_put(rpmh_node);
	#endif
}

module_init(oplus_rpmh_statics_init);
module_exit(oplus_rpmh_statics_exit);