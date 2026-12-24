#include <linux/irqreturn.h>
#include <linux/interrupt.h>
#include <linux/irq.h>
#include <linux/irqdesc.h>
#include <linux/delay.h>
#include <linux/of_gpio.h>
#include <linux/kthread.h>
#include <linux/version.h>
#include <linux/reboot.h>
#include <linux/sched.h>
#include <linux/sched/clock.h>
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/input.h>
#include <linux/input/mt.h>
#include <linux/ktime.h>
#include <linux/hrtimer.h>
#include <linux/workqueue.h>
#include <linux/clk.h>
#include <linux/clk-provider.h>

#include "hbp_core.h"
#include "hbp_report.h"
#include "hbp_tui.h"
#include "hbp_frame.h"
#include "hbp_spi.h"

#define CREATE_TRACE_POINTS
#include "hbp_trace.h"

#define HBP_IOCTRL_GROUP                                         0xC5
#define HBP_IOCTRL_START                   _IO(HBP_IOCTRL_GROUP, 0x03)
#define HBP_IOCTRL_SET_PARAM               _IO(HBP_IOCTRL_GROUP, 0x04)
#define HBP_IOCTRL_NOTIFY                  _IO(HBP_IOCTRL_GROUP, 0x08)
#define HBP_IOCTRL_SYNC_KERNEL             _IO(HBP_IOCTRL_GROUP, 0x09)
#define HBP_IOCTRL_IRQ_ENABLE              _IO(HBP_IOCTRL_GROUP, 0x0A)
#define HBP_IOCTRL_RESET                   _IO(HBP_IOCTRL_GROUP, 0x0B)
#define HBP_IOCTRL_POWER                   _IO(HBP_IOCTRL_GROUP, 0x0C)
#define HBP_IOCTRL_WRITE                   _IO(HBP_IOCTRL_GROUP, 0x0D)
#define HBP_IOCTRL_READ	                   _IO(HBP_IOCTRL_GROUP, 0x0E)
#define HBP_IOCTRL_SPI_SYNC                _IO(HBP_IOCTRL_GROUP, 0x0F)
#define HBP_IOCTRL_GET_FRAME               _IO(HBP_IOCTRL_GROUP, 0x10)
#define HBP_IOCTRL_SET_FRAMESIZE           _IO(HBP_IOCTRL_GROUP, 0x11)

#define HBP_SPI_WR_BUF_SIZE                (4 * 1024)
#define HBP_SPI_RD_BUF_SIZE                (8 * 1024)
#define HBP_IOCTRL_TRIGGER_IFP             _IO(HBP_IOCTRL_GROUP, 0x12)
#define HBP_IOCTRL_CLEAR_FIFO              _IO(HBP_IOCTRL_GROUP, 0x13)
#define HBP_IOCTRL_SET_DEBUG_LEVEL         _IO(HBP_IOCTRL_GROUP, 0x14)
#define HBP_IOCTRL_SET_BS_DATA_RECORD      _IO(HBP_IOCTRL_GROUP, 0x15)
#define HBP_IOCTRL_SPI_SET_PARA            _IO(HBP_IOCTRL_GROUP, 0x16)
#define HBP_IOCTRL_SPI_GET_PARA            _IO(HBP_IOCTRL_GROUP, 0x17)
#define HBP_IOCTRL_SYNC_INPUT_TIME         _IO(HBP_IOCTRL_GROUP, 0x18)
#define HBP_IOCTRL_UPDATE_FILM_INFO        _IO(HBP_IOCTRL_GROUP, 0x19)
#define HBP_IOCTRL_GET_HEALTH_INFO         _IO(HBP_IOCTRL_GROUP, 0x1A)
#define HBP_IOCTRL_SET_HEALTH_INFO         _IO(HBP_IOCTRL_GROUP, 0x1B)

#define HBP_IOCTRL_PEN_STATUS              _IO(HBP_IOCTRL_GROUP, 0x21)
/*fpGripStatus*/
#define HBP_IOCTRL_FP_GRIP_STATUS          _IO(HBP_IOCTRL_GROUP, 0x22)

#define HBP_IOCTRL_IRQ_FREE                _IO(HBP_IOCTRL_GROUP, 0x23)
/* Unified kernel reporting: pass timestamp and point data via one ioctl, then report and sync in kernel */
#define HBP_IOCTRL_REPORT_POINTS           _IO(HBP_IOCTRL_GROUP, 0x24)

#define HBP_INSERT_DELAY_US_MAX            (50000u) /* 50ms cap */

#define TOUCH_MINOR_SPECIAL_VALUE          0xFF
#define MAX_FIRST_TIME_DELAY_MS            600
#define TOUCH_MAJOR_X_WIDTH                256
#define TOUCH_MAJOR_Y_WIDTH                256

#define HBP_TOUCH_STATUS_NO                0
#define HBP_TOUCH_STATUS_DOWN              1
#define HBP_TOUCH_STATUS_MOVE              2
#define HBP_TOUCH_STATUS_UP                3
#define HBP_TOUCH_STATUS_RESTRAIN          0xFF
/* Valid finger id is 0..MAX_TOUCH_POINTS-1; not used when hal_pos_id is out of range (slot skipped). */
#define HBP_REPORT_POS_ID_INVALID          0xFFFF
#define FP_EVENT_COST_TIME_OVER_10MS_US  10000
#define FP_EVENT_COST_TIME_OVER_18MS_US  18000
#define FP_EVENT_COST_TIME_OVER_26MS_US  26000

extern void hbp_state_notify(struct hbp_core *hbp, int id, hbp_panel_event event);
extern int hbp_register_notify_cb(struct hbp_device *hbp_dev, struct device *dev);
extern void hbp_power_ctrl(struct hbp_device *hbp_dev, struct power_sequeue sq[]);
static int hbp_register_irq_func(struct hbp_device *hbp_dev);
extern int hbp_init_pinctrl(struct device *dev, struct hbp_device *hbp_dev);
extern int hbp_init_power(struct device *dev, struct hbp_device *hbp_dev);
extern void hbp_core_set_gesture_coord(struct gesture_info *gesture);
extern bool hbp_tui_mem_map(struct hbp_core *hbp, struct hbp_device *hbp_dev, const char *vm_env);
static int hbp_alloc_spi_buffer(struct hbp_device *hbp_dev);

struct hbp_device *hbp_device_create(void *priv, struct hbp_core *hbp,
		struct device *dev, struct dev_operations *dev_ops, int id);
void touch_call_fp_grip(struct hbp_device *hbp_dev, int state);
int hbp_unregister_irq(struct hbp_device *hbp_dev);
void hbp_set_irq_status(struct hbp_device *hbp_dev, bool en);
void pen_resume(struct hbp_device *hbp_dev);
void pen_suspend(struct hbp_device *hbp_dev);

extern struct hbp_core *g_hbp;
static struct file_operations hbp_ctrl_fops;
static const struct file_operations hbp_report_fops;

static enum hrtimer_restart hbp_insert_hrtimer_fn(struct hrtimer *ht);
static void hbp_insert_report_work_fn(struct work_struct *work);
static void hbp_cancel_insert_report(struct hbp_device *hbp_dev);

static void hbp_assert_ops(struct dev_operations *ops)
{
	assert(!IS_ERR_OR_NULL(ops->get_frame));
}

static void hbp_start_flow(struct hbp_core *hbp)
{
	//TODO: set daemon is ready.
}

