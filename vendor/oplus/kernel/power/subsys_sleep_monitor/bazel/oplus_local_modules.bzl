load("//build/kernel/kleaf:kernel.bzl", "ddk_headers")
load("//build/kernel/oplus:oplus_modules_define.bzl", "define_oplus_ddk_module", "oplus_ddk_get_kernel_version", "oplus_ddk_get_target", "oplus_ddk_get_variant", "bazel_support_platform")
load("//build/kernel/oplus:oplus_modules_dist.bzl", "ddk_copy_to_dist_dir")

def define_oplus_local_modules():
    target = oplus_ddk_get_target()
    variant  = oplus_ddk_get_variant()
    kernel_build_variant = "{}_{}".format(target, variant)
    bazel_support_target = oplus_ddk_get_target()

    oplus_subsys_sleepmon_ko_deps = []


    ddk_copy_to_dist_dir(
        name = "oplus_ss_sleep_monitor",
        module_list = [
            "oplus_subsys_sleep_monitor",
        ],
    )
