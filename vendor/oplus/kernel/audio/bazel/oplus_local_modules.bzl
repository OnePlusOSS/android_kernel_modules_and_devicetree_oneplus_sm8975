load("//build/kernel/kleaf:kernel.bzl", "ddk_headers")
load("//build/kernel/oplus:oplus_modules_define.bzl",
    "define_oplus_ddk_module",
    "bazel_support_platform",
    "oplus_ddk_get_kernel_version",
    "oplus_ddk_get_target",
    "oplus_ddk_get_variant",
)
load("//vendor/oplus/kernel/charger/bazel:kleaf-scripts/defconfig.bzl", "oplus_modules_get_config")

def define_oplus_local_modules():
    kernel_version = oplus_ddk_get_kernel_version()

    tfa98xx_ko_deps = [
    ]
    tfa98xx_header_deps = [
    ]

    define_oplus_ddk_module(
        name = "snd-soc-tfa98xx",
        srcs = native.glob([
            "**/*.h",
            "tfa98xx_v6.14.2/src/tfa98xx.c",
            "tfa98xx_v6.14.2/src/tfa_container.c",
            "tfa98xx_v6.14.2/src/tfa_dsp.c",
            "tfa98xx_v6.14.2/src/tfa_init.c",
            "tfa98xx_v6.14.2/src/oplus_tfa98xx_feedback.c",
        ]),
        includes = [
            ".",
            "tfa98xx_v6.14.2/inc",
        ],
        local_defines = [
            "CONFIG_OPLUS_FEATURE_MM_FEEDBACK",
            "OPLUS_ARCH_EXTENDS",
            "TFA98XX_GIT_VERSIONS=v6",
            "OPLUS_FEATURE_SPEAKER_MUTE"
        ],
        copts = [
            "-Werror",
        ],
        ko_deps = tfa98xx_ko_deps,
        header_deps = tfa98xx_header_deps,
    )



    define_oplus_ddk_module(
        name = "oplus_audio_netlink",
        srcs = native.glob([
            "**/*.h",
            "oplus_audio_netlink/oplus_audio_netlink_kernel.c"
        ]),
        includes = [
            ".",
            "oplus_audio_netlink/oplus_audio_netlink_kernel.h",
        ],
    )

    define_oplus_ddk_module(
        name = "snd-speaker_manager",
        srcs = native.glob([
            "**/*.h",
        ]),
        includes = ["."],
    )



    _snd_soc_typec_tcpc_ko_deps = []
    _snd_soc_typec_tcpc_header_deps = []