static int init_input_device(struct hbp_device *hbp_dev, int id)
{
	int ret = 0;

	hbp_dev->i_dev = input_allocate_device();
	if (!hbp_dev->i_dev) {
		hbp_err("Failed to allocate input device %d\n", id);
		return -ENODEV;
	}

	if (id == 1) {
		hbp_dev->i_dev->name = TOUCH_NAME"1";
	} else {
		hbp_dev->i_dev->name = TOUCH_NAME;
	}

	hbp_dev->i_dev->id.bustype = id + 1;
	hbp_dev->i_dev->id.vendor = id + 1;
	hbp_dev->i_dev->id.product = id + 1;

	set_bit(EV_SYN, hbp_dev->i_dev->evbit);
	set_bit(EV_ABS, hbp_dev->i_dev->evbit);
	set_bit(EV_KEY, hbp_dev->i_dev->evbit);
	set_bit(ABS_MT_TOUCH_MAJOR, hbp_dev->i_dev->absbit);
	set_bit(ABS_MT_TOUCH_MINOR, hbp_dev->i_dev->absbit);
	set_bit(ABS_MT_WIDTH_MAJOR, hbp_dev->i_dev->absbit);
	set_bit(ABS_MT_POSITION_X, hbp_dev->i_dev->absbit);
	set_bit(ABS_MT_POSITION_Y, hbp_dev->i_dev->absbit);
	set_bit(ABS_MT_PRESSURE, hbp_dev->i_dev->absbit);
	set_bit(ABS_MT_TOOL_TYPE, hbp_dev->i_dev->absbit);
	set_bit(INPUT_PROP_DIRECT, hbp_dev->i_dev->propbit);
	set_bit(BTN_TOUCH, hbp_dev->i_dev->keybit);
	set_bit(BTN_TOOL_FINGER, hbp_dev->i_dev->keybit);
	set_bit(KEY_F4, hbp_dev->i_dev->keybit);		/*for black gesture*/
	set_bit(KEY_SLEEP, hbp_dev->i_dev->keybit);

	input_mt_init_slots(hbp_dev->i_dev, MAX_TOUCH_POINTS, INPUT_MT_DIRECT);
	input_set_abs_params(hbp_dev->i_dev, ABS_MT_TOUCH_MAJOR, 0, 255, 0, 0);
	input_set_abs_params(hbp_dev->i_dev, ABS_MT_TOUCH_MINOR, 0, 255, 0, 0);
	input_set_abs_params(hbp_dev->i_dev, ABS_MT_POSITION_X, 0,
			     hbp_dev->hw.resolution.x - 1, 0, 0);
	input_set_abs_params(hbp_dev->i_dev, ABS_MT_POSITION_Y, 0,
			     hbp_dev->hw.resolution.y - 1, 0, 0);
	input_set_drvdata(hbp_dev->i_dev, hbp_dev);

	ret = input_register_device(hbp_dev->i_dev);
	if (ret < 0) {
		input_free_device(hbp_dev->i_dev);
		hbp_dev->i_dev = NULL;
		return -ENODEV;
	}

	if (hbp_dev->pen_support) {
		hbp_dev->p_dev = input_allocate_device();
		if (hbp_dev->p_dev == NULL) {
			ret = -ENOMEM;
			hbp_err("Failed to allocate pen input device\n");
			input_unregister_device(hbp_dev->i_dev);
			hbp_dev->i_dev = NULL;
			return ret;
		}

		if (id == 1) {
			hbp_dev->p_dev->name = TOUCH_NAME"_pen1";
			hbp_dev->p_dev->phys =  TOUCH_NAME"_pen_phys_secondary";
		} else {
			hbp_dev->p_dev->name = TOUCH_NAME"_pen";
			hbp_dev->p_dev->phys = TOUCH_NAME"_pen_phys_main";
		}

		set_bit(EV_SYN, hbp_dev->p_dev->evbit);
		set_bit(EV_ABS, hbp_dev->p_dev->evbit);
		set_bit(EV_KEY, hbp_dev->p_dev->evbit);
		set_bit(BTN_TOUCH, hbp_dev->p_dev->keybit);
		set_bit(BTN_TOOL_PEN, hbp_dev->p_dev->keybit);
		set_bit(BTN_STYLUS, hbp_dev->p_dev->keybit);
		set_bit(BTN_STYLUS2, hbp_dev->p_dev->keybit);
		set_bit(INPUT_PROP_DIRECT, hbp_dev->p_dev->propbit);

		input_set_abs_params(hbp_dev->p_dev, ABS_X, 0, hbp_dev->hw.resolution.x - 1, 0, 0);
		input_set_abs_params(hbp_dev->p_dev, ABS_Y, 0, hbp_dev->hw.resolution.y - 1, 0, 0);
		input_set_abs_params(hbp_dev->p_dev, ABS_PRESSURE, 0, hbp_dev->hw.pen_pressure_max - 1, 0, 0);
		input_set_abs_params(hbp_dev->p_dev, ABS_DISTANCE, 0, 1, 0, 0);
		input_set_abs_params(hbp_dev->p_dev, ABS_TILT_X, -60, 60, 0, 0);
		input_set_abs_params(hbp_dev->p_dev, ABS_TILT_Y, -60, 60, 0, 0);

		if (input_register_device(hbp_dev->p_dev)) {
			hbp_err("%s: Failed to register pen input device\n", __func__);
			input_free_device(hbp_dev->p_dev);
			hbp_dev->p_dev = NULL;
			input_unregister_device(hbp_dev->i_dev);
			hbp_dev->i_dev = NULL;
			return -1;
		}
	}

	return 0;
}

static int hbp_device_dt_parse_props(struct device_node *np, struct hbp_device *hbp_dev)
{
	int ret;
	const char *clock_name;

	ret = of_property_read_u32_array(np, "device,resolution", (uint32_t *)&hbp_dev->hw.resolution, 2);
	if (ret < 0) {
		hbp_err("failed to get resolution\n");
		return ret;
	}

	hbp_dev->frame_insert_support = of_property_read_bool(np, "device,frame_insert_support");
	hbp_info("frame_insert_support:%d\n", hbp_dev->frame_insert_support);

	hbp_dev->pen_support = of_property_read_bool(np, "pen_support");
	hbp_info("pen_support:%d\n", hbp_dev->pen_support);

	ret = of_property_read_u32(np, "device,pen_pressure_max", &hbp_dev->hw.pen_pressure_max);
	if (ret < 0) {
		hbp_dev->hw.pen_pressure_max = 4096;
	}
	hbp_info("pen_pressure_max:%u\n", hbp_dev->hw.pen_pressure_max);

	hbp_dev->fp_grip_support = of_property_read_bool(np, "fp_grip_support");
	hbp_info("fp_grip_support:%d\n", hbp_dev->fp_grip_support);

	memset(hbp_dev->clk_name, 0, 16);
	ret = of_property_read_string(np, "clock-names", &clock_name);
	if (ret < 0) {
		hbp_err("clock-names not defined, use default\n");
	} else {
		hbp_err("got clk name : %s.\n", clock_name);
		strncpy(hbp_dev->clk_name, clock_name, 16);
	}

	return 0;
}

static int hbp_device_dt_parse_irq(struct device_node *np, struct hbp_device *hbp_dev)
{
#if (LINUX_VERSION_CODE >= KERNEL_VERSION(6, 6, 0))
	int ret;
	int buf[3] = {0, 0, 0};

	hbp_dev->hw.irq_gpio = of_get_named_gpio(np, "irq-gpio", 0);
	if (!hbp_dev->hw.irq_gpio) {
		hbp_err("Failed to get irq gpio\n");
		return -ENODEV;
	}
	ret = of_property_read_u32_array(np, "irq-gpio", buf, 3);
	if (ret) {
		hbp_info("irq flag use default(0x2008)\n");
		hbp_dev->irq_flags = 0x2008;
	} else {
		hbp_dev->irq_flags = buf[2];
		hbp_info("irq flag use 0x%x.\n", hbp_dev->irq_flags);
	}
#else
	hbp_dev->hw.irq_gpio = of_get_named_gpio_flags(np, "irq-gpio", 0, &hbp_dev->irq_flags);
	if (!hbp_dev->hw.irq_gpio) {
		hbp_err("Failed to get irq gpio\n");
		return -ENODEV;
	}
#endif

	if (!gpio_is_valid(hbp_dev->hw.irq_gpio)) {
		hbp_err("irq gpio is not valid\n");
		return -ENODEV;
	}
	hbp_dev->irq = gpio_to_irq(hbp_dev->hw.irq_gpio);
	hbp_debug("irq gpio:%d, irq:%d\n", hbp_dev->hw.irq_gpio, hbp_dev->irq);

	return 0;
}

static void hbp_device_dt_parse_vm(struct hbp_core *hbp, struct hbp_device *hbp_dev,
				   struct device_node *np)
{
	const char *vm_label;
	int ret;

	ret = of_property_read_string(np, "vm,label", &vm_label);
	if (!ret) {
		if (hbp_tui_mem_map(hbp, hbp_dev, vm_label)) {
#if IS_ENABLED(CONFIG_GH_ARM64_DRV)
			hbp_info("tui mem matched, env:%d %s\n",
				 hbp_dev->env,
				 hbp_dev->vm_info->mem->env_type);
#endif
		}
	}
}

static int hbp_device_dt_parse(struct hbp_core *hbp, struct hbp_device *hbp_dev)
{
	int ret;
	struct device *dev = hbp_dev->dev;
	struct device_node *np = dev->of_node;

	hbp_info("%s start.\n", dev->of_node->name);

	ret = hbp_init_power(dev, hbp_dev);
	if (ret < 0) {
		hbp_err("failed to init power\n");
		return ret;
	}

	ret = hbp_init_pinctrl(dev, hbp_dev);
	if (ret < 0) {
		hbp_err("failed to init pin ctrl\n");
		return ret;
	}

	ret = hbp_device_dt_parse_props(np, hbp_dev);
	if (ret < 0) {
		return ret;
	}

	ret = hbp_device_dt_parse_irq(np, hbp_dev);
	if (ret < 0) {
		return ret;
	}

	hbp_device_dt_parse_vm(hbp, hbp_dev, np);

	return 0;
}

static int hbp_create_dev(struct hbp_core *hbp, struct hbp_device *hbp_dev, int id)
{
	struct device *dev;
	int major;

	major = register_chrdev(0, HBP_CORE, &hbp_ctrl_fops);
	if (major < 0) {
		hbp_fatal("Failed to register char device \n");
		goto err;
	}

	dev = device_create(hbp->cls, NULL, MKDEV(major, id),
			    hbp_dev, HBP_CTRL"%d", id);
	if (IS_ERR(dev)) {
		hbp_fatal("Failed to create device\n");
		goto err_class;
	}

	hbp_dev->ctrl_major = (unsigned int)major;
	return 0;

err_class:
	unregister_chrdev(major, HBP_CORE);
err:
	return -EINVAL;
}

static int hbp_create_report_dev(struct hbp_core *hbp, struct hbp_device *hbp_dev, int id)
{
	int major;
	struct device *dev;

	major = register_chrdev(0, HBP_REPORT_CORE, &hbp_report_fops);
	if (major < 0) {
		hbp_fatal("Failed to register hbp report char device\n");
		return -EINVAL;
	}

	dev = device_create(hbp->cls, NULL, MKDEV(major, id),
			    hbp_dev, HBP_REPORT "%d", id);
	if (IS_ERR(dev)) {
		hbp_fatal("Failed to create hbp report device\n");
		unregister_chrdev(major, HBP_REPORT_CORE);
		return -EINVAL;
	}

	hbp_dev->report_major = (unsigned int)major;
	return 0;
}

static void hbp_destroy_report_chrdev(struct hbp_core *hbp, struct hbp_device *hbp_dev, int id)
{
	if (!hbp_dev->report_major)
		return;
	device_destroy(hbp->cls, MKDEV(hbp_dev->report_major, id));
	unregister_chrdev(hbp_dev->report_major, HBP_REPORT_CORE);
	hbp_dev->report_major = 0;
}

static void hbp_destroy_ctrl_chrdev(struct hbp_core *hbp, struct hbp_device *hbp_dev, int id)
{
	if (!hbp_dev->ctrl_major)
		return;
	device_destroy(hbp->cls, MKDEV(hbp_dev->ctrl_major, id));
	unregister_chrdev(hbp_dev->ctrl_major, HBP_CORE);
	hbp_dev->ctrl_major = 0;
}

