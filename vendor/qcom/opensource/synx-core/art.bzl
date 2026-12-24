load(":synx_core_modules.bzl", "synx_core_modules")
load(":synx_core_module_build.bzl", "define_consolidate_perf_modules")

def define_art(target):
    define_consolidate_perf_modules(
        target = target,
        registry = synx_core_modules,
        modules = [
            "synx-impl",
            "ipclite",
            "ipclite_test",
        ],
        config_options = [
            "CONFIG_SYNX_IMPL",
            "CONFIG_EXTENSIBLE_GLCOREDATA",
        ],
    )
