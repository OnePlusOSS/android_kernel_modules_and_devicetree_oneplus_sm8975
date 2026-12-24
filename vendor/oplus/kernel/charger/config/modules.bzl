load("//build/kernel/kleaf:kernel.bzl", "ddk_headers")
load("//build/kernel/oplus:oplus_modules_dist.bzl", "ddk_copy_to_dist_dir")

load(":kleaf-scripts/module_register.bzl", "define_oplus_chg_modules")

def define_oplus_cfg_module():
    module_list = define_oplus_chg_modules(
        name = "oplus_cfg",
        out = "oplus_cfg.ko",
        srcs = native.glob([
            "config/**/*.h",
            "config/oplus_cfg.c"
        ]),
        includes = [
            "config"
        ],
        ko_deps = [],
        local_defines = [],
        conditional_defines = {
        },
        hdrs = [],
        module_config = "CONFIG_OPLUS_DYNAMIC_CONFIG"
    )

    ddk_headers(
        name = "oplus_cfg_headers",
        hdrs  = native.glob([
            "config/*.h"
        ]),
        includes = [
            "config",
        ]
    )

    return module_list