static void hbp_device_unregister_chrdevs_and_notify(struct hbp_core *hbp, struct hbp_device *hbp_dev,
						     int id)
{
	hbp_destroy_report_chrdev(hbp, hbp_dev, id);
	hbp_destroy_ctrl_chrdev(hbp, hbp_dev, id);
	hbp_unregister_panel_notify_cb(hbp_dev);
}

static void hbp_device_undo_irq_spi_input(struct hbp_device *hbp_dev)
{
	if (!hbp_dev->irq_freed)
		hbp_unregister_irq(hbp_dev);
	if (hbp_dev->_rd) {
		kfree(hbp_dev->_rd);
		hbp_dev->_rd = NULL;
	}
	if (hbp_dev->_wr) {
		kfree(hbp_dev->_wr);
		hbp_dev->_wr = NULL;
	}

	if (hbp_dev->p_dev) {
		input_unregister_device(hbp_dev->p_dev);
		hbp_dev->p_dev = NULL;
	}
	if (hbp_dev->i_dev) {
		input_unregister_device(hbp_dev->i_dev);
		hbp_dev->i_dev = NULL;
	}
}

static void hbp_device_undo_waitqueues_timers_work(struct hbp_device *hbp_dev)
{
	hbp_cancel_insert_report(hbp_dev);
	mutex_destroy(&hbp_dev->mreport);
	mutex_destroy(&hbp_dev->mlock);
	mutex_destroy(&hbp_dev->mifp);
	mutex_destroy(&hbp_dev->frame_queue.lock);
}

/*
 * Full teardown for a panel that completed hbp_device_create (module unload / core remove).
 * Order: stop deferred insert -> frame pool -> IRQ/SPI/input -> mutexes -> per-panel chrdevs.
 */
void hbp_device_release_all(struct hbp_core *hbp, struct hbp_device *hbp_dev, int id)
{
	if (!hbp || !hbp_dev)
		return;

	hbp_cancel_insert_report(hbp_dev);
	frame_destory(&hbp_dev->frame_queue);
	vfree(hbp_dev->frame_queue.data);
	hbp_dev->frame_queue.data = NULL;
	hbp_healthinfo_clear(&hbp_dev->monitor_data);

	hbp_device_undo_irq_spi_input(hbp_dev);

	mutex_destroy(&hbp_dev->mreport);
	mutex_destroy(&hbp_dev->mlock);
	mutex_destroy(&hbp_dev->mifp);
	mutex_destroy(&hbp_dev->frame_queue.lock);

	hbp_device_unregister_chrdevs_and_notify(hbp, hbp_dev, id);

#if IS_ENABLED(CONFIG_GH_ARM64_DRV)
	kfree(hbp_dev->vm_info);
	hbp_dev->vm_info = NULL;
#endif
	kfree(hbp_dev);
}

static void hbp_queue_init(struct frame_queue *queue)
{
	mutex_init(&queue->lock);
	init_waitqueue_head(&queue->waitq);
	INIT_LIST_HEAD(&queue->freed);
	INIT_LIST_HEAD(&queue->cunsume);

	queue->data = NULL;
	queue->data_size = 0;
	queue->waitq_flag = QUEUE_WAIT;
}

static hbp_panel_event hbp_panel_event_convert(hbp_panel_event event)
{
	//TODO:
	//(1) if oncell panel, ignore suspend event, only use early suspend event
	//to avoid repeat early suspend or suspend event
	//(2) if tddi ic, need update
	if (event == HBP_PANEL_EVENT_SUSPEND) {
		return HBP_PANEL_EVENT_EARLY_SUSPEND;
	}

	if (event == HBP_PANEL_EVENT_RESUME) {
		return HBP_PANEL_EVENT_EARLY_RESUME;
	}

	return event;
}

static void hbp_panel_notify_callback(hbp_panel_event event, struct hbp_device *hbp_dev)
{
	if (!g_hbp) {
		hbp_err("g_hbp is null\n");
		return;
	}
	if (!hbp_dev) {
		hbp_err("hbp_dev is null\n");
		return;
	}
	if (event != HBP_PANEL_EVENT_UNKNOWN) {
		if (hbp_dev->id >= MAX_DEVICES || !g_hbp->devices[hbp_dev->id]) {
		    hbp_err("invalid device id = %d \n", hbp_dev->id);
		    return;
		}
		hbp_debug("notify id %d event %d\n", hbp_dev->id, event);

		event = hbp_panel_event_convert(event);

		/* state_notify_mtx held by display notify entry (hbp_notify.c) */
		if ((g_hbp->state_notify_id == hbp_dev->id &&
		     g_hbp->state_notify_event == event)) {
			hbp_info("same screen notify event %d, ignore\n", event);
			return;
		}
		g_hbp->state_notify_id = hbp_dev->id;
		g_hbp->state_notify_event = event;

		if (g_hbp->state_notify_wq) {
			queue_work(g_hbp->state_notify_wq, &g_hbp->state_notify_work);
		} else {
			hbp_err("state_notify_wq is null\n");
		}
	}
}

static int hbp_device_register_devnodes(struct hbp_core *hbp, struct hbp_device *hbp_dev,
					struct device *dev, int id)
{
	int ret;

	ret = hbp_register_notify_cb(hbp_dev, dev);
	if (ret < 0) {
		hbp_err("Failed to register notify\n");
		return ret;
	}

	ret = hbp_create_dev(hbp, hbp_dev, id);
	if (ret < 0) {
		hbp_err("failed to create control device\n");
		hbp_unregister_panel_notify_cb(hbp_dev);
		return ret;
	}

	ret = hbp_create_report_dev(hbp, hbp_dev, id);
	if (ret < 0) {
		hbp_err("failed to create report device\n");
		hbp_destroy_ctrl_chrdev(hbp, hbp_dev, id);
		hbp_unregister_panel_notify_cb(hbp_dev);
		return ret;
	}
	return 0;
}

static void hbp_device_init_waitqueues_and_mutexes(struct hbp_device *hbp_dev)
{
	init_waitqueue_head(&hbp_dev->poll_wait);

	mutex_init(&hbp_dev->mifp);
	mutex_init(&hbp_dev->mlock);
	mutex_init(&hbp_dev->mreport);
#if (LINUX_VERSION_CODE < KERNEL_VERSION(6, 18, 0))
	hrtimer_init(&hbp_dev->insert_hrtimer, CLOCK_MONOTONIC, HRTIMER_MODE_REL);
	hbp_dev->insert_hrtimer.function = hbp_insert_hrtimer_fn;
#else
	hrtimer_setup(&hbp_dev->insert_hrtimer, hbp_insert_hrtimer_fn, CLOCK_MONOTONIC, HRTIMER_MODE_REL);
#endif
	INIT_WORK(&hbp_dev->insert_report_work, hbp_insert_report_work_fn);
	init_waitqueue_head(&hbp_dev->sts_event);
	init_waitqueue_head(&hbp_dev->drv_event);
}

static int hbp_device_init_dt_input_spi_irq(struct hbp_core *hbp, struct hbp_device *hbp_dev, int id)
{
	int ret;

	ret = hbp_device_dt_parse(hbp, hbp_dev);
	if (ret < 0) {
		hbp_err("Failed to parse device dt\n");
		return ret;
	}

	/*register input device*/
	ret = init_input_device(hbp_dev, id);
	if (ret < 0) {
		hbp_err("Failed to init input device %d\n", id);
		return ret;
	}

	ret = hbp_alloc_spi_buffer(hbp_dev);
	if (ret < 0) {
		hbp_err("failed to alloc spi buffer\n");
		return ret;
	}

	hbp_dev->drv_ack = DRV_NOREADY;
	hbp_dev->irq_freed = true;
	ret = hbp_register_irq_func(hbp_dev);
	if (ret < 0) {
		hbp_err("Failed to register irq\n");
		return ret;
	}
	return 0;
}

static void hbp_device_try_get_pen_clk(struct hbp_device *hbp_dev)
{
	if (!hbp_dev->clk_name[0])
		return;
	hbp_dev->pen_ck = devm_clk_get(hbp_dev->dev, hbp_dev->clk_name);
	if (IS_ERR(hbp_dev->pen_ck)) {
		hbp_err("failed to get %s.\n", hbp_dev->clk_name);
		hbp_dev->pen_ck = NULL;
	}
}

struct hbp_device *hbp_device_create(void *priv,
				     struct hbp_core *hbp,
				     struct device *dev,
				     struct dev_operations *dev_ops,
				     int id)
{
	struct hbp_device *hbp_dev = NULL;
	int ret;
	bool devnodes_registered = false;
	bool waitqueues_inited = false;

	hbp_assert_ops(dev_ops);

	hbp_dev = kzalloc(sizeof(struct hbp_device), GFP_KERNEL);
	if (!hbp_dev) {
		hbp_err("Failed to alloc memory\n");
		goto exit;
	}

	hbp_dev->state = HBP_PANEL_EVENT_EARLY_RESUME;
	mutex_lock(&hbp->state_notify_mtx);
	hbp->states[id].state = hbp_dev->state;
	mutex_unlock(&hbp->state_notify_mtx);
	hbp_dev->priv = priv;
	hbp_dev->dev_ops = dev_ops;
	hbp_dev->dev = dev;
	hbp_dev->id = id;
	hbp_dev->panel_cb = hbp_panel_notify_callback;
	hbp_dev->errReason = 0;

	hbp_healthinfo_init(&hbp_dev->monitor_data);

	ret = hbp_device_register_devnodes(hbp, hbp_dev, dev, id);
	if (ret < 0) {
		hbp_dev->errReason = ret;
		goto exit;
	}
	devnodes_registered = true;

	hbp_device_init_waitqueues_and_mutexes(hbp_dev);
	hbp_queue_init(&hbp_dev->frame_queue);
	waitqueues_inited = true;

	ret = hbp_device_init_dt_input_spi_irq(hbp, hbp_dev, id);
	if (ret < 0) {
		hbp_dev->errReason = ret;
		goto exit;
	}

	hbp_dev->pre_fpstate = -1;
	hbp_dev->screenoff_ifp = false;
	hbp_device_try_get_pen_clk(hbp_dev);

	return hbp_dev;

exit:
	if (hbp_dev && hbp_dev->errReason < 0) {
		if (waitqueues_inited) {
			hbp_device_undo_waitqueues_timers_work(hbp_dev);
			hbp_device_undo_irq_spi_input(hbp_dev);
		}
		if (devnodes_registered)
			hbp_device_unregister_chrdevs_and_notify(hbp, hbp_dev, id);
	}

	return hbp_dev;
}

