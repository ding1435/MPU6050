obj-m += mpu6050.o

KDIR := /home/ding/rk3568/rk356x-linux-20251212/rk356x-linux/kernel
PWD  := $(shell pwd)

ARCH := arm64
CROSS_COMPILE := /home/ding/rk3568/rk356x-linux-20251212/rk356x-linux/prebuilts/gcc/linux-x86/aarch64/gcc-arm-10.3-2021.07-x86_64-aarch64-none-linux-gnu/bin/aarch64-none-linux-gnu-

all:
	make -C $(KDIR) M=$(PWD) ARCH=$(ARCH) CROSS_COMPILE=$(CROSS_COMPILE) modules

clean:
	@mkdir -p .json_backup
	@cp -f *.json .json_backup/ 2>/dev/null || true
	make -C $(KDIR) M=$(PWD) ARCH=$(ARCH) CROSS_COMPILE=$(CROSS_COMPILE) clean
	@cp -f .json_backup/*.json . 2>/dev/null || true
	@rm -rf .json_backup