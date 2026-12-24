TARGET_MMRM_TEST_ENABLE := false
ifeq ($(TARGET_KERNEL_DLKM_DISABLE),true)
	ifeq ($(TARGET_KERNEL_DLKM_MMRM_OVERRIDE),true)
		TARGET_MMRM_TEST_ENABLE := true
	endif
else
TARGET_MMRM_TEST_ENABLE := true
endif

TARGET_MMRM_TEST_ENABLE := false
ifeq ($(TARGET_MMRM_TEST_ENABLE),true)
# Set LOCAL_PATH first and avoid $(shell)
LOCAL_PATH := $(call my-dir)
MMRM_BLD_DIR := $(abspath $(LOCAL_PATH))

# Build mmrm_test_module.ko
###########################################################
# This is set once per LOCAL_PATH, not per (kernel) module
KBUILD_OPTIONS := MMRM_ROOT=$(MMRM_BLD_DIR)
KBUILD_OPTIONS += BOARD_PLATFORM=$(TARGET_BOARD_PLATFORM)
###########################################################

DLKM_DIR   := device/qcom/common/dlkm

LOCAL_MODULE_DDK_BUILD    := true
LOCAL_MODULE_KO_DIRS      := mmrm_test_module.ko

include $(CLEAR_VARS)
# For incremental compilation
ENABLE_DDK_BUILD          := true
LOCAL_SRC_FILES           := $(wildcard $(LOCAL_PATH)/**/*) $(wildcard $(LOCAL_PATH)/*)
LOCAL_MODULE              := mmrm-test-module-symvers
LOCAL_MODULE_STEM         := Module.symvers
LOCAL_MODULE_KBUILD_NAME  := Module.symvers
LOCAL_MODULE_PATH         := $(KERNEL_MODULES_OUT)
# Include kp_module.ko in the /vendor/lib/modules (vendor.img)
# BOARD_VENDOR_KERNEL_MODULES += $(LOCAL_MODULE_PATH)/$(LOCAL_MODULE)
include $(DLKM_DIR)/Build_external_kernelmodule.mk

include $(CLEAR_VARS)
# For incremental compilation
ENABLE_DDK_BUILD          := true
LOCAL_SRC_FILES           := $(wildcard $(LOCAL_PATH)/**/*) $(wildcard $(LOCAL_PATH)/*)
LOCAL_MODULE              := mmrm_test_module.ko
LOCAL_MODULE_KBUILD_NAME  := mmrm_test_module.ko
LOCAL_MODULE_TAGS         := optional
LOCAL_MODULE_DEBUG_ENABLE := true
LOCAL_MODULE_PATH         := $(KERNEL_MODULES_OUT)
# Include kp_module.ko in the /vendor/lib/modules (vendor.img)
# BOARD_VENDOR_KERNEL_MODULES += $(LOCAL_MODULE_PATH)/$(LOCAL_MODULE)
include $(DLKM_DIR)/Build_external_kernelmodule.mk

endif
