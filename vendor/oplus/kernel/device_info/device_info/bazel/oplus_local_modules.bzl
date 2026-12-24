load("//build/kernel/kleaf:kernel.bzl", "ddk_headers")
load("//build/kernel/oplus:oplus_modules_define.bzl", "define_oplus_ddk_module", "oplus_ddk_get_kernel_version", "bazel_support_platform", "socrepo_support")
load("//build/kernel/oplus:oplus_modules_dist.bzl", "ddk_copy_to_dist_dir")

def version_compare(v1, v2):
    v1_parts = [int(x) for x in v1.split(".")]
    v2_parts = [int(x) for x in v2.split(".")]
    return v1_parts >= v2_parts

def define_oplus_local_modules():
    kernel_version = oplus_ddk_get_kernel_version()
    if bazel_support_platform == "qcom" :
        if socrepo_support == True :
            oplus_bsp_boot_projectinfo_ko_deps = [
                "//vendor/oplus/kernel/boot:oplus_bsp_boot_projectinfo",
            ]
        else :
            oplus_bsp_boot_projectinfo_ko_deps = []

    define_oplus_ddk_module(
        name = "device_info",
        srcs = native.glob([
            "*.h",
            "device_info.c",
        ]),
        includes = ["."],
        local_defines = ["CONFIG_OPLUS_FEATURE_OPROJECT"],
        ko_deps = oplus_bsp_boot_projectinfo_ko_deps,
        conditional_defines = {
        },
    )

    ddk_headers(
        name = "config_headers",
        hdrs = native.glob([
            "*.h",
            "soc/oplus/*.h",
        ]),
        includes = [".", "soc/oplus"],
    )

    ddk_copy_to_dist_dir(
        name = "device_info",
        module_list = [
            "device_info",
        ],
    )
