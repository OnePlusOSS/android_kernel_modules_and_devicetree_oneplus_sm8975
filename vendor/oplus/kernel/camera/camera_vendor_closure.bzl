load("//build/kernel/kleaf:kernel.bzl", "kernel_module_group")
load("//vendor/qcom/opensource/camera-kernel:target_variants.bzl", "get_all_variants")

def _camera_vendor_closure_srcs(tv, target):
    """Return kernel_module/ddk_module targets that must be installed alongside camera.ko.

    Keep this aligned with `//vendor/qcom/opensource/camera-kernel:camera_modules.bzl`
    optional dependency blocks.
    """

    srcs = [
        "//vendor/qcom/opensource/camera-kernel:{}_camera".format(tv),
    ]

    if target in [
        "pineapple",
        "sun",
        "canoe",
        "alor-le",
        "art",
        "art16k",
    ]:
        srcs.extend([
            "//vendor/qcom/opensource/synx-kernel:{}_modules".format(tv),
            "//vendor/qcom/opensource/mm-drivers/hw_fence:{}_msm_hw_fence".format(tv),
            "//vendor/qcom/opensource/securemsm-kernel:{}_smcinvoke_dlkm".format(tv),
            "//vendor/qcom/opensource/securemsm-kernel:{}_smmu_proxy_dlkm".format(tv),
            "//vendor/qcom/opensource/mmrm-driver:{}_mmrm_driver".format(tv),
        ])

    if target == "art" or target == "art16k":
        srcs.append("//vendor/qcom/opensource/synx-core:{}_modules".format(tv))

    return srcs

def define_camera_vendor_closure_modules():
    for (target, variant) in get_all_variants():
        tv = "{}_{}".format(target, variant)
        kernel_module_group(
            name = "{}_camera_vendor_closure".format(tv),
            srcs = _camera_vendor_closure_srcs(tv, target),
            visibility = ["//visibility:public"],
        )
