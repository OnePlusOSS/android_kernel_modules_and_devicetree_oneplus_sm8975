load("//build/kernel/kleaf:kernel.bzl", "ddk_headers")
load("//build/kernel/oplus:oplus_modules_define.bzl", "define_oplus_ddk_module", "oplus_ddk_get_kernel_version", "oplus_ddk_get_target", "oplus_ddk_get_variant", "bazel_support_platform")
load("//build/kernel/oplus:oplus_modules_dist.bzl", "ddk_copy_to_dist_dir")

def define_oplus_local_modules():
    target = oplus_ddk_get_target()
    variant  = oplus_ddk_get_variant()
    kernel_build_variant = "{}_{}".format(target, variant)
    kernel_version = oplus_ddk_get_kernel_version()

    oplus_unisoc_header_deps = [
        "//unisoc-modules/drivers/unisoc_platform/sprd_hub:sprd_hub_private_headers",
    ]
    oplus_unisoc_ko_deps = [
        "//unisoc-modules/drivers/unisoc_platform/sprd_hub:sensorhub_sipc",
    ]

    define_oplus_ddk_module(
        name = "oplus_sensor_deviceinfo",
        srcs = [
            "oplus_sensor_devinfo/sensor_interface.h",
            "oplus_sensor_devinfo/sensor_devinfo.c",
            "oplus_sensor_devinfo/sensor_devinfo.h",
            "oplus_sensor_devinfo/oplus_ssc_interact.c",
            "oplus_sensor_devinfo/sensor_interface_v2.c",
            "oplus_sensor_devinfo/hf_sensor_type.h",
            "oplus_sensor_devinfo/lcdinfo_notifier.c",
        ],
        includes = ["oplus_sensor_devinfo"],
        ko_deps = oplus_unisoc_ko_deps,
        header_deps = oplus_unisoc_header_deps,
        local_defines = ["CFG_OPLUS_ARCH_IS_UNISOC"],
        conditional_defines = {
            "unisoc": ["CONFIG_OPLUS_SENSOR_USE_SCREENSHOT_INFO"],
        },
    )

    ddk_copy_to_dist_dir(
        name = "oplus_sensor_deviceinfo",
        module_list = [
            "oplus_sensor_deviceinfo",
        ],
    )
