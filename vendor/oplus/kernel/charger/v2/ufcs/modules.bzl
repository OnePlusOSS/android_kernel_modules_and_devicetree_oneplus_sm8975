load("//build/kernel/kleaf:kernel.bzl", "ddk_headers")
load("//build/kernel/oplus:oplus_modules_define.bzl",
    "oplus_ddk_get_kernel_version",
    "bazel_support_platform")

load(":kleaf-scripts/module_register.bzl", "define_oplus_chg_modules")

def define_ufcs_class_module():
    module_list = []

    ddk_srcs = native.glob([
        "v2/ufcs/include/**/*.h",
        "v2/ufcs/ufcs_core.c",
        "v2/ufcs/ufcs_event.c",
        "v2/ufcs/ufcs_event_ctrl.c",
        "v2/ufcs/ufcs_event_data.c",
        "v2/ufcs/ufcs_event_vendor.c",
        "v2/ufcs/ufcs_intf.c",
        "v2/ufcs/ufcs_notify.c",
        "v2/ufcs/ufcs_policy_engine.c",
        "v2/ufcs/ufcs_pe_cable.c",
        "v2/ufcs/ufcs_pe_powerbank.c",
        "v2/ufcs/ufcs_pe_vendor.c",
        "v2/ufcs/ufcs_pe_test.c",
        "v2/ufcs/ufcs_sha256.c",
        "v2/ufcs/ufcs_timer.c",
    ])

    ddk_conditional_srcs = {
        "CONFIG_OPLUS_UFCS_CLASS_DEBUG": {
            True: [
                "v2/ufcs/ufcs_debug.c",
            ],
        },
    }

    ddk_includes = [
        "v2/ufcs/include",
        "v2/ufcs/include/internal"
    ]

    module_list = define_oplus_chg_modules(
        name = "ufcs_class",
        out = "ufcs_class.ko",
        srcs = ddk_srcs,
        conditional_srcs = ddk_conditional_srcs,
        includes = ddk_includes,
        ko_deps = [],
        local_defines = [],
        conditional_defines = {
        },
        hdrs = [],
        module_config = "CONFIG_OPLUS_UFCS_CLASS",
    )

    ddk_headers(
        name = "ufcs_class_headers",
        hdrs  = native.glob([
            "v2/ufcs/include/*.h"
        ]),
        includes = [
            "v2/ufcs/include",
        ]
    )

    return module_list
