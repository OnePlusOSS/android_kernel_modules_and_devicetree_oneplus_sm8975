# Include dev_optional.mk if present (optional for dev branch)
-include $(CAMERA_DEVICETREE_ROOT)/config/dev_optional.mk

ENABLE_CAMERA_CPP_OVERLAY_DEV ?= false

dtbo-$(CONFIG_ARCH_ART)   += art-camera.dtbo \
	art-camera-v2.dtbo \
	pebble-camera.dtbo \
#	artl-camera.dtbo \
#	arth-camera.dtbo \

#dtbo-$(CONFIG_ARCH_ART)   += art-camera-sensor.dtbo \
#	art-camera-sensor-qrd.dtbo  \
#	artl-camera-sensor.dtbo     \
#	artl-camera-sensor-qrd.dtbo \
#	arth-camera-sensor.dtbo     \
#	pebble-camera-sensor.dtbo

dtbo-$(CONFIG_ARCH_ART)   += oplus/pokemon-camera-sensor-mtp.dtbo \
                             oplus/pokemon-camera-sensor-mtp-T0.dtbo \

dtbo-$(CONFIG_ARCH_COAST)  += coast-camera.dtbo \
	coast-camera-sensor-mtp.dtbo \
	coast-camera-sensor-cdp.dtbo

ifeq ($(ENABLE_CAMERA_CPP_OVERLAY_DEV),true)
dtbo-$(CONFIG_ARCH_ART) += art-camera-cpp.dtbo \
	pebble-camera-cpp.dtbo
endif
