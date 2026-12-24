// SPDX-License-Identifier: GPL-2.0-only
/*
 * ocpb_sysfs.c — /sys/class/oplus_ocpb module-level observability (OBS-01)
 */

#include <linux/device.h>
#include <linux/version.h>
#include <linux/errno.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/string.h>
#include <linux/sysfs.h>

#include "oplus_ocpb.h"

#define OCPB_PATCH_RX_MAX  (4 * 1024 * 1024)

struct ocpb_sysfs_state {
	char base_state[16];
	char patch_state[16];
	char base_source[OPLUS_OCPB_FW_NAME_MAX];
	struct oplus_ocpb_version_info base_ver;
	struct oplus_ocpb_version_info active_ver;
	struct oplus_ocpb_version_info effective_ver;
	struct oplus_ocpb_version_info applied_patch_ver;
	int last_base_error;
	int last_patch_error;
};

static struct ocpb_sysfs_state ocpb_sysfs_st;
static DEFINE_MUTEX(ocpb_sysfs_mutex);

static struct class *ocpb_sysfs_class;
static struct device *ocpb_sysfs_dev;

static ssize_t ocpb_sysfs_show_version(char *buf, const struct oplus_ocpb_version_info *v)
{
	if (!v->valid)
		return sysfs_emit(buf, "none\n");
	return sysfs_emit(buf, "%u.%u\n", v->major, v->minor);
}

static ssize_t ready_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	return sysfs_emit(buf, "%d\n", oplus_ocpb_is_ready() ? 1 : 0);
}
static DEVICE_ATTR_RO(ready);

static ssize_t base_state_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	char state[16];

	mutex_lock(&ocpb_sysfs_mutex);
	strscpy(state, ocpb_sysfs_st.base_state, sizeof(state));
	mutex_unlock(&ocpb_sysfs_mutex);
	return sysfs_emit(buf, "%s\n", state);
}
static DEVICE_ATTR_RO(base_state);

static ssize_t patch_state_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	char state[16];

	mutex_lock(&ocpb_sysfs_mutex);
	strscpy(state, ocpb_sysfs_st.patch_state, sizeof(state));
	mutex_unlock(&ocpb_sysfs_mutex);
	return sysfs_emit(buf, "%s\n", state);
}
static DEVICE_ATTR_RO(patch_state);

static ssize_t base_version_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	ssize_t n;

	mutex_lock(&ocpb_sysfs_mutex);
	n = ocpb_sysfs_show_version(buf, &ocpb_sysfs_st.base_ver);
	mutex_unlock(&ocpb_sysfs_mutex);
	return n;
}
static DEVICE_ATTR_RO(base_version);

static ssize_t active_version_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	ssize_t n;

	mutex_lock(&ocpb_sysfs_mutex);
	n = ocpb_sysfs_show_version(buf, &ocpb_sysfs_st.active_ver);
	mutex_unlock(&ocpb_sysfs_mutex);
	return n;
}
static DEVICE_ATTR_RO(active_version);

static ssize_t effective_version_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	ssize_t n;

	mutex_lock(&ocpb_sysfs_mutex);
	n = ocpb_sysfs_show_version(buf, &ocpb_sysfs_st.effective_ver);
	mutex_unlock(&ocpb_sysfs_mutex);
	return n;
}
static DEVICE_ATTR_RO(effective_version);

static ssize_t applied_patch_version_show(struct device *dev,
					  struct device_attribute *attr, char *buf)
{
	ssize_t n;

	mutex_lock(&ocpb_sysfs_mutex);
	n = ocpb_sysfs_show_version(buf, &ocpb_sysfs_st.applied_patch_ver);
	mutex_unlock(&ocpb_sysfs_mutex);
	return n;
}
static DEVICE_ATTR_RO(applied_patch_version);

static ssize_t last_base_error_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	int err;

	mutex_lock(&ocpb_sysfs_mutex);
	err = ocpb_sysfs_st.last_base_error;
	mutex_unlock(&ocpb_sysfs_mutex);
	return sysfs_emit(buf, "%d\n", err);
}
static DEVICE_ATTR_RO(last_base_error);

