#include "fingerprint_ree_dts.h"
#include <linux/spi/spi.h>
#include <linux/spi/spidev.h>
#include <linux/version.h>
#include "fingerprint_log.h"
#include <linux/platform_device.h>
#include <linux/pinctrl/consumer.h>
int g_cs_gpio_disable;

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

void fp_cleanup_pwr_list(struct spidev_data *dev) {
    unsigned index = 0;
    FP_LOGI("%s cleanup power list", __func__);
    for (index = 0; index < dev->power_num; index++) {
        if (dev->pwr_list[index].pwr_type == FP_POWER_MODE_GPIO) {
            if (gpio_is_valid(dev->irq_gpio)) {
                gpio_free(dev->pwr_list[index].pwr_gpio);
                FP_LOGI("remove pwr_gpio success\n");
            }
        }
        if (dev->pwr_list[index].pwr_type == FP_POWER_MODE_LDO) {
            memset(&(dev->pwr_list[index]), 0, sizeof(fp_power_info_t));
        }
    }
}

static int fp_vreg_enable_path(struct device *dev, fp_power_info_t *pwr_info,
    struct regulator *vreg, const char *name)
{
    int rc;

    if (!vreg) {
        vreg = regulator_get(dev, name);
        if (IS_ERR(vreg)) {
            FP_LOGE("Unable to get  %s\n", name);
            return PTR_ERR(vreg);
        }
    }
    if (regulator_count_voltages(vreg) > 0) {
        rc = regulator_set_voltage(vreg, pwr_info->vreg_config.vmin,
                pwr_info->vreg_config.vmax);
        if (rc) {
            FP_LOGE("Unable to set voltage on %s, %d\n", name, rc);
        }
    }
    rc = regulator_set_load(vreg, pwr_info->vreg_config.ua_load);
    if (rc < 0) {
        FP_LOGE("Unable to set current on %s, %d\n", name, rc);
    }
    rc = regulator_enable(vreg);
    if (rc) {
        FP_LOGE("error enabling %s: %d\n", name, rc);
        regulator_put(vreg);
        vreg = NULL;
    }
    pwr_info->vreg = vreg;
    return rc;
}

static int fp_vreg_disable_path(fp_power_info_t *pwr_info, struct regulator *vreg,
    const char *name)
{
    if (vreg) {
        if (regulator_is_enabled(vreg)) {
            regulator_disable(vreg);
            FP_LOGE("disabled %s\n", name);
        }
        regulator_put(vreg);
        pwr_info->vreg = NULL;
    }
    FP_LOGE("disable vreg is null \n");
    return 0;
}

static int vreg_setup(struct spidev_data *fp_dev, fp_power_info_t *pwr_info,
    bool enable)
{
    struct regulator *vreg;
    struct device *dev = &fp_dev->spi->dev;
    const char *name = NULL;

    if (NULL == pwr_info || NULL == pwr_info->vreg_config.name) {
        FP_LOGE("pwr_info is NULL\n");
        return -EINVAL;
    }
    vreg = pwr_info->vreg;
    name = pwr_info->vreg_config.name;
    FP_LOGI("Regulator %s vreg_setup,enable=%d \n", name, enable);

    if (enable) {
        return fp_vreg_enable_path(dev, pwr_info, vreg, name);
    }
    return fp_vreg_disable_path(pwr_info, vreg, name);
}

