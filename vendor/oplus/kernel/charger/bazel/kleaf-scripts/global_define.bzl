load("//build/kernel/oplus:oplus_modules_define.bzl",
    "bazel_support_platform")
load(":kleaf-scripts/kconfig.bzl", "define_oplus_chg_kconfig")
load(":kleaf-scripts/defconfig.bzl", "define_oplus_chg_defconfig")
load(":kleaf-scripts/targets.bzl", "oplus_modules_get_all_variants")

def global_define():
    variants = oplus_modules_get_all_variants()
    for t, v in variants:
        define_oplus_chg_defconfig(
            name = "oplus_chg",
            target = "{}_{}".format(t, v)
        )
    define_oplus_chg_kconfig(name = "oplus_chg")