#if 0
static void hbp_pm_awake(struct hbp_core *hbp, bool hold)
{
	static DEFINE_SPINLOCK(ws_lock);
	static int count = 0;

	if (!hbp || !hbp->ws) {
		return;
	}

	spin_lock(&ws_lock);
	if (hold) {
		if (!count) {
			__pm_stay_awake(hbp->ws);
		}
		count++;
	} else {
		count--;
		if (!count) {
			__pm_relax(hbp->ws);
		}
	}
	spin_unlock(&ws_lock);
}
#endif

static void hbp_pm_wakeup_timeout(struct hbp_core *hbp, const unsigned long j)
{
	if (!hbp || !hbp->ws) {
		return;
	}

	__pm_wakeup_event(hbp->ws, jiffies_to_msecs(j));

}

static void driver_notify_kernel(struct hbp_device *hbp_dev, int drv_ack)
{
	hbp_dev->drv_ack = drv_ack;
	wake_up_all(&hbp_dev->drv_event);
}

static int sync_with_driver(struct hbp_device *hbp_dev)
{
	int ret = 0;

	ret = wait_event_timeout(hbp_dev->drv_event,
				 (hbp_dev->drv_ack == DRV_ACK),
				 msecs_to_jiffies(DRIVER_SYNC_TIMEOUT));
	if (!ret) {
		hbp_err("failed to wait drv ack %d\n", hbp_dev->drv_ack);
		return -1;
	}

	return ret;
}

static void hbp_film_info_update(struct hbp_device *hbp_dev, struct film_info *film_info)
{
	mutex_lock(&hbp_dev->mifp);

	hbp_info("film info update: %u, %d, %u\n", film_info->filmed, film_info->level, film_info->trusty);

	hbp_event_call_notifier(EVENT_ACTION_FOR_FILM, (void *)film_info);

	mutex_unlock(&hbp_dev->mifp);
}

/* Bucketing for fp down->first up interval (us); IC-agnostic healthinfo counters */
static void hbp_fp_health_report_cost_time_us(struct hbp_device *hbp_dev, s64 delta_time_us)
{
	if (delta_time_us <= 0 || delta_time_us > FP_EVENT_COST_TIME_OVER_26MS_US)
		return;
	if (delta_time_us <= FP_EVENT_COST_TIME_OVER_10MS_US) {
		hbp_healthinfo_report(&hbp_dev->monitor_data, "fp_event_cost_time_over_10ms_cnt");
	} else if (delta_time_us > FP_EVENT_COST_TIME_OVER_10MS_US &&
		   delta_time_us <= FP_EVENT_COST_TIME_OVER_18MS_US) {
		hbp_healthinfo_report(&hbp_dev->monitor_data, "fp_event_cost_time_over_18ms_cnt");
	} else if (delta_time_us > FP_EVENT_COST_TIME_OVER_18MS_US &&
		   delta_time_us <= FP_EVENT_COST_TIME_OVER_26MS_US) {
		hbp_healthinfo_report(&hbp_dev->monitor_data, "fp_event_cost_time_over_26ms_cnt");
	}
}

static void hbp_fp_health_handle_gesture_timing(struct hbp_device *hbp_dev, struct gesture_info *gesture)
{
	ktime_t now;
	s64 delta_us;

	if (gesture->type == FingerprintDown || gesture->type == FingerprintEarlyDown) {
		now = ktime_get();
		if (!hbp_dev->fp_health_down_cnt)
			hbp_dev->fp_health_seq_down_ts = now;
		hbp_dev->fp_health_down_cnt++;
		hbp_dev->fp_health_up_cnt = 0;
	} else if (gesture->type == FingerprintUp) {
		if (!hbp_dev->fp_health_up_cnt) {
			now = ktime_get();
			delta_us = ktime_to_us(ktime_sub(now, hbp_dev->fp_health_seq_down_ts));
			hbp_fp_health_report_cost_time_us(hbp_dev, delta_us);
		}
		hbp_dev->fp_health_up_cnt++;
		hbp_dev->fp_health_down_cnt = 0;
	}
}

static void hbp_fingerprint_report(struct hbp_device *hbp_dev, struct gesture_info *gesture, int source)
{
	struct fp_event fp_ev;

	mutex_lock(&hbp_dev->mifp);
	hbp_fp_health_handle_gesture_timing(hbp_dev, gesture);
	memset(&fp_ev, 0, sizeof(fp_ev));
	fp_ev.id = hbp_dev->id;
	fp_ev.x = gesture->Point_start.x;
	fp_ev.y = gesture->Point_start.y;
	if (!source) {
		fp_ev.tp_firmware_time = gesture->tp_firmware_time * FP_FRAME_TIME;
	} else {
		fp_ev.tp_firmware_time = gesture->tp_firmware_time;
	}

	fp_ev.touch_state = (gesture->type == FingerprintDown || gesture->type == FingerprintEarlyDown)?1:0;

	if (gesture->type == FingerprintEarlyDown) {
		fp_ev.touch_early_down_flag = 1;
	}
	fp_ev.fp_down_time = ktime_get();
	fp_ev.touch_fp_area_time = hbp_dev->touch_fp_area_time;
	fp_ev.is_touch_fp_area_cnt = hbp_dev->is_touch_fp_area_cnt;

	hbp_debug("touch_fp_area_time:%lld, is_touch_fp_area_cnt:%ld, fp_down_time:%lld, touch_early_down_flag:%d, tp_firmware_time:%d\n",
		fp_ev.touch_fp_area_time, fp_ev.is_touch_fp_area_cnt, fp_ev.fp_down_time, fp_ev.touch_early_down_flag, fp_ev.tp_firmware_time);

	/*screen off source*/
	if (!source) {
		hbp_dev->screenoff_ifp = (gesture->type == FingerprintDown || gesture->type == FingerprintEarlyDown)?true:false;
	}

	hbp_info("screen %s fingerprint %s:(%d, %d)(screenoff_ifp = %d)\n",
		 source?"on":"off",
		 fp_ev.touch_state?"down":"up",
		 fp_ev.x,
		 fp_ev.y,
		 hbp_dev->screenoff_ifp);

	if (hbp_dev->pre_fpstate != fp_ev.touch_state) {
		hbp_event_call_notifier(EVENT_ACTION_FOR_FINGPRINT, (void *)&fp_ev);
	}
	hbp_dev->pre_fpstate = fp_ev.touch_state;

	mutex_unlock(&hbp_dev->mifp);
}

void touch_call_fp_grip(struct hbp_device *hbp_dev, int state)
{
	struct touch_fp_grip_info event_data;
	memset(&event_data, 0, sizeof(event_data));
	if (!hbp_dev) {
		return;
	}
	event_data.value = state;
	hbp_event_call_notifier(EVENT_ACTION_FOR_FP_GIRP, (void *)&event_data);
	hbp_info("transfer girp of fp pass state:%d\n", event_data.value);
}

static void hbp_gesture_report(struct hbp_device *hbp_dev, struct gesture_info *gesture)
{

	if (gesture->type == FingerprintDown ||
		gesture->type == FingerprintEarlyDown ||
	    gesture->type == FingerprintUp) {
		hbp_fingerprint_report(hbp_dev, gesture, 0);
	} else {
		hbp_info("device-%d detect %s gesture\n",
			hbp_dev->id,
			gesture->type == DoubleTap? "double tap" :
			gesture->type == UpVee? "up vee" :
			gesture->type == DownVee? "down vee" :
			gesture->type == LeftVee? "(>)" :
			gesture->type == RightVee? "(<)" :
			gesture->type == Circle? "circle" :
			gesture->type == DoubleSwip? "(||)" :
			gesture->type == Left2RightSwip? "(-->)" :
			gesture->type == Right2LeftSwip? "(<--)" :
			gesture->type == Up2DownSwip? "up to down |" :
			gesture->type == Down2UpSwip? "down to up |" :
			gesture->type == Mgestrue? "(M)" :
			gesture->type == Wgestrue? "(W)" :
			gesture->type == FingerprintDown? "(fingerprintdown)" :
			gesture->type == FingerprintEarlyDown? "(fingerprintdownearly)" :
			gesture->type == FingerprintUp? "(fingerprintup)" :
			gesture->type == SingleTap? "single tap" :
			gesture->type == Heart? "heart" :
			gesture->type == PenDetect? "(pen detect)" :
			gesture->type == FP_GESTURE_HOLD ? "fp_gesture_hold" :
			gesture->type == FP_GESTURE_RELEASE ? "fp_gesture_release" :
			gesture->type == SwipeUp ? "swipe up" :
			gesture->type == SGesture? "(S)" : "unknown");

		if (gesture->type != UnknownGesture) {
			gesture->id = hbp_dev->id;
			hbp_core_set_gesture_coord(gesture);

			//back up gesture info
			input_report_key(hbp_dev->i_dev, KEY_F4, 1);
			input_sync(hbp_dev->i_dev);
			input_report_key(hbp_dev->i_dev, KEY_F4, 0);
			input_sync(hbp_dev->i_dev);
		} else {
			hbp_err("detect unkown gesture\n");
		}

		if (hbp_dev->fp_grip_support) {
			/* fp_grip_hold shared with resume-side atomic_xchg, must use atomic ops */
			if (gesture->type == FP_GESTURE_HOLD) {
				atomic_set(&hbp_dev->fp_grip_hold, 1);
				hbp_info("FP_GESTURE_HOLD:%d\n", atomic_read(&hbp_dev->fp_grip_hold));
				touch_call_fp_grip(hbp_dev, 1);
			} else if (gesture->type == FP_GESTURE_RELEASE) {
				atomic_set(&hbp_dev->fp_grip_hold, 0);
				hbp_info("FP_GESTURE_RELEASE:%d\n", atomic_read(&hbp_dev->fp_grip_hold));
				touch_call_fp_grip(hbp_dev, 0);
			}
		}
	}
}

