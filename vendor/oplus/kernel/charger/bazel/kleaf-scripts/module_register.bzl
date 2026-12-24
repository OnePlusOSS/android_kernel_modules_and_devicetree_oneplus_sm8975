load("//build/kernel/oplus:oplus_modules_define.bzl",
    "define_oplus_ddk_module", "oplus_ddk_get_kernel_version",
    "bazel_support_platform")

load(":kleaf-scripts/targets.bzl", "oplus_modules_get_all_variants")
load(":kleaf-scripts/filter_target.bzl", "filter_deps_map", "replace_target_str")
load(":kleaf-scripts/version.bzl", "version_compare")


def define_oplus_chg_modules(
    name,
    srcs = None,
    header_deps = [],
    ko_deps = [],
    hdrs = [],
    includes = None,
    conditional_srcs = None,
    conditional_defines = None,
    linux_includes = None,
    out = None,
    local_defines = None,
    copts = [],
    conditional_build = None,
    conditional_ko_deps = None,
    conditional_hdr_deps = None,
    conditional_copt_deps = None,
    module_config = None,
    **kwargs):

    target_variants = oplus_modules_get_all_variants()
    module_list = []

    for t, v in target_variants:
        target = "{}_{}".format(t, v)

        ddk_ko_deps=[]
        if conditional_ko_deps != None:
            deps = filter_deps_map(target, conditional_ko_deps)
            if bazel_support_platform == "qcom":
                for dep in deps:
                    if dep.startswith("//vendor/oplus/"):
                        package, dep_name = dep.rsplit(":", 1)
                        ddk_ko_deps.append("{}:{}_{}_{}".format(package, t, v, dep_name))
                    else:
                        ddk_ko_deps.append(dep)
        ddk_hdrs = []
        if conditional_hdr_deps != None:
            ddk_hdrs = filter_deps_map(target, conditional_hdr_deps)
        ddk_copts = []
        if conditional_copt_deps != None:
            ddk_copts = filter_deps_map(target, conditional_copt_deps)
        kernel_version = oplus_ddk_get_kernel_version()

        if bazel_support_platform == "qcom":
            kconfig = None
            defconfig = None
            ddk_config = "//soc-repo:{}_config".format(target)

        ko_deps = replace_target_str(target, ko_deps)

        define_oplus_ddk_module(
            name = "{}_{}".format(target, name),
            out = out,
            srcs = srcs,
            header_deps = header_deps,
            conditional_srcs = conditional_srcs,
            linux_includes = linux_includes,
            includes = includes,
            ko_deps = ko_deps + ddk_ko_deps,
            local_defines = local_defines,
            conditional_defines = conditional_defines,
            conditional_build = conditional_build,
            copts = copts + ddk_copts,
            hdrs = hdrs + ddk_hdrs,
            kconfig = kconfig,
            defconfig = defconfig,
            config = ddk_config,
            target = t,
            variant = v,
            **kwargs
        )

        if module_config != None:
            module_list.extend(filter_deps_map(target, {
                module_config: "{}_{}".format(target, name)
            }))
        else:
            module_list.extend("{}_{}".format(target, name))

    return module_list

