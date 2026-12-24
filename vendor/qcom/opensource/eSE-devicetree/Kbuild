ifeq ($(CONFIG_ARCH_SUN),y)
dtbo-y += sun-ese-mtp.dtbo
dtbo-y += sun-ese-rcm-v8.dtbo
dtbo-y += sun-ese-rcm.dtbo
dtbo-y += sun-ese-mtp-kiwi-v8.dtbo
dtbo-y += sun-ese-cdp-kiwi-v8.dtbo
dtbo-y += sun-ese-atp.dtbo
dtbo-y += sun-ese-qrd-sku1.dtbo
dtbo-y += sun-ese-qrd-sku1-v8.dtbo
dtbo-y += sun-ese-qrd-sku2-v8.dtbo
dtbo-y += sun-ese-cdp.dtbo
dtbo-y += sun-ese-qrd.dtbo
dtbo-y += sun-v2-ese-mtp.dtbo
dtbo-y += sun-v2-ese-cdp.dtbo
dtbo-y += sun-v2-ese-qrd.dtbo
endif

ifeq ($(CONFIG_ARCH_ALOR),y)
dtbo-y += alor-ese.dtbo
endif

ifeq ($(CONFIG_ARCH_CANOE),y)
dtbo-y += canoe-ese.dtbo
endif

ifeq ($(CONFIG_ARCH_VIENNA),y)
dtbo-y += vienna-ese.dtbo
endif

ifeq ($(CONFIG_ARCH_TUNA),y)
dtbo-y += tuna-ese.dtbo
endif

ifeq ($(CONFIG_ARCH_KERA),y)
dtbo-y += kera-ese.dtbo
endif

ifeq ($(CONFIG_ARCH_ART),y)
dtbo-y += art-ese.dtbo
dtbo-y += artl-ese.dtbo
dtbo-y += arth-ese.dtbo
endif

ifeq ($(CONFIG_ARCH_PEBBLE),y)
dtbo-y += pebble-ese.dtbo
endif

ifeq ($(CONFIG_ARCH_COAST),y)
dtbo-y += coast-ese.dtbo
endif

always-y	:= $(dtb-y) $(dtbo-y)
subdir-y	:= $(dts-dirs)
clean-files	:= *.dtb *.dtbo
