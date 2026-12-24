#!/bin/bash
#
# Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
# SPDX-License-Identifier: BSD-3-Clause-Clear

# build_dtbo.sh build dtbo.img in Vendor Build environment
# Script assumes running after lunch w/Android build environment variables available
#

set -e

function build_base_dtbs ()
{
    DTBOS_DIST="//qcom/opensource/devicetree:${KERNEL_TARGET}_dtbos_dist"
    echo "  ${DTBOS_DIST}"

    cd "${ROOT_DIR}"
    [ ! -d "${ANDROID_KP_OUT_DIR}/dist" ] && mkdir -p "${ANDROID_KP_OUT_DIR}/dist"
    rm -rf "${ANDROID_KP_OUT_DIR}/dist/"*.dtb*

    tools/bazel "${BAZEL_OPTS[@]}" run "${DTBOS_DIST}" \
        -- --destdir "${ANDROID_KP_OUT_DIR}/dist"

    [ -e "${ANDROID_KERNEL_OUT}/kp-dtbs" ] && rm -rf "${ANDROID_KERNEL_OUT}/kp-dtbs"
    mkdir -p "${ANDROID_KERNEL_OUT}/kp-dtbs"
    cp "${ANDROID_KP_OUT_DIR}/dist/"*.dtb* "${ANDROID_KERNEL_OUT}/kp-dtbs"
}

function build_techpack_dtbs ()
{
    dtbs_path="vendor/qcom/opensource"
    mapfile -t VENDOR_TARGETS < <(
        tools/bazel "${BAZEL_OPTS[@]}" query \
          "attr(name, \"^${KERNEL_TARGET}_${KERNEL_VARIANT}_dtbos_dist\$\", //${dtbs_path}/...)" \
          2>/dev/null
    )

    if [ "${#VENDOR_TARGETS[@]}" -eq 0 ]; then
        echo "ERROR: no targets found matching ${KERNEL_TARGET}_${KERNEL_VARIANT}_dtbos_dist" >&2
        exit 1
    fi

    echo "  Found ${#VENDOR_TARGETS[@]} vendor targets:"
    printf '    %s\n' "${VENDOR_TARGETS[@]}"

    echo "  Building all vendor targets ..."
    tools/bazel "${BAZEL_OPTS[@]}" build "${BUILD_FLAGS[@]}" "${VENDOR_TARGETS[@]}"

    echo "  Installing vendor DTBOs ..."
    for target in "${VENDOR_TARGETS[@]}"; do
        pkg_path="${target#//}"
        pkg_path="${pkg_path%%:*}"
        dest="${ANDROID_DLKM_OBJ_OUT_DIR}/${pkg_path}"
        [ -e "${dest}" ] && rm -rf "${dest}"
        mkdir -p "${dest}"
        echo "    ${target} -> ${dest}"
        tools/bazel "${BAZEL_OPTS[@]}" run "${BUILD_FLAGS[@]}" "${target}" \
            -- --destdir "${dest}"
    done
}

function merge_techpack_dtb_to_base ()
{
    [ -d "${ANDROID_KERNEL_OUT}/dtbs" ] && rm -rf "${ANDROID_KERNEL_OUT}/dtbs"
    mkdir -p "${ANDROID_KERNEL_OUT}/dtbs"

    [ ! -d "${ANDROID_KP_OUT_DIR}/host" ] && mkdir -p "${ANDROID_KP_OUT_DIR}/host"
    if [ ! -e "${ANDROID_KP_OUT_DIR}/host/bin/dtc" ]; then
        dtc_target="//soc-repo:${KERNEL_TARGET}_${KERNEL_VARIANT}_dtc_dist"
        tools/bazel "${BAZEL_OPTS[@]}" run "${dtc_target}" \
            -- --destdir "${ANDROID_KP_OUT_DIR}/host"
    fi
    export PATH="${ANDROID_KP_OUT_DIR}/host/bin:${PATH}"

    "${SCRIPT_DIR}/merge_dtbs.sh" "${ANDROID_KERNEL_OUT}/kp-dtbs" \
        "${ANDROID_DLKM_OBJ_OUT_DIR}" "${ANDROID_KERNEL_OUT}/dtbs"
}

