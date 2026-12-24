// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2018-2020 Oplus. All rights reserved.
 */
#define pr_fmt(fmt) KBUILD_MODNAME ": " fmt

#include <linux/delay.h>
#include <linux/err.h>
#include <linux/gpio.h>
#include <linux/of_gpio.h>
#include <linux/version.h>
#include <linux/platform_device.h>
#include <linux/regulator/consumer.h>
#include <linux/spi/spi.h>
#include <linux/spi/spidev.h>
#include <linux/timer.h>
#include <linux/workqueue.h>
#include <linux/mutex.h>
#include "fp_driver.h"
#include <linux/pinctrl/consumer.h>

#if defined(CONFIG_FP_SUPPLY_MODE_LDO)
#include "wl2868c.h"
#else
static int fingerprint_ldo_enable(unsigned int ldo_num, unsigned int mv)
{
    return 0;
}
static int fingerprint_ldo_disable(unsigned int ldo_num, unsigned int mv)
{
    return 0;
}
#endif

#if defined(CONFIG_FP_SUPPLY_MODE_LDO_DIO8018)
#include "dio8018.h"
#else
static int DIO8018_cam_ldo_set_voltage(unsigned int ldo_num, int mv)
{
    return 0;
}
static int DIO8018_cam_ldo_disable(unsigned int ldo_num)
{
    return 0;
}
#endif

static DEFINE_MUTEX(g_power_lock);

static inline int fp_devm_gpio_request_compat(struct device *dev, unsigned int gpio,
    unsigned long flags, const char *label)
{
#if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 18, 0)
    return devm_gpio_request_one(dev, gpio, flags, label);
#else
    return devm_gpio_request(dev, gpio, label);
#endif
}

static inline int fp_gpio_direction_output_compat(unsigned int gpio, int value)
{
#if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 18, 0)
    return 0;
#else
    return gpio_direction_output(gpio, value);
#endif
}

static inline int fp_gpio_direction_input_compat(unsigned int gpio)
{
#if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 18, 0)
    return 0;
#else
    return gpio_direction_input(gpio);
#endif
}

static int vreg_setup_enable_regulator(struct device *dev, fp_power_info_t *pwr_info,
    const char *name)
{
    int rc;
    struct regulator *vreg = pwr_info->vreg;

    if (vreg == NULL) {
        vreg = regulator_get(dev, name);
        if (IS_ERR(vreg)) {
            pr_err("Unable to get  %s\n", name);
            rc = PTR_ERR(vreg);
            return rc;
        }
    }

    if (regulator_is_enabled(vreg)) {
        pr_err("Regulator working no need set again\n");
        return 0;
    }

    if (regulator_count_voltages(vreg) > 0) {
        rc = regulator_set_voltage(vreg, pwr_info->vreg_config.vmin,
            pwr_info->vreg_config.vmax);
        if (rc) {
            pr_err("Unable to set voltage on %s, %d\n", name, rc);
        }
    }
    rc = regulator_set_load(vreg, pwr_info->vreg_config.ua_load);
    if (rc < 0) {
        pr_err("Unable to set current on %s, %d\n", name, rc);
    }
    rc = regulator_enable(vreg);
    if (rc) {
        pr_err("error enabling %s: %d\n", name, rc);
        regulator_put(vreg);
        vreg = NULL;
    }
    pwr_info->vreg = vreg;
    return rc;
}

static int vreg_setup_disable_regulator(fp_power_info_t *pwr_info, const char *name)
{
    struct regulator *vreg = pwr_info->vreg;

    if (vreg) {
        if (regulator_is_enabled(vreg)) {
            regulator_disable(vreg);
            pr_err("disabled %s\n", name);
        }
        regulator_put(vreg);
        pwr_info->vreg = NULL;
    } else {
        pr_err("disable vreg is null \n");
    }
    return 0;
}

