# Build audio kernel driver

ifeq ($(call is-board-platform-in-list,art), true)
AUDIO_KERNEL_MODULES += $(KERNEL_MODULES_OUT)/oplus_audio_extend.ko
AUDIO_KERNEL_MODULES += $(KERNEL_MODULES_OUT)/oplus_audio_tfa98xx.ko
AUDIO_KERNEL_MODULES += $(KERNEL_MODULES_OUT)/oplus_audio_daemon.ko
AUDIO_KERNEL_MODULES += $(KERNEL_MODULES_OUT)/oplus_audio_netlink.ko
endif