/*
 * MT finger down. Non-supplement: width, touch_major (if nz), pressure, minor after X/Y.
 * aft_supplement_down: same sequence as LEGACY ACTION_EXTRA_POINTS up to X/Y, then return
 * (no size/shape ABS). Ordering: SLOT, TRACKING, TOOL, BTN×2, X, Y.
 */
static inline void tp_touch_down(struct hbp_device *hbp_dev, struct point_info points,
				 int slot, bool use_hal_pos_id, bool aft_supplement_down)
{
	int tracking_id;

	if (hbp_dev->i_dev == NULL) {
		return;
	}

	tracking_id = use_hal_pos_id ? ((int)points.report_pos_id + 0x10) : (slot + 0x10);

	input_mt_slot(hbp_dev->i_dev, slot);
	input_report_abs(hbp_dev->i_dev, ABS_MT_TRACKING_ID, tracking_id);
	input_report_abs(hbp_dev->i_dev, ABS_MT_TOOL_TYPE, MT_TOOL_FINGER);
	input_report_key(hbp_dev->i_dev, BTN_TOUCH, 1);
	input_report_key(hbp_dev->i_dev, BTN_TOOL_FINGER, 1);
	input_report_abs(hbp_dev->i_dev, ABS_MT_POSITION_X, points.x);
	input_report_abs(hbp_dev->i_dev, ABS_MT_POSITION_Y, points.y);

	if (aft_supplement_down)
		return;

	input_report_abs(hbp_dev->i_dev, ABS_MT_WIDTH_MAJOR, points.width_major);
	if (points.touch_major != 0)
		input_report_abs(hbp_dev->i_dev, ABS_MT_TOUCH_MAJOR, points.touch_major);
	input_report_abs(hbp_dev->i_dev, ABS_MT_PRESSURE, points.z);
	input_report_abs(hbp_dev->i_dev, ABS_MT_TOUCH_MINOR, points.touch_minor);
}

static inline void tp_legacy_mt_release(struct hbp_device *hbp_dev, int slot)
{
	if (hbp_dev->i_dev == NULL)
		return;
	input_mt_slot(hbp_dev->i_dev, slot);
	input_report_abs(hbp_dev->i_dev, ABS_MT_TRACKING_ID, -1);
}

static inline void tp_touch_up(struct hbp_device *hbp_dev)
{
	if (hbp_dev->i_dev == NULL) {
		return;
	}

	input_report_key(hbp_dev->i_dev, BTN_TOUCH, 0);
	input_report_key(hbp_dev->i_dev, BTN_TOOL_FINGER, 0);
}

static void tp_all_touch_up(struct hbp_device *hbp_dev, int finger_num)
{
	int i = 0;

	for (i = 0; i < MAX_TOUCH_POINTS; i++)
		tp_legacy_mt_release(hbp_dev, i);

	tp_touch_up(hbp_dev);
	hbp_dev->irq_slot = 0;
	hbp_dev->up_status = true;
	hbp_dev->is_minor_report = false;
	memset(hbp_dev->prev_touch_status, 0, sizeof(hbp_dev->prev_touch_status));
	hbp_dev->up_counts++;
	if (hbp_dev->up_counts == 1)
		hbp_info("all touch up\n");
}

static bool hbp_slot_hal_id_invalid(const int32_t *hal_prev, const struct point_info *pt, int slot)
{
	return hal_prev && (pt[slot].hal_pos_id < 0 ||
			    pt[slot].hal_pos_id > MAX_TOUCH_POINTS - 1);
}

static uint8_t hbp_slot_prev_status_check(struct hbp_device *hbp_dev, struct point_info *points,
					  int slot, const int32_t *hal_prev)
{
	if (hal_prev)
		return (uint8_t)hal_prev[slot];

	if (hbp_dev->prev_touch_status[slot] == points[slot].status)
		hbp_dev->prev_touch_status[slot] = 0xFF;
	return hbp_dev->prev_touch_status[slot];
}

static void hbp_slot_up_phase(struct hbp_device *hbp_dev, struct point_info *points, int slot,
			     uint8_t prev_sc, int obj_attention)
{
	if (points[slot].status != HBP_TOUCH_STATUS_UP)
		return;
	tp_legacy_mt_release(hbp_dev, slot);
	if (prev_sc && (!obj_attention))
		tp_touch_up(hbp_dev);
}

static bool hbp_slot_skip_no_obj_bit(struct hbp_device *hbp_dev, struct point_info *points,
				     int slot, int obj_attention, const int32_t *hal_prev)
{
	if (((obj_attention & TOUCH_BIT_CHECK) >> slot) & 0x01)
		return false;
	if (!hal_prev)
		hbp_dev->prev_touch_status[slot] = points[slot].status;
	return true;
}

static bool hbp_slot_skip_irq_no(struct hbp_device *hbp_dev, struct point_info *points,
				 int slot, const int32_t *hal_prev)
{
	if (hal_prev || points[slot].status != HBP_TOUCH_STATUS_NO)
		return false;
	hbp_dev->prev_touch_status[slot] = points[slot].status;
	return true;
}

static void hbp_touch_report_dispatch(struct hbp_device *hbp_dev, struct point_info *points,
					     int slot, int obj_attention, const int32_t *hal_prev,
					     uint32_t hal_flags, uint8_t prev_sc, uint8_t *finger_num)
{
	uint8_t st = points[slot].status;
	bool aft_supplement_down = (hal_flags & HBP_REPORT_POINTS_FLAG_AFT_SUPPLEMENT_DOWN);

	if (st == HBP_TOUCH_STATUS_DOWN || st == HBP_TOUCH_STATUS_MOVE) {
		hbp_dev->up_counts = 0;
		if (!CHK_BIT(hbp_dev->irq_slot, (1 << slot))) {
			hbp_info("first touch point id %d :Down[%4d %4d %4d]\n",
				 (!!hal_prev) ? (int)points[slot].report_pos_id : slot,
				 points[slot].x, points[slot].y, points[slot].z);
		}
		tp_touch_down(hbp_dev, points[slot], slot, !!hal_prev, aft_supplement_down);
		(*finger_num)++;
	} else if (st == HBP_TOUCH_STATUS_RESTRAIN) {
		/* legacy: no MT events, SET_BIT still runs */
	} else {
		/* UP already released in hbp_slot_up_phase; avoid duplicate TRACKING_ID -1 */
		if (st != HBP_TOUCH_STATUS_UP)
			tp_legacy_mt_release(hbp_dev, slot);
		if (prev_sc && (!obj_attention))
			tp_touch_up(hbp_dev);
	}
}

/*
 * One slot: matches legacy ReportChannel::report() ordering.
 */
static void hbp_touch_report_one_slot(struct hbp_device *hbp_dev, struct point_info *points,
				      int slot, int obj_attention,
				      const int32_t *hal_prev_status_check, uint32_t hal_flags,
				      uint8_t *finger_num)
{
	uint8_t prev_status_check;

	if (hbp_slot_hal_id_invalid(hal_prev_status_check, points, slot))
		return;

	prev_status_check = hbp_slot_prev_status_check(hbp_dev, points, slot, hal_prev_status_check);
	hbp_slot_up_phase(hbp_dev, points, slot, prev_status_check, obj_attention);

	if (hbp_slot_skip_no_obj_bit(hbp_dev, points, slot, obj_attention, hal_prev_status_check))
		return;

	if (hbp_slot_skip_irq_no(hbp_dev, points, slot, hal_prev_status_check))
		return;

	hbp_touch_report_dispatch(hbp_dev, points, slot, obj_attention, hal_prev_status_check,
					 hal_flags, prev_status_check, finger_num);
	SET_BIT(hbp_dev->irq_slot, (1 << slot));
	if (!hal_prev_status_check)
		hbp_dev->prev_touch_status[slot] = points[slot].status;
}

/*
 * obj_attention == 0: repeat BTN up, full all-finger release, BTN-only supplement, or forced full release.
 * FORCE_ALL_TOUCH_UP: always tp_all_touch_up (HAL releaseAllTouch, LEGACY parity on every call).
 */
static bool hbp_touch_report_zero_attention(struct hbp_device *hbp_dev, uint8_t finger_num,
					    uint32_t hal_flags)
{
	if (hal_flags & HBP_REPORT_POINTS_FLAG_FORCE_ALL_TOUCH_UP) {
		tp_all_touch_up(hbp_dev, finger_num);
		return false; /* caller input_sync — same as LEGACY releaseAllTouch every time */
	}

	if (hbp_dev->up_status) {
		tp_touch_up(hbp_dev);
		return true;
	}

	if (hal_flags & HBP_REPORT_POINTS_FLAG_AFT_SUPPLEMENT_BTN_ALL_UP) {
		tp_touch_up(hbp_dev);
		return false; /* caller input_sync */
	}

	tp_all_touch_up(hbp_dev, finger_num);
	return false;
}