static int fp_pwr_parse_ldo_child(struct device_node *np, struct device_node *child,
    fp_power_info_t *entry)
{
    int ret;
    int ldo_param_amount;
    const char *node_name = NULL;

    ret = of_property_read_string(child, FP_POWER_NAME_NODE, &(entry->vreg_config.name));
    if (ret) {
        FP_LOGE("the param %s is not found !\n", FP_POWER_NAME_NODE);
        return -FP_ERROR_GENERAL;
    }
    FP_LOGD("get ldo node name %s", entry->vreg_config.name);

    ret = of_property_read_string(child, FP_POWER_CONFIG, &node_name);
    if (ret) {
        FP_LOGE("the param %s is not found !\n", FP_POWER_CONFIG);
        return -FP_ERROR_GENERAL;
    }
    FP_LOGD("get config node name %s", node_name);

    ldo_param_amount = of_property_count_elems_of_size(np, node_name, sizeof(u32));
    FP_LOGD("get ldo_param_amount %d", ldo_param_amount);
    if (ldo_param_amount != LDO_PARAM_AMOUNT) {
        FP_LOGE("failed to request size %s\n", node_name);
        return -FP_ERROR_GENERAL;
    }

    ret = of_property_read_u32_index(np, node_name, LDO_VMAX_INDEX, &(entry->vreg_config.vmax));
    if (ret) {
        FP_LOGE("failed to request %s(%d), rc = %u\n", node_name, LDO_VMAX_INDEX, ret);
        return ret;
    }

    ret = of_property_read_u32_index(np, node_name, LDO_VMIN_INDEX, &(entry->vreg_config.vmin));
    if (ret) {
        FP_LOGE("failed to request %s(%d), rc = %u\n", node_name, LDO_VMIN_INDEX, ret);
        return ret;
    }

    ret = of_property_read_u32_index(np, node_name, LDO_UA_INDEX, &(entry->vreg_config.ua_load));
    if (ret) {
        FP_LOGE("failed to request %s(%d), rc = %u\n", node_name, LDO_UA_INDEX, ret);
        return ret;
    }

    FP_LOGI("%s size = %d, ua=%d, vmax=%d, vmin=%d\n", node_name, ldo_param_amount,
            entry->vreg_config.ua_load, entry->vreg_config.vmax, entry->vreg_config.vmin);
    return 0;
}

static int fp_pwr_parse_gpio_child(struct spidev_data *fp_dev, struct device_node *np,
    struct device_node *child, unsigned child_node_index, fp_power_info_t *entry)
{
    int ret;
    const char *node_name = NULL;
    struct device *dev = &fp_dev->spi->dev;

    ret = of_property_read_string(child, FP_POWER_NAME_NODE, &node_name);
    if (ret) {
        FP_LOGE("the param %s is not found !\n", FP_POWER_NAME_NODE);
        return -FP_ERROR_GENERAL;
    }
    FP_LOGI("get config node name %s", node_name);

    entry->pwr_gpio = of_get_named_gpio(np, node_name, 0);
    FP_LOGD("end of_get_named_gpio %s, pwr_gpio: %d!\n", node_name, entry->pwr_gpio);
    if (entry->pwr_gpio < 0) {
        FP_LOGE("falied to get goodix_pwr gpio!\n");
        return -FP_ERROR_GENERAL;
    }

    FP_LOGI("get poweron level: %s", FP_POWERON_LEVEL_NODE);
    ret = of_property_read_u32(child, FP_POWERON_LEVEL_NODE, &entry->poweron_level);
    if (ret) {
        entry->poweron_level = 1;
    } else if (entry->poweron_level != 0) {
        entry->poweron_level = 1;
    }
    FP_LOGI("gpio poweron level: %d\n", entry->poweron_level);

    ret = fp_devm_gpio_request_compat(dev, entry->pwr_gpio,
        entry->poweron_level == 0 ? GPIOF_OUT_INIT_HIGH : GPIOF_OUT_INIT_LOW,
        node_name);
    if (ret) {
        FP_LOGE("failed to request %s gpio, ret = %d\n", node_name, ret);
        return ret;
    }
    fp_gpio_direction_output_compat(entry->pwr_gpio,
        (entry->poweron_level == 0 ? 1 : 0));
    FP_LOGE("set goodix_pwr %u output %d \n", child_node_index, entry->poweron_level);
    return 0;
}

static int fp_pwr_read_child_delay(struct device_node *child, fp_power_info_t *entry)
{
    int ret;

    ret = of_property_read_u32(child, FP_POWER_DELAY_TIME, &entry->delay);
    if (ret) {
        FP_LOGE("failed to request %s, ret = %d\n", FP_POWER_NODE, ret);
        return ret;
    }
    return 0;
}