static ssize_t last_patch_error_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	int err;

	mutex_lock(&ocpb_sysfs_mutex);
	err = ocpb_sysfs_st.last_patch_error;
	mutex_unlock(&ocpb_sysfs_mutex);
	return sysfs_emit(buf, "%d\n", err);
}
static DEVICE_ATTR_RO(last_patch_error);

static ssize_t last_error_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	int b, p, abs_b, abs_p, out;

	mutex_lock(&ocpb_sysfs_mutex);
	b = ocpb_sysfs_st.last_base_error;
	p = ocpb_sysfs_st.last_patch_error;
	mutex_unlock(&ocpb_sysfs_mutex);

	abs_b = b < 0 ? -b : b;
	abs_p = p < 0 ? -p : p;
	if (abs_p > abs_b)
		out = p;
	else if (abs_b > abs_p)
		out = b;
	else if (p != 0)
		out = p;
	else
		out = b;

	return sysfs_emit(buf, "%d\n", out);
}
static DEVICE_ATTR_RO(last_error);

static ssize_t base_source_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	char src[OPLUS_OCPB_FW_NAME_MAX];

	mutex_lock(&ocpb_sysfs_mutex);
	strscpy(src, ocpb_sysfs_st.base_source, sizeof(src));
	mutex_unlock(&ocpb_sysfs_mutex);

	if (src[0] == '\0')
		return sysfs_emit(buf, "none\n");
	return sysfs_emit(buf, "%s\n", src);
}
static DEVICE_ATTR_RO(base_source);

static ssize_t patch_load_state_show(struct device *dev,
				     struct device_attribute *attr, char *buf)
{
	return sysfs_emit(buf, "%s\n", ocpb_patch_load_state_str());
}
static DEVICE_ATTR_RO(patch_load_state);

static ssize_t patch_load_write(struct file *file, struct kobject *kobj,
#if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 18, 0)
				const struct bin_attribute *attr, char *buf,
#else
				struct bin_attribute *attr, char *buf,
#endif
				loff_t off, size_t count)
{
	int ret;

	if (count == 0)
		return 0;

	ret = ocpb_patch_rx_append(buf, count, off);
	if (ret)
		return ret;
	return count;
}

static struct bin_attribute dev_attr_patch_load = {
	.attr = {
		.name = "patch_load",
		.mode = 0200,
	},
	.size = OCPB_PATCH_RX_MAX,
	.write = patch_load_write,
};

/**
 * ocpb_trim_and_copy_trigger() - trim trailing \n/\0 and copy into buffer
 * @buf:  source from sysfs write
 * @count: raw byte count from sysfs write
 * @tmp:  destination buffer
 * @tmp_size: size of @tmp
 * @out_len: output — length of trimmed string (excluding NUL)
 *
 * Strips trailing '\n' and '\0' characters, copies the trimmed content into
 * @tmp, NUL-terminates it, and sets @out_len.
 *
 * Returns 0 on success, -EINVAL if input is empty or too long for @tmp.
 */
static int ocpb_trim_and_copy_trigger(const char *buf, size_t count,
				      char *tmp, size_t tmp_size,
				      size_t *out_len)
{
	size_t len = count;

	while (len > 0 && (buf[len - 1] == '\n' || buf[len - 1] == '\0'))
		len--;
	if (len == 0)
		return -EINVAL;
	if (len >= tmp_size)
		return -EINVAL;

	memmove(tmp, buf, len);
	tmp[len] = '\0';
	*out_len = len;
	return 0;
}

static int ocpb_sysfs_parse_trigger(const char *buf, size_t count,
				    bool *commit, bool *cancel)
{
	char tmp[32];
	size_t len;

	if (!buf || !commit || !cancel)
		return -EINVAL;

	*commit = false;
	*cancel = false;

	if (ocpb_trim_and_copy_trigger(buf, count, tmp, sizeof(tmp), &len))
		return -EINVAL;

	if (strncmp(tmp, "cancel", sizeof(tmp)) == 0) {
		*cancel = true;
		return 0;
	}

	if (strncmp(tmp, "commit", sizeof(tmp)) == 0 || strncmp(tmp, "1", sizeof(tmp)) == 0) {
		*commit = true;
		return 0;
	}

	return -EINVAL;
}

