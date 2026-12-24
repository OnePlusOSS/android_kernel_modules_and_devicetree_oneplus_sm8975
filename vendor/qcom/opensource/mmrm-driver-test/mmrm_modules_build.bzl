load("//build/kernel/kleaf:kernel.bzl", "ddk_module", "kernel_module_group")
load("@rules_pkg//pkg:install.bzl", "pkg_install")
load("@rules_pkg//pkg:mappings.bzl", "pkg_files", "strip_prefix")

def _register_module_to_map(module_map, name, path, config_option, srcs, deps):
    module = struct(
        name = name,
        path = path,
        srcs = srcs,
        config_option = config_option,
        deps = deps,
    )
    module_map[name] = module

def _get_kernel_build_options(modules, config_options):
    all_options = {option: True for option in config_options}
    all_options = all_options | {
        module.config_option: True
        for module in modules
        if module and module.config_option
    }
    return all_options

def _get_kernel_build_module_srcs(module, options, formatter):
    srcs = module.srcs
    module_path = "{}/".format(module.path) if module.path else ""
    globbed_srcs = native.glob([
        "{}{}".format(module_path, formatter(src)) for src in srcs
    ])
    return globbed_srcs

def mmrm_test_driver_modules_entry(hdrs = []):
    module_map = {}
    def register(name, path = None, config_option = None, srcs = [], deps = []):
        _register_module_to_map(
            module_map,
            name,
            path,
            config_option,
            srcs,
            deps,
        )
    return struct(
        register = register,
        get = module_map.get,
        hdrs = hdrs,
        module_map = module_map,
    )

def define_target_variant_modules(target, variant, registry, modules, config_options = []):
    kernel_build = "{}_{}".format(target, variant)

    deps = select({
        "//build/qcom_build_extensions:qtisocrepo_true": [
            "//soc-repo:all_headers",
            "//soc-repo:{}/drivers/clk/qcom/clk-qcom".format(kernel_build),
        ],
        "//build/qcom_build_extensions:qtisocrepo_false": [
            "//msm-kernel:all_headers",
        ],
    })

    kernel_build_label = select({
        "//build/qcom_build_extensions:qtisocrepo_true": "//soc-repo:{}_base_kernel".format(kernel_build),
        "//build/qcom_build_extensions:qtisocrepo_false": "//msm-kernel:{}".format(kernel_build),
    })

    # Resolve module structs from names passed in `modules`
    modules = [registry.get(module_name) for module_name in modules]

    # Merge Kconfig-like options from config_options + modules' own config_option
    options = _get_kernel_build_options(modules, config_options)

    # Allow simple token substitution in src globs: %b -> kernel_build, %t -> target
    formatter = lambda s: s.replace("%b", kernel_build).replace("%t", target)

    all_module_rules = []

    # Core MMRM provider built via its own DDK package
    mmrm_core_label = "//vendor/qcom/opensource/mmrm-driver:{}_{}".format(kernel_build, "msm-mmrm")

    for module in modules:
        if not module:
            continue

        rule_name = "{}_{}".format(kernel_build, module.name)
        module_srcs = _get_kernel_build_module_srcs(module, options, formatter)
        if not module_srcs:
            continue

        base_deps = deps + registry.hdrs
        extra_deps = []

        if module.name == "mmrm_test_module":
            # Depend on the in-package core mmrm provider
            extra_deps.append(mmrm_core_label)

            # Add in-kernel providers so DDK can pick their Module.symvers automatically
            extra_deps += select({
                "//build/qcom_build_extensions:qtisocrepo_true": [
                    "//soc-repo:{kb}/drivers/soc/qcom/socinfo".format(kb = kernel_build),
                    "//soc-repo:{kb}/drivers/soc/qcom/crm-v2".format(kb = kernel_build),
                ],
                "//build/qcom_build_extensions:qtisocrepo_false": [
			# Access goes via all_headers only.
                ],
            })

        ddk_module(
            name = rule_name,
            srcs = module_srcs,
            out = "{}.ko".format(module.name),
            deps = base_deps + module.deps + extra_deps,
            local_defines = options.keys(),
            kernel_build = kernel_build_label,
            generate_btf = True,
            visibility = ["//visibility:public"],
        )
        all_module_rules.append(rule_name)

    kernel_module_group(
        name = "{}_mmrm_test_driver".format(kernel_build),
        srcs = all_module_rules,
    )

    pkg_files(
        name = kernel_build + "_mmrm_test_driver_files",
        srcs = ["{}_mmrm_test_driver".format(kernel_build)],
        strip_prefix = strip_prefix.files_only(),
        visibility = ["//visibility:private"],
    )

    pkg_install(
        name = "{}_mmrm_test_driver_dist".format(kernel_build),
        srcs = ["{}_mmrm_test_driver_files".format(kernel_build)],
        destdir = "out/target/product/{}/dlkm/lib/modules/".format(target),
    )
