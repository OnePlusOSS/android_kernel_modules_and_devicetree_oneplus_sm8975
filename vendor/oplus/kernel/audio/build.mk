MY_LOCAL_PATH := $(call my-dir)

# This makefile is only for DLKM
ifneq ($(findstring vendor,$(MY_LOCAL_PATH)),)

#This makefile is only for soft links
ifneq ($(findstring audio-kernel,$(MY_LOCAL_PATH)),)

DLKM_DIR := $(TOP)/device/qcom/common/dlkm

OPLUS_AUDIO_SRC_FILES := \
	$(wildcard $(MY_LOCAL_PATH)/*) \
	$(wildcard $(MY_LOCAL_PATH)/*/*) \
	$(wildcard $(MY_LOCAL_PATH)/*/*/*) \
	$(wildcard $(MY_LOCAL_PATH)/*/*/*/*) \
	$(wildcard $(MY_LOCAL_PATH)/*/*/*/*/*)

# Only declare modules that are actually provided for this platform
# (prebuilt under device/qcom/$(TARGET_BOARD_PLATFORM)-kernel/vendor_dlkm,
# or built with corresponding CONFIG enabled). Optional codec/switch drivers
# that are not enabled for art must not be declared here: PRODUCT_16K_DEVELOPER_OPTION
# would otherwise force-packaging missing 16k .ko copies and fail the build.

# Build/Package only in case of supported target
########################### Audio extend driver  ###########################
#Add for audio extend dirver
include $(CLEAR_VARS)
LOCAL_SRC_FILES           := $(OPLUS_AUDIO_SRC_FILES)
LOCAL_MODULE              := oplus_audio_extend.ko
LOCAL_MODULE_KBUILD_NAME  := oplus/qcom/oplus_audio_extend.ko
LOCAL_MODULE_TAGS         := optional
LOCAL_MODULE_DEBUG_ENABLE := true
LOCAL_MODULE_PATH         := $(KERNEL_MODULES_OUT)
include $(DLKM_DIR)/Build_external_kernelmodule.mk
###########################################################

########################### TFA98xx CODEC  ######################
#add for tfa98xx bringup
include $(CLEAR_VARS)
LOCAL_SRC_FILES           := $(OPLUS_AUDIO_SRC_FILES)
LOCAL_MODULE              := oplus_audio_tfa98xx.ko
LOCAL_MODULE_KBUILD_NAME  := oplus/codecs/tfa98xx_v6.14.2/oplus_audio_tfa98xx.ko
LOCAL_MODULE_TAGS         := optional
LOCAL_MODULE_DEBUG_ENABLE := true
LOCAL_MODULE_PATH         := $(KERNEL_MODULES_OUT)
include $(DLKM_DIR)/Build_external_kernelmodule.mk
###########################################################

################# usbc_switch-symvers ##############
#ifdef OPLUS_ARCH_EXTENDS
include $(CLEAR_VARS)
LOCAL_SRC_FILES           := $(wildcard $(MY_LOCAL_PATH)/codecs/usbc_switch/*.c)
LOCAL_MODULE              := oplus-usbc_switch-symvers
LOCAL_MODULE_STEM         := Module.symvers
LOCAL_MODULE_KBUILD_NAME  := Module.symvers
LOCAL_MODULE_PATH         := $(KERNEL_MODULES_OUT)
include $(DLKM_DIR)/Build_external_kernelmodule.mk
#endif /* OPLUS_ARCH_EXTENDS */
###########################################################

########################### AUDIO DAEMON KERNEL  ###########################
#add for audio daemon kernel on QCOM platform
include $(CLEAR_VARS)
LOCAL_SRC_FILES           := $(OPLUS_AUDIO_SRC_FILES)
LOCAL_MODULE              := oplus_audio_daemon.ko
LOCAL_MODULE_KBUILD_NAME  := oplus/oplus_audio_daemon/oplus_audio_daemon.ko
LOCAL_MODULE_TAGS         := optional
LOCAL_MODULE_DEBUG_ENABLE := true
LOCAL_MODULE_PATH         := $(KERNEL_MODULES_OUT)
include $(DLKM_DIR)/Build_external_kernelmodule.mk
###########################################################

########################### AUDIO NETLINK KERNEL  ###########################
#add for audio netlink kernel communication
include $(CLEAR_VARS)
LOCAL_SRC_FILES           := $(OPLUS_AUDIO_SRC_FILES)
LOCAL_MODULE              := oplus_audio_netlink.ko
LOCAL_MODULE_KBUILD_NAME  := oplus/oplus_audio_netlink/oplus_audio_netlink.ko
LOCAL_MODULE_TAGS         := optional
LOCAL_MODULE_DEBUG_ENABLE := true
LOCAL_MODULE_PATH         := $(KERNEL_MODULES_OUT)
include $(DLKM_DIR)/Build_external_kernelmodule.mk
###########################################################
endif # audio-kernel
endif # DLKM check