static void hbp_touch_points_report(struct hbp_device *hbp_dev, struct point_info *points,
				    int obj_attention, const int32_t *hal_prev_status_check,
				    uint32_t hal_flags)
{
	int i = 0;
	uint8_t finger_num = 0;

	if ((obj_attention & TOUCH_BIT_CHECK) != 0) {
		hbp_dev->up_status = false;
		for (i = 0; i < MAX_TOUCH_POINTS; i++)
			hbp_touch_report_one_slot(hbp_dev, points, i, obj_attention,
						  hal_prev_status_check, hal_flags, &finger_num);
		/* LEGACY ACTION_UP: BTN×2 after TRACKING -1 on target slot (same input_sync). */
		if (hal_flags & HBP_REPORT_POINTS_FLAG_AFT_SUPPLEMENT_BTN_ALL_UP)
			tp_touch_up(hbp_dev);
	} else if (hbp_touch_report_zero_attention(hbp_dev, finger_num, hal_flags)) {
		return;
	}

	input_sync(hbp_dev->i_dev);

	/* One line per up edge that reached input_sync; MOVE frames add nothing. */
	if (!(obj_attention & TOUCH_BIT_CHECK) ||
	    (hal_flags & (HBP_REPORT_POINTS_FLAG_AFT_SUPPLEMENT_UP |
			  HBP_REPORT_POINTS_FLAG_AFT_SUPPLEMENT_BTN_ALL_UP))) {
		int trk = -2, btn = -1;

		if (hbp_dev->i_dev && hbp_dev->i_dev->mt)
			trk = input_mt_get_value(&hbp_dev->i_dev->mt->slots[0], ABS_MT_TRACKING_ID);
		if (hbp_dev->i_dev)
			btn = !!test_bit(BTN_TOUCH, hbp_dev->i_dev->key);
		hbp_info("up frame: obj=0x%x flags=0x%x up=%d irq=0x%x core[trk0=%d btn=%d]\n",
			 obj_attention, hal_flags, hbp_dev->up_status, hbp_dev->irq_slot, trk, btn);
	}
}

static irqreturn_t hbp_irq_handler(int irq, void *dev_id)
{
	struct hbp_device *hbp_dev = (struct hbp_device *)dev_id;

	hbp_dev->top_irq_frame_tv.value[0] = ktime_get();

	return IRQ_WAKE_THREAD;
}

static irqreturn_t hbp_irq_threaded_fn(int irq, void *dev_id)
{
	struct hbp_device *hbp_dev = (struct hbp_device *)dev_id;
	struct frame_queue *queue = &hbp_dev->frame_queue;
	struct gesture_info gesture;
	struct point_info points[MAX_TOUCH_POINTS];
	enum irq_reason reason = IRQ_REASON_NORMAL;
	int ret = 0;
	int obj_attention = 0;

	if (!hbp_dev->dev_ops)
		return IRQ_HANDLED;

	//hbp_pm_awake(g_hbp, true);
	hbp_pm_wakeup_timeout(g_hbp, HZ);

	ret = hbp_dev->dev_ops->get_irq_reason(hbp_dev->priv, &reason);
	if (ret < 0) {
		hbp_err("failed to get irq type\n");
		if (hbp_dev->hw.irq_gpio > 0) {
			hbp_err("gpio level = %d.\n", gpio_get_value(hbp_dev->hw.irq_gpio));
		}
	} else {
		if (reason == IRQ_REASON_RESET_WDT
				|| reason == IRQ_REASON_RESET_PWR
				|| reason == IRQ_REASON_RESET_FWUPDATE
				|| reason == IRQ_REASON_RESPONSE
				|| reason == IRQ_REASON_RESET_IDENTIFY
				|| reason == IRQ_REASON_UPLINK_REPORT) {
			goto report_frame;
		}
	}

	//black gesture or fingerprint flow
	if (unlikely(hbp_dev->state == HBP_PANEL_EVENT_SUSPEND ||
		(hbp_dev->state == HBP_PANEL_EVENT_EARLY_SUSPEND))) {
		if (reason == IRQ_REASON_GESTURE_DIFF) {
			//for debug gesture, record frame data
			if (hbp_dev->debug.report_gesture_frm) {
				goto report_frame;
			}
		} else {
			memset(&gesture, 0, sizeof(gesture));
			ret = hbp_dev->dev_ops->get_gesture(hbp_dev->priv, &gesture);
			if (ret < 0) {
				hbp_err("failed to get gesture type\n");
				hbp_exception_report(EXCEP_GESTURE, "gesture_invalid_irq", sizeof("gesture_invalid_irq"));
			} else {
				hbp_gesture_report(hbp_dev, &gesture);
				//for debug gesture, record frame data
				if (hbp_dev->debug.report_gesture_frm || gesture.need_report_frame) {
					goto report_frame;
				}
			}
		}
		goto exit;
	}

	if (!g_hbp->in_hbp_mode) {
		memset(points, 0, sizeof(struct point_info) * MAX_TOUCH_POINTS);
		obj_attention = hbp_dev->dev_ops->get_touch_points(hbp_dev->priv, points);
		if (obj_attention < 0) {
			hbp_err("failed to get touch points\n");
		} else {
			/* Same mutex as hbp_apply_report_payload: protects prev_touch_status/up_status/irq_slot. */
			mutex_lock(&hbp_dev->mreport);
			hbp_touch_points_report(hbp_dev, points, obj_attention, NULL, 0);
			mutex_unlock(&hbp_dev->mreport);
		}
		goto exit;
	}
report_frame:
	ret = hbp_dev->dev_ops->get_frame(hbp_dev->priv,
					  queue->data,
					  queue->data_size);
	if (ret >= 0) {
		hbp_dev->frame_queue.frame_count++;
		frame_put(queue->data, queue->data_size, reason, queue, hbp_dev->top_irq_frame_tv);
		frame_wake_up_waitq(queue);
		goto exit;
	}

	if (hbp_dev->drv_ack == DRV_NOREADY) {
		goto exit;
	}

	hbp_dev->drv_ack = DRV_INT;
	wake_up_interruptible(&hbp_dev->poll_wait);
	/*sync with driver*/
	if (sync_with_driver(hbp_dev) < 0) {
		hbp_err("failed to sync with user driver\n");
	}

exit:
	//hbp_pm_awake(g_hbp, false);
	return IRQ_HANDLED;
}

int hbp_unregister_irq(struct hbp_device *hbp_dev)
{
	if (hbp_dev->irq_freed) {
		return -EBUSY;
	}

	disable_irq(hbp_dev->irq);
	free_irq(hbp_dev->irq, hbp_dev);
	hbp_dev->irq_freed = true;

	return 0;
}

static int hbp_set_qcom_irq_thread_affinity(struct hbp_device *hbp_dev)
{
	struct irq_desc *desc;
	struct cpumask mask;
	int cpu;
	int ret;

	desc = irq_to_desc(hbp_dev->irq);
	if (!desc || !desc->action || !desc->action->thread) {
		dev_warn(hbp_dev->dev, "touch: irq thread not ready\n");
		return -ENODEV;
	}

	cpus_read_lock();
	cpumask_clear(&mask);
	for_each_online_cpu(cpu)
		cpumask_set_cpu(cpu, &mask);
	cpus_read_unlock();
	if (cpumask_empty(&mask)) {
		dev_warn(hbp_dev->dev, "touch: skip irq affinity, online cpu mask is empty\n");
		return -EINVAL;
	}

	ret = set_cpus_allowed_ptr(desc->action->thread, &mask);
	if (ret) {
		dev_err(hbp_dev->dev, "touch: set irq thread affinity failed:%d\n", ret);
		return ret;
	}

	dev_info(hbp_dev->dev, "touch: irq thread [%s] affinity mask:%*pb (%d CPUs)\n",
		 desc->action->thread->comm, cpumask_pr_args(&mask), cpumask_weight(&mask));

	return 0;
}

static int hbp_register_irq_func(struct hbp_device *hbp_dev)
{
	int ret = 0;
	const char *irq_name = NULL;

	if (hbp_dev->id == 0) {
		irq_name = "touch-00";
	} else if (hbp_dev->id == 1) {
		irq_name = "touch-01";
	} else {
		irq_name = "touch-02";
	}

	if (hbp_dev->irq_freed) {
		ret = request_threaded_irq(hbp_dev->irq,
					   hbp_irq_handler,
					   hbp_irq_threaded_fn,
					   hbp_dev->irq_flags | IRQF_ONESHOT,
					   irq_name,
					   hbp_dev);
		if (ret < 0) {
			hbp_err("Failed to register irq func\n");
			return ret;
		}

		ret = hbp_set_qcom_irq_thread_affinity(hbp_dev);
		if (ret < 0) {
			hbp_err("Failed to set qcom irq thread affinity, ret:%d\n", ret);
		}

		disable_irq(hbp_dev->irq);
		hbp_dev->irq_freed = false;
		hbp_dev->irq_enabled = false;
	}

	return 0;
}

static int hbp_alloc_spi_buffer(struct hbp_device *hbp_dev)
{
	hbp_dev->_wr = kzalloc(HBP_SPI_WR_BUF_SIZE, GFP_KERNEL | GFP_DMA);
	if (!hbp_dev->_wr) {
		hbp_err("failed to alloc spi write buffer\n");
		hbp_healthinfo_report(&hbp_dev->monitor_data, FAILED_TO_ALLOC_SPI_WRITE_BUFFER);
		return -ENOMEM;
	}

	hbp_dev->_rd = kzalloc(HBP_SPI_RD_BUF_SIZE, GFP_KERNEL | GFP_DMA);
	if (!hbp_dev->_rd) {
		hbp_err("failed to alloc spi read buffer\n");
		hbp_healthinfo_report(&hbp_dev->monitor_data, FAILED_TO_ALLOC_SPI_READ_BUFFER);
		if (hbp_dev->_wr) {
			kfree(hbp_dev->_wr);
			hbp_dev->_wr = NULL;
		}
		return -ENOMEM;
	}

	return 0;
}

static bool hbp_dev_spi_copy_tx_failed(struct hbp_device *hbp_dev, union usr_data *usr, size_t tx_len)
{
	if (tx_len) {
		if (copy_from_user(hbp_dev->_wr, usr->rw.tx, tx_len)) {
			hbp_info("failed to copy tx from user, abort\n");
			return true;
		}
	}

	return false;
}

