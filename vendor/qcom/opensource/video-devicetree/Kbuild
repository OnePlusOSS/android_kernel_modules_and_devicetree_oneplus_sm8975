ifneq ($(CONFIG_QLI_VIDEO_DEVICETREE), y)

ifeq ($(CONFIG_ARCH_WAIPIO), y)
dtbo-y += waipio-vidc.dtbo
endif

ifeq ($(CONFIG_ARCH_X1E80100), y)
dtbo-y += x1e80100-vidc.dtbo
endif

ifeq ($(CONFIG_ARCH_KALAMA), y)
dtbo-y += kalama-vidc.dtbo
dtbo-y += kalama-vidc-v2.dtbo
endif

ifeq ($(CONFIG_ARCH_PINEAPPLE), y)
dtbo-y += pineapple-vidc.dtbo
dtbo-y += pineapple-vidc-v2.dtbo
endif

ifeq ($(CONFIG_ARCH_SUN), y)
dtbo-y += sun-vidc.dtbo
dtbo-y += sun-vidc-v2.dtbo
endif

ifeq ($(CONFIG_ARCH_TUNA), y)
dtbo-y += tuna-vidc.dtbo
endif

ifeq ($(CONFIG_ARCH_KERA), y)
dtbo-y += kera-vidc.dtbo
endif

ifeq ($(CONFIG_ARCH_CHORA), y)
dtbo-y += chora-vidc.dtbo
endif

ifeq ($(CONFIG_ARCH_COAST), y)
dtbo-y += coast-vidc.dtbo
endif

ifeq ($(CONFIG_ARCH_NIOBE), y)
dtbo-y += niobe-vidc.dtbo
endif

ifeq ($(CONFIG_ARCH_CANOE), y)
dtbo-y += canoe-vidc.dtbo
dtbo-y += canoe-vidc-v2.dtbo
dtbo-y += canoe-vidc-v3.dtbo
endif

ifeq ($(CONFIG_ARCH_ALOR), y)
dtbo-y += alor-vidc.dtbo
endif

ifeq ($(CONFIG_ARCH_SERAPH), y)
	COMPILE_OSS_DTS := false
	ifeq ($(shell [[ $(VERSION) -ge 6 && $(PATCHLEVEL) -ge 6 ]] && echo true), true)
	COMPILE_OSS_DTS := true
	endif

	ifeq ($(COMPILE_OSS_DTS), true)
		dtbo-y += seraph-vidc-v2.dtbo
	else
		dtbo-y += seraph-vidc.dtbo
	endif
endif

ifeq ($(CONFIG_ARCH_PIKACHU), y)
dtbo-y += pikachu-vidc.dtbo
endif

ifeq ($(CONFIG_ARCH_ART), y)
dtbo-y += art-vidc.dtbo
dtbo-y += art-vidc-v2.dtbo
dtbo-y += artlh-vidc.dtbo
endif

ifeq ($(CONFIG_ARCH_RAVELIN), y)
dtbo-y += ravelin-vidc.dtbo
endif

ifeq (y, $(filter y, $(CONFIG_ARCH_QTI_VM) $(CONFIG_QTI_QUIN_GVM)))
dtbo-y += sa8797p-vidc-vm-la-sdp8.dtbo
dtbo-y += sa8797p-vidc-vm-la-gunyah.dtbo
endif

ifeq ($(CONFIG_ARCH_BOURTZI), y)
dtbo-y += bourtzi-vidc.dtbo
endif

ifeq ($(CONFIG_ARCH_SHIKRA), y)
dtbo-y += shikra-vidc.dtbo
endif

ifeq ($(CONFIG_ARCH_PEBBLE), y)
dtbo-y += pebble-vidc.dtbo
endif

always-y    := $(dtb-y) $(dtbo-y)
subdir-y    := $(dts-dirs)
clean-files    := *.dtb *.dtbo
endif
