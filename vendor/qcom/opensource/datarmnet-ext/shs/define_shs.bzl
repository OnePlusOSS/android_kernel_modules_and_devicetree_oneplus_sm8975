load("//build/kernel/kleaf:kernel.bzl", "ddk_module")
load("@rules_pkg//pkg:install.bzl", "pkg_install")
load("@rules_pkg//pkg:mappings.bzl", "pkg_files", "strip_prefix")

def define_shs(target, variant):
    kernel_build_variant = "{}_{}".format(target, variant)
    include_base = "../../../{}".format(native.package_name())

    deps_shs = select({
	"//build/qcom_build_extensions:qtisocrepo_true": [
		"//soc-repo:all_headers",
		"//soc-repo:{}/kernel/sched/walt/sched-walt".format(kernel_build_variant),
	],
	"//build/qcom_build_extensions:qtisocrepo_false": ["//msm-kernel:all_headers"],
    })

    kernel_build = select({
	"//build/qcom_build_extensions:qtisocrepo_true": "//soc-repo:{}_base_kernel".format(kernel_build_variant),
	"//build/qcom_build_extensions:qtisocrepo_false": "//msm-kernel:{}".format(kernel_build_variant),
    })

    shs_copts = ["-Wno-misleading-indentation"]
    extra_srcs = []
    # Add a conditional similar to this in case the shared memory file is needed
    #
    # if target == "art":
    #    shs_copts.append("-DCONFIG_RMNET_SHS_SHARED_MEMORY")
    #    shs_copts.append("-DCONFIG_RMNET_SHS_LEGACY_NETLINK")
    #    extra_srcs.append("rmnet_shs_wq_mem.c")

    ddk_module(
        name = "{}_shs".format(kernel_build_variant),
        out = "rmnet_shs.ko",
        srcs = [
            "rmnet_shs.h",
            "rmnet_shs_common.c",
            "rmnet_shs_common.h",
            "rmnet_shs_config.c",
            "rmnet_shs_config.h",
            "rmnet_shs_freq.c",
            "rmnet_shs_freq.h",
            "rmnet_shs_ll.c",
            "rmnet_shs_ll.h",
            "rmnet_shs_main.c",
            "rmnet_shs_modules.c",
            "rmnet_shs_modules.h",
            "rmnet_shs_wq.c",
            "rmnet_shs_wq.h",
            "rmnet_shs_wq_genl.c",
            "rmnet_shs_wq_genl.h",
            "rmnet_shs_wq_mem.h",
            "rmnet_shs_ngenl.c",
            "rmnet_shs_ngenl.h",
        ] + extra_srcs,
	kernel_build = kernel_build,
	deps = deps_shs + [
		":include_headers",
		"//vendor/qcom/opensource/datarmnet:{}_rmnet_core".format(kernel_build_variant),
		"//vendor/qcom/opensource/datarmnet:rmnet_core_headers",
        ],
        copts = shs_copts,
    )

    pkg_files(
        name = kernel_build_variant + "_dist_files",
        srcs = [":{}_shs".format(kernel_build_variant)],
        visibility = ["//visibility:private"],
        strip_prefix = strip_prefix.files_only(),
    )

    pkg_install(
        name = "{}_datarment-ext_shs_dist".format(kernel_build_variant),
        srcs = [":{}_dist_files".format(kernel_build_variant)],
        destdir = "out/target/product/{}/dlkm/lib/modules/".format(target),
    )