static bool hbp_dev_spi_copy_rx_failed(struct hbp_device *hbp_dev, union usr_data *usr, size_t rx_len)
{
	if (rx_len) {
		if (copy_to_user(usr->rw.rx, hbp_dev->_rd, rx_len)) {
			hbp_info("faile to copy rx to user\n");
			return true;
		}
	}

	return false;
}

static int hbp_dev_spi_sync(struct hbp_device *hbp_dev, int cmd, union usr_data *usr)
{
	int ret = 0;
	int32_t rw_len = usr->rw.len;
	size_t tx_len;
	size_t rx_len;

	trace_hbp(hbp_dev->id, "spi-sync", TRACE_START);

	if (rw_len < 0) {
		hbp_warn("spi sync invalid negative length:%d\n", rw_len);
		goto copy_err;
	}

	tx_len = usr->rw.tx ? (size_t)rw_len : 0;
	rx_len = usr->rw.rx ? (size_t)rw_len : 0;

	if (tx_len > HBP_SPI_WR_BUF_SIZE || rx_len > HBP_SPI_RD_BUF_SIZE) {
		hbp_warn("spi sync length too long, tx:%zu rx:%zu\n", tx_len, rx_len);
		goto copy_err;
	}

	if (hbp_dev_spi_copy_tx_failed(hbp_dev, usr, tx_len)) {
		goto copy_err;
	}

	ret = hbp_dev->dev_ops->spi_sync(hbp_dev->priv, tx_len ? hbp_dev->_wr : NULL, tx_len,
					 rx_len ? hbp_dev->_rd : NULL, rx_len);
	if (ret < 0) {
		goto copy_err;
	}

	if (hbp_dev_spi_copy_rx_failed(hbp_dev, usr, rx_len)) {
		goto copy_err;
	}

	trace_hbp(hbp_dev->id, "spi-sync", TRACE_END);
	return 0;

copy_err:
	if (!ret) {
		ret = -EINVAL;
	}
	trace_hbp(hbp_dev->id, "spi-sync", TRACE_END);
	return ret;
}

static int hbp_sync_input_time(struct hbp_device *hbp_dev, int64_t time)
{
	if (!hbp_dev || !hbp_dev->i_dev)
		return -ENODEV;
	input_set_timestamp(hbp_dev->i_dev, time);
	return 0;
}

static void hbp_cancel_insert_report(struct hbp_device *hbp_dev)
{
	hrtimer_cancel(&hbp_dev->insert_hrtimer);
	cancel_work_sync(&hbp_dev->insert_report_work);
}

static int hbp_apply_report_payload(struct hbp_device *hbp_dev,
				    const struct hbp_report_points_payload *payload,
				    int64_t timestamp_ns)
{
	struct input_dev *idev;
	struct point_info *points;
	int32_t *hal_prev_status_check;
	int i;

	if (!hbp_dev || !payload)
		return -ENODEV;

	idev = hbp_dev->i_dev;
	if (!idev)
		return -ENODEV;

	if (timestamp_ns)
		input_set_timestamp(idev, timestamp_ns);

	points = hbp_dev->report_points;
	hal_prev_status_check = hbp_dev->report_prev_status;

	mutex_lock(&hbp_dev->mreport);
	memset(points, 0, sizeof(hbp_dev->report_points));
	for (i = 0; i < MAX_TOUCH_POINTS; i++) {
		points[i].x = payload->points[i].x;
		points[i].y = payload->points[i].y;
		points[i].z = payload->points[i].z;
		points[i].width_major = payload->points[i].width_major;
		points[i].touch_major = payload->points[i].touch_major;
		points[i].touch_minor = payload->points[i].touch_minor;
		points[i].status = payload->points[i].touch_status;
		points[i].tx_press = 0;
		points[i].rx_press = 0;
		points[i].tx_er = 0;
		points[i].rx_er = 0;
		points[i].hal_pos_id = payload->points[i].pos_id;
		if (payload->points[i].pos_id >= 0 &&
		    payload->points[i].pos_id <= MAX_TOUCH_POINTS - 1) {
			points[i].report_pos_id = (uint16_t)payload->points[i].pos_id;
		} else {
			points[i].report_pos_id = HBP_REPORT_POS_ID_INVALID;
		}
		hal_prev_status_check[i] = payload->points[i].prev_status_check;
	}

	hbp_touch_points_report(hbp_dev, points, payload->obj_attention, hal_prev_status_check,
				payload->flags);
	mutex_unlock(&hbp_dev->mreport);
	return 0;
}

static void hbp_insert_report_work_fn(struct work_struct *work)
{
	struct hbp_device *hbp_dev = container_of(work, struct hbp_device, insert_report_work);
	struct hbp_report_points_payload payload;
	int64_t timestamp_ns;

	mutex_lock(&hbp_dev->mreport);
	payload = hbp_dev->insert_payload_pending;
	timestamp_ns = hbp_dev->insert_report_timestamp_ns;
	mutex_unlock(&hbp_dev->mreport);

	hbp_apply_report_payload(hbp_dev, &payload, timestamp_ns);
}

static enum hrtimer_restart hbp_insert_hrtimer_fn(struct hrtimer *ht)
{
	struct hbp_device *hbp_dev = container_of(ht, struct hbp_device, insert_hrtimer);

	schedule_work(&hbp_dev->insert_report_work);
	return HRTIMER_NORESTART;
}

/*
 * report dev: usr.report.data -> hbp_report_points_dual, usr.report.size must match.
 * Primary uses dual.timestamp; insert uses dual.timestamp + insert_delay_us (us->ns).
 */
static int hbp_report_points_from_user(struct hbp_device *hbp_dev, void __user *udata, size_t size)
{
	struct hbp_report_points_dual dual;
	uint32_t delay_us;
	int ret;

	if (!hbp_dev || !udata)
		return -EINVAL;

	if (size != sizeof(struct hbp_report_points_dual))
		return -EINVAL;

	if (copy_from_user(&dual, udata, sizeof(dual)))
		return -EFAULT;

	hbp_cancel_insert_report(hbp_dev);

	ret = hbp_apply_report_payload(hbp_dev, &dual.primary, dual.timestamp);
	if (ret)
		return ret;

	delay_us = dual.insert_delay_us;
	if (delay_us == 0)
		return 0;

	if (delay_us > HBP_INSERT_DELAY_US_MAX)
		delay_us = HBP_INSERT_DELAY_US_MAX;

	mutex_lock(&hbp_dev->mreport);
	hbp_dev->insert_payload_pending = dual.insert;
	hbp_dev->insert_report_timestamp_ns =
		dual.timestamp + (int64_t)delay_us * (int64_t)NSEC_PER_USEC;
	mutex_unlock(&hbp_dev->mreport);

	hrtimer_start(&hbp_dev->insert_hrtimer,
		      ns_to_ktime((u64)delay_us * NSEC_PER_USEC),
		      HRTIMER_MODE_REL);
	return 0;
}

static int hbp_dev_spi_set_para(struct hbp_device *hbp_dev, int cmd, union usr_data *usr)
{
	int ret = 0;

	ret = hbp_dev->dev_ops->spi_set_para(hbp_dev->priv, usr->spi_setup.mode,
		usr->spi_setup.bits_per_word, usr->spi_setup.speed);

	hbp_info("mode:%d,bits_per_word:%d,speed:%d.\n", usr->spi_setup.mode,
		usr->spi_setup.bits_per_word, usr->spi_setup.speed);

	return ret;
}

static int hbp_dev_spi_get_para(struct hbp_device *hbp_dev, int cmd, char __user *user_data)
{
	int ret = 0;
	union usr_data data;

	ret = hbp_dev->dev_ops->spi_get_para(hbp_dev->priv, &data.spi_setup.mode,
		&data.spi_setup.bits_per_word, &data.spi_setup.speed);

	hbp_info("mode:%d,bits_per_word:%d,speed:%d.\n", data.spi_setup.mode,
		data.spi_setup.bits_per_word, data.spi_setup.speed);

	if (user_data) {
		if (copy_to_user(user_data, &data, sizeof(union usr_data))) {
			hbp_info("faile to copy spi_setup to user\n");
		}
	}

	return ret;
}

static int hbp_queue_config(unsigned int buf_size, struct hbp_device *hbp_dev)
{
	int ret = 0;
	int data_size = 0;
	struct frame_queue *queue = &hbp_dev->frame_queue;

	data_size = buf_size - sizeof(struct frame_buf) + 1;
	hbp_info("queue config size buf:%d data:%d\n", buf_size, data_size);

	if (data_size > PAGE_SIZE) {
        hbp_err("data_size exceed PAGE_SIZE");
        return -EINVAL;
     }

	if (data_size > 0 && (data_size > queue->data_size)) {
		queue->data_size = data_size;
		if (queue->data) {
			vfree(queue->data);
			queue->data = NULL;
		}
		queue->data = vzalloc(data_size);
		if (!queue->data) {
			hbp_healthinfo_report(&hbp_dev->monitor_data, FAILED_TO_ALLOC_FRAME_QUEUE_DATA);
			return -ENOMEM;
		}
		ret = frame_init(queue, buf_size);
		if (ret < 0) {
			hbp_err("failed frame init\n");
			vfree(queue->data);
			queue->data = NULL;
			queue->data_size = 0;
			return ret;
		}
	}

	return 0;
}

void hbp_set_irq_status(struct hbp_device *hbp_dev, bool en)
{
	if (hbp_dev->irq_freed == true) {
	    disable_irq(hbp_dev->irq);
	    hbp_dev->irq_enabled = false;
	    return;
	}

	if (hbp_dev->irq_enabled != (!!en)) {
		en ? enable_irq(hbp_dev->irq): disable_irq(hbp_dev->irq);
		hbp_dev->irq_enabled = (!!en);
	}
}

