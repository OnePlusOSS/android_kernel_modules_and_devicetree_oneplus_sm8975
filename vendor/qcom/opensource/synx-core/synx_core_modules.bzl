load(":synx_core_module_build.bzl", "create_module_registry")

SYNX_IMPL_ROOT = "synx-core"

synx_core_modules = create_module_registry([
    ":synx_impl_headers",
    "//vendor/qcom/opensource/synx-kernel:synx_headers",
])
register_synx_core_module = synx_core_modules.register

register_synx_core_module(
    name = "synx-impl",
    path = "msm",
    srcs = [
        "synx/synx.c",
        "synx/synx_global.c",
        "synx/synx_util.c",
        "synx/synx_debugfs.c",
        "synx/synx_debugfs_util.c",
    ],
    deps = ["ipclite"],
)

register_synx_core_module(
    name = "ipclite",
    path = "msm/synx",
    srcs = [
        "ipclite.c",
    ],
)

register_synx_core_module(
    name = "ipclite_test",
    path = "msm/test",
    srcs = [
        "ipclite_test.c",
    ],
    deps = ["ipclite"],
)
