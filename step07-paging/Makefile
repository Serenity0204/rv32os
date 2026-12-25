CROSS ?= riscv64-unknown-elf-
CC := $(CROSS)gcc
BUILD ?= build

# Newer toolchains need _zicsr for the CSR instructions; older ones have them in rv32ima and reject mixing.
MARCH := $(shell echo 'csrr a0, mcause' | $(CC) -march=rv32ima -mabi=ilp32 -c -x assembler -o /dev/null - 2>/dev/null && echo rv32ima || echo rv32ima_zicsr)
CFLAGS := -march=$(MARCH) -mabi=ilp32 -mcmodel=medany -std=gnu11 -ffreestanding -fno-pic \
          -fno-stack-protector -fno-tree-loop-distribute-patterns -Og -g -Wall -Wextra
LDFLAGS := -nostdlib -static -T kernel.ld

SRCS := $(wildcard *.S *.c)
OBJS := $(SRCS:%=$(BUILD)/%.o)

QEMU := qemu-system-riscv32
QEMUFLAGS := -machine virt -bios none -m 128M -nographic -kernel $(BUILD)/kernel.elf

.PHONY: all run gdb clean

all: $(BUILD)/kernel.elf

$(BUILD)/kernel.elf: $(OBJS) kernel.ld
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $(OBJS)

# boot.S becomes boot.S.o and main.c becomes main.c.o, so the names never collide.
$(BUILD)/%.o: % $(wildcard *.h) | $(BUILD)
	$(CC) $(CFLAGS) -c -o $@ $<

$(BUILD):
	mkdir -p $@

run: all
	$(QEMU) $(QEMUFLAGS)

# QEMU stops before the first instruction and waits for gdb on port 1234.
gdb: all
	$(QEMU) $(QEMUFLAGS) -s -S

clean:
	rm -rf $(BUILD)
