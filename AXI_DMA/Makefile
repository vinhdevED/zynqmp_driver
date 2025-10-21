obj-m += testDMA.o

KERNEL_HEADERS_TARGET = /media/tdinhvinh/yocto_disk1/ProjectEth/PL-AXIDMA-CCI/build/tmp/work/zynqmp_generic-xilinx-linux/linux-xlnx/5.15.36+gitAUTOINC+19984dd147-r0/linux-zynqmp_generic-standard-build
ARCH = arm64
CRORSS_COMPILE = aarch64-xilinx-linux-
IP_TARGET = 192.168.1.100
DIR_TARGET = /home

all:
	$(MAKE) -C $(KERNEL_HEADERS_TARGET) ARCH=$(ARCH) CRORSS_COMPILE=$(CRORSS_COMPILE) M=$(PWD) modules
	@echo "Module built successfully for TARGET DEVICE"
clean:
	$(MAKE) -C $(KERNEL_HEADERS_TARGET) ARCH=$(ARCH) CRORSS_COMPILE=$(CRORSS_COMPILE) M=$(PWD) clean


clean_host:
	$(MAKE) -C $(KERNEL_HEADERS_HOST)  M=$(PWD) clean

sent: 
	scp testDMA.ko petalinux@$(IP_TARGET):$(DIR_TARGET)
	@echo "Module sent successfully to TARGET DEVICE"