static void hbp_queue_clear(struct frame_queue *queue)
{
	frame_clear(queue);
}

void pen_resume(struct hbp_device *hbp_dev){
	hbp_info("pen connect resume\n");

	if (hbp_dev->pen_ck) {
		hbp_info("enable pen clk.\n");
		clk_prepare_enable(hbp_dev->pen_ck);
	}
}

void pen_suspend(struct hbp_device *hbp_dev){
	hbp_info("pen connect suspend\n");

	if (hbp_dev->pen_ck) {
		hbp_info("disable pen clk.\n");
		clk_disable_unprepare(hbp_dev->pen_ck);
	}
}

static long hbp_ctrl_unlocked_ioctl(struct file *filp, unsigned int cmd, unsigned long arg)
{
	int ret = 0;
	struct hbp_device *hbp_dev = (struct hbp_device *)filp->private_data;
	union usr_data usr;
	struct gesture_info gesture;
	struct film_info film_info;
	char __user *user_data = (char __user *)arg;

	if (copy_from_user(&usr, (void *)arg, sizeof(union usr_data))) {
		hbp_err("failed to copy data from user space\n");
		return -EFAULT;
	}

	if (cmd != HBP_IOCTRL_GET_FRAME) {
		hbp_debug("unlocked ioctl cmd: 0x%x\n", cmd);
	}

	switch (cmd) {
	case HBP_IOCTRL_POWER:
		hbp_power_ctrl(hbp_dev, usr.sq);
		break;
	case HBP_IOCTRL_SYNC_KERNEL:
		driver_notify_kernel(hbp_dev, usr.val);
		break;
	case HBP_IOCTRL_NOTIFY:
		hbp_dev->drv_ack = usr.val;
		break;
	case HBP_IOCTRL_IRQ_ENABLE:
		hbp_info("HBP_IOCTRL_IRQ_ENABLE:%lld\n", usr.val);
		hbp_set_irq_status(hbp_dev, usr.val);
		break;
	case HBP_IOCTRL_IRQ_FREE:
		hbp_info("HBP_IOCTRL_IRQ_FREE!");
		hbp_unregister_irq(hbp_dev);
		break;
	case HBP_IOCTRL_START:
		hbp_start_flow(NULL);
		break;
	case HBP_IOCTRL_WRITE:
	case HBP_IOCTRL_READ:
	case HBP_IOCTRL_SPI_SYNC:
		ret = hbp_dev_spi_sync(hbp_dev, cmd, &usr);
		if (ret < 0) {
			hbp_err("failed to write");
			return ret;
		}
		break;
	case HBP_IOCTRL_SPI_SET_PARA:
		ret = hbp_dev_spi_set_para(hbp_dev, cmd, &usr);
		if (ret < 0) {
			hbp_err("failed to spi setup");
			return ret;
		}
		break;

	case HBP_IOCTRL_SPI_GET_PARA:
		ret = hbp_dev_spi_get_para(hbp_dev, cmd, user_data);
		if (ret < 0) {
			hbp_err("failed to spi get setup data");
			return ret;
		}
		break;

	case HBP_IOCTRL_GET_FRAME:
		ret = frame_get(usr.frame.data, usr.frame.size, &hbp_dev->frame_queue);
		if (ret < 0) {
			hbp_err("failed to frame_get ");
			return -EFAULT;
		}
		break;
	case HBP_IOCTRL_SET_FRAMESIZE:
		ret = hbp_queue_config(usr.val, hbp_dev);
		break;
	case HBP_IOCTRL_TRIGGER_IFP:
		if (usr.ifp.state == 1) {
			gesture.type = FingerprintDown;
			gesture.Point_start.x = usr.ifp.x;
			gesture.Point_start.y = usr.ifp.y;
			gesture.tp_firmware_time = usr.ifp.tp_firmware_time;
			hbp_fingerprint_report(hbp_dev, &gesture, 1);
		} else if (usr.ifp.state == 2) {
			hbp_dev->touch_fp_area_time = ktime_get();
			hbp_dev->touch_early_down_flag = usr.ifp.touch_early_down_flag;
			hbp_dev->is_touch_fp_area_cnt = usr.ifp.is_touch_fp_area_Cnt;
			hbp_debug("%d,%d,%d,%d,%ld, %lld.\n", usr.ifp.state, usr.ifp.x, usr.ifp.y,
				hbp_dev->touch_early_down_flag, hbp_dev->is_touch_fp_area_cnt, hbp_dev->touch_fp_area_time);
		} else {
			gesture.type = FingerprintUp;
			gesture.Point_start.x = 0;
			gesture.Point_start.y = 0;
			gesture.tp_firmware_time = 0;
			hbp_fingerprint_report(hbp_dev, &gesture, 1);
		}
		break;
	case HBP_IOCTRL_UPDATE_FILM_INFO:
		film_info.filmed = usr.film.filmed;
		film_info.level = usr.film.level;
		film_info.trusty = usr.film.trusty;
		hbp_film_info_update(hbp_dev, &film_info);
		break;
	case HBP_IOCTRL_CLEAR_FIFO:
		hbp_queue_clear(&hbp_dev->frame_queue);
		break;
	case HBP_IOCTRL_SET_DEBUG_LEVEL:
		set_debug_level(usr.val);
		hbp_info("debug_level:%lld\n", usr.val);
		break;
	case HBP_IOCTRL_SET_BS_DATA_RECORD:
		hbp_dev->debug.report_gesture_frm = (LOG_LEVEL_DEBUG == usr.val) ? true : false;
		hbp_info("report_gesture_frm:%lld\n", usr.val);
		break;
	case HBP_IOCTRL_SYNC_INPUT_TIME:
		ret = hbp_sync_input_time(hbp_dev, usr.val);
		if (ret < 0) {
			hbp_err("failed to write");
			return ret;
		}
		break;
	case HBP_IOCTRL_GET_HEALTH_INFO:
		ret = hbp_healthinfo_read(usr.health_info.info, usr.health_info.info_size, &hbp_dev->monitor_data);
		if (ret < 0) {
			hbp_err("failed to get health info");
			return -EFAULT;
		}
		break;
	case HBP_IOCTRL_SET_HEALTH_INFO:
		if (!usr.val) {
			ret = hbp_healthinfo_clear(&hbp_dev->monitor_data);
			if (ret < 0) {
				hbp_err("failed to clear health info");
				return -EFAULT;
			}
		}
		break;
	case HBP_IOCTRL_PEN_STATUS:
		if (usr.val > 0) {
			pen_resume(hbp_dev);
		} else {
			pen_suspend(hbp_dev);
		}
		break;
	case HBP_IOCTRL_FP_GRIP_STATUS:
		if (hbp_dev->fp_grip_support) {
			if (usr.val == FP_GRIP_DISABLE_TIMEOUT || usr.val == FP_GRIP_DISABLE) {
				hbp_dev->fp_grip_enable = FP_GRIP_DISABLE;
			} else {
				hbp_dev->fp_grip_enable = FP_GRIP_ENABLE;
			}
			hbp_info("transfer girp of fp pass state %s\n", hbp_dev->fp_grip_enable > 0 ? "enable" : "disable");
		}
		break;
	default:
		hbp_err("invalid cmd\n");
		break;
	}

	return ret;
}

static __poll_t hbp_virq_poll(struct file *file, poll_table *wait)
{
	__poll_t mask = 0;
	struct hbp_device *hbp_dev = (struct hbp_device *)file->private_data;

	poll_wait(file, &hbp_dev->poll_wait, wait);

	if (hbp_dev->drv_ack == DRV_INT) {
		mask = EPOLLIN | EPOLLRDNORM;
	}

	return mask;
}

static int hbp_ctrl_release(struct inode *inode, struct file *file)
{
	module_put(THIS_MODULE);
	file->private_data = NULL;
	return 0;
}

static int hbp_ctrl_open(struct inode *inode, struct file *file)
{
	if (!try_module_get(THIS_MODULE)) {
		return -ENODEV;
	}

	if (iminor(inode) >= MAX_DEVICES) {
		hbp_err("invalid iminor(inode): %d\n", iminor(inode));
		return -EINVAL;
	}

	file->private_data = (void *)g_hbp->devices[iminor(inode)];
	return 0;
}

static long hbp_report_unlocked_ioctl(struct file *filp, unsigned int cmd, unsigned long arg)
{
	struct hbp_device *hbp_dev = (struct hbp_device *)filp->private_data;
	union report_usr_data usr;

	if (!hbp_dev)
		return -ENODEV;

	switch (cmd) {
	case HBP_IOCTRL_REPORT_POINTS:
		if (copy_from_user(&usr, (void __user *)arg, sizeof(usr))) {
			hbp_err("report dev: failed to copy data from user space\n");
			return -EFAULT;
		}
		return hbp_report_points_from_user(hbp_dev,
						   (void __user *)usr.report.data,
						   usr.report.size);
	default:
		hbp_err("report dev: invalid cmd 0x%x\n", cmd);
		return -EINVAL;
	}
}

static const struct file_operations hbp_report_fops = {
	.owner = THIS_MODULE,
	.open = hbp_ctrl_open,
	.release = hbp_ctrl_release,
	.unlocked_ioctl = hbp_report_unlocked_ioctl,
};

static struct file_operations hbp_ctrl_fops = {
	.owner = THIS_MODULE,
	.open = hbp_ctrl_open,
	.unlocked_ioctl = hbp_ctrl_unlocked_ioctl,
	.poll = hbp_virq_poll,
	.release = hbp_ctrl_release,
};

void hbp_set_irq_wake(struct hbp_device *hbp_dev, bool wake)
{
	if (wake && hbp_dev->irq_freed == false) {
		enable_irq_wake(hbp_dev->irq);
	} else {
		disable_irq_wake(hbp_dev->irq);
	}
	hbp_info("%s irq wake; irq_freed %d\n", wake?"enable":"disable", hbp_dev->irq_freed);
}
