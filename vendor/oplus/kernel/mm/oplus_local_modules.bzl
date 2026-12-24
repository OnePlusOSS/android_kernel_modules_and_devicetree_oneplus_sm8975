load("//build/kernel/kleaf:kernel.bzl", "ddk_headers")
load("//build/kernel/oplus:oplus_modules_define.bzl", "define_oplus_ddk_module", "oplus_ddk_get_target", "oplus_ddk_get_variant", "bazel_support_platform")
load("//build/kernel/oplus:oplus_modules_dist.bzl", "ddk_copy_to_dist_dir")

def define_oplus_local_modules():
    target = oplus_ddk_get_target()
    variant  = oplus_ddk_get_variant()
    kernel_build_variant = "{}_{}".format(target, variant)

    if bazel_support_platform == "qcom" :
        zram_opt_ko_deps = ["//soc-repo:{}/drivers/block/zram/zram".format(kernel_build_variant),"//vendor/oplus/kernel/cpu:oplus_bsp_sched_assist",":oplus_bsp_mm_osvelte"]
        hybridswap_zram_ko_deps = [
            ":oplus_bsp_zstdn_o",
        ]

#    define_oplus_ddk_module(
#        name = "oplus_bsp_memleak_detect_simple",
#        srcs = native.glob([
#            "**/*.h",
#            "memleak_detect/slub_track_simple.c",
#            "memleak_detect/vmalloc_track_simple.c",
#        ]),
#        includes = ["."],
#        )
#
    define_oplus_ddk_module(
        name = "oplus_bsp_hybridswap_zram",
        srcs = native.glob([
            "**/*.h",
            "hybridswap_zram/backend_lz4.c",
            "hybridswap_zram/backend_zstd.c",
            "hybridswap_zram/backend_zstdn_o.c",
            "hybridswap_zram/zcomp.c",
            "hybridswap_zram/zram_drv.c",
            "hybridswap_zram/kcompressd/kcompressd.c",
            "hybridswap_zram/hybridswap/hybridmain.c",
            "hybridswap_zram/hybridswap/hybridswapd.c",
            "hybridswap_zram/hybridswap/hybridswap.c",
            "hybridswap_zram/hybridswap/display.c",
        ]),
        hdrs = native.glob(["**/*.h"]),
        ko_deps = hybridswap_zram_ko_deps,
        includes = ["."],
        local_defines = [
            "CONFIG_HYBRIDSWAP",
            "CONFIG_HYBRIDSWAP_SWAPD",
            "CONFIG_HYBRIDSWAP_CORE",
            "CONFIG_HYBRIDSWAP_OPLUS_ZRAM",
            "CONFIG_CRYPTO_ZSTDN_O",
            "CONFIG_KCOMPRESSD",
        ],
        conditional_defines = {
            "qcom":  ["CONFIG_QCOM_PANEL_EVENT_NOTIFIER"],
        },
    )

    define_oplus_ddk_module(
        name = "oplus_bsp_sigkill_diagnosis",
        srcs = native.glob([
            "sigkill_diagnosis/sigkill_diagnosis.c",
        ]),
        includes = ["."],
    )

    define_oplus_ddk_module(
        name = "oplus_bsp_zram_opt",
        srcs = native.glob([
            "**/*.h",
            "zram_opt/zram_opt.c",
        ]),
        includes = ["."],
        ko_deps = zram_opt_ko_deps,
        local_defines = ["CONFIG_DYNAMIC_TUNING_SWAPPINESS", "CONFIG_OPLUS_BALANCE_ANON_FILE_RECLAIM", "CONFIG_HYBRIDSWAP_SWAPD", "CONFIG_OPLUS_EXTRA_FREE_KBYTES"],
        conditional_defines = {
            "qcom":  [ "CONFIG_OPLUS_VENDOR_QCOM" ],
        },
        #copts = select({
        #    "//build/kernel/kleaf:kocov_is_true": ["-fprofile-arcs", "-ftest-coverage"],
        #    "//conditions:default": [],
        #}),
    )

    define_oplus_ddk_module(
        name = "oplus_bsp_proactive_compact",
        srcs = native.glob([
            "**/*.h",
            "proactive_compact/proactive_compact.c",
        ]),
        includes = ["."],
    )

    define_oplus_ddk_module(
        name = "oplus_bsp_kshrink_slabd",
        srcs = native.glob([
            "**/*.h",
            "async_reclaim_opt/kshrink_slabd/kshrink_slabd.c",
        ]),
        includes = ["."],
        #copts = select({
        #    "//build/kernel/kleaf:kocov_is_true": ["-fprofile-arcs", "-ftest-coverage"],
        #    "//conditions:default": [],
        #}),
    )

    define_oplus_ddk_module(
        name = "oplus_bsp_uxmem_opt",
        srcs = native.glob([
            "**/*.h",
            "uxmem_opt/uxmem_opt.c",
        ]),
        includes = ["."],
        local_defines = ["CONFIG_OPLUS_FEATURE_UXMEM_OPT"],
        ko_deps = [":oplus_bsp_mm_osvelte", "//vendor/oplus/kernel/cpu:oplus_bsp_sched_assist"],
        header_deps = [
            "//vendor/oplus/kernel/cpu:sched_assist_headers",
            "//vendor/oplus/kernel/cpu:sched_ext_headers",
        ],
    )

    define_oplus_ddk_module(
        name = "oplus_bsp_mglru_opt",
        srcs = native.glob([
            "**/*.h",
            "mglru_opt/mglru_opt.c",
        ]),
        includes = ["."],
        local_defines = ["CONFIG_OPLUS_FEATURE_MGLRU_OPT"],
        ko_deps = ["//vendor/oplus/kernel/mm:oplus_bsp_mm_osvelte"],
    )

    define_oplus_ddk_module(
        name = "oplus_bsp_dynamic_readahead",
        srcs = native.glob([
            "**/*.h",
            "dynamic_readahead/dynamic_readahead.c",
        ]),
        includes = ["."],
        local_defines = ["CONFIG_OPLUS_FEATURE_DYNAMIC_READAHEAD"],
        ko_deps = ["//vendor/oplus/kernel/cpu:oplus_bsp_sched_assist"],
    )

    define_oplus_ddk_module(
        name = "oplus_bsp_pcppages_opt",
        srcs = native.glob([
            "**/*.h",
            "async_reclaim_opt/pcppages_opt/pcppages_opt.c",
        ]),
        includes = ["."],
        #copts = select({
        #    "//build/kernel/kleaf:kocov_is_true": ["-fprofile-arcs", "-ftest-coverage"],
        #    "//conditions:default": [],
        #}),
    )

    define_oplus_ddk_module(
        name = "oplus_bsp_kswapd_opt",
        srcs = native.glob([
            "kswapd_opt/kswapd_opt.c",
        ]),
        includes = ["."],
        local_defines = ["CONFIG_OPLUS_FEATURE_KSWAPD_OPT"],
#       copts = select({
#           "//build/kernel/kleaf:kocov_is_true": ["-fprofile-arcs", "-ftest-coverage"],
#           "//conditions:default": [],
#       }),
    )

    define_oplus_ddk_module(
        name = "oplus_bsp_file_read_record",
        srcs = native.glob([
            "**/*.h",
            "file_read_record/file_read_record.c",
        ]),
        includes = ["."],
        ko_deps = [":oplus_bsp_mm_osvelte"],
    )


    define_oplus_ddk_module(
        name = "oplus_bsp_memleak_detect",
        srcs = native.glob([
            "**/*.h",
            "memleak_detect/slub_track.c",
            "memleak_detect/vmalloc_track.c",
            "memleak_detect/memleak_debug_stackdepot.c"
        ]),
        includes = ["."],
    )

    define_oplus_ddk_module(
        name = "oplus_bsp_mm_osvelte",
        srcs = native.glob([
            "mm_osvelte/common.h",
            "mm_osvelte/internal.h",
            "mm_osvelte/logger.h",
            "mm_osvelte/lowmem-dbg.h",
            "mm_osvelte/memstat.h",
            "mm_osvelte/mm-config.h",
            "mm_osvelte/mm-trace.h",
            "mm_osvelte/proc-memstat.h",
            "mm_osvelte/sys-memstat.h",
            "mm_osvelte/mm-hooks.h",
            "mm_osvelte/mm-utils.h",

            "mm_osvelte/common.c",
            "mm_osvelte/logger.c",
            "mm_osvelte/lowmem-dbg.c",
            "mm_osvelte/mm-config.c",
            "mm_osvelte/proc-memstat.c",
            "mm_osvelte/sys-dmabuf.c",
            "mm_osvelte/sys-memstat.c",
            "mm_osvelte/vsprintf-dup.c",
            "mm_osvelte/hooks.c",
            "mm_osvelte/mm-trace.c",
        ]),
        includes = ["."],
        conditional_defines = {
            "qcom":  [ "CONFIG_OPLUS_VENDOR_QCOM" ],
        },
        ko_deps = [
            "//vendor/oplus/kernel/cpu:oplus_bsp_sched_assist",
        ],
        local_defines = ["CONFIG_OPLUS_FEATURE_MM_BOOSTPOOL"],
    )

    define_oplus_ddk_module(
        name = "oplus_bsp_zstdn_o",
        srcs = native.glob([
            "**/*.h",
            "zstd_o/include/*.h",
            "zstd_o/common/*.h",
            "zstd_o/compress/*.h",
            "zstd_o/decompress/*.h",
            "zstd_o/crypto_zstd.c",
            "zstd_o/zstd_compress_module.c",
            "zstd_o/xxhash.c",
            "zstd_o/common/debug.c",
            "zstd_o/common/entropy_common.c",
            "zstd_o/common/error_private.c",
            "zstd_o/common/fse_decompress.c",
            "zstd_o/common/zstd_common.c",
            "zstd_o/compress/fse_compress.c",
            "zstd_o/compress/hist.c",
            "zstd_o/compress/huf_compress.c",
            "zstd_o/compress/zstd_compress.c",
            "zstd_o/compress/zstd_compress_literals.c",
            "zstd_o/compress/zstd_compress_sequences.c",
            "zstd_o/compress/zstd_compress_superblock.c",
            "zstd_o/compress/zstd_double_fast.c",
            "zstd_o/compress/zstd_fast.c",
            "zstd_o/compress/zstd_lazy.c",
            "zstd_o/compress/zstd_ldm.c",
            "zstd_o/compress/zstd_opt.c",
            "zstd_o/zstd_decompress_module.c",
            "zstd_o/decompress/huf_decompress.c",
            "zstd_o/decompress/zstd_ddict.c",
            "zstd_o/decompress/zstd_decompress.c",
            "zstd_o/decompress/zstd_decompress_block.c"
        ]),
        includes = ["."],
    )

    define_oplus_ddk_module(
        name = "oplus_bsp_mm_misc",
        srcs = native.glob([
            "mm_misc/mm_misc.c",
        ]),
        includes = ["."],
        local_defines = ["CONFIG_ALLOC_SLOWPATH_STAT"],
    )

    ddk_copy_to_dist_dir(
        name = "oplus_bsp_mm",
        module_list = [
#            "oplus_bsp_memleak_detect_simple",
            "oplus_bsp_sigkill_diagnosis",
            "oplus_bsp_zram_opt",
            "oplus_bsp_proactive_compact",
#            "oplus_bsp_hybridswap_zram",
            "oplus_bsp_file_read_record",
            "oplus_bsp_uxmem_opt",
            "oplus_bsp_dynamic_readahead",
            "oplus_bsp_kswapd_opt",
            "oplus_bsp_pcppages_opt",
            "oplus_bsp_kshrink_slabd",
            "oplus_bsp_memleak_detect",
#           "oplus_bsp_zstdn",
            "oplus_bsp_mm_osvelte",
            "oplus_bsp_zstdn_o",
            "oplus_bsp_mglru_opt",
            "oplus_bsp_mm_misc",
        ],
    )
