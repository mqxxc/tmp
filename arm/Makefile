# arm_app/Makefile
#
# 交叉编译（Linux 主机 / WSL）：
#   make CROSS_COMPILE=/opt/gcc-linaro-7.5.0-2019.12-x86_64_arm-linux-gnueabihf/bin/arm-linux-gnueabihf-
#
# 可选变量：
#   STATIC=0        动态链接（默认 STATIC=1 静态链接，便于直接拷到板子上运行）
#   ARCH_FLAGS=...  目标 CPU 参数，默认 Cortex-A9（Zynq-7000）
#   BUILD=dir       输出目录，默认 build

TARGET  ?= gzcam_arm
BUILD   ?= build
SRC_DIR := src
INCLUDES := -I$(SRC_DIR) -Iinclude

CROSS_COMPILE ?= arm-linux-gnueabihf-
CC    := $(CROSS_COMPILE)gcc

# Zynq-7000 = Cortex-A9，armhf（硬浮点）。换成其他 ARM 板卡时覆盖 ARCH_FLAGS。
ARCH_FLAGS ?= -mcpu=cortex-a9 -mfloat-abi=hard
OPT_FLAGS  ?= -O2 -g
WARN_FLAGS := -Wall -Wextra
C_FLAGS    := $(OPT_FLAGS) $(WARN_FLAGS) -std=gnu11 -D_GNU_SOURCE -D_FILE_OFFSET_BITS=64

STATIC ?= 1
LDFLAGS ?=
ifeq ($(STATIC),1)
LDFLAGS += -static
endif

SRCS := $(SRC_DIR)/main.c $(SRC_DIR)/platform_linux.c
OBJS := $(patsubst $(SRC_DIR)/%.c,$(BUILD)/%.o,$(SRCS))

all: $(BUILD)/$(TARGET)

$(BUILD)/%.o: $(SRC_DIR)/%.c | $(BUILD)
	$(CC) $(C_FLAGS) $(ARCH_FLAGS) $(INCLUDES) -c $< -o $@

$(BUILD)/$(TARGET): $(OBJS)
	$(CC) $(ARCH_FLAGS) $(OBJS) $(LDFLAGS) -o $@
	@echo "Built: $@"
	@file $@ 2>/dev/null || true

$(BUILD):
	mkdir -p $@

strip: $(BUILD)/$(TARGET)
	$(CROSS_COMPILE)strip --strip-unneeded $(BUILD)/$(TARGET)

clean:
	rm -rf $(BUILD)

.PHONY: all strip clean
