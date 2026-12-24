load("//build/kernel/kleaf:kernel.bzl", "ddk_headers")
load("//build/kernel/oplus:oplus_modules_define.bzl", "define_oplus_ddk_module", "oplus_ddk_get_target", "oplus_ddk_get_variant", "bazel_support_platform")
load("//build/kernel/oplus:oplus_modules_dist.bzl", "ddk_copy_to_dist_dir")

def define_oplus_local_modules():
    target = oplus_ddk_get_target()
    variant  = oplus_ddk_get_variant()
    kernel_build_variant = "{}_{}".format(target, variant)
    bazel_support_target = oplus_ddk_get_target()
    platform = bazel_support_platform
    # Create headers for sensor_fb_event_id
    ddk_headers(
        name = "sensor_fb_event_id_headers",
        hdrs = ["sensor_fb_event_id/sensor_fb_event_id.h"],
        includes = ["."],
    )

    # Create headers for oplus_trace_sensor_err (always available)
    ddk_headers(
        name = "oplus_trace_sensor_err_headers",
        hdrs = native.glob([
            "oplus_sensor_err/*.h",
        ]),
        includes = ["oplus_sensor_err"],
    )

    # Define oplus_trace_sensor_err module (common for both QCOM and MTK)
    define_oplus_ddk_module(
        name = "oplus_trace_sensor_err",
        srcs = native.glob([
            "**/*.h",
            "oplus_sensor_err/oplus_trace_sensor_err.c",
        ]),
        includes = ["oplus_sensor_err", "."],
        header_deps = [":sensor_fb_event_id_headers"],
        local_defines = [
            "CONFIG_OPLUS_FEATURE_TRACE_SENSOR_ERR=1",
        ],
        conditional_defines = {
            "qcom": ["CFG_OPLUS_ARCH_IS_QCOM"],
            "mtk": ["CFG_OPLUS_ARCH_IS_MTK"],
        },
    )

    # Platform-specific oplus_sensor_deviceinfo module
    # Unisoc: defined here with unisoc source files
    # MTK/QCOM: defined in sensorhub/ sub-package
    if platform == "unisoc":
        _unisoc_srcs = [
            "unisoc/oplus_sensor_devinfo/sensor_interface.h",
            "unisoc/oplus_sensor_devinfo/sensor_devinfo.c",
            "unisoc/oplus_sensor_devinfo/sensor_devinfo.h",
            "unisoc/oplus_sensor_devinfo/oplus_ssc_interact.c",
            "unisoc/oplus_sensor_devinfo/sensor_interface_v2.c",
            "unisoc/oplus_sensor_devinfo/hf_sensor_type.h",
            "unisoc/oplus_sensor_devinfo/lcdinfo_notifier.c",
        ]
        _unisoc_ko_deps = [
            "//unisoc-modules/drivers/unisoc_platform/sprd_hub:sensorhub_sipc",
        ]
        _unisoc_header_deps = [
            "//unisoc-modules/drivers/unisoc_platform/sprd_hub:sprd_hub_private_headers",
        ]

        define_oplus_ddk_module(
            name = "oplus_sensor_deviceinfo",
            srcs = _unisoc_srcs,
            includes = ["unisoc/oplus_sensor_devinfo"],
            ko_deps = _unisoc_ko_deps,
            header_deps = _unisoc_header_deps,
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