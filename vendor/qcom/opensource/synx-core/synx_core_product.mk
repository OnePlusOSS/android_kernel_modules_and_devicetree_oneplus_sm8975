CONFIG_SYNX_IMPL := false
ifeq ($(TARGET_KERNEL_DLKM_DISABLE),true)
	ifeq ($(TARGET_KERNEL_DLKM_SYNX_OVERRIDE),true)
		CONFIG_SYNX_IMPL := true
	endif
else
CONFIG_SYNX_IMPL := true
endif

ifeq ($(CONFIG_SYNX_IMPL), true)
ifneq ($(call is-board-platform-in-list2, art),true)
PRODUCT_PACKAGES += synx-impl.ko
PRODUCT_PACKAGES += ipclite.ko
PRODUCT_PACKAGES += ipclite_test.ko
endif
endif
