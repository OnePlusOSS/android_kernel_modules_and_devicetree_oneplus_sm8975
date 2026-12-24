load("//build/kernel/kleaf:kernel.bzl", "ddk_headers")
load("//build/kernel/oplus:oplus_modules_define.bzl", 
"define_oplus_ddk_module", 
"oplus_ddk_get_kernel_version", 
"oplus_ddk_get_target", 
"oplus_ddk_get_variant", 
"bazel_support_platform",
"socrepo_support",
)
load("//build/kernel/oplus:oplus_modules_dist.bzl", "ddk_copy_to_dist_dir")

def version_compare(v1, v2):
    v1_parts = [int(x) for x in v1.split(".")]
    v2_parts = [int(x) for x in v2.split(".")]
    return v1_parts >= v2_parts

def define_oplus_local_modules():
    target = oplus_ddk_get_target()
    variant  = oplus_ddk_get_variant()
    kernel_build_variant = "{}_{}".format(target, variant)
    kernel_version = oplus_ddk_get_kernel_version()
    bazel_support_target = oplus_ddk_get_target()

    olc_ko_deps = [
        "//vendor/oplus/kernel/dft/bazel:oplus_bsp_dft_olc",
    ]

    if bazel_support_platform == "qcom" :
        if socrepo_support == True :
            panel_event_notifier_ko_deps = [
                "//soc-repo:{}/drivers/soc/qcom/panel_event_notifier".format(kernel_build_variant),
            ]
            tp_others_ko_deps = [
                "//vendor/oplus/kernel/touchpanel/touchpanel_notify/bazel:oplus_bsp_tp_notify",
                "//vendor/oplus/kernel/touchpanel/kernelFwUpdate/bazel:oplus_bsp_fw_update",
            ]
        else :
            panel_event_notifier_ko_deps = []
            tp_others_ko_deps = []

        ko_deps = [
                "//vendor/oplus/kernel/tp/hbp/hbp:oplus_hbp_core",
        ]
        copts = []

    define_oplus_ddk_module(
        name = "oplus_hbp_core",
        srcs = native.glob([
            "**/*.h",
            "hbp_core.c",
            "hbp_notify.c",
            "hbp_tui.c",
            "hbp_frame.c",
            "utils/debug.c",
            "utils/platform.c",
            "chips/touch_custom.c",
            "hbp_device.c",
            "hbp_power.c",
            "hbp_spi.c",
            "hbp_sysfs.c",
            "hbp_exception.c",
            "hbp_healthinfo.c"
        ]),
        includes = ["."],
        ko_deps = panel_event_notifier_ko_deps + tp_others_ko_deps + olc_ko_deps,
        copts = copts,
        local_defines = [
                 "BUILD_BY_BAZEL",
        ],
        conditional_defines = {
            "qcom":  ["CONFIG_QCOM_PANEL_EVENT_NOTIFIER", "CONFIG_OPLUS_FEATURE_OLC"],
        },
    )



    define_oplus_ddk_module(
        name = "oplus_bsp_tp_hbp_syna_s3910",
        srcs = native.glob([
            "**/*.h",
            "chips/synaptics/s3910/syna_tcm2.c",
            "chips/synaptics/s3910/syna_tcm2_sysfs.c",
            "chips/synaptics/s3910/tcm/synaptics_touchcom_core_v1.c",
            "chips/synaptics/s3910/tcm/synaptics_touchcom_func_base.c",
            "chips/synaptics/s3910/tcm/synaptics_touchcom_func_touch.c",
        ]),
        includes = ["."],
        ko_deps = ko_deps + panel_event_notifier_ko_deps + tp_others_ko_deps,
        copts = copts,
        local_defines = [
            "BUILD_BY_BAZEL",
        ],
        conditional_defines = {
            "qcom":  ["CONFIG_QCOM_PANEL_EVENT_NOTIFIER"],
        },
    )

    define_oplus_ddk_module(
        name = "oplus_bsp_tp_hbp_goodix_gt99x6",
        srcs = native.glob([
            "**/*.h",
            "chips/goodix/gt99x6/gt99x6_core.c",
            "chips/goodix/gt99x6/gtx8_tools.c",
        ]),
        includes = ["."],
        ko_deps = [
            "//vendor/oplus/kernel/tp/hbp/hbp:oplus_hbp_core",
        ],
        local_defines = [
            "BUILD_BY_BAZEL",
        ],
        conditional_defines = {
            "qcom":  ["CONFIG_QCOM_PANEL_EVENT_NOTIFIER"],
        },
    )

    define_oplus_ddk_module(
        name = "oplus_bsp_tp_hbp_oplus_t_series",
        srcs = native.glob([
            "**/*.h",
            "chips/oplus/t_series/ots_tp_chip.c",
            "chips/oplus/t_series/ots_spi_bus.c",
            "chips/oplus/t_series/ots_tp_misc.c",
        ]),
        includes = ["."],
        ko_deps = [
            "//vendor/oplus/kernel/tp/hbp/hbp:oplus_hbp_core",
        ],
        local_defines = [
            "BUILD_BY_BAZEL",
        ],
        conditional_defines = {
            "qcom":  ["CONFIG_QCOM_PANEL_EVENT_NOTIFIER"],
        },
    )

    ddk_headers(
        name = "config_headers",
        hdrs  = native.glob([
            "**/*.h",
        ]),
        includes = ["."],
    )

    ddk_copy_to_dist_dir(
        name = "oplus_hbp_core",
        module_list = [
            "oplus_hbp_core",
            "oplus_bsp_tp_hbp_syna_s3910",
            "oplus_bsp_tp_hbp_goodix_gt99x6",
            "oplus_bsp_tp_hbp_oplus_t_series"
        ],
    )
