#include <linux/delay.h>
#include <linux/power_supply.h>
#include <linux/proc_fs.h>
#include <linux/uaccess.h>
#include <linux/of_gpio.h>
#include <linux/kthread.h>
#include <linux/version.h>
#include <linux/reboot.h>
#include <linux/sched.h>
#include <linux/sched/clock.h>
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/pm_runtime.h>
#include <linux/syscalls.h>
#include <linux/vmalloc.h>
#include <uapi/linux/sched/types.h>
#include <drm/drm_panel.h>
#include <linux/mutex.h>

#include "hbp_notify.h"
#include "hbp_core.h"
#include "utils/debug.h"
#include "hbp_exception.h"
#include "hbp_healthinfo.h"

extern struct hbp_core *g_hbp;

int hbp_register_notify_cb(struct hbp_device *hbp_dev, struct device *dev);

#if IS_ENABLED(CONFIG_QCOM_PANEL_EVENT_NOTIFIER)
#include <linux/msm_drm_notify.h>
#include <linux/soc/qcom/panel_event_notifier.h>

static void qcom_record_notify_list(struct panel_event_notification *notify,
	struct monitor_data *moni)
{
	char report[MAX_HEALTH_REPORT_LEN] = {0};

	if (!notify) {
		hbp_err("notify is null\n");
		return;
	}
	if (!moni) {
		hbp_err("moni is null\n");
		return;
	}
	/*record the notify list when phone boot up*/
	if (moni->notify.notify_cnt < MAX_NOTIFY_LIST) {
		moni->notify.notif_type_list[moni->notify.notify_cnt] = notify->notif_type;
		moni->notify.early_trigger_list[moni->notify.notify_cnt] = notify->notif_data.early_trigger;
		memset(report, 0, MAX_HEALTH_REPORT_LEN);
		snprintf(report, MAX_HEALTH_REPORT_LEN, "notify_type_%d", moni->notify.notif_type_list[moni->notify.notify_cnt]);
		report[MAX_HEALTH_REPORT_LEN - 1] = '\0';
		hbp_healthinfo_report(moni, report);

		memset(report, 0, MAX_HEALTH_REPORT_LEN);
		snprintf(report, MAX_HEALTH_REPORT_LEN, "notify_early_trigger_%d", moni->notify.early_trigger_list[moni->notify.notify_cnt]);
		report[MAX_HEALTH_REPORT_LEN - 1] = '\0';
		hbp_healthinfo_report(moni, report);
		moni->notify.notify_cnt++;
	}
}

static void qcom_record_screen_off_notify(struct panel_event_notification *notify,
	struct monitor_data *moni)
{
	char report[MAX_HEALTH_REPORT_LEN] = {0};
	ktime_t first_time = 0;

	if (!notify) {
		hbp_err("notify is null\n");
		return;
	}
	if (!moni) {
		hbp_err("moni is null\n");
		return;
	}
	/*record the first screen off notify kernel time*/
	if (notify->notif_type == DRM_PANEL_EVENT_BLANK
			|| notify->notif_type ==  DRM_PANEL_EVENT_BLANK_LP) {
		if (!moni->notify.is_first_screen_off_notify) {
			first_time = ktime_to_ms(ktime_get());
			hbp_err("first_screen_off_notify_time:%lld, below:%d\n", first_time, MAX_SCREEN_OFF_NOTIFY_TIME);
			snprintf(report, MAX_HEALTH_REPORT_LEN, "first_screen_off_notify_time_%lld", first_time);
			report[MAX_HEALTH_REPORT_LEN - 1] = '\0';
			hbp_healthinfo_report(moni, report);
			if (first_time <= MAX_SCREEN_OFF_NOTIFY_TIME) {
				hbp_exception_report(EXCEP_RESUME, SIG_SCREEN_ON_NO_ACK, sizeof(SIG_SCREEN_ON_NO_ACK));
				hbp_err("first_screen_off_notify_time_below:%lld, below:%d\n", first_time, MAX_SCREEN_OFF_NOTIFY_TIME);
				hbp_healthinfo_report(moni, FIRST_SCREEN_OFF_NOTIFY_TIME);
			}
		}
		moni->notify.is_first_screen_off_notify = true;
	}
}