static int vreg_setup(struct fp_dev *fp_dev, fp_power_info_t *pwr_info, bool enable) {
    int rc;
    struct device *dev = &fp_dev->pdev->dev;
    const char *name = NULL;

    mutex_lock(&g_power_lock);
    if (NULL == pwr_info || NULL == pwr_info->vreg_config.name) {
        pr_err("pwr_info is NULL\n");
        rc = -EINVAL;
        goto fp_out;
    }

    name = pwr_info->vreg_config.name;
    pr_err("Regulator %s fingerprint set power enable=%d \n", name, enable);
    if (enable) {
        rc = vreg_setup_enable_regulator(dev, pwr_info, name);
    } else {
        rc = vreg_setup_disable_regulator(pwr_info, name);
    }
fp_out:
    mutex_unlock(&g_power_lock);
    return rc;
}

void fp_cleanup_pwr_list(struct fp_dev *fp_dev) {
    unsigned index = 0;
    pr_err("%s cleanup", __func__);
    for (index = 0; index < fp_dev->power_num; index++) {
        if (fp_dev->pwr_list[index].pwr_type == FP_POWER_MODE_GPIO) {
            gpio_free(fp_dev->pwr_list[index].pwr_gpio);
        }
        pr_info("---- free pwr ok  with mode = %d, index = %d  ----\n",
        fp_dev->pwr_list[index].pwr_type, index);
        memset(&(fp_dev->pwr_list[index]), 0, sizeof(fp_power_info_t));
    }
}

static int fp_parse_pwr_ldo_entry(struct device_node *np, struct device_node *child,
    fp_power_info_t *entry)
{
    int ret;
    int ldo_param_amount;
    const char *node_name;

    ret = of_property_read_string(child, FP_POWER_NAME_NODE, &entry->vreg_config.name);
    if (ret) {
        pr_err("the param %s is not found !\n", FP_POWER_NAME_NODE);
        return -FP_ERROR_GENERAL;
    }
    pr_debug("get ldo node name %s", entry->vreg_config.name);

    ret = of_property_read_string(child, FP_POWER_CONFIG, &node_name);
    if (ret) {
        pr_err("the param %s is not found !\n", FP_POWER_CONFIG);
        return -FP_ERROR_GENERAL;
    }
    pr_debug("get config node name %s", node_name);

    ldo_param_amount = of_property_count_elems_of_size(np, node_name, sizeof(u32));
    pr_debug("get ldo_param_amount %d", ldo_param_amount);
    if (ldo_param_amount != LDO_PARAM_AMOUNT) {
        pr_err("failed to request size %s\n", node_name);
        return -FP_ERROR_GENERAL;
    }

    ret = of_property_read_u32_index(np, node_name, LDO_VMAX_INDEX, &entry->vreg_config.vmax);
    if (ret) {
        pr_err("failed to request %s(%d), rc = %u\n", node_name, LDO_VMAX_INDEX, ret);
        return ret;
    }

    ret = of_property_read_u32_index(np, node_name, LDO_VMIN_INDEX, &entry->vreg_config.vmin);
    if (ret) {
        pr_err("failed to request %s(%d), rc = %u\n", node_name, LDO_VMIN_INDEX, ret);
        return ret;
    }

    ret = of_property_read_u32_index(np, node_name, LDO_UA_INDEX, &entry->vreg_config.ua_load);
    if (ret) {
        pr_err("failed to request %s(%d), rc = %u\n", node_name, LDO_UA_INDEX, ret);
        return ret;
    }

    pr_info("%s size = %d, ua=%d, vmax=%d, vmin=%d\n", node_name, ldo_param_amount,
        entry->vreg_config.ua_load, entry->vreg_config.vmax, entry->vreg_config.vmin);
    return 0;
}

static int fp_parse_pwr_gpio_entry(struct device *dev, struct device_node *np,
    struct device_node *child, fp_power_info_t *entry)
{
    int ret;
    const char *node_name;

    ret = of_property_read_string(child, FP_POWER_NAME_NODE, &node_name);
    if (ret) {
        pr_err("the param %s is not found !\n", FP_POWER_NAME_NODE);
        return -FP_ERROR_GENERAL;
    }
    pr_info("get config node name %s", node_name);

    entry->pwr_gpio = of_get_named_gpio(np, node_name, 0);
    pr_debug("end of_get_named_gpio %s, pwr_gpio: %d!\n", node_name, entry->pwr_gpio);
    if (entry->pwr_gpio < 0) {
        pr_err("falied to get uff_pwr gpio!\n");
        return -FP_ERROR_GENERAL;
    }

