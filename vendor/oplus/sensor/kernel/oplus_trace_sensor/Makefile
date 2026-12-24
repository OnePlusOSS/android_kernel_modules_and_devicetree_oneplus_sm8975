# SPDX-License-Identifier: GPL-2.0

# prebuilt kernel_links installs under kernel_device_modules-*/include/soc/oplus/system,
# but GKI builds often use srctree=common kernel (kernel-6.6) where that tree is empty.
oplus_trace_sensor_system_inc := -I$(srctree)/include/soc/oplus/system
oplus_trace_sensor_kdm_sys := $(firstword $(wildcard $(srctree)/../kernel_device_modules-*/include/soc/oplus/system))
ifneq ($(oplus_trace_sensor_kdm_sys),)
oplus_trace_sensor_system_inc += -I$(oplus_trace_sensor_kdm_sys)
endif

$(info "CONFIG_OPLUS_DEVICE_INFO_MTK_PLATFORM is $(CONFIG_OPLUS_DEVICE_INFO_MTK_PLATFORM)")

ifeq ($(CONFIG_OPLUS_DEVICE_INFO_MTK_PLATFORM),y)
    ccflags-y += -DCFG_OPLUS_ARCH_IS_MTK
    ccflags-y += -I$(srctree)/drivers/misc/mediatek/scp/include
    ccflags-y += $(oplus_trace_sensor_system_inc)
else ifeq ($(CONFIG_OPLUS_DEVICE_INFO_MTK_PLATFORM),m)
    ccflags-y += -DCFG_OPLUS_ARCH_IS_MTK
    ccflags-y += -I$(srctree)/drivers/misc/mediatek/scp/include
    ccflags-y += $(oplus_trace_sensor_system_inc)
else
    ccflags-y += -DCFG_OPLUS_ARCH_IS_QCOM
    ccflags-y += $(oplus_trace_sensor_system_inc)
endif

obj-$(CONFIG_OPLUS_FEATURE_TRACE_SENSOR) += oplus_trace_sensor.o

