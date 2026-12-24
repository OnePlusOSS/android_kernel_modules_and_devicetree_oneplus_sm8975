# Build audio kernel driver

ifeq ($(call is-board-platform-in-list,art), true)
PRODUCT_PACKAGES += $(KERNEL_MODULES_OUT)/oplus_audio_extend.ko
PRODUCT_PACKAGES += $(KERNEL_MODULES_OUT)/oplus_audio_tfa98xx.ko
PRODUCT_PACKAGES += $(KERNEL_MODULES_OUT)/oplus_audio_daemon.ko
PRODUCT_PACKAGES += $(KERNEL_MODULES_OUT)/oplus_audio_netlink.ko
endif