static ssize_t trigger_store(struct device *dev, struct device_attribute *attr,
			     const char *buf, size_t count)
{
	bool commit, cancel;
	int ret;

	ret = ocpb_sysfs_parse_trigger(buf, count, &commit, &cancel);
	if (ret) {
		pr_err("oplus_ocpb: sysfs trigger parse failed\n");
		return ret;
	}

	if (cancel) {
		pr_info("oplus_ocpb: sysfs trigger cancel\n");
		ocpb_patch_rx_cancel();
		return count;
	}

	ret = ocpb_patch_schedule_commit();
	if (ret) {
		pr_err("oplus_ocpb: sysfs trigger commit schedule failed: %d\n", ret);
		return ret;
	}
	return count;
}
static DEVICE_ATTR_WO(trigger);

static struct attribute *ocpb_sysfs_attrs[] = {
	&dev_attr_ready.attr,
	&dev_attr_base_state.attr,
	&dev_attr_patch_state.attr,
	&dev_attr_base_version.attr,
	&dev_attr_active_version.attr,
	&dev_attr_effective_version.attr,
	&dev_attr_applied_patch_version.attr,
	&dev_attr_last_base_error.attr,
	&dev_attr_last_patch_error.attr,
	&dev_attr_last_error.attr,
	&dev_attr_base_source.attr,
	&dev_attr_patch_load_state.attr,
	&dev_attr_trigger.attr,
	NULL,
};

static const struct attribute_group ocpb_sysfs_attr_group = {
	.attrs = ocpb_sysfs_attrs,
};

static const struct attribute_group *ocpb_sysfs_attr_groups[] = {
	&ocpb_sysfs_attr_group,
	NULL,
};

void ocpb_sysfs_set_base_loading(void)
{
	mutex_lock(&ocpb_sysfs_mutex);
	strscpy(ocpb_sysfs_st.base_state, "loading", sizeof(ocpb_sysfs_st.base_state));
	mutex_unlock(&ocpb_sysfs_mutex);
}

void ocpb_sysfs_set_base_source(const char *name)
{
	mutex_lock(&ocpb_sysfs_mutex);
	if (name)
		strscpy(ocpb_sysfs_st.base_source, name,
			sizeof(ocpb_sysfs_st.base_source));
	else
		strscpy(ocpb_sysfs_st.base_source, "none",
			sizeof(ocpb_sysfs_st.base_source));
	mutex_unlock(&ocpb_sysfs_mutex);
}

void ocpb_sysfs_set_base_error(int err)
{
	mutex_lock(&ocpb_sysfs_mutex);
	ocpb_sysfs_st.last_base_error = err;
	strscpy(ocpb_sysfs_st.base_state, "error", sizeof(ocpb_sysfs_st.base_state));
	mutex_unlock(&ocpb_sysfs_mutex);
}

void ocpb_sysfs_set_patch_error(int err)
{
	mutex_lock(&ocpb_sysfs_mutex);
	ocpb_sysfs_st.last_patch_error = err;
	strscpy(ocpb_sysfs_st.patch_state, "error", sizeof(ocpb_sysfs_st.patch_state));
	mutex_unlock(&ocpb_sysfs_mutex);
}

void ocpb_sysfs_set_patch_state(const char *state)
{
	if (!state)
		return;
	mutex_lock(&ocpb_sysfs_mutex);
	strscpy(ocpb_sysfs_st.patch_state, state, sizeof(ocpb_sysfs_st.patch_state));
	mutex_unlock(&ocpb_sysfs_mutex);
}

void ocpb_sysfs_on_staging_parsed(struct oplus_ocpb_param_set *ps)
{
	if (!ps)
		return;

	mutex_lock(&ocpb_sysfs_mutex);
	ocpb_sysfs_st.base_ver.major = ps->file_version_major;
	ocpb_sysfs_st.base_ver.minor = ps->file_version_minor;
	ocpb_sysfs_st.base_ver.valid = true;
	strscpy(ocpb_sysfs_st.base_state, "loading", sizeof(ocpb_sysfs_st.base_state));
	mutex_unlock(&ocpb_sysfs_mutex);
}

