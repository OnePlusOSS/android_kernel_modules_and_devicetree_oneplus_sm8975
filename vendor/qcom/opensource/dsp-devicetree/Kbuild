ifeq ($(CONFIG_ARCH_PINEAPPLE), y)
ifeq ($(CONFIG_ARCH_QTI_VM), y)
dtbo-y += pineapple/pineapple-dsp-trustedvm.dtbo
else
dtbo-y += pineapple/pineapple-dsp.dtbo
endif
endif

ifeq ($(CONFIG_ARCH_BLAIR), y)
dtbo-y += blair/blair-dsp.dtbo
endif

ifeq ($(CONFIG_ARCH_SUN), y)
ifeq ($(CONFIG_ARCH_QTI_VM), y)
dtbo-y += sun/sun-dsp-trustedvm.dtbo
else
dtbo-y += sun/sun-dsp.dtbo
endif
endif

ifeq ($(CONFIG_ARCH_TUNA), y)
dtbo-y += tuna/tuna-dsp.dtbo
endif

ifeq ($(CONFIG_ARCH_KERA), y)
dtbo-y += kera/kera-dsp.dtbo
endif

ifeq ($(CONFIG_ARCH_MONACO), y)
dtbo-y += monaco/monaco-dsp.dtbo
endif

ifeq ($(CONFIG_ARCH_PARROT), y)
dtbo-y += parrot/parrot-dsp.dtbo
endif

ifeq ($(CONFIG_ARCH_RAVELIN), y)
dtbo-y += ravelin/ravelin-dsp.dtbo
endif

ifeq ($(CONFIG_ARCH_CANOE), y)
ifeq ($(CONFIG_ARCH_QTI_VM), y)
dtbo-y += canoe/canoe-dsp-trustedvm.dtbo
else
dtbo-y += canoe/canoe-dsp.dtbo
dtbo-y += canoe/canoe-dsp_v2.dtbo
endif
endif

ifeq ($(CONFIG_ARCH_ART), y)
ifeq ($(CONFIG_ARCH_QTI_VM), y)
dtbo-y += art/art-dsp-trustedvm.dtbo
else
dtbo-y += art/art-dsp.dtbo
endif
endif

ifeq ($(CONFIG_ARCH_PEBBLE), y)
dtbo-y += pebble/pebble-dsp.dtbo
endif

ifeq ($(CONFIG_ARCH_ALOR), y)
dtbo-y += alor/alor-dsp.dtbo
endif

ifeq ($(CONFIG_ARCH_X1E80100), y)
dtbo-y += x1e80100/x1e80100-dsp.dtbo
endif

ifeq ($(CONFIG_ARCH_SERAPH), y)
#Compile opensource dt for seraph only if kernel 6.6+
ifeq ($(shell [ $(VERSION) -ge 6 ] && [ $(PATCHLEVEL) -ge 6 ] && echo true), true)
ifeq ($(CONFIG_ARCH_QTI_VM), y)
dtbo-y += seraph/seraph-dsp-trustedvm.dtbo
else
dtbo-y += seraph/seraph-dsp.dtbo
endif
endif
endif

ifeq ($(CONFIG_ARCH_VIENNA), y)
dtbo-y += vienna/vienna-dsp.dtbo
endif

always-y	:= $(dtb-y) $(dtbo-y)
subdir-y	:= $(dts-dirs)
clean-files	:= *.dtb *.dtbo
