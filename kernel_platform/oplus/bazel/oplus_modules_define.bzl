load("//build/kernel/kleaf:kernel.bzl", "ddk_module")
load(":oplus_modules_variant.bzl",
    "LINUX_KERNEL_VERSION",
    "OPLUS_FEATURES",
    "bazel_support_target",
    "bazel_support_variant",
)

bazel_support_platform = "qcom"
socrepo_support = True
bazel_wifionly = None

targets = [
    # keep sorted
    "art",
    "art16k",
]

variants = [
    # keep sorted
    "perf",
    "consolidate",
]

def get_all_variants():
    return [(t, v) for t in targets for v in variants]

def oplus_ddk_get_target():
    return bazel_support_target[0]

def oplus_ddk_get_variant():
    return bazel_support_variant[0]

def oplus_ddk_get_kernel_version():
    return LINUX_KERNEL_VERSION

"""
Convert environment variables prefixed with OPLUS_FEATURE_ into a dictionary
"""
def oplus_ddk_get_oplus_features():
    oplus_feature_list = {}
    for o in OPLUS_FEATURES.strip().split(' '):
        lst = o.split('=')
        if len(lst) != 2:
            # print('Error: environment variable [%s]' % o)
            continue
        oplus_feature_list[lst[0]] = lst[1]

    return oplus_feature_list


"""
Convert environment variables prefixed with OPLUS_FEATURE_ into a dictionary
"""
def get_oplus_features_as_list():
    oplus_features = []
    for o in OPLUS_FEATURES.strip().split(' '):
        lst = o.split('=')
        if len(lst) != 2:
            # print('Error: environment variable [%s]' % o)
            continue
        oplus_features.append(o)

    return oplus_features


def define_oplus_ddk_module(
    name,
    srcs = None,
    header_deps = [],
    ko_deps = [],
    hdrs = None,
    includes = None,
    conditional_srcs = None,
    conditional_defines = None,
    linux_includes = None,
    out = None,
    local_defines = None,
    kconfig = None,
    defconfig = None,
    copts = None,
    conditional_build = None,
    config = None,
    target = None,
    variant = None,
    **kwargs):

    # If target and variant are provided, use them directly; otherwise iterate over all variants
    should_format = (target == None or variant == None)
    if target != None and variant != None:
        # Use provided target and variant, no formatting for ko_deps, config, name
        target_variant_list = [(target, variant)]
    else:
        # Use all variants, will format ko_deps, config, name
        target_variant_list = get_all_variants()

    for target, variant in target_variant_list:
        # Set default srcs if not provided
        # Default to glob all .c and .h files, excluding hidden files
        if srcs == None:
            srcs = native.glob(
                [
                    "**/*.c",
                    "**/*.h",
                ],
                exclude = [
                    ".*",
                    ".*/**",
                ],
            )

        # Set default output name if not provided
        if out == None:
            out = name + ".ko"

        # Initialize local_defines if needed
        if local_defines == None:
            local_defines = []

        # Merge platform-specific defines from conditional_defines into local_defines
        if conditional_defines:
            platform_defines = conditional_defines.get(bazel_support_platform)
            if platform_defines:
                local_defines = local_defines + platform_defines

        # Format ko_deps, config, name only if target and variant were not provided
        if should_format:
            # Format ko_deps to include target_variant prefix
            formatted_ko_deps = []
            for dep in ko_deps:
                if dep.startswith(":"):
                    # ":name" -> ":{target}_{variant}_name"
                    dep_name = dep[1:]
                    formatted_ko_deps.append(":{}_{}_{}".format(target, variant, dep_name))
                elif dep.startswith("//vendor/oplus/"):
                    # "//vendor/oplus/xxxx:name" -> "//vendor/oplus/xxxx:{target}_{variant}_name"
                    package, dep_name = dep.rsplit(":", 1)
                    formatted_ko_deps.append("{}:{}_{}_{}".format(package, target, variant, dep_name))
                elif dep.startswith("//soc-repo:"):
                    # "//soc-repo:canoe_perf/drivers/..." -> "//soc-repo:{target}_{variant}/drivers/..."
                    # Extract path part after target_variant prefix
                    package_part = dep[len("//soc-repo:"):]
                    parts = package_part.split("/", 1)
                    if len(parts) == 2:
                        # Replace existing target_variant with current one
                        formatted_ko_deps.append("//soc-repo:{}_{}/{}".format(target, variant, parts[1]))
                    else:
                        # Should not happen, but keep as is
                        formatted_ko_deps.append(dep)
                else:
                    # Other formats, keep as is
                    formatted_ko_deps.append(dep)

            # Format config parameter if present (for //soc-repo:target_variant_config format)
            formatted_config = config
            if config != None and config.startswith("//soc-repo:") and "_config" in config:
                # "//soc-repo:canoe_perf_config" -> "//soc-repo:{target}_{variant}_config"
                formatted_config = "//soc-repo:{}_{}_config".format(target, variant)

            # Format module name
            formatted_name = "{}_{}_{}".format(target, variant, name)
        else:
            # Use original values without formatting
            formatted_ko_deps = ko_deps
            formatted_config = config
            formatted_name = name

        deps_all_headers = ["//soc-repo:all_headers"]
        all_deps = deps_all_headers + header_deps + formatted_ko_deps

        ddk_module(
            name = formatted_name,
            srcs = srcs,
            out = out,
            local_defines = local_defines,
            copts = copts,
            includes = includes,
            conditional_srcs = conditional_srcs,
            linux_includes = linux_includes,
            hdrs = hdrs,
            deps = all_deps,
            kernel_build = "//soc-repo:{}_{}_base_kernel".format(target, variant),
            kconfig = kconfig,
            defconfig = defconfig,
            config = formatted_config,
            visibility = ["//visibility:public"],
            **kwargs
        )