    pr_info("get poweron level: %s", FP_POWERON_LEVEL_NODE);
    ret = of_property_read_u32(child, FP_POWERON_LEVEL_NODE, &entry->poweron_level);
    if (ret) {
        entry->poweron_level = 1;
    } else if (entry->poweron_level != 0) {
        entry->poweron_level = 1;
    }
    pr_info("gpio poweron level: %d\n", entry->poweron_level);

    ret = fp_devm_gpio_request_compat(dev, entry->pwr_gpio,
        entry->poweron_level == 0 ? GPIOF_OUT_INIT_HIGH : GPIOF_OUT_INIT_LOW, node_name);
    if (ret) {
        pr_err("failed to request %s gpio, ret = %d\n", node_name, ret);
        return ret;
    }
    fp_gpio_direction_output_compat(entry->pwr_gpio, (entry->poweron_level == 0 ? 1 : 0));
    pr_err("set uff_pwr gpio output %d \n", entry->poweron_level);
    return 0;
}

static int fp_parse_pwr_extchip_entry(struct fp_dev *fp_dev, struct device_node *np)
{
    int ret;

    ret = of_property_read_u32(np, LDO_CONFIG_NODE, &fp_dev->ldo_voltage);
    if (ret) {
        pr_err("failed to request %s, ret = %d\n", LDO_CONFIG_NODE, ret);
        return ret;
    }
    pr_info("get %s: %u(mv)\n", LDO_CONFIG_NODE, fp_dev->ldo_voltage);

    ret = of_property_read_u32(np, LDO_NUM_NODE, &fp_dev->ldo_num);
    if (ret) {
        pr_err("failed to request %s, ret = %d\n", LDO_NUM_NODE, ret);
        return ret;
    }
    pr_info("get %s: %u\n", LDO_NUM_NODE, fp_dev->ldo_num);
    return 0;
}

static int fp_parse_pwr_list_one(struct fp_dev *fp_dev, struct device *dev, struct device_node *np,
    struct device_node *child, unsigned int child_node_index)
{
    int ret;
    fp_power_info_t *pwr_list = fp_dev->pwr_list;

    if (child_node_index >= FP_MAX_PWR_LIST_LEN) {
        pr_err("too many nodes");
        return -FP_ERROR_GENERAL;
    }

    ret = of_property_read_u32(child, FP_POWER_NODE, &(pwr_list[child_node_index].pwr_type));
    if (ret) {
        pr_err("failed to request %s, ret = %d\n", FP_POWER_NODE, ret);
        return ret;
    }

    pr_info("read power type of index %d, type : %u\n", child_node_index,
        pwr_list[child_node_index].pwr_type);
    switch (pwr_list[child_node_index].pwr_type) {
        case FP_POWER_MODE_LDO:
            ret = fp_parse_pwr_ldo_entry(np, child, &pwr_list[child_node_index]);
            break;
        case FP_POWER_MODE_GPIO:
            ret = fp_parse_pwr_gpio_entry(dev, np, child, &pwr_list[child_node_index]);
            break;
        case FP_POWER_MODE_AUTO:
            pr_info("[%s] auto power mode, no need parse\n", __func__);
            ret = 0;
            break;
        case FP_POWER_MODE_WL2868C:
        case FP_POWER_MODE_DIO8018:
            ret = fp_parse_pwr_extchip_entry(fp_dev, np);
            break;
        default:
            pr_err("unknown type %u\n", pwr_list[child_node_index].pwr_type);
            ret = -FP_ERROR_GENERAL;
            break;
    }
    if (ret) {
        return ret;
    }

    ret = of_property_read_u32(child, FP_POWER_DELAY_TIME, &pwr_list[child_node_index].delay);
    if (ret) {
        pr_err("failed to request %s, ret = %d\n", FP_POWER_DELAY_TIME, ret);
        return ret;
    }
    return 0;
}

