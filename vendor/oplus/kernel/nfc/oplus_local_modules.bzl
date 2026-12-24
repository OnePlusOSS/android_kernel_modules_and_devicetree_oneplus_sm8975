load("//build/kernel/kleaf:kernel.bzl", "ddk_headers")
load("//build/kernel/oplus:oplus_modules_define.bzl", "define_oplus_ddk_module", "oplus_ddk_get_kernel_version", "oplus_ddk_get_target", "oplus_ddk_get_variant", "bazel_support_platform")
load("//build/kernel/oplus:oplus_modules_dist.bzl", "ddk_copy_to_dist_dir")

def version_compare(v1, v2):
    v1_parts = [int(x) for x in v1.split(".")]
    v2_parts = [int(x) for x in v2.split(".")]
    return v1_parts >= v2_parts

def define_oplus_local_modules():
    kernel_version = oplus_ddk_get_kernel_version()
    target = oplus_ddk_get_target()
    variant  = oplus_ddk_get_variant()
    tv = "{}_{}".format(target, variant)


    if bazel_support_platform == "qcom" :
        ko_deps = [
                 "//vendor/oplus/kernel/boot:oplus_bsp_bootmode",
                 "//soc-repo:{}/drivers/pinctrl/qcom/pinctrl-msm".format(tv),
        ]
        i2c_copts = []


    ko_deps_oplus_nfc = [
             "//vendor/oplus/kernel/boot:oplus_bsp_boot_projectinfo",
    ]



    ddk_copy_to_dist_dir(
        name = "oplus_network_nfc",
        module_list = [
            "oplus_network_nfc_sn_ese",
            "oplus_network_nfc_i2c",
            "oplus_network_nfc_thn31",
            "oplus_network_nfc_pn557_i2c",
            "oplus_nfc",
        ],
    )
