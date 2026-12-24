ifeq ($(CONFIG_QLI_VIDEO_DEVICETREE), y)
%:
	echo "Processing target $@"
	${CC} -undef -x assembler-with-cpp $@.dtso -I ${KERNEL_INCLUDE} -E -o $@.dts.preprocessed
	${DTC} -O dtb -o $@.dtbo $@.dts.preprocessed

clean:
	rm -rf *.dtbo
	rm -rf *.preprocessed
else
KBUILD_OPTIONS+=KBUILD_EXTMOD_DTS=.

all: dtbs

clean:
	$(MAKE) -C $(KERNEL_SRC) M=$(M) clean

%:
	$(MAKE) -C $(KERNEL_SRC) M=$(M) $@ $(KBUILD_OPTIONS)
endif
