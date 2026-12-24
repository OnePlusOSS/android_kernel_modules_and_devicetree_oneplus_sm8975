load("//build/kernel/oplus:oplus_modules_define.bzl", "define_oplus_ddk_module", "oplus_ddk_get_kernel_version", "oplus_ddk_get_target", "oplus_ddk_get_variant", "bazel_support_platform")
load("//build/kernel/oplus:oplus_modules_dist.bzl", "ddk_copy_to_dist_dir")
load(":game_opt/oplus_game_opt_local_modules.bzl", "define_oplus_game_opt_local_modules")
load(":thermal/oplus_thermal_local_modules.bzl", "define_oplus_thermal_local_modules")
load(":sched/oplus_sched_local_modules.bzl", "define_oplus_sched_local_modules")
load(":midas/oplus_midas_local_modules.bzl", "define_oplus_midas_local_modules")
load(":sched_ext/oplus_sched_ext_local_modules.bzl", "define_oplus_sched_ext_local_modules")

def oplus_cpu_build_modules_qcom():
    define_oplus_game_opt_local_modules()
    define_oplus_thermal_local_modules()
    define_oplus_sched_local_modules()
    define_oplus_midas_local_modules()
    define_oplus_sched_ext_local_modules()
    ddk_copy_to_dist_dir(
        name = "oplus_bsp_cpu",
        module_list = [
            "oplus_bsp_game_opt",
            "oplus_bsp_sched_assist",
            "horae_shell_temp",
            "oplus_bsp_midas",
            "oplus_bsp_sched_ext",
            "osml_monitor",
        ],
    )
