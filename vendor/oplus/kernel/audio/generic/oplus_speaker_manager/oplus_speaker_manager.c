/************************************************************************************
** File:     oplus_speaker_manager.c
** Copyright (C), 2026, OPLUS Mobile Comm Corp., Ltd
**
** Description:
**      Unified PA (Power Amplifier) Manager
**
** Version:  2.0
************************************************************************************/

#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/slab.h>
#include <sound/soc.h>

#include "oplus_speaker_manager.h"
#include "oplus_speaker_manager_platform.h"
#include "oplus_speaker_manager_codec.h"

#define PA_DRV "oplus_pa_mgr"

#define FF_VAL 0xFF
#define PA_KCONTROL_NAME_MAX (50)

#define PA_LOG_INFO(fmt, ...) \
	pr_info(PA_DRV ": [%s] " fmt, __func__, ##__VA_ARGS__)
#define PA_LOG_ERR(fmt, ...) \
	pr_err(PA_DRV ": [%s] " fmt, __func__, ##__VA_ARGS__)
#define PA_LOG_DEBUG(fmt, ...) \
	pr_debug(PA_DRV ": [%s] " fmt, __func__, ##__VA_ARGS__)

struct oplus_pa_manager {
	uint32_t chipset;
	int enable;
	int vdd_need;
	int boost_vol;
	int force_mute;
	int fb_enable;
	int fb_bypass;
	enum oplus_pa_work_mode work_mode;
};

struct oplus_pa_node {
	struct oplus_pa_device dev;
	struct list_head list;
};

static LIST_HEAD(g_dev_list);
static DEFINE_MUTEX(g_mutex);
static DEFINE_MUTEX(g_probe_mutex);
static struct oplus_pa_manager *g_pa;

static void pa_enable(int enable);

static const char *const pa_vdd_text[]    = {"None", "Need"};

static struct soc_enum pa_vdd_enum =
	SOC_ENUM_SINGLE_EXT(ARRAY_SIZE(pa_vdd_text), pa_vdd_text);

static const char *const pa_boost_voltage_text[]  = {
	[PA_BOOST_LEVEL_1]   = "Level_1",
	[PA_BOOST_LEVEL_2]   = "Level_2",
	[PA_BOOST_LEVEL_3]   = "Level_3",
	[PA_BOOST_LEVEL_4]   = "Level_4",
};

static struct soc_enum pa_boost_voltage_enum =
	SOC_ENUM_SINGLE_EXT(ARRAY_SIZE(pa_boost_voltage_text), pa_boost_voltage_text);

static const char *const pa_mode_text[] = {
	[PA_WM_OFF]         = "Off",
	[PA_WM_MUSIC]       = "Music",
	[PA_WM_VOICE]       = "Voice",
	[PA_WM_FM]          = "Fm",
	[PA_WM_RECEIVER]    = "Receiver",
	[PA_WM_FACTORY]     = "Factory",
};

static struct soc_enum pa_mode_enum =
	SOC_ENUM_SINGLE_EXT(ARRAY_SIZE(pa_mode_text), pa_mode_text);

static const char *const switch_text[] = {"Off", "On"};

static struct soc_enum pa_switch_enum =
	SOC_ENUM_SINGLE_EXT(ARRAY_SIZE(switch_text), switch_text);

static struct soc_enum pa_force_mute_enum =
	SOC_ENUM_SINGLE_EXT(ARRAY_SIZE(switch_text), switch_text);

static struct soc_enum pa_feedback_enum =
	SOC_ENUM_SINGLE_EXT(ARRAY_SIZE(switch_text), switch_text);

static const struct snd_kcontrol_new pa_controls[] = {
	SOC_SINGLE_EXT("Ext_Amp_Chipset", SND_SOC_NOPM, 0, FF_VAL, 0,
			pa_chipset_get, pa_chipset_set),
	SOC_ENUM_EXT("Ext_Amp_Vdd_Need", pa_vdd_enum,
			pa_vdd_get, pa_vdd_set),
	SOC_ENUM_EXT("Ext_Amp_Boost_Voltage", pa_boost_voltage_enum,
			pa_boost_voltage_get, pa_boost_voltage_set),
	SOC_ENUM_EXT("Ext_Amp_Mode", pa_mode_enum,
			pa_mode_get, pa_mode_set),
	SOC_ENUM_EXT("Ext_Amp_Force_Mute", pa_force_mute_enum,
			pa_force_mute_get, pa_force_mute_set),
	SOC_ENUM_EXT("Ext_Amp_Switch", pa_switch_enum,
			pa_switch_get, pa_switch_set),
	SOC_ENUM_EXT("Amp_Check_Feedback", pa_feedback_enum,
			pa_feedback_get, pa_feedback_set),
	SOC_SINGLE_EXT("Amp_Bypass_Feedback", SND_SOC_NOPM, 0, FF_VAL, 0,
			pa_feedback_bypass_get, pa_feedback_bypass_set),
};

static inline bool is_ready(void)
{
	return !list_empty(&g_dev_list) && g_pa;
}

static inline int validate_val(int val, unsigned max)
{
	if (val < 0 || (unsigned)val >= max) {
		PA_LOG_ERR("value %d out of range [0, %u)\n", val, max);
		return -EINVAL;
	}
	return 0;
}

int pa_chipset_get(struct snd_kcontrol *kcontrol, struct snd_ctl_elem_value *ucontrol)
{
	struct oplus_pa_node *entry;
	int ret = 0;

	mutex_lock(&g_mutex);
	if (!is_ready()) {
		ucontrol->value.integer.value[0] = PA_MFR_COUNT;
		ret = 1;
		goto exit;
	}

	g_pa->chipset = 0;
	list_for_each_entry(entry, &g_dev_list, list) {
		g_pa->chipset |= entry->dev.chipset;
	}
	ucontrol->value.integer.value[0] = g_pa->chipset;

exit:
	mutex_unlock(&g_mutex);
	return ret;
}

int pa_chipset_set(struct snd_kcontrol *kcontrol, struct snd_ctl_elem_value *ucontrol)
{
	return 0;
}

int pa_vdd_get(struct snd_kcontrol *kcontrol, struct snd_ctl_elem_value *ucontrol)
{
	struct oplus_pa_node *entry;
	int ret = 0;

	mutex_lock(&g_mutex);
	if (!is_ready()) {
		ucontrol->value.integer.value[0] = 0;
		ret = 1;
		goto exit;
	}

	g_pa->vdd_need = 0;
	list_for_each_entry(entry, &g_dev_list, list) {
		if (entry->dev.vdd_need) {
			g_pa->vdd_need = 1;
			break;
		}
	}
	ucontrol->value.integer.value[0] = g_pa->vdd_need;

exit:
	mutex_unlock(&g_mutex);
	return ret;
}

int pa_vdd_set(struct snd_kcontrol *kcontrol, struct snd_ctl_elem_value *ucontrol)
{
	return 0;
}

int pa_boost_voltage_get(struct snd_kcontrol *kcontrol, struct snd_ctl_elem_value *ucontrol)
{
	mutex_lock(&g_mutex);
	ucontrol->value.integer.value[0] = g_pa ? g_pa->boost_vol : 0;
	mutex_unlock(&g_mutex);

	return 0;
}

int pa_boost_voltage_set(struct snd_kcontrol *kcontrol, struct snd_ctl_elem_value *ucontrol)
{
	struct oplus_pa_node *entry;
	int val = ucontrol->value.integer.value[0];
	int ret = 0;

	if (validate_val(val, ARRAY_SIZE(pa_boost_voltage_text))) {
		return -EINVAL;
	}

	mutex_lock(&g_mutex);
	if (!is_ready()) {
		ret = 1;
		goto exit;
	}

	g_pa->boost_vol = val;
	list_for_each_entry(entry, &g_dev_list, list) {
		if (entry->dev.ops && entry->dev.ops->boost_voltage_set) {
			entry->dev.ops->boost_voltage_set(&entry->dev, val);
		}
	}

exit:
	mutex_unlock(&g_mutex);
	return ret;
}

int pa_mode_get(struct snd_kcontrol *kcontrol, struct snd_ctl_elem_value *ucontrol)
{
	mutex_lock(&g_mutex);
	ucontrol->value.integer.value[0] = g_pa ? (int)g_pa->work_mode : 0;
	mutex_unlock(&g_mutex);

	return 0;
}

int pa_mode_set(struct snd_kcontrol *kcontrol, struct snd_ctl_elem_value *ucontrol)
{
	struct oplus_pa_node *entry;
	int val = ucontrol->value.integer.value[0];
	int ret = 0;

	if (validate_val(val, ARRAY_SIZE(pa_mode_text))) {
		return -EINVAL;
	}

	mutex_lock(&g_mutex);
	if (!is_ready()) {
		ret = 1;
		goto exit;
	}

	g_pa->work_mode = (enum oplus_pa_work_mode)val;
	list_for_each_entry(entry, &g_dev_list, list) {
		entry->dev.mode = val;
		if (entry->dev.ops && entry->dev.ops->mode_set) {
			entry->dev.ops->mode_set(&entry->dev, val);
		}
	}

exit:
	mutex_unlock(&g_mutex);
	return ret;
}

int pa_force_mute_get(struct snd_kcontrol *kcontrol, struct snd_ctl_elem_value *ucontrol)
{
	mutex_lock(&g_mutex);
	ucontrol->value.integer.value[0] = g_pa ? g_pa->force_mute : 0;
	mutex_unlock(&g_mutex);

	return 0;
}

int pa_force_mute_set(struct snd_kcontrol *kcontrol, struct snd_ctl_elem_value *ucontrol)
{
	struct oplus_pa_node *entry;
	int val = ucontrol->value.integer.value[0];

	if (validate_val(val, ARRAY_SIZE(switch_text))) {
		return -EINVAL;
	}

	mutex_lock(&g_mutex);
	if (!is_ready()) {
		mutex_unlock(&g_mutex);
		return 1;
	}

	if (val == g_pa->force_mute) {
		mutex_unlock(&g_mutex);
		return 0;
	}

	g_pa->force_mute = val;
	PA_LOG_INFO("val=%d\n", val);
	list_for_each_entry(entry, &g_dev_list, list) {
		if (entry->dev.ops && entry->dev.ops->force_mute_set) {
			entry->dev.ops->force_mute_set(&entry->dev, val);
		}
	}
	mutex_unlock(&g_mutex);

	return 0;
}

int pa_switch_get(struct snd_kcontrol *kcontrol, struct snd_ctl_elem_value *ucontrol)
{
	mutex_lock(&g_mutex);
	ucontrol->value.integer.value[0] = g_pa ? g_pa->enable : 0;
	mutex_unlock(&g_mutex);

	return 0;
}

int pa_switch_set(struct snd_kcontrol *kcontrol, struct snd_ctl_elem_value *ucontrol)
{
	int val = ucontrol->value.integer.value[0];

	if (validate_val(val, ARRAY_SIZE(switch_text))) {
		return -EINVAL;
	}

	mutex_lock(&g_mutex);
	if (!g_pa) {
		mutex_unlock(&g_mutex);
		return 1;
	}

	g_pa->enable = val;
	PA_LOG_INFO("enable=%d\n", val);
	if (val) {
		pa_enable(PA_ON);
	} else {
		pa_enable(PA_OFF);
	}
	mutex_unlock(&g_mutex);

	return 0;
}

int pa_feedback_get(struct snd_kcontrol *kcontrol, struct snd_ctl_elem_value *ucontrol)
{
	mutex_lock(&g_mutex);
	ucontrol->value.integer.value[0] = g_pa ? g_pa->fb_enable : 0;
	mutex_unlock(&g_mutex);

	return 0;
}

int pa_feedback_set(struct snd_kcontrol *kcontrol, struct snd_ctl_elem_value *ucontrol)
{
	struct oplus_pa_node *entry;
	int val = ucontrol->value.integer.value[0];
	int ret = 0;

	if (validate_val(val, ARRAY_SIZE(switch_text))) {
		return -EINVAL;
	}

	mutex_lock(&g_mutex);
	if (!is_ready()) {
		ret = 1;
		goto exit;
	}

	if (val == g_pa->fb_enable) {
		goto exit;
	}

	g_pa->fb_enable = val;
	list_for_each_entry(entry, &g_dev_list, list) {
		if (entry->dev.ops && entry->dev.ops->feedback_set) {
			entry->dev.ops->feedback_set(val);
		}
	}

exit:
	mutex_unlock(&g_mutex);
	return ret;
}

int pa_feedback_bypass_get(struct snd_kcontrol *kcontrol, struct snd_ctl_elem_value *ucontrol)
{
	mutex_lock(&g_mutex);
	ucontrol->value.integer.value[0] = g_pa ? g_pa->fb_bypass : 0;
	mutex_unlock(&g_mutex);

	return 0;
}

int pa_feedback_bypass_set(struct snd_kcontrol *kcontrol, struct snd_ctl_elem_value *ucontrol)
{
	struct oplus_pa_node *entry;
	int val = ucontrol->value.integer.value[0];
	int ret = 0;

	if (val < 0 || val > FF_VAL) {
		return -EINVAL;
	}

	mutex_lock(&g_mutex);
	if (!is_ready()) {
		ret = 1;
		goto exit;
	}

	if (val == g_pa->fb_bypass) {
		goto exit;
	}

	g_pa->fb_bypass = val;
	list_for_each_entry(entry, &g_dev_list, list) {
		if (entry->dev.ops && entry->dev.ops->feedback_bypass_set) {
			entry->dev.ops->feedback_bypass_set(val);
		}
	}

exit:
	mutex_unlock(&g_mutex);
	return ret;
}


int pa_channel_switch_info(struct snd_kcontrol *kcontrol, struct snd_ctl_elem_info *uinfo)
{
	int count = 0;

	uinfo->type = SNDRV_CTL_ELEM_TYPE_ENUMERATED;
	uinfo->count = 1;

	count = ARRAY_SIZE(switch_text);
	uinfo->value.enumerated.items = count;

	if (uinfo->value.enumerated.item >= count) {
		uinfo->value.enumerated.item = count - 1;
	}

	strscpy(uinfo->value.enumerated.name,
		switch_text[uinfo->value.enumerated.item],
		strlen(switch_text[uinfo->value.enumerated.item]) + 1);

	return 0;
}

int pa_channel_switch_get(struct snd_kcontrol *kcontrol, struct snd_ctl_elem_value *ucontrol)
{
	struct oplus_pa_device *dev = NULL;

	mutex_lock(&g_mutex);
	dev = (struct oplus_pa_device *)kcontrol->private_value;
	if (dev) {
		ucontrol->value.integer.value[0] = dev->state;
	} else {
		ucontrol->value.integer.value[0] = 0;
	}
	mutex_unlock(&g_mutex);

	return 0;
}

int pa_channel_switch_set(struct snd_kcontrol *kcontrol, struct snd_ctl_elem_value *ucontrol)
{
	struct oplus_pa_device *dev = NULL;

	mutex_lock(&g_mutex);
	dev = (struct oplus_pa_device *)kcontrol->private_value;
	if (dev) {
		dev->state = ucontrol->value.integer.value[0];
	}
	mutex_unlock(&g_mutex);

	return 0;
}

/* Caller need to lock before to call */
static void pa_enable(int enable)
{
	struct oplus_pa_node *entry;

	if (!is_ready()) {
		return;
	}

	/* Check if is force_mute state */
	if (g_pa->force_mute) {
		PA_LOG_INFO("pa force_mute\n");
		return;
	}

	PA_LOG_INFO("enable=%d\n", enable);
	list_for_each_entry(entry, &g_dev_list, list) {
		if (entry->dev.ops && entry->dev.ops->enable) {
			if (enable) {
				/* Only enable pa which mark on */
				if (entry->dev.state) {
					entry->dev.ops->enable(&entry->dev, enable);
				}
			} else {
				entry->dev.ops->enable(&entry->dev, enable);
			}
		}
	}
}

static int pa_dapm_event(struct snd_soc_dapm_widget *w,
		  struct snd_kcontrol *kcontrol, int event)
{
	PA_LOG_INFO("widget=%s event=%#x\n", w ? w->name : "null", event);

	mutex_lock(&g_mutex);
	switch (event) {
	case SND_SOC_DAPM_POST_PMU:
		pa_enable(PA_ON);
		break;

	case SND_SOC_DAPM_PRE_PMD:
		pa_enable(PA_OFF);
		break;

	default:
		break;
	}
	mutex_unlock(&g_mutex);

	return 0;
}

/* DAPM widget definition */
static const struct snd_soc_dapm_widget pa_dapm_widgets[] = {
	SND_SOC_DAPM_SPK("OPLUS_SPKR_DRV", pa_dapm_event),
};

#define PA_ROUTE_STR_NUM	2 /* sink + source per route pair */

/* ================================================================== */
/* DAPM Route Builder from Device Tree                                 */
/* ================================================================== */
static int pa_add_routes_from_dt(struct snd_soc_dapm_context *dapm)
{
	struct snd_soc_dapm_route *routes = NULL;
	struct device_node *np;
	int n_routes = 0;
	int i = 0;
	int ret = 0;

	if (!dapm || !dapm->card || !dapm->card->dev) {
		PA_LOG_ERR("invalid dapm context\n");
		return -EINVAL;
	}

	np = dapm->card->dev->of_node;
	n_routes = of_property_count_strings(np, "oplus,pa-manager-routing");
	if (n_routes <= 0) {
		PA_LOG_ERR("DT: oplus,pa-manager-routing not found\n");
		return -EINVAL;
	}
	n_routes /= PA_ROUTE_STR_NUM;

	routes = kcalloc(n_routes, sizeof(*routes), GFP_KERNEL);
	if (!routes) {
		PA_LOG_ERR("kcalloc failed\n");
		return -ENOMEM;
	}

	for (i = 0; i < n_routes; i++) {
		ret = of_property_read_string_index(np,
				"oplus,pa-manager-routing",
				PA_ROUTE_STR_NUM * i, &routes[i].sink);
		if (ret) {
			PA_LOG_ERR("DT: read sink[%d] failed (%d)\n", i, ret);
			goto out;
		}
		ret = of_property_read_string_index(np,
				"oplus,pa-manager-routing",
				PA_ROUTE_STR_NUM * i + 1, &routes[i].source);
		if (ret) {
			PA_LOG_ERR("DT: read source[%d] failed (%d)\n", i, ret);
			goto out;
		}
	}

	ret = snd_soc_dapm_add_routes(dapm, routes, n_routes);
	if (ret < 0) {
		PA_LOG_ERR("add routes failed (%d)\n", ret);
	}
out:
	kfree(routes);
	return ret;
}

static void do_pa_channel_kcontrol_create(struct snd_soc_component *cmpnt, struct oplus_pa_device *dev)
{
	struct snd_kcontrol_new *pa_kcontrol = NULL;
	char *kctl_name = NULL;

	if (!cmpnt || !cmpnt->card || !cmpnt->card->dev || !dev) {
		return;
	}

	PA_LOG_INFO("device channel=%d \n", dev->channel);

	pa_kcontrol = devm_kzalloc(cmpnt->card->dev,
			sizeof(struct snd_kcontrol_new),
			GFP_KERNEL);
	if (pa_kcontrol == NULL) {
		PA_LOG_ERR("pa_kcontrol devm_kzalloc  failed\n");
		return;
	}

	kctl_name = devm_kzalloc(cmpnt->card->dev, PA_KCONTROL_NAME_MAX, GFP_KERNEL);
	if (kctl_name == NULL) {
		PA_LOG_ERR("kctl_name devm_kzalloc  failed\n");
		return;
	}

	snprintf(kctl_name, PA_KCONTROL_NAME_MAX, "Ext_Amp_Channel_%d", dev->channel);

	pa_kcontrol->name = kctl_name;
	pa_kcontrol->iface = SNDRV_CTL_ELEM_IFACE_MIXER;
	pa_kcontrol->info = pa_channel_switch_info;
	pa_kcontrol->get = pa_channel_switch_get;
	pa_kcontrol->put = pa_channel_switch_set;
	pa_kcontrol->private_value = (unsigned long)dev;

	snd_soc_add_component_controls(cmpnt, pa_kcontrol, 1);
}

static void pa_channel_kcontrol_create(struct snd_soc_component *cmpnt)
{
	struct oplus_pa_node *entry;

	mutex_lock(&g_mutex);
	if (!is_ready()) {
		mutex_unlock(&g_mutex);
		return;
	}

	list_for_each_entry(entry, &g_dev_list, list) {
		do_pa_channel_kcontrol_create(cmpnt, &entry->dev);
	}
	mutex_unlock(&g_mutex);
}

/* ================================================================== */
/* Public API: Add Controls + DAPM                                     */
/* ================================================================== */

int oplus_pa_add_controls(struct snd_soc_component *cmpnt)
{
	int ret = 0;

	if (!cmpnt) {
		return -EINVAL;
	}

	/* Add channel controls */
	pa_channel_kcontrol_create(cmpnt);

	/* Add common controls */
	ret = snd_soc_add_component_controls(cmpnt, pa_controls, ARRAY_SIZE(pa_controls));

	return ret;
}
EXPORT_SYMBOL(oplus_pa_add_controls);

int oplus_pa_add_dapm(struct snd_soc_dapm_context *dapm)
{
	int ret;

	ret = snd_soc_dapm_new_controls(dapm, pa_dapm_widgets,
					ARRAY_SIZE(pa_dapm_widgets));
	if (ret < 0) {
		PA_LOG_ERR("add widgets failed (%d)\n", ret);
		return ret;
	}

	snd_soc_dapm_ignore_suspend(dapm, "OPLUS_SPKR_DRV");

	ret = pa_add_routes_from_dt(dapm);
	if (ret < 0) {
		PA_LOG_ERR("add DT routes failed (%d)\n", ret);
		return ret;
	}

	PA_LOG_INFO("DAPM widget+route registered\n");
	return ret;
}
EXPORT_SYMBOL(oplus_pa_add_dapm);

/* ================================================================== */
/* Public API: Device Query                                             */
/* ================================================================== */
bool oplus_pa_is_registered(int channel)
{
	struct oplus_pa_node *entry;
	bool ret = false;

	mutex_lock(&g_mutex);
	if (list_empty(&g_dev_list)) {
		PA_LOG_DEBUG("device list empty\n");
		goto exit;
	}

	list_for_each_entry(entry, &g_dev_list, list) {
		if (entry->dev.channel == channel) {
			ret = true;
			break;
		}
	}

exit:
	mutex_unlock(&g_mutex);
	return ret;
}
EXPORT_SYMBOL(oplus_pa_is_registered);

/* ================================================================== */
/* Public API: Device Registration                                     */
/* ================================================================== */

void oplus_pa_register(const struct oplus_pa_device *dev)
{
	struct oplus_pa_node *node;

	if (!dev) {
		PA_LOG_ERR("register: null device\n");
		return;
	}

	mutex_lock(&g_mutex);
	if (!g_pa) {
		g_pa = kzalloc(sizeof(*g_pa), GFP_KERNEL);
		if (!g_pa) {
			PA_LOG_INFO("kzalloc fail!\n");
			goto exit;
		}
	}

	node = kzalloc(sizeof(*node), GFP_KERNEL);
	if (!node) {
		PA_LOG_ERR("node alloc failed\n");
		goto exit;
	}

	node->dev = *dev;
	list_add(&node->list, &g_dev_list);
	PA_LOG_INFO("registered: channel=%d\n", dev->channel);

exit:
	mutex_unlock(&g_mutex);
}
EXPORT_SYMBOL(oplus_pa_register);

int oplus_pa_remove(int channel)
{
	struct oplus_pa_node *entry;
	struct oplus_pa_node *tmp;

	mutex_lock(&g_mutex);
	list_for_each_entry_safe(entry, tmp, &g_dev_list, list) {
		if (entry->dev.channel == channel) {
			PA_LOG_INFO("removed: channel=%d\n", channel);
			list_del(&entry->list);
			kfree(entry);
			break;
		}
	}

	/* Release global status when last device gone */
	if (list_empty(&g_dev_list) && g_pa) {
		kfree(g_pa);
		g_pa = NULL;
	}
	mutex_unlock(&g_mutex);

	return 0;
}
EXPORT_SYMBOL(oplus_pa_remove);

void oplus_pa_probe_lock(void)
{
	mutex_lock(&g_probe_mutex);
}
EXPORT_SYMBOL(oplus_pa_probe_lock);

void oplus_pa_probe_unlock(void)
{
	mutex_unlock(&g_probe_mutex);
}
EXPORT_SYMBOL(oplus_pa_probe_unlock);

static int __init pa_manager_init(void)
{
	PA_LOG_INFO("module loaded\n");
	return 0;
}

static void __exit pa_manager_exit(void)
{
	struct oplus_pa_node *entry;
	struct oplus_pa_node *tmp;

	mutex_lock(&g_mutex);
	list_for_each_entry_safe(entry, tmp, &g_dev_list, list) {
		list_del(&entry->list);
		kfree(entry);
	}

	if (g_pa) {
		kfree(g_pa);
		g_pa = NULL;
	}
	mutex_unlock(&g_mutex);

	PA_LOG_INFO("module unloaded\n");
}

module_init(pa_manager_init);
module_exit(pa_manager_exit);

MODULE_AUTHOR("OPLUS");
MODULE_DESCRIPTION("OPLUS Audio PA Manager ASoC Driver");
MODULE_LICENSE("GPL");
