load("//build/kernel/kleaf:kernel.bzl", "ddk_headers")
load("//build/kernel/oplus:oplus_modules_define.bzl",
    "oplus_ddk_get_kernel_version",
    "bazel_support_platform")
load("//build/kernel/oplus:oplus_modules_dist.bzl", "ddk_copy_to_dist_dir")
load(":kleaf-scripts/targets.bzl", "oplus_modules_get_target_variant")
load(":kleaf-scripts/module_register.bzl", "define_oplus_chg_modules")

conditional_ko_deps = {
}

def define_test_kit_module():
    if bazel_support_platform == "qcom":
        ddk_header_deps = []

    module_list = define_oplus_chg_modules(
        name = "test-kit",
        out = "test-kit.ko",
        srcs = native.glob([
            "test-kit/**/*.h",
            "test-kit/test-kit-core.c",
            "test-kit/test-kit-unisoc.c",
        ]),
        includes = [
            "test-kit"
        ],
        ko_deps = [],
        local_defines = [],
        conditional_defines = {
        },
        copts = [
            "-I$(srctree)/drivers/gpio"
        ],
        hdrs = [
            ":oplus_chg_v2_headers"
        ],
        header_deps = ddk_header_deps,
        conditional_ko_deps = conditional_ko_deps,
        module_config = "CONFIG_OPLUS_CHG_TEST_KIT",
    )

    ddk_headers(
        name = "test_kit_headers",
        hdrs  = native.glob([
            "test-kit/*.h"
        ]),
        includes = [
            "test-kit",
        ]
    )

    return module_list
