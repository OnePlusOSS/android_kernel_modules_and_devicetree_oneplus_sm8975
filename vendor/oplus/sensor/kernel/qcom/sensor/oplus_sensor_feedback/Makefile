# sensor_fb_event_id.h: enum sensor_fb_event_id is under #elif CFG_OPLUS_ARCH_IS_QCOM.
ccflags-y += -DCFG_OPLUS_ARCH_IS_QCOM

oplus_bsp_sensor_feedback-y := sensor_feedback.o
obj-$(CONFIG_OPLUS_SENSOR_FB_QC)	+= oplus_bsp_sensor_feedback.o
