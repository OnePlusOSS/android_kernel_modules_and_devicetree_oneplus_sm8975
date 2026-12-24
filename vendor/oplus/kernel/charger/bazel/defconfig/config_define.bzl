load(":defconfig/oplus_canoe_perf_config.bzl", "oplus_canoe_perf_config")
load(":defconfig/oplus_canoe_consolidate_config.bzl", "oplus_canoe_consolidate_config")
load(":defconfig/oplus_malabar_perf_config.bzl", "oplus_malabar_perf_config")
load(":defconfig/oplus_malabar_consolidate_config.bzl", "oplus_malabar_consolidate_config")
load(":defconfig/oplus_art_perf_config.bzl", "oplus_art_perf_config")
load(":defconfig/oplus_art_consolidate_config.bzl", "oplus_art_consolidate_config")

oplus_config = {
    "qcom": {
        "canoe": {
            "perf": oplus_canoe_perf_config,
            "consolidate": oplus_canoe_perf_config | oplus_canoe_consolidate_config
        },
        "malabar": {
            "perf": oplus_malabar_perf_config,
            "consolidate": oplus_malabar_perf_config | oplus_malabar_consolidate_config
        },
        "art": {
            "perf": oplus_art_perf_config,
            "consolidate": oplus_art_perf_config | oplus_art_consolidate_config
        },
        "art16k": {
            "perf": oplus_art_perf_config,
            "consolidate": oplus_art_perf_config | oplus_art_consolidate_config
        },
    },
}
