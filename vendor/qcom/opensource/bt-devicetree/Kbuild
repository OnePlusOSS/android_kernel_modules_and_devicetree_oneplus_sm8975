ifeq ($(CONFIG_ARCH_X1P42100), y)
dtbo-y += x1p42100-kiwi-bt.dtbo
endif

ifeq ($(CONFIG_ARCH_CANOE), y)
dtbo-y += canoe-peach-bt.dtbo
dtbo-y += canoe-wcn786x-bt.dtbo
dtbo-y += canoe-kiwi-bt.dtbo
dtbo-y += canoep-hdk-peach-bt.dtbo
dtbo-y += canoe-cdp-kiwi-no-l6k.dtbo
dtbo-y += canoe-cdp-peach-no-l6k.dtbo
dtbo-y += canoe-wcn786x-no-l6k.dtbo
endif

ifeq ($(CONFIG_ARCH_X1P42100), y)
dtbo-y += x1p42100-kiwi-bt.dtbo
dtbo-y += x1p42100-cologne-bt.dtbo
endif

ifeq ($(CONFIG_ARCH_PINEAPPLE),y)
dtbo-y += pineapple-kiwi-bt.dtbo
endif

ifeq ($(CONFIG_ARCH_SUN), y)
dtbo-y += sun-peach-bt.dtbo
dtbo-y += sun-kiwi-bt.dtbo
dtbo-y += sun-peach-bt-v8.dtbo
dtbo-y += sun-kiwi-bt-v8.dtbo
dtbo-y += sun-wcn786x-v8.dtbo
dtbo-y += sunp-hdk-peach-bt-v8.dtbo
endif

ifeq ($(CONFIG_ARCH_RAVELIN), y)
dtbo-y += ravelin-bt.dtbo
endif

ifeq ($(CONFIG_ARCH_TUNA),y)
dtbo-y += tuna-wcn7750-bt.dtbo
dtbo-y += tuna-wcn7750-no-L6K.dtbo
dtbo-y += tuna-kiwi-bt.dtbo
endif

ifeq ($(CONFIG_ARCH_KERA), y)
dtbo-y += kera-qca6750-bt.dtbo
dtbo-y += kera-wcn7750-bt.dtbo
dtbo-y += kera-wcn7760-bt-evk.dtbo
endif

ifeq ($(CONFIG_ARCH_KHAJE),y)
dtbo-y += khaje-bt.dtbo
endif

ifeq ($(CONFIG_ARCH_SCUBA),y)
dtbo-y += scuba-bt.dtbo
endif

ifeq ($(CONFIG_ARCH_PARROT), y)
dtbo-y += parrot-wcn3990-bt.dtbo
dtbo-y += parrot-wcn6750-bt.dtbo
endif

ifeq ($(CONFIG_ARCH_ALOR), y)
dtbo-y += alor-peach-bt.dtbo
dtbo-y += alor-wcn7750-bt.dtbo
dtbo-y += alor-mtp-wcn786x-bt.dtbo
endif

ifeq ($(CONFIG_ARCH_LAHAINA), y)
dtbo-y += yupik-wcn6750-bt.dtbo
dtbo-y += lahaina-qca6490-bt.dtbo
endif

ifeq ($(CONFIG_ARCH_X1E80100), y)
dtbo-y += x1e80100-kiwi-bt.dtbo
endif

ifeq ($(CONFIG_ARCH_CHORA), y)
dtbo-y += chora-wcn6450-bt.dtbo
dtbo-y += chora-wcn7750-bt.dtbo
dtbo-y += chora-wcn6450-Bonefish-bt.dtbo
dtbo-y += chora-wcn7750-Bonefish-bt.dtbo
dtbo-y += ravelin-bt.dtbo
endif

ifeq ($(CONFIG_ARCH_BOURTZI), y)
dtbo-y += bourtzi-wcn3990-bt.dtbo
dtbo-y += bourtzi-wcn6450-bt.dtbo
endif

ifeq ($(CONFIG_ARCH_MALABAR), y)
dtbo-y += malabar-bt.dtbo
endif

ifeq ($(CONFIG_ARCH_SERAPH),y)
dtbo-y += seraph-bt.dtbo
dtbo-y += seraph-qar-bt.dtbo
endif

ifeq ($(CONFIG_ARCH_ART), y)
dtbo-y += art-fig-bt.dtbo
dtbo-y += art-peach-bt.dtbo
dtbo-y += art-fig-bt-uart.dtbo
dtbo-y += arth-fig-bt.dtbo
dtbo-y += art-fig-pro-bt.dtbo
dtbo-y += artp-hdk-fig-bt.dtbo
endif

ifeq ($(CONFIG_ARCH_PIKACHU), y)
dtbo-y += pikachu-wcn786x-bt.dtbo
endif

ifeq ($(CONFIG_ARCH_PEBBLE), y)
dtbo-y += pebble-fig-bt.dtbo
dtbo-y += pebble-wcn7750-bt.dtbo
dtbo-y += pebble-kiwi-bt.dtbo
dtbo-y += pebble-peach-bt.dtbo
endif

ifeq ($(CONFIG_ARCH_COAST),y)
dtbo-y += coast-wcn7750-bt.dtbo
dtbo-y += coast-wcn6750-bt.dtbo
endif

always-y        := $(dtb-y) $(dtbo-y)
subdir-y        := $(dts-dirs)
clean-files     := *.dtb *.dtbo