static void qcom_panel_event_healthinfo(struct panel_event_notification *notify,
	struct hbp_device *hbp_dev)
{
	struct monitor_data *moni = &hbp_dev->monitor_data;

	qcom_record_screen_off_notify(notify, moni);
	qcom_record_notify_list(notify, moni);

}

static hbp_panel_event qcom_map_panel_event(struct panel_event_notification *notify)
{
	hbp_panel_event event = HBP_PANEL_EVENT_UNKNOWN;

	if (notify->notif_type == DRM_PANEL_EVENT_UNBLANK) {
		if (notify->notif_data.early_trigger) {
			event = HBP_PANEL_EVENT_EARLY_RESUME;
		} else {
			event = HBP_PANEL_EVENT_RESUME;
		}
	}

	if (notify->notif_type == DRM_PANEL_EVENT_BLANK
			|| notify->notif_type ==  DRM_PANEL_EVENT_BLANK_LP) {
		if (notify->notif_data.early_trigger) {
			event = HBP_PANEL_EVENT_EARLY_SUSPEND;
		} else {
			event = HBP_PANEL_EVENT_SUSPEND;
		}
	}

	return event;
}

static void qcom_panel_event_callback(enum panel_event_notifier_tag tag,
				      struct panel_event_notification *notify,
				      void *pvt_data)
{
	struct hbp_device *hbp_dev = (struct hbp_device *)pvt_data;
	hbp_panel_event event = HBP_PANEL_EVENT_UNKNOWN;

	if (!notify) {
		hbp_err("notify is null\n");
		return;
	}

	if (!hbp_dev || !g_hbp) {
		hbp_err("hbp_dev or g_hbp is null\n");
		return;
	}

	hbp_debug("tag %d, notify type %d, early_trigger %d\n", tag,
		  notify->notif_type,
		  notify->notif_data.early_trigger);

	mutex_lock(&g_hbp->state_notify_mtx);

	qcom_panel_event_healthinfo(notify, hbp_dev);
	event = qcom_map_panel_event(notify);
	hbp_dev->panel_cb(event, hbp_dev);

	mutex_unlock(&g_hbp->state_notify_mtx);
}
#if 0
#include <linux/msm_drm_notify.h>
#include <drm/drm_panel.h>
static int qcom_drm_panel_notifier_callback(struct notifier_block *nb, unsigned long event, void *data)
{
	struct hbp_device *hbp_dev = container_of(nb, struct hbp_device, fb_notif);
	hbp_panel_event touch_event = HBP_PANEL_EVENT_UNKNOWN;
	struct msm_drm_notifier *evdata = data;
	int blank =  *(int *)(evdata->data);

	hbp_debug("blank %d, event %d\n", blank, event);

	/*power on*/
	if (blank == MSM_DRM_BLANK_UNBLANK) {
		if (event == MSM_DRM_EARLY_EVENT_BLANK) {
			touch_event = HBP_PANEL_EVENT_EARLY_RESUME;
		} else {
			touch_event = HBP_PANEL_EVENT_RESUME;
		}
	} else if (blank == MSM_DRM_BLANK_POWERDOWN) { /*poweroff*/
		if (event ==  MSM_DRM_EARLY_EVENT_BLANK) {
			touch_event = HBP_PANEL_EVENT_EARLY_SUSPEND;
		} else {
			touch_event = HBP_PANEL_EVENT_SUSPEND;
		}
	} else {
		hbp_err("unknow blank %d event %d\n", blank, event);
	}

	hbp_dev->panel_cb(touch_event, hbp_dev);

	return 0;
}

#endif