int fp_parse_pwr_list(struct fp_dev *fp_dev)
{
    int                 ret              = 0;
    struct device *     dev              = &fp_dev->pdev->dev;
    struct device_node *np               = dev->of_node;
    struct device_node *child            = NULL;
    unsigned            child_node_index = 0;

    fp_cleanup_pwr_list(fp_dev);

    for_each_available_child_of_node(np, child) {
        ret = fp_parse_pwr_list_one(fp_dev, dev, np, child, child_node_index);
        if (ret) {
            goto exit;
        }
        child_node_index++;
    }
    fp_dev->power_num = child_node_index;
exit:
    if (ret) {
        fp_cleanup_pwr_list(fp_dev);
    }
    return ret;
}

void fp_cleanup_ftm_poweroff_flag(struct fp_dev *fp_dev) {
    fp_dev->ftm_poweroff_flag = 0;
    pr_err("%s cleanup", __func__);
}

int fp_parse_ftm_poweroff_flag(struct fp_dev *fp_dev) {
    int                 ret               = 0;
    struct device *     dev               = &fp_dev->pdev->dev;
    struct device_node *np                = dev->of_node;
    uint32_t            ftm_poweroff_flag = 0;

    fp_cleanup_ftm_poweroff_flag(fp_dev);

    ret = of_property_read_u32(np, FP_FTM_POWEROFF_FLAG, &ftm_poweroff_flag);
    if (ret) {
        pr_err("failed to request %s, ret = %d\n", FP_FTM_POWEROFF_FLAG, ret);
        goto exit;
    }
    fp_dev->ftm_poweroff_flag = ftm_poweroff_flag;
    pr_err("fp_dev->ftm_poweroff_flag = %d\n", fp_dev->ftm_poweroff_flag);

exit:
    if (ret) {
        fp_cleanup_ftm_poweroff_flag(fp_dev);
    }
    return ret;
}

void fp_cleanup_notify_tpinfo_flag(struct fp_dev *fp_dev) {
    fp_dev->notify_tpinfo_flag = 0;
    pr_err("%s cleanup", __func__);
}

int fp_parse_notify_tpinfo_flag(struct fp_dev *fp_dev) {
    int                 ret                = 0;
    struct device *     dev                = &fp_dev->pdev->dev;
    struct device_node *np                 = dev->of_node;
    uint32_t            notify_tpinfo_flag = 0;

    fp_cleanup_notify_tpinfo_flag(fp_dev);

    ret = of_property_read_u32(np, FP_NOTIFY_TPINFO_FLAG, &notify_tpinfo_flag);
    if (ret) {
        pr_err("failed to request %s, ret = %d\n", FP_NOTIFY_TPINFO_FLAG, ret);
        goto exit;
    }
    fp_dev->notify_tpinfo_flag = notify_tpinfo_flag;
    pr_err("fp_dev->notify_tpinfo_flag = %d\n", fp_dev->notify_tpinfo_flag);

exit:
    if (ret) {
        fp_cleanup_notify_tpinfo_flag(fp_dev);
    }
    return ret;
}

void fp_clean_optical_irq_disable_flag(struct fp_dev *fp_dev)
{
    fp_dev->optical_irq_disable_flag = 0;
    pr_err("%s cleanup", __func__);
}

int fp_parse_optical_irq_disable_flag(struct fp_dev *fp_dev)
{
    int                ret                      = 0;
    struct device *    dev                      = &fp_dev->pdev->dev;
    struct device_node *np                      = dev->of_node;
    uint32_t           optical_irq_disable_flag = 0;

    fp_clean_optical_irq_disable_flag(fp_dev);

    ret = of_property_read_u32(np, FP_OPTICAL_IRQ_DISABLE_FLAG, &optical_irq_disable_flag);
    if (ret) {
        pr_err("failed to request %s, ret = %d\n", FP_OPTICAL_IRQ_DISABLE_FLAG, ret);
        goto exit;
    }
    fp_dev->optical_irq_disable_flag = optical_irq_disable_flag;
    pr_err("fp_dev->optical_irq_disable_flag = %d\n", fp_dev->optical_irq_disable_flag);

exit:
    if (ret) {
        fp_clean_optical_irq_disable_flag(fp_dev);
    }
    return ret;
}