function sign_dtbo_image ()
{
    cd "${ANDROID_BUILD_TOP}"
    AVBTOOL="${ROOT_DIR}/../out/host/linux-x86/bin/avbtool"
    if [ ! -e "${AVBTOOL}" ]; then
        echo "Compiling avbtool"
        # Cleaning up kernel_platform tree for Android
        find "${ROOT_DIR}" \( -name Android.mk -o -name Android.bp \) \
            -a -not -path "${ROOT_DIR}/soc-repo/Android.bp" -delete

        m avbtool
    fi

    PARTITION_SIZE=$(_get_build_var_cached BOARD_DTBOIMG_PARTITION_SIZE)
    if [ -n "${ANDROID_PRODUCT_OUT}" ]; then
        TEMP_ANDROID_OUT_DIR=$(mktemp -d -p "${ANDROID_PRODUCT_OUT}")
    else
        TEMP_ANDROID_OUT_DIR=$(mktemp -d)
    fi

    cp -rf "${ANDROID_KERNEL_OUT}/dtbs/dtbo.img" "${TEMP_ANDROID_OUT_DIR}"
    chmod +w "${TEMP_ANDROID_OUT_DIR}/dtbo.img"

    BUILD_FINGERPRINT_FILE="${ANDROID_PRODUCT_OUT}/build_fingerprint-${TARGET_PRODUCT}.txt"
    if [ -f "${BUILD_FINGERPRINT_FILE}" ]; then
        BUILD_FINGERPRINT="$(cat "${BUILD_FINGERPRINT_FILE}")"
    else
        eval "$("${ANDROID_BUILD_TOP}/build/soong/soong_ui.bash" --dumpvars-mode \
            --vars="BUILD_ID PRODUCT_BRAND TARGET_DEVICE BUILD_VERSION_TAGS SOONG_OUT_DIR")"
        BUILD_NUMBER_FILE="${SOONG_OUT_DIR}"/build_number.txt
        if [ -f "${BUILD_NUMBER_FILE}" ]; then
            BUILD_NUMBER_FROM_FILE="$(cat "$BUILD_NUMBER_FILE")"
        else
            username="${BUILD_USERNAME:-$(whoami)}"
            BUILD_NUMBER_FROM_FILE="eng.${username:0:6}"
        fi
        BUILD_FINGERPRINT="${PRODUCT_BRAND}/${TARGET_PRODUCT}/${TARGET_DEVICE}:${PLATFORM_VERSION}/"
        BUILD_FINGERPRINT+="${BUILD_ID}/${BUILD_NUMBER_FROM_FILE}:"
        BUILD_FINGERPRINT+="${TARGET_BUILD_VARIANT}/${BUILD_VERSION_TAGS}"
    fi
    salt="$(echo -n "${BUILD_FINGERPRINT}" | sha256sum | cut -d' ' -f1)"

    "${AVBTOOL}" add_hash_footer --image "${TEMP_ANDROID_OUT_DIR}/dtbo.img" --partition_size \
        "${PARTITION_SIZE}" --partition_name dtbo --salt "${salt}" --prop \
        com.android.build.dtbo.fingerprint:"${BUILD_FINGERPRINT}"

    cp "${TEMP_ANDROID_OUT_DIR}/dtbo.img" "${ANDROID_PRODUCT_OUT}"
    rm -rf "${TEMP_ANDROID_OUT_DIR}"

    echo ""
    echo "dtbo image created at ${ANDROID_PRODUCT_OUT}/dtbo.img"
}

if [ -z "${TARGET_BOARD_PLATFORM}" ] || [ -z "${TARGET_BUILD_VARIANT}" ]; then
    echo "TARGET_BOARD_PLATFORM or TARGET_BUILD_VARIANT is not set. . Have you run lunch yet?" 1>&2
    exit 1
fi

source "${ANDROID_BUILD_TOP}/build/envsetup.sh"

SCRIPT_DIR=$(readlink -f "$(dirname "$0")")
ROOT_DIR="${SCRIPT_DIR%/build/kernel/android}"
OUT_ROOT="${ROOT_DIR}/out"

################################################################################
# Set bazel cache dir in output dir and set Build flags
if [ -n "$ANDROID_BUILD_TOP" ]; then
    BAZEL_CACHE_DIR="${ANDROID_BUILD_TOP}/out/kernel_platform"
else
    BAZEL_CACHE_DIR="${ROOT_DIR}/out"
fi
BAZEL_OPTS=(
    --output_root="${OUT_ROOT}"
    --output_user_root="${OUT_ROOT}/bazel-cache"
)

BUILD_FLAGS=(
    --//vendor/qcom/opensource/camera-kernel:project_name="${TARGET}"
)

################################################################################
# Determine requested kernel target and variant
if [ -z "${KERNEL_TARGET}" ]; then
    KERNEL_TARGET="${1:-${TARGET_BOARD_PLATFORM}}"
fi

if [ -z "${KERNEL_VARIANT}" ]; then
    KERNEL_VARIANT="${2}"
fi

case "${KERNEL_TARGET}" in
    taro)
        KERNEL_TARGET="waipio"
    ;;
    chora)
        KERNEL_TARGET="canoe"
    ;;
