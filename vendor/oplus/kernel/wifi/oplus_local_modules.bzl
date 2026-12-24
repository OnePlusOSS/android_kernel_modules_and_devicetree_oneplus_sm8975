load("//build/kernel/kleaf:kernel.bzl", "checkpatch", "ddk_headers", "ddk_module")
load("//build/kernel/oplus:oplus_modules_define.bzl", "oplus_ddk_get_target", "define_oplus_ddk_module",
 "oplus_ddk_get_kernel_version", "bazel_support_platform", "oplus_ddk_get_variant")
load("//build/kernel/oplus:oplus_modules_dist.bzl", "ddk_copy_to_dist_dir")

def version_compare(v1, v2):
    v1_parts = [int(x) for x in v1.split(".")]
    v2_parts = [int(x) for x in v2.split(".")]
    return v1_parts >= v2_parts

def define_oplus_local_modules():

    define_oplus_ddk_module(
        name = "oplus_connectivity_routerboost",
        srcs = native.glob([
            "**/*.h",
            "oplus_connectivity_routerboost/oplus_routerboost.c",
            "oplus_connectivity_routerboost/oplus_routerboost_game_monitor.c"
        ]),
        includes = ["."],
    )

    define_oplus_ddk_module(
        name = "oplus_connectivity_sla",
        srcs = native.glob([
            "oplus_connectivity_sla/oplus_connectivity_sla.c"
        ]),
        includes = ["."],
    )

    define_oplus_ddk_module(
        name = "oplus_wifi_wsa",
        srcs = native.glob([
            "oplus_wifi_wsa/oplus_wifismartantenna.c"
        ]),
        local_defines = ["OPLUS_FEATURE_WIFI_SMARTANTENNA"],
        includes = ["."],
    )

    define_oplus_ddk_module(
        name = "oplus_wificapcenter",
        srcs = native.glob([
            "**/*.h",
            "oplus_wificapcenter/oplus_wificapcenter.c"
        ]),
        includes = ["."],
    )

    module_list = [
        "oplus_connectivity_routerboost",
        "oplus_connectivity_sla",
        "oplus_wifi_wsa",
        "oplus_wificapcenter",
    ]

    # QCOM only: used to form labels into //soc-repo:{target}_{variant}/
    if bazel_support_platform == "qcom" :
        _KERNEL_BUILD_VARIANT = "{}_{}".format(oplus_ddk_get_target(), oplus_ddk_get_variant())
        target = oplus_ddk_get_target()


    ddk_headers(
        name = "config_headers",
        hdrs = native.glob([
            "**/*.h",
        ]) + [
            "wonder/Makefile.include",
        ],
    )

    ddk_copy_to_dist_dir(
        name = "oplus_wifi",
        module_list = module_list,
    )