#if defined(MTK_PLATFORM)
static int fp_parse_dts_mtk_pinctrl(struct fp_dev *fp_dev, struct device *dev)
{
    fp_dev->pinctrl = NULL;
    fp_dev->pstate_spi = NULL;
    fp_dev->pstate_default = NULL;

    /*get clk pinctrl resource*/
    fp_dev->pinctrl = devm_pinctrl_get(dev);
    if (IS_ERR(fp_dev->pinctrl)) {
        dev_err(dev, "can not get the fp pinctrl");
        return PTR_ERR(fp_dev->pinctrl);
    }

    fp_dev->pstate_default = pinctrl_lookup_state(fp_dev->pinctrl, "default");
    if (IS_ERR(fp_dev->pstate_default)) {
        dev_err(dev, "Can't find default pinctrl state\n");
        return PTR_ERR(fp_dev->pstate_default);
    }
    pinctrl_select_state(fp_dev->pinctrl, fp_dev->pstate_default);

    fp_dev->pstate_spi = pinctrl_lookup_state(fp_dev->pinctrl, "fp_spi_driver");
    if (IS_ERR(fp_dev->pstate_spi)) {
        dev_err(dev, "Can't find fp_spi_driver pinctrl state\n");
        return PTR_ERR(fp_dev->pstate_spi);
    }

    fp_dev->pstate_cs_func = pinctrl_lookup_state(fp_dev->pinctrl, "fp_cs_func");
    if (IS_ERR(fp_dev->pstate_cs_func)) {
        dev_err(dev, "Can't find fp_cs_func pinctrl state\n");
    } else {
        pr_info("find fp_cs_func ok.\n");
    }

    fp_dev->pstate_cs_pull_down = pinctrl_lookup_state(fp_dev->pinctrl, "gpio_cs_pull_down");
    if (IS_ERR(fp_dev->pstate_cs_pull_down)) {
        dev_err(dev, "Can't find gpio_cs_pull_down pinctrl state\n");
    } else {
        pr_info("find gpio_cs_pull_down ok.\n");
    }
    return 0;
}
#else
static int fp_parse_dts_mtk_pinctrl(struct fp_dev *fp_dev, struct device *dev)
{
    (void)fp_dev;
    (void)dev;
    return 0;
}
#endif

static void fp_parse_dts_setup_intr3(struct fp_dev *fp_dev, struct device *dev,
    struct device_node *np, int *rc_intr3, bool *need_err_intr3)
{
    *need_err_intr3 = false;
    fp_dev->gpio_intr3_available = false;
    fp_dev->gpio_intr3 = of_get_named_gpio(np, "uff,gpio_intr3", 0);
    if (fp_dev->gpio_intr3 < 0) {
        pr_err("falied to get intr3 gpio!\n");
        return;
    }
    *rc_intr3 = fp_devm_gpio_request_compat(dev, fp_dev->gpio_intr3,
        GPIOF_OUT_INIT_LOW, "gpio_intr3");
    if (*rc_intr3) {
        pr_err("failed to request intr3 gpio, rc = %d\n", *rc_intr3);
        *need_err_intr3 = true;
        return;
    }
    fp_dev->gpio_intr3_available = true;
    fp_gpio_direction_output_compat(fp_dev->gpio_intr3, 0);
}

/* Returns 0 success; negative from of_get (caller returns); positive from devm (goto err_reset) */
static int fp_parse_dts_setup_reset_gpio(struct fp_dev *fp_dev, struct device *dev,
    struct device_node *np)
{
    int trc;

    fp_dev->reset_gpio = of_get_named_gpio(np, "uff,gpio_reset", 0);
    if (fp_dev->reset_gpio < 0) {
        pr_err("falied to get reset gpio!\n");
        return fp_dev->reset_gpio;
    }

    trc = fp_devm_gpio_request_compat(dev, fp_dev->reset_gpio,
        GPIOF_OUT_INIT_LOW, "uff_reset");
    if (trc) {
        pr_err("failed to request reset gpio, rc = %d\n", trc);
        return trc;
    }
    fp_gpio_direction_output_compat(fp_dev->reset_gpio, 0);
    return 0;
}

