load("//build/kernel/kleaf:kernel.bzl", "ddk_headers")
load("//build/kernel/oplus:oplus_modules_define.bzl", 
"define_oplus_ddk_module", 
"oplus_ddk_get_target", 
"oplus_ddk_get_variant", 
"bazel_support_platform", 
"oplus_ddk_get_kernel_version",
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

    if bazel_support_platform == "qcom" :
        if socrepo_support == True :
            ko_deps = [
                "//soc-repo:{}/drivers/soc/qcom/qcom_stats".format(kernel_build_variant),
                "//soc-repo:{}/drivers/soc/qcom/smem".format(kernel_build_variant),
            ]
        else :
            ko_deps = []
        copts = ["-DCONFIG_QCOM_SMEM"]
        ddk_config = "//soc-repo:{}_config".format(kernel_build_variant)
        header_deps = []

    define_oplus_ddk_module(
        name = "oplus_rpmh_statics",
        #outs = "oplus_rpmh_statics.ko",
        srcs = native.glob([
            "**/*.h",
            "oplus_rpmh_statics.c",
        ]),
        includes = ["."],
        ko_deps = ko_deps,
        copts = copts,
        header_deps = header_deps,
        config = ddk_config,
    )

    ddk_copy_to_dist_dir(
        name = "oplus_rpmh_statics",
        module_list = [
            "oplus_rpmh_statics",
        ],
    )
