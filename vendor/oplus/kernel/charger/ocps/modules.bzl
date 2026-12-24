load("//build/kernel/kleaf:kernel.bzl", "ddk_headers")
load("//build/kernel/oplus:oplus_modules_define.bzl",
    "define_oplus_ddk_module", "oplus_ddk_get_kernel_version",
    "bazel_support_platform")
load("//build/kernel/oplus:oplus_modules_dist.bzl", "ddk_copy_to_dist_dir")
load(":kleaf-scripts/targets.bzl", "oplus_modules_get_target_variant")
load(":kleaf-scripts/module_register.bzl", "define_oplus_chg_modules")

conditional_ko_deps = {
    "CONFIG_OPLUS_ADSP_CHARGER": {
        True: [
            "//soc-repo:{target_variant}/drivers/soc/qcom/smem",
        ],
    },
    "CONFIG_DISABLE_OPLUS_FUNCTION": {
        False: [
            "//vendor/oplus/kernel/boot:oplus_bsp_boot_projectinfo",
        ],
    },
}

def define_oplus_ocpb_module():
    module_list = []

    module_list += define_oplus_chg_modules(
        name = "oplus_ocpb",
        out = "oplus_ocpb.ko",
        srcs = native.glob([
            "ocps/**/*.h",
            "ocps/**/*.c",
        ], exclude = [
            "ocps/test/**",
        ]),
        includes = [
            "ocps",
        ],
        ko_deps = [],
        local_defines = [],
        conditional_defines = {
        },
        hdrs = [],
        conditional_ko_deps = conditional_ko_deps,
        module_config = "CONFIG_OPLUS_OCPB",
    )

    ddk_headers(
        name = "oplus_ocpb_headers",
        hdrs  = native.glob([
            "ocps/*.h"
        ]),
        includes = [
            "ocps",
        ]
    )


    return module_list