/* Returns 0 success; negative from of_get (caller returns); positive from devm (goto err_irq) */
static int fp_parse_dts_setup_irq_gpio(struct fp_dev *fp_dev, struct device *dev,
    struct device_node *np)
{
    int trc;

    fp_dev->irq_gpio = of_get_named_gpio(np, "uff,gpio_irq", 0);
    if (fp_dev->irq_gpio < 0) {
        pr_err("falied to get irq gpio!\n");
        return fp_dev->irq_gpio;
    }

    trc = fp_devm_gpio_request_compat(dev, fp_dev->irq_gpio, GPIOF_IN, "uff_irq");
    if (trc) {
        pr_err("failed to request irq gpio, rc = %d\n", trc);
        return trc;
    }
    fp_gpio_direction_input_compat(fp_dev->irq_gpio);
    return 0;
}

static void fp_parse_dts_log_end_and_notify(struct fp_dev *fp_dev)
{
    pr_err("end fp_parse_dts !\n");
    fp_parse_notify_tpinfo_flag(fp_dev);
    pr_err("end fp_parse_dts !\n");
}

int fp_parse_dts(struct fp_dev *fp_dev)
{
    int                 rc  = 0;
    int                 rc_intr3  = -1;
    struct device *     dev = &fp_dev->pdev->dev;
    struct device_node *np  = dev->of_node;
    bool                intr3_to_err = false;

    fp_parse_optical_irq_disable_flag(fp_dev);

    rc = fp_parse_dts_mtk_pinctrl(fp_dev, dev);
    if (rc) {
        return rc;
    }

    fp_parse_dts_setup_intr3(fp_dev, dev, np, &rc_intr3, &intr3_to_err);
    if (intr3_to_err) {
        goto err_intr3;
    }

    rc = fp_parse_dts_setup_reset_gpio(fp_dev, dev, np);
    if (rc) {
        goto err_reset;
    }

    if (0 == fp_dev->optical_irq_disable_flag) {
        rc = fp_parse_dts_setup_irq_gpio(fp_dev, dev, np);
        if (rc) {
            goto err_irq;
        }
    }

    rc = fp_parse_pwr_list(fp_dev);
    if (rc) {
        pr_err("failed to parse power list, rc = %d\n", rc);
        goto err_pwr;
    }
    fp_parse_dts_log_end_and_notify(fp_dev);

    return rc;

err_pwr:
    fp_cleanup_pwr_list(fp_dev);
err_irq:
    fp_dev->gpiod_reset = gpio_to_desc(fp_dev->reset_gpio);
    devm_gpiod_put(dev, fp_dev->gpiod_reset);
err_reset:
    if (0 == rc_intr3) {
        fp_dev->gpiod_intr3 = gpio_to_desc(fp_dev->gpio_intr3);
        devm_gpiod_put(dev, fp_dev->gpiod_intr3);
    }
err_intr3:
    return rc;
}

void fp_cleanup_device(struct fp_dev *fp_dev) {
    pr_info("[info] %s\n", __func__);
    if (fp_dev->optical_irq_disable_flag == 0) {
        if (gpio_is_valid(fp_dev->irq_gpio)) {
            gpio_free(fp_dev->irq_gpio);
            pr_info("remove irq_gpio success\n");
        }
    }
    if (gpio_is_valid(fp_dev->reset_gpio)) {
        gpio_free(fp_dev->reset_gpio);
        pr_info("remove reset_gpio success\n");
    }
    if (fp_dev->gpio_intr3_available == true) {
        if (gpio_is_valid(fp_dev->gpio_intr3)) {
            gpio_free(fp_dev->gpio_intr3);
            pr_info("remove gpio_intr3 success\n");
        }
    }

    fp_cleanup_pwr_list(fp_dev);
}

