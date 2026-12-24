ifeq ($(CONFIG_OPLUS_CHG),n)

obj-$(CONFIG_OPLUS_CHG_V2)	+= v2/

else ifeq ($(CONFIG_OPLUS_CHG),)

obj-$(CONFIG_OPLUS_CHG_V2)	+= v2/

else

obj-$(CONFIG_OPLUS_CHG_V2)	+= v2/

endif

obj-$(CONFIG_OPLUS_CHG_TEST_KIT) += test-kit/
obj-$(CONFIG_OPLUS_FEATURE_CHG_DEBUG_KIT) += debug-kit/
obj-$(CONFIG_OPLUS_DYNAMIC_CONFIG) += config/
obj-$(CONFIG_OPLUS_I2C_RST_NOTIFY) += gauge_i2c_rst/