void ocpb_sysfs_on_base_committed(bool first_ready)
{
	mutex_lock(&ocpb_sysfs_mutex);
	if (first_ready) {
		ocpb_sysfs_st.active_ver = ocpb_sysfs_st.base_ver;
		ocpb_sysfs_st.effective_ver = ocpb_sysfs_st.base_ver;
		ocpb_sysfs_st.applied_patch_ver.valid = false;
	}
	strscpy(ocpb_sysfs_st.base_state, "ready", sizeof(ocpb_sysfs_st.base_state));
	ocpb_sysfs_st.last_base_error = 0;
	mutex_unlock(&ocpb_sysfs_mutex);
}

void ocpb_sysfs_on_patch_committed(struct oplus_ocpb_param_set *ps)
{
	if (!ps)
		return;

	mutex_lock(&ocpb_sysfs_mutex);
	ocpb_sysfs_st.applied_patch_ver.major = ps->file_version_major;
	ocpb_sysfs_st.applied_patch_ver.minor = ps->file_version_minor;
	ocpb_sysfs_st.applied_patch_ver.valid = true;
	ocpb_sysfs_st.effective_ver = ocpb_sysfs_st.applied_patch_ver;
	ocpb_sysfs_st.active_ver = ocpb_sysfs_st.effective_ver;
	strscpy(ocpb_sysfs_st.patch_state, "applied", sizeof(ocpb_sysfs_st.patch_state));
	ocpb_sysfs_st.last_patch_error = 0;
	mutex_unlock(&ocpb_sysfs_mutex);
}

void ocpb_sysfs_clear_patch_version(void)
{
	mutex_lock(&ocpb_sysfs_mutex);
	ocpb_sysfs_st.applied_patch_ver.valid = false;
	ocpb_sysfs_st.effective_ver = ocpb_sysfs_st.base_ver;
	mutex_unlock(&ocpb_sysfs_mutex);
}

int ocpb_sysfs_init(void)
{
	int ret;

	mutex_lock(&ocpb_sysfs_mutex);
	strscpy(ocpb_sysfs_st.base_state, "idle", sizeof(ocpb_sysfs_st.base_state));
	strscpy(ocpb_sysfs_st.patch_state, "idle", sizeof(ocpb_sysfs_st.patch_state));
	strscpy(ocpb_sysfs_st.base_source, "none", sizeof(ocpb_sysfs_st.base_source));
	ocpb_sysfs_st.last_base_error = 0;
	ocpb_sysfs_st.last_patch_error = 0;
	mutex_unlock(&ocpb_sysfs_mutex);

#if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 4, 0)
	ocpb_sysfs_class = class_create("oplus_ocpb");
#else
	ocpb_sysfs_class = class_create(THIS_MODULE, "oplus_ocpb");
#endif
	if (IS_ERR(ocpb_sysfs_class))
		return PTR_ERR(ocpb_sysfs_class);

	ocpb_sysfs_class->dev_groups = ocpb_sysfs_attr_groups;

	ocpb_sysfs_dev = device_create(ocpb_sysfs_class, NULL, MKDEV(0, 0), NULL,
				       "oplus_ocpb");
	if (IS_ERR(ocpb_sysfs_dev)) {
		ret = PTR_ERR(ocpb_sysfs_dev);
		class_destroy(ocpb_sysfs_class);
		ocpb_sysfs_class = NULL;
		return ret;
	}

	ret = device_create_bin_file(ocpb_sysfs_dev, &dev_attr_patch_load);
	if (ret) {
		device_destroy(ocpb_sysfs_class, ocpb_sysfs_dev->devt);
		ocpb_sysfs_dev = NULL;
		class_destroy(ocpb_sysfs_class);
		ocpb_sysfs_class = NULL;
		return ret;
	}
	return 0;
}

void ocpb_sysfs_exit(void)
{
	if (ocpb_sysfs_dev) {
		device_remove_bin_file(ocpb_sysfs_dev, &dev_attr_patch_load);
		device_destroy(ocpb_sysfs_class, ocpb_sysfs_dev->devt);
		ocpb_sysfs_dev = NULL;
	}
	if (ocpb_sysfs_class) {
		class_destroy(ocpb_sysfs_class);
		ocpb_sysfs_class = NULL;
	}
}