/*power on auto during boot, no need fp driver power on*/
int fp_power_on(struct fp_dev *fp_dev) {
    int      rc    = 0;
    unsigned index = 0;

    for (index = 0; index < fp_dev->power_num; index++) {
        switch (fp_dev->pwr_list[index].pwr_type) {
            case FP_POWER_MODE_LDO:
                rc = vreg_setup(fp_dev, &(fp_dev->pwr_list[index]), true);
                pr_info("---- power on ldo ----\n");
                break;
            case FP_POWER_MODE_GPIO:
                gpio_set_value(
                    fp_dev->pwr_list[index].pwr_gpio, fp_dev->pwr_list[index].poweron_level);
                pr_info("set pwr_gpio %d\n", fp_dev->pwr_list[index].poweron_level);
                break;
            case FP_POWER_MODE_AUTO:
                pr_info("[%s] power on auto, no need power on again\n", __func__);
                break;
            case FP_POWER_MODE_WL2868C:
                rc = fingerprint_ldo_enable(fp_dev->ldo_num, fp_dev->ldo_voltage);
                pr_info("---- power on wl2868c ldo ----\n");
                pr_info("ldo-num: %u ldo_voltage: %u\n", fp_dev->ldo_num, fp_dev->ldo_voltage);
                break;
            case FP_POWER_MODE_DIO8018:
                rc = DIO8018_cam_ldo_set_voltage(fp_dev->ldo_num, fp_dev->ldo_voltage);
                pr_info("---- power on DIO8018 ldo ----\n");
                pr_info("ldo-num: %u ldo_voltage: %u\n", fp_dev->ldo_num, fp_dev->ldo_voltage);
                break;
            case FP_POWER_MODE_NOT_SET:
            default:
                rc = -1;
                pr_info("---- power on mode not set !!! ----\n");
                break;
        }
        if (rc) {
            pr_err(
                "---- power on failed with mode = %d, index = %d, rc = %d "
                "----\n",
                fp_dev->pwr_list[index].pwr_type, index, rc);
            break;
        } else {
            pr_info("---- power on ok with mode = %d, index = %d  ----\n",
                fp_dev->pwr_list[index].pwr_type, index);
        }
        msleep(fp_dev->pwr_list[index].delay);
    }

    msleep(30);
    return rc;
}

static int fp_power_off_mode_ldo(struct fp_dev *fp_dev, unsigned int index)
{
    int rc;

    rc = vreg_setup(fp_dev, &(fp_dev->pwr_list[index]), false);
    pr_info("---- power off ldo ----\n");
    return rc;
}

static int fp_power_off_mode_gpio(struct fp_dev *fp_dev, unsigned int index)
{
    gpio_set_value(fp_dev->pwr_list[index].pwr_gpio,
        (fp_dev->pwr_list[index].poweron_level == 0 ? 1 : 0));
    pr_info("set pwr_gpio %d\n", (fp_dev->pwr_list[index].poweron_level == 0 ? 1 : 0));
    return 0;
}

static int fp_power_off_mode_auto(void)
{
    pr_info("[%s] power on auto, no need power on again\n", "fp_power_off");
    return 0;
}

static int fp_power_off_mode_wl2868c(struct fp_dev *fp_dev)
{
    int rc;

    rc = fingerprint_ldo_disable(fp_dev->ldo_num, 0);
    pr_info("---- power off wl2868c ldo ----\n");
    pr_info("ldo_num: %u\n", fp_dev->ldo_num);
    return rc;
}

static int fp_power_off_mode_dio8018(struct fp_dev *fp_dev)
{
    int rc;

    rc = DIO8018_cam_ldo_disable(fp_dev->ldo_num);
    pr_info("---- power off DIO8018 ldo ----\n");
    pr_info("ldo_num: %u\n", fp_dev->ldo_num);
    return rc;
}

static int fp_power_off_mode_not_set(void)
{
    pr_info("---- power on mode not set !!! ----\n");
    return -1;
}

static int fp_power_off_apply_entry(struct fp_dev *fp_dev, unsigned int index)
{
    switch (fp_dev->pwr_list[index].pwr_type) {
        case FP_POWER_MODE_LDO:
            return fp_power_off_mode_ldo(fp_dev, index);
        case FP_POWER_MODE_GPIO:
            return fp_power_off_mode_gpio(fp_dev, index);
        case FP_POWER_MODE_AUTO:
            return fp_power_off_mode_auto();
        case FP_POWER_MODE_WL2868C:
            return fp_power_off_mode_wl2868c(fp_dev);
        case FP_POWER_MODE_DIO8018:
            return fp_power_off_mode_dio8018(fp_dev);
        case FP_POWER_MODE_NOT_SET:
        default:
            return fp_power_off_mode_not_set();
    }
}