esac

ANDROID_KERNEL_OUT=${ANDROID_BUILD_TOP}/device/qcom/${KERNEL_TARGET}-kernel
################################################################################
# Create a build config used for this run of build_dtbo
# Temporary KP output directory so as to not accidentally touch a prebuilt KP output folder
if [ ! -e "${ROOT_DIR}/build.config" ] || [ ! -e "${ANDROID_KERNEL_OUT}/build.config" ] || \
  { [ -e "${ANDROID_KERNEL_OUT}/build.config" ] && \
    ! diff -q "${ANDROID_KERNEL_OUT}/build.config" "${ROOT_DIR}/build.config"; }; then
    if [ -n "${ANDROID_PRODUCT_OUT}" ]; then
        TEMP_KP_OUT_DIR=$(mktemp -d -p "${ANDROID_PRODUCT_OUT}")
    else
        TEMP_KP_OUT_DIR=$(mktemp -d)
    fi

    trap "rm -rf '${TEMP_KP_OUT_DIR}'" EXIT
    (
        cd "$ROOT_DIR"
        OUT_DIR="${TEMP_KP_OUT_DIR}" ./build/brunch "${KERNEL_TARGET}" \
            "${KERNEL_VARIANT}" < /dev/null
    )

    [ ! -d  "${ANDROID_KERNEL_OUT}" ] && mkdir -p "${ANDROID_KERNEL_OUT}"
    cp -rf "${ROOT_DIR}/build.config" "${ANDROID_KERNEL_OUT}"

    # Clean up temporary KP output directory
    rm -rf "${TEMP_KP_OUT_DIR}"
    trap - EXIT
fi

################################################################################
# If KERNEL_VARIANT is still unset at this point, grab it from the brunch output
if [ -z "$KERNEL_VARIANT" ]; then
    KERNEL_VARIANT=$(cd "$ROOT_DIR" && source build/_setup_env.sh && echo "$VARIANT")
fi

################################################################################
# Set the output path for base and vendor DTB/DTBO files
ANDROID_KP_OUT_DIR="${OUT_ROOT}/msm-kernel-${KERNEL_TARGET}-${KERNEL_VARIANT}"
ANDROID_DLKM_OBJ_OUT_DIR="${ANDROID_PRODUCT_OUT}/obj/DLKM_OBJ"

################################################################################
# Parse device.bazelrc for ddk_dts flag
DDK_DTS=false
if [[ -f "${ROOT_DIR}/soc-repo/device.bazelrc" ]] && \
    grep -q '^build --//build/kernel/kleaf:ddk_dts=true' "${ROOT_DIR}/soc-repo/device.bazelrc"; then
    DDK_DTS=true
fi

if [ "${DDK_DTS}" == "true" ]; then
    ################################################################################
    # Step 1: Build Base DTBs - qcom/opensource/devicetree
    ################################################################################
    echo "Step 1: building and installing individual base DTBOs ..."
    build_base_dtbs

    ################################################################################
    # Step 2: Build Techpack DTBs - vendor/qcom/opensource
    ################################################################################
    echo ""
    echo "=== Step 2: Building vendor/qcom/opensource DTBs ==="
    build_techpack_dtbs

    ################################################################################
    # Step 3: Merge vendor DTBOs into base DTBs via merge_dtbs.sh
    ################################################################################
    echo ""
    echo "=== Step 3: Merging via merge_dtbs.sh ==="
    echo "  base:     ${ANDROID_KERNEL_OUT}/kp-dtbs"
    echo "  techpack: ${ANDROID_DLKM_OBJ_OUT_DIR}"
    echo "  out:      ${ANDROID_KERNEL_OUT}/dtbs"
    merge_techpack_dtb_to_base

    ################################################################################
    # Step 4: DTBO AVB signature + padding to partition size via avbtool
    ################################################################################
    echo ""
    echo "=== Step 4: DTBO image signed via avbtool ==="
    echo "  avbtool:  ${ROOT_DIR}/../out/host/linux-x86/bin/avbtool"
    echo "  out:      ${ANDROID_PRODUCT_OUT}"
    sign_dtbo_image
else
    ################################################################################
    # Legacy
    ################################################################################
    # Prepare dtbo related files
    source "${ANDROID_BUILD_TOP}/kernel_platform/build/kernel/android/_setup_env.sh"

    cd "${ANDROID_BUILD_TOP}"
    RECOMPILE_KERNEL=1 RECOMPILE_ABL=0 RECOMPILE_MODULE=0 RECOMPILE_DTBO=1 \
        ./kernel_platform/build/android/prepare_vendor.sh < /dev/null

    # Building dtbo
    command "make dtboimage"
fi