static int hbp_register_notify_cb_qcom(struct hbp_device *hbp_dev, struct drm_panel *drm)
{
#if 1
	void *entry;
	enum panel_event_notifier_tag tag = (hbp_dev->id == 0)?
					    PANEL_EVENT_NOTIFICATION_PRIMARY:
					    PANEL_EVENT_NOTIFICATION_SECONDARY;
	enum panel_event_notifier_client client = (hbp_dev->id == 0)?
			PANEL_EVENT_NOTIFIER_CLIENT_PRIMARY_TOUCH:
			PANEL_EVENT_NOTIFIER_CLIENT_SECONDARY_TOUCH;

	entry = panel_event_notifier_register(tag, client, drm, qcom_panel_event_callback, hbp_dev);
	if (!entry) {
		hbp_err("Failed to register panel notify\n");
		return -EINVAL;
	}
	hbp_dev->panel_notifier_cookie = entry;
	return 0;
#else
int ret = 0;
	hbp_dev->fb_notif.notifier_call = qcom_drm_panel_notifier_callback;
	if (drm) {
		ret = drm_panel_notifier_register(drm, &hbp_dev->fb_notif);
		if (ret < 0) {
			hbp_err("failed to register notifier\n");
		}
	}
	return 0;
#endif
}
#endif

int hbp_register_notify_cb(struct hbp_device *hbp_dev, struct device *dev)
{
	int ret;

#if IS_ENABLED(CONFIG_QCOM_PANEL_EVENT_NOTIFIER)
	struct drm_panel *drm;
	struct device_node *dsi_np, *panel_np;
	const char *dsi_name;
	int i = 0, count = 0;
	int retry = 0;

	for(retry = 0; retry < 10; retry++) {
		dsi_np = of_find_node_by_name(NULL, "oplus,dsi-display-dev");
		if (!dsi_np) {
			dsi_name = "dsi_panel";
			dsi_np = dev->of_node;
		} else {
			if (hbp_dev->id == 0) {
				dsi_name = "oplus,dsi-panel-primary";
			} else {
				dsi_name = "oplus,dsi-panel-secondary";
			}
		}

		count = of_count_phandle_with_args(dsi_np, dsi_name, NULL);
		for (i = 0; i < count; i++) {
			panel_np = of_parse_phandle(dsi_np, dsi_name, i);
			if (panel_np) {
				hbp_info("panel list name:%s\n", panel_np->name);
				drm = of_drm_find_panel(panel_np);
				of_node_put(panel_np);
				if (!IS_ERR_OR_NULL(drm)) {
					break;
				} else {
					hbp_err("drm err %ld",  PTR_ERR(drm));
				}
			} else {
				hbp_err("failed to find dsi name %s\n", dsi_name);
			}
			if (count < 0 || i == count) {
				hbp_err("Failed to find attached panel, count = %d\n", count);
				break;
			}
		}
		if (!IS_ERR_OR_NULL(drm)) {
			hbp_info("Success to get panel info\n");
			break;
		}
	}
	if (retry == 10) {
		hbp_err("ts check panel dt failed\n");
		return -EPROBE_DEFER;
	}

	ret = hbp_register_notify_cb_qcom(hbp_dev, drm);
	if (ret)
		return ret;
#else
	ret = hbp_register_notify_cb_mtk(hbp_dev, NULL);
	if (ret)
		return ret;
#endif
	return 0;
}

void hbp_unregister_panel_notify_cb(struct hbp_device *hbp_dev)
{
	if (!hbp_dev)
		return;

#if IS_ENABLED(CONFIG_QCOM_PANEL_EVENT_NOTIFIER)
	if (hbp_dev->panel_notifier_cookie) {
		panel_event_notifier_unregister(hbp_dev->panel_notifier_cookie);
		hbp_dev->panel_notifier_cookie = NULL;
	}
#endif
}

void hbp_event_call_notifier(unsigned long action, void *data)
{
	touchpanel_event_call_notifier(action, data);
}

/*
int (*tp_gesture_enable_notifier)(unsigned int tp_index) = NULL;
EXPORT_SYMBOL(tp_gesture_enable_notifier);
*/