int parse_kernel_pwr_list(struct spidev_data *fp_dev)
{
    int ret = 0;
    struct device *dev = &fp_dev->spi->dev;
    struct device_node *np = dev->of_node;
    struct device_node *child = NULL;
    unsigned child_node_index = 0;
    fp_power_info_t *pwr_list = fp_dev->pwr_list;

    fp_cleanup_pwr_list(fp_dev);

    for_each_available_child_of_node(np, child) {
        if (child_node_index >= FP_MAX_PWR_LIST_LEN) {
            FP_LOGE("too many nodes");
            ret = -FP_ERROR_GENERAL;
            goto exit;
        }

        ret = of_property_read_u32(child, FP_POWER_NODE, &(pwr_list[child_node_index].pwr_type));
        if (ret) {
            FP_LOGE("failed to request %s, ret = %d\n", FP_POWER_NODE, ret);
            goto exit;
        }

        switch (pwr_list[child_node_index].pwr_type) {
        case FP_POWER_MODE_LDO:
            ret = fp_pwr_parse_ldo_child(np, child, &pwr_list[child_node_index]);
            break;
        case FP_POWER_MODE_GPIO:
            ret = fp_pwr_parse_gpio_child(fp_dev, np, child, child_node_index,
                &pwr_list[child_node_index]);
            break;
        default:
            FP_LOGE("unknown type %u\n", pwr_list[child_node_index].pwr_type);
            ret = -FP_ERROR_GENERAL;
            break;
        }
        if (ret) {
            goto exit;
        }

        ret = fp_pwr_read_child_delay(child, &pwr_list[child_node_index]);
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

static void fp_dts_init_dev_fields(struct spidev_data *dev)
{
    dev->cs_gpio_set = false;
    dev->pinctrl = NULL;
    dev->pstate_spi_6mA = NULL;
    dev->pstate_default = NULL;
    dev->pstate_cs_func = NULL;
    dev->pstate_irq_no_pull = NULL;
    dev->is_optical = false;
    g_cs_gpio_disable = 0;
}

static int fp_dts_find_goodix_pdev(struct device_node **node_out,
    struct platform_device **pdev_out)
{
    struct device_node *node;
    struct platform_device *pdev;

    node = of_find_compatible_node(NULL, NULL, "goodix,goodix_fp");
    if (!node) {
        FP_LOGE("[err] %s can not find compatible node \n", __func__);
        return -1;
    }

    pdev = of_find_device_by_node(node);
    if (!pdev) {
        FP_LOGE("[err] %s can not find device by node \n", __func__);
        return -1;
    }

    *node_out = node;
    *pdev_out = pdev;
    return 0;
}

static void fp_dts_read_cs_gpio_disable(struct device_node *node,
    struct platform_device *pdev)
{
    int rc;

    rc = of_property_read_u32(node, "gf,cs_gpio_disable", &g_cs_gpio_disable);
    if (rc) {
        dev_err(&pdev->dev, "failed to request gf,cs_gpio_disable, ret = %d\n", rc);
        g_cs_gpio_disable = 0;
    }
}

static int fp_dts_setup_pinctrl_optical(struct spidev_data *dev,
    struct platform_device *pdev)
{
    dev->pstate_spi_6mA = pinctrl_lookup_state(dev->pinctrl, "gf_spi_drive_6mA");
    if (IS_ERR(dev->pstate_spi_6mA)) {
        dev_err(&pdev->dev, "Can't find gf_spi_drive_6mA pinctrl state\n");
        return PTR_ERR(dev->pstate_spi_6mA);
    }
    pinctrl_select_state(dev->pinctrl, dev->pstate_spi_6mA);

    dev->pstate_default = pinctrl_lookup_state(dev->pinctrl, "default");
    if (IS_ERR(dev->pstate_default)) {
        dev_err(&pdev->dev, "Can't find default pinctrl state\n");
        return PTR_ERR(dev->pstate_default);
    }
    pinctrl_select_state(dev->pinctrl, dev->pstate_default);
    return 0;
}

static int fp_dts_setup_pinctrl_non_optical(struct spidev_data *dev,
    struct platform_device *pdev)
{
    dev->pstate_irq_no_pull = pinctrl_lookup_state(dev->pinctrl, "gf_spi_drive_6mA");
    if (IS_ERR(dev->pstate_irq_no_pull)) {
        dev_err(&pdev->dev, "Can't find irq_no_pull pinctrl state\n");
        return PTR_ERR(dev->pstate_irq_no_pull);
    }
    pinctrl_select_state(dev->pinctrl, dev->pstate_irq_no_pull);

    dev->pstate_default = pinctrl_lookup_state(dev->pinctrl, "default");
    if (IS_ERR(dev->pstate_default)) {
        dev_err(&pdev->dev, "Can't find default pinctrl state\n");
        return PTR_ERR(dev->pstate_default);
    }
    pinctrl_select_state(dev->pinctrl, dev->pstate_default);
    return 0;
}

static int fp_dts_setup_pinctrl(struct spidev_data *dev, struct platform_device *pdev)
{
    dev->pinctrl = devm_pinctrl_get(&pdev->dev);
    if (IS_ERR(dev->pinctrl)) {
        dev_err(&pdev->dev, "can not get the gf pinctrl");
        return PTR_ERR(dev->pinctrl);
    }

    if (g_cs_gpio_disable != 1) {
        dev->pstate_cs_func = pinctrl_lookup_state(dev->pinctrl, "gf_cs_func");
        if (IS_ERR(dev->pstate_cs_func)) {
            dev_err(&pdev->dev, "Can't find gf_cs_func pinctrl state\n");
            return PTR_ERR(dev->pstate_cs_func);
        }
    }

    if (dev->is_optical == true) {
        return fp_dts_setup_pinctrl_optical(dev, pdev);
    }
    return fp_dts_setup_pinctrl_non_optical(dev, pdev);
}

static int fp_dts_setup_reset_gpio(struct spidev_data *dev, struct platform_device *pdev)
{
    int rc;

    dev->reset_gpio = of_get_named_gpio(pdev->dev.of_node, "goodix,gpio_reset", 0);
    if (!gpio_is_valid(dev->reset_gpio)) {
        FP_LOGI("RESET GPIO is invalid.\n");
        return -1;
    }
    rc = gpio_request(dev->reset_gpio, "goodix_reset");
    if (rc) {
        dev_err(&dev->spi->dev, "Failed to request RESET GPIO. rc = %d\n", rc);
        return -1;
    }
    gpio_direction_output(dev->reset_gpio, 0);
    msleep(3);
    return 0;
}

static int fp_dts_setup_cs_gpio(struct spidev_data *dev, struct platform_device *pdev)
{
    int rc;

    if (g_cs_gpio_disable == 1) {
        return 0;
    }

    dev->cs_gpio = of_get_named_gpio(pdev->dev.of_node, "goodix,gpio_cs", 0);
    if (!gpio_is_valid(dev->cs_gpio)) {
        FP_LOGI("CS GPIO is invalid.\n");
        return -1;
    }
    rc = gpio_request(dev->cs_gpio, "goodix_cs");
    if (rc) {
        dev_err(&dev->spi->dev, "Failed to request CS GPIO. rc = %d\n", rc);
        return -1;
    }
    gpio_direction_output(dev->cs_gpio, 0);
    dev->cs_gpio_set = true;
    return 0;
}

static int fp_dts_setup_irq_gpio(struct spidev_data *dev, struct platform_device *pdev)
{
    int rc;

    dev->irq_gpio = of_get_named_gpio(pdev->dev.of_node, "goodix,gpio_irq", 0);
    if (!gpio_is_valid(dev->irq_gpio)) {
        FP_LOGI("IRQ GPIO is invalid.\n");
        return -1;
    }
    rc = gpio_request(dev->irq_gpio, "goodix_irq");
    if (rc) {
        dev_err(&dev->spi->dev, "Failed to request IRQ GPIO. rc = %d\n", rc);
        return -1;
    }
    gpio_direction_input(dev->irq_gpio);
    return 0;
}

int fp_parse_dts(struct spidev_data *dev)
{
    int rc;
    struct device_node *node;
    struct platform_device *pdev;

    fp_dts_init_dev_fields(dev);

    rc = fp_dts_find_goodix_pdev(&node, &pdev);
    if (rc) {
        return rc;
    }

    fp_dts_read_cs_gpio_disable(node, pdev);

    rc = fp_dts_setup_pinctrl(dev, pdev);
    if (rc) {
        return rc;
    }

    rc = fp_dts_setup_reset_gpio(dev, pdev);
    if (rc) {
        return rc;
    }

    rc = fp_dts_setup_cs_gpio(dev, pdev);
    if (rc) {
        return rc;
    }

    rc = fp_dts_setup_irq_gpio(dev, pdev);
    if (rc) {
        return rc;
    }

    rc = parse_kernel_pwr_list(dev);
    if (rc) {
        FP_LOGE("failed to parse power list, rc = %d\n", rc);
        fp_cleanup_pwr_list(dev);
        return rc;
    }
    return 0;
}

void sensor_cleanup(struct spidev_data *dev) {
    FP_LOGI("[info] %s\n", __func__);
    if (gpio_is_valid(dev->irq_gpio)) {
        gpio_free(dev->irq_gpio);
        FP_LOGI("remove irq_gpio success\n");
    }
    if (gpio_is_valid(dev->cs_gpio)) {
        gpio_free(dev->cs_gpio);
        FP_LOGI("remove cs_gpio success\n");
    }
    if (gpio_is_valid(dev->reset_gpio)) {
        gpio_free(dev->reset_gpio);
        FP_LOGI("remove reset_gpio success\n");
    }

    fp_cleanup_pwr_list(dev);
}

// power function
int fp_power_on(struct spidev_data *dev)
{
    int rc = 0;
    unsigned index = 0;
    for (index = 0; index < dev->power_num; index++) {
        switch (dev->pwr_list[index].pwr_type) {
        case FP_POWER_MODE_LDO:
            rc = vreg_setup(dev, &(dev->pwr_list[index]), true);
            FP_LOGI(" power on ldo \n");
            break;
        case FP_POWER_MODE_GPIO:
            gpio_set_value(dev->pwr_list[index].pwr_gpio, dev->pwr_list[index].poweron_level);
            FP_LOGI("set pwr_gpio %d\n", dev->pwr_list[index].poweron_level);
            break;
        default:
            rc = -1;
            FP_LOGI(" power on mode not set !!! \n");
            break;
        }

        if (rc) {
            FP_LOGE(" power on failed with mode = %d, index = %d, rc = %d \n",
                dev->pwr_list[index].pwr_type, index, rc);
            break;
        } else {
            FP_LOGI(" power on ok with mode = %d, index = %d  \n",
                    dev->pwr_list[index].pwr_type, index);
        }
        msleep(dev->pwr_list[index].delay);
    }

    msleep(30);
    return rc;
}

int fp_power_off(struct spidev_data *dev)
{
    int rc = 0;
    unsigned index = 0;

    for (index = 0; index < dev->power_num; index++) {
        switch (dev->pwr_list[index].pwr_type) {
        case FP_POWER_MODE_LDO:
            rc = vreg_setup(dev, &(dev->pwr_list[index]), false);
            FP_LOGI(" power on ldo \n");
            break;
        case FP_POWER_MODE_GPIO:
            gpio_set_value(dev->pwr_list[index].pwr_gpio, (dev->pwr_list[index].poweron_level == 0 ? 1 : 0));
            FP_LOGI("set pwr_gpio %d\n", (dev->pwr_list[index].poweron_level == 0 ? 1 : 0));
            break;
        default:
            rc = -1;
            FP_LOGI(" power on mode not set !!! \n");
            break;
        }

        if (rc) {
            FP_LOGE(" power off failed with mode = %d, index = %d, rc = %d \n",
                    dev->pwr_list[index].pwr_type, index, rc);
            break;
        } else {
            FP_LOGI(" power off ok with mode = %d, index = %d  \n",
                    dev->pwr_list[index].pwr_type, index);
        }
    }
    msleep(30);
    return rc;
}

// hardware control
int fp_hw_reset(struct spidev_data *dev, unsigned int delay_ms) {
    if (dev == NULL) {
        FP_LOGI("Input buff is NULL.\n");
        return -1;
    }

    gpio_set_value(dev->reset_gpio, 0);
    mdelay(20);
    gpio_set_value(dev->reset_gpio, 1);
    if (dev->cs_gpio_set) {
        FP_LOGI(" pull CS up and set CS from gpio to func ");
        gpio_set_value(dev->cs_gpio, 1);
        pinctrl_select_state(dev->pinctrl, dev->pstate_cs_func);
        dev->cs_gpio_set = false;
    }
    mdelay(delay_ms);
    return 0;
}

int fp_irq_num(struct spidev_data *dev) {
    if (dev == NULL) {
        FP_LOGI("Input buff is NULL.\n");
        return -1;
    } else {
        return gpio_to_irq(dev->irq_gpio);
    }
}
