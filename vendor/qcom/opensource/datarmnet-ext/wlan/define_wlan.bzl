load("//build/kernel/kleaf:kernel.bzl", "ddk_module")
load("@rules_pkg//pkg:install.bzl", "pkg_install")
load("@rules_pkg//pkg:mappings.bzl", "pkg_files", "strip_prefix")
def define_wlan(target, variant):
    kernel_build_variant = "{}_{}".format(target, variant)
    include_base = "../../../{}".format(native.package_name())
    deps = select({
        "//build/qcom_build_extensions:qtisocrepo_true": ["//soc-repo:all_headers"],
        "//build/qcom_build_extensions:qtisocrepo_false": ["//msm-kernel:all_headers"],
    })
    kernel_build = select({
        "//build/qcom_build_extensions:qtisocrepo_true": "//soc-repo:{}_base_kernel".format(kernel_build_variant),
        "//build/qcom_build_extensions:qtisocrepo_false": "//msm-kernel:{}".format(kernel_build_variant),
    })
    ddk_module(
        name = "{}_wlan".format(kernel_build_variant),
        out = "rmnet_wlan.ko",
        srcs = [
            "rmnet_wlan.h",
            "rmnet_wlan_connection.c",
            "rmnet_wlan_connection.h",
            "rmnet_wlan_fragment.c",
            "rmnet_wlan_fragment.h",
            "rmnet_wlan_genl.c",
            "rmnet_wlan_main.c",
            "rmnet_wlan_stats.c",
            "rmnet_wlan_stats.h",
        ],
        kernel_build = kernel_build,
        deps = deps + [
            ":include_headers",
            "//vendor/qcom/opensource/datarmnet:{}_rmnet_core".format(kernel_build_variant),
            "//vendor/qcom/opensource/datarmnet:rmnet_core_headers",
        ],
        copts = ["-Wno-misleading-indentation"],
    )

    pkg_files(
        name = kernel_build_variant + "_dist_files",
        srcs = [":{}_wlan".format(kernel_build_variant)],
        visibility = ["//visibility:private"],
        strip_prefix = strip_prefix.files_only(),
    )

    pkg_install(
        name = "{}_datarment-ext_wlan_dist".format(kernel_build_variant),
        srcs = [":{}_dist_files".format(kernel_build_variant)],
        destdir = "out/target/product/{}/dlkm/lib/modules/".format(target),
    )
