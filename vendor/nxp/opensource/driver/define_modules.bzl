load("//build/kernel/kleaf:kernel.bzl", "ddk_module")
load("@rules_pkg//pkg:install.bzl", "pkg_install")
load("@rules_pkg//pkg:mappings.bzl", "pkg_files", "strip_prefix")

def define_modules(target, variant):
    tv = "{}_{}".format(target, variant)
    copts = []
    deps = []
    deps = select({
        "//build/kernel/kleaf:socrepo_true": [
            "//soc-repo:all_headers",
            "//soc-repo:{}/drivers/pinctrl/qcom/pinctrl-msm".format(tv),
            "//soc-repo:{}/kernel/trace/qcom_ipc_logging".format(tv),
        ],
        "//build/kernel/kleaf:socrepo_false": [
            "//msm-kernel:all_headers",
        ],
    })
    kernel_build = select({
        "//build/kernel/kleaf:socrepo_true": "//soc-repo:{}_base_kernel".format(tv),
        "//build/kernel/kleaf:socrepo_false": "//msm-kernel:{}".format(tv),
    })
    if target == "sun":
        deps += select({
            "//build/kernel/kleaf:socrepo_true": ["//soc-repo:{}/drivers/misc/qseecom_proxy".format(tv)],
            "//build/kernel/kleaf:socrepo_false": [],
        })
    if target == "sun":
        copts.append("-DNFC_SECURE_PERIPHERAL_ENABLED")
        deps += [
            "//vendor/qcom/opensource/securemsm-kernel:smcinvoke_kernel_headers",
            "//vendor/qcom/opensource/securemsm-kernel:{}_smcinvoke_dlkm".format(tv),
        ]

    if target == "parrot":
        copts.append("-DNFC_CLK_REQ_GPIO_WAKEUP")

    if target == "canoe":
        copts.append("-DCONFIG_NFC_BOB1")
        copts.append("-DNFC_SECURE_PERIPHERAL_ENABLED")
        deps += [
            "//vendor/qcom/opensource/securemsm-kernel:smcinvoke_kernel_headers",
            "//vendor/qcom/opensource/securemsm-kernel:{}_smcinvoke_dlkm".format(tv),
        ]

    if target == "art" or target == "art16k":
        deps += [
            "//vendor/oplus/kernel/boot:{}_oplus_bsp_bootmode".format(tv),
        ]
        #copts.append("-DCONFIG_NFC_BOB1")
        #copts.append("-DNFC_SECURE_PERIPHERAL_ENABLED")
        #deps += [
        #    "//vendor/qcom/opensource/securemsm-kernel:smcinvoke_kernel_headers",
        #    "//vendor/qcom/opensource/securemsm-kernel:{}_smcinvoke_dlkm".format(tv),
        #]


    ddk_module(
        name = "{}_nxp-nci".format(tv),
        out = "nxp-nci.ko",
        srcs = [
            "nfc/common.c",
            "nfc/common_nxp.c",
            "nfc/common_qcom.c",
            "nfc/ese_cold_reset.c",
            "nfc/i2c_drv.c",
            "nfc/nfc_vbat_monitor.c",
            "nfc/common.h",
            "nfc/common_nxp.h",
            "nfc/ese_cold_reset.h",
            "nfc/nfc_vbat_monitor.h",
            "nfc/i2c_drv.h",
        ],
        hdrs = [
            "include/uapi/linux/nfc/nfcinfo.h",
            "include/uapi/linux/nfc/sn_uapi.h",
        ],
        includes = [".", "linux", "nfc", "include/uapi/linux/nfc"],
        copts = copts,
        deps = deps,
        kernel_build = kernel_build,
        visibility = ["//visibility:public"],
    )

    pkg_files(
        name = tv + "_dist_files",
        srcs = [":{}_nxp-nci".format(tv)],
        visibility = ["//visibility:private"],
        strip_prefix = strip_prefix.files_only(),
    )

    pkg_install(
        name = "{}_nxp-nci_dist".format(tv),
        srcs = [":{}_dist_files".format(tv)],
        destdir = "out/target/product/{}/dlkm/lib/modules/".format(target),
    )
