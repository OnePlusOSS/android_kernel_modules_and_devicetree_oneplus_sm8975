load("//build/kernel/oplus:oplus_modules_define.bzl", "define_oplus_ddk_module", "oplus_ddk_get_kernel_version", "oplus_ddk_get_target", "oplus_ddk_get_variant", "bazel_support_platform")
load("//build/kernel/oplus:oplus_modules_dist.bzl", "ddk_copy_to_dist_dir")
load("//build/kernel/kleaf:kernel.bzl", "ddk_headers")
load(":build/bazel/oplus_cpu_local_modules_qcom.bzl", "oplus_cpu_build_modules_qcom")

def define_oplus_hrds_local_modules():

    ddk_headers(
        name = "sched_assist_headers",
        hdrs  = native.glob([
            "sched/sched_assist/*.h",
        ]),
        includes = [".","sched/sched_assist", "sched_ext"],
    )

def define_oplus_local_modules():
    #build for headers
    define_oplus_hrds_local_modules()

    if bazel_support_platform == "qcom" :
        oplus_cpu_build_modules_qcom()
