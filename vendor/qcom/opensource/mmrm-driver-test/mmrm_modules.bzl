load(":mmrm_modules_build.bzl", "mmrm_test_driver_modules_entry")

MMRM_DRV_PATH = ""

mmrm_test_driver_modules = mmrm_test_driver_modules_entry([":mmrm_test_driver_headers"])
module_entry = mmrm_test_driver_modules.register

#--------------- MM-DRIVERS MODULES ------------------

module_entry(
    name = "mmrm_test_module",
    path = MMRM_DRV_PATH,
    config_option = "CONFIG_MSM_MMRM",
    srcs = [
        "mmrm_test.c",
        "mmrm_test_internal.c",
    ],
)
