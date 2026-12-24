load("//build/kernel/kleaf:kernel.bzl", "ddk_headers")
load("//build/kernel/oplus:oplus_modules_define.bzl", "define_oplus_ddk_module", "oplus_ddk_get_kernel_version", "oplus_ddk_get_target", "oplus_ddk_get_variant", "bazel_support_platform")
load("//build/kernel/oplus:oplus_modules_dist.bzl", "ddk_copy_to_dist_dir")

def define_oplus_local_modules():
    target = oplus_ddk_get_target()
    variant  = oplus_ddk_get_variant()
    kernel_build_variant = "{}_{}".format(target, variant)
    kernel_version = oplus_ddk_get_kernel_version()

    if bazel_support_platform == "qcom" :
        haptic_feedback_ko_deps = [
            "//vendor/oplus/kernel/dft/bazel:oplus_bsp_dft_kernel_fb",
        ]
        haptic_copts = []

    define_oplus_ddk_module(
        name = "oplus_bsp_haptic_feedback",
        srcs = native.glob([
            "haptic_feedback/*.h",
            "haptic_feedback/haptic_feedback.c",
        ]),
        hdrs = ["haptic_feedback/haptic_feedback.h"],
        includes = [".", "haptic_feedback"],
        ko_deps = haptic_feedback_ko_deps,
        local_defines = ["CONFIG_OPLUS_FEATURE_FEEDBACK",
                         "CONFIG_OPLUS_FEATURE_TRACE_VIBRATOR_ERR"],
    )


    ddk_copy_to_dist_dir(
        name = "oplus_haptic",
        module_list = [
            "oplus_bsp_haptic_feedback",
        ],
    )