/*power off auto during shut down, no need fp driver power off*/
int fp_power_off(struct fp_dev *fp_dev) {
    int      rc    = 0;
    unsigned index = 0;

    for (index = 0; index < fp_dev->power_num; index++) {
        rc = fp_power_off_apply_entry(fp_dev, index);
        if (rc) {
            pr_err(
                "---- power off failed with mode = %d, index = %d, rc = %d "
                "----\n",
                fp_dev->pwr_list[index].pwr_type, index, rc);
            break;
        } else {
            pr_info("---- power off ok with mode = %d, index = %d  ----\n",
                fp_dev->pwr_list[index].pwr_type, index);
        }
    }

    msleep(30);
    return rc;
}

int fp_hw_reset(struct fp_dev *fp_dev, unsigned int delay_ms) {
    if (fp_dev == NULL) {
        pr_info("Input buff is NULL.\n");
        return -1;
    }
    // gpio_direction_output(fp_dev->reset_gpio, 1);
    gpio_set_value(fp_dev->reset_gpio, 0);
    mdelay(5);
    gpio_set_value(fp_dev->reset_gpio, 1);
#if defined(MTK_PLATFORM)
    pr_info("set pstate_spi pinctrl_select_state.\n");
    pinctrl_select_state(fp_dev->pinctrl, fp_dev->pstate_spi);
#endif
    mdelay(delay_ms);
    return 0;
}

int fp_reset_gpio_ctl(struct fp_dev *fp_dev, uint32_t value)
{
    if (fp_dev == NULL) {
        pr_info("Input buff is NULL.\n");
        return -1;
    }
    // gpio_direction_output(fp_dev->reset_gpio, 1);
    gpio_set_value(fp_dev->reset_gpio, value);
    return 0;
}

int fp_power_reset(struct fp_dev *fp_dev) {
    if (fp_dev == NULL) {
        pr_info("Input buff is NULL.\n");
        return -1;
    }
    gpio_set_value(fp_dev->reset_gpio, 0);
    fp_cs_ctl(fp_dev, 0);
    fp_power_off(fp_dev);
    mdelay(50);
    fp_power_on(fp_dev);
    fp_cs_ctl(fp_dev, 1);
    mdelay(10);
    gpio_set_value(fp_dev->reset_gpio, 1);
    mdelay(3);
    return 0;
}
int fp_irq_num(struct fp_dev *fp_dev) {
    if (fp_dev == NULL) {
        pr_info("Input buff is NULL.\n");
        return -1;
    } else {
        return gpio_to_irq(fp_dev->irq_gpio);
    }
}

int fp_enable_intr3(struct fp_dev *fp_dev)
{
    if (fp_dev->gpio_intr3_available) {
        pr_info("%s fp_enable_intr3. \n", __func__);
        gpio_set_value(fp_dev->gpio_intr3, 1);
    }
    return 0;
}

int fp_disable_intr3(struct fp_dev *fp_dev)
{
    if (fp_dev->gpio_intr3_available) {
        pr_info("%s fp_disable_intr3. \n", __func__);
        gpio_set_value(fp_dev->gpio_intr3, 0);
    }
    return 0;
}

int fp_cs_ctl(struct fp_dev *fp_dev, uint32_t value)
{
#if defined(MTK_PLATFORM)
    int ret = 0;
    if (fp_dev == NULL) {
        pr_info("Input buff is NULL.\n");
        return -1;
    }

    if (IS_ERR(fp_dev->pstate_cs_func) == 0 && IS_ERR(fp_dev->pstate_cs_pull_down) == 0) {
        if (value) {
            ret = pinctrl_select_state(fp_dev->pinctrl, fp_dev->pstate_cs_func);
        } else {
            ret = pinctrl_select_state(fp_dev->pinctrl, fp_dev->pstate_cs_pull_down);
        }
        if (ret) {
            pr_err("falied to select pinctrl fp_cs_ctl, ret = %d!\n", ret);
            return ret;
        } else {
            pr_info("select cs pstate value = %d.\n", value);
        }
    }
#endif
    return 0;
}
