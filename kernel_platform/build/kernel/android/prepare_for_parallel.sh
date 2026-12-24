#!/bin/bash
#
# Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
# SPDX-License-Identifier: BSD-3-Clause-Clear
#
# prepare_for_parallel.sh

set -e

MYPATH=$(readlink -f "$0")
MYDIR=${MYPATH%/*}
ROOT_DIR=${MYDIR%build/kernel/android}
ROOT_DIR=${ROOT_DIR%/}

if [ -z "${ANDROID_BUILD_TOP}" ]; then
  echo "ANDROID_BUILD_TOP is not set. Have you run lunch yet?" 1>&2
  exit 1
fi

if [ -z "${TARGET_BOARD_PLATFORM}" ]; then
  echo "TARGET_BOARD_PLATFORM is not set. Have you run lunch yet?" 1>&2
  exit 1
fi

# Determine requested kernel target and variant
if [ -z "${KERNEL_TARGET}" ]; then
  KERNEL_TARGET=${1:-${TARGET_BOARD_PLATFORM}}
fi

if [ -z "${KERNEL_VARIANT}" ]; then
  KERNEL_VARIANT=${2}
fi

if [ -z "$KERNEL_VARIANT" ]; then
  KERNEL_VARIANT="consolidate"
fi

if [ -n "$ANDROID_BUILD_TOP" ]; then
  BAZEL_CACHE_DIR=${ANDROID_BUILD_TOP}/out/kernel_platform
else
  BAZEL_CACHE_DIR=${ROOT_DIR}/out
fi
BAZEL_OPTS=(
  "--output_user_root=${BAZEL_CACHE_DIR}/bazel-cache"
  "--output_root=${BAZEL_CACHE_DIR}"
)

if [ ! -f "${ROOT_DIR}/build/msm_kernel_extensions.bzl" ] \
      && [ -f "${ROOT_DIR}/soc-repo/kleaf-scripts/msm_kernel_extensions.bzl" ]; then
  ln -fs "../soc-repo/kleaf-scripts/msm_kernel_extensions.bzl" "${ROOT_DIR}/build/msm_kernel_extensions.bzl"
fi

if [ -L "${ROOT_DIR}/soc-repo/kleaf-scripts/techpack_modules.bzl" ]; then
  rm -f "${ROOT_DIR}/soc-repo/kleaf-scripts/techpack_modules.bzl"
fi

if [ -f "${ROOT_DIR}/prebuilts/${TARGET_BOARD_PLATFORM}/techpack_modules.bzl" ]; then
  ln -fs "${ROOT_DIR}/prebuilts/${TARGET_BOARD_PLATFORM}/techpack_modules.bzl" "${ROOT_DIR}/soc-repo/kleaf-scripts/techpack_modules.bzl"
elif [ -f "${ANDROID_BUILD_TOP}/device/qcom/${TARGET_BOARD_PLATFORM}/techpack_modules.bzl" ]; then
  ln -fs "${ANDROID_BUILD_TOP}/device/qcom/${TARGET_BOARD_PLATFORM}/techpack_modules.bzl" "${ROOT_DIR}/soc-repo/kleaf-scripts/techpack_modules.bzl"
fi

BAZEL_TARGETS=(
    "//common:gki_system_dlkm_modules_arm64"
    "//soc-repo:${KERNEL_TARGET}_${KERNEL_VARIANT}_extra_cmdline"
    "//soc-repo:${KERNEL_TARGET}_${KERNEL_VARIANT}_extra_bootconfig"
    "//soc-repo:${KERNEL_TARGET}_${KERNEL_VARIANT}_system_dlkm_blocklist"
    "//soc-repo:${KERNEL_TARGET}_${KERNEL_VARIANT}_merge_msm_uapi_headers"
    "//soc-repo:${KERNEL_TARGET}_${KERNEL_VARIANT}_vendor_dlkm_modules_list_generated"
)

# Check if this target supports 16k builds
LIST_16K_TARGETS="${ROOT_DIR}/build/kernel/16k_targets.txt"
if [ -f "$LIST_16K_TARGETS" ] && grep -Fxq -- "${KERNEL_TARGET}" "$LIST_16K_TARGETS"; then
  BAZEL_TARGETS+=(
    "//soc-repo:${KERNEL_TARGET}16k_${KERNEL_VARIANT}_extra_cmdline"
    "//soc-repo:${KERNEL_TARGET}16k_${KERNEL_VARIANT}_extra_bootconfig"
    "//soc-repo:${KERNEL_TARGET}16k_${KERNEL_VARIANT}_system_dlkm_blocklist"
    "//soc-repo:${KERNEL_TARGET}16k_${KERNEL_VARIANT}_merge_msm_uapi_headers"
    "//soc-repo:${KERNEL_TARGET}16k_${KERNEL_VARIANT}_vendor_dlkm_modules_list_generated"
  )
fi

# Cleaning up kernel_platform tree for Android
find kernel_platform \( -name Android.mk -o -name Android.bp \) -a -not -path kernel_platform/soc-repo/Android.bp -delete

mkdir -p "device/qcom/${KERNEL_TARGET}-kernel/vendor_dlkm/"
mkdir -p "device/qcom/${KERNEL_TARGET}-kernel/system_dlkm/"

pushd kernel_platform

tools/bazel "${BAZEL_OPTS[@]}" build "${BAZEL_TARGETS[@]}"

GKI_MODULES_LIST_PATH=$(tools/bazel "${BAZEL_OPTS[@]}" cquery "//common:gki_system_dlkm_modules_arm64" --output=files)

cp "soc-repo/modules-lists/modules.vendor_blocklist.msm.${KERNEL_TARGET}" "../device/qcom/${KERNEL_TARGET}-kernel/vendor_dlkm/modules.blocklist"
cp "soc-repo/modules-lists/modules.systemdlkm_blocklist.msm.${KERNEL_TARGET}" "../device/qcom/${KERNEL_TARGET}-kernel/vendor_dlkm/system_dlkm.modules.blocklist"

mkdir -p bazel-bin/soc-repo/kernel-uapi-headers
tar xf "bazel-bin/soc-repo/${KERNEL_TARGET}_${KERNEL_VARIANT}_kernel-uapi-headers.tar.gz" -C bazel-bin/soc-repo/kernel-uapi-headers
./build/android/export_headers.py bazel-bin/soc-repo/kernel-uapi-headers/usr/include ../bionic/libc/kernel/uapi "../device/qcom/${KERNEL_TARGET}-kernel/kernel-headers" arm64

cp "${GKI_MODULES_LIST_PATH}" "../device/qcom/${KERNEL_TARGET}-kernel/system_dlkm/modules.load"

grep -x -F -f "soc-repo/modules-lists/modules.list.msm.${KERNEL_TARGET}" "bazel-bin/soc-repo/modules.list.vendor_dlkm.${KERNEL_TARGET}_${KERNEL_VARIANT}" > "../device/qcom/${KERNEL_TARGET}-kernel/modules.load" || true
grep -x -v -F -f "../device/qcom/${KERNEL_TARGET}-kernel/modules.load" "bazel-bin/soc-repo/modules.list.vendor_dlkm.${KERNEL_TARGET}_${KERNEL_VARIANT}" > "../device/qcom/${KERNEL_TARGET}-kernel/vendor_dlkm/modules.load" || true

cp "bazel-bin/soc-repo/${KERNEL_TARGET}_${KERNEL_VARIANT}/system_dlkm.modules.blocklist" "../device/qcom/${KERNEL_TARGET}-kernel/vendor_dlkm/"
cp "bazel-bin/soc-repo/board_extra_cmdline_${KERNEL_TARGET}_${KERNEL_VARIANT}" "../device/qcom/${KERNEL_TARGET}-kernel/extra_cmdline"
cp "bazel-bin/soc-repo/board_extra_bootconfig_${KERNEL_TARGET}_${KERNEL_VARIANT}" "../device/qcom/${KERNEL_TARGET}-kernel/extra_bootconfig"

# Handle 16k targets if supported
if [ -f "$LIST_16K_TARGETS" ] && grep -Fxq -- "${KERNEL_TARGET}" "$LIST_16K_TARGETS"; then
  mkdir -p "../device/qcom/${KERNEL_TARGET}-kernel/16k/vendor_dlkm/"
  mkdir -p "../device/qcom/${KERNEL_TARGET}-kernel/16k/system_dlkm/flatten/lib/modules/"

  # 16k module lists are aliases to the base target's lists
  cp "soc-repo/modules-lists/modules.vendor_blocklist.msm.${KERNEL_TARGET}" \
    "../device/qcom/${KERNEL_TARGET}-kernel/16k/vendor_dlkm/modules.blocklist"
  cp "soc-repo/modules-lists/modules.systemdlkm_blocklist.msm.${KERNEL_TARGET}" \
    "../device/qcom/${KERNEL_TARGET}-kernel/16k/vendor_dlkm/system_dlkm.modules.blocklist"

  cp "${GKI_MODULES_LIST_PATH}" "../device/qcom/${KERNEL_TARGET}-kernel/16k/system_dlkm/flatten/lib/modules/modules.load"

  grep -x -F -f "soc-repo/modules-lists/modules.list.msm.${KERNEL_TARGET}" \
    "bazel-bin/soc-repo/modules.list.vendor_dlkm.${KERNEL_TARGET}16k_${KERNEL_VARIANT}" \
    > "../device/qcom/${KERNEL_TARGET}-kernel/16k/modules.load" || true

  vendor_dlkm_blocklist_kos_16k=$(mktemp)
  sed -n 's/^blocklist \(.*\)/\1.ko/p' \
    "../device/qcom/${KERNEL_TARGET}-kernel/16k/vendor_dlkm/modules.blocklist" \
    > "${vendor_dlkm_blocklist_kos_16k}"
  grep -x -v -F -f "../device/qcom/${KERNEL_TARGET}-kernel/16k/modules.load" \
    "bazel-bin/soc-repo/modules.list.vendor_dlkm.${KERNEL_TARGET}16k_${KERNEL_VARIANT}" \
    | grep -x -v -F -f "${vendor_dlkm_blocklist_kos_16k}" \
    > "../device/qcom/${KERNEL_TARGET}-kernel/16k/vendor_dlkm/modules.load" || true
  rm -f "${vendor_dlkm_blocklist_kos_16k}"

  cp "bazel-bin/soc-repo/${KERNEL_TARGET}16k_${KERNEL_VARIANT}/system_dlkm.modules.blocklist" \
    "../device/qcom/${KERNEL_TARGET}-kernel/16k/vendor_dlkm/"
  cp "bazel-bin/soc-repo/board_extra_cmdline_${KERNEL_TARGET}16k_${KERNEL_VARIANT}" \
    "../device/qcom/${KERNEL_TARGET}-kernel/16k/extra_cmdline"
  cp "bazel-bin/soc-repo/board_extra_bootconfig_${KERNEL_TARGET}16k_${KERNEL_VARIANT}" \
    "../device/qcom/${KERNEL_TARGET}-kernel/16k/extra_bootconfig"
fi

# Clean the workspace
rm -rf out
rm -rf bazel-*
rm -rf exports.txt

popd
