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

# User programs: each is user/NAME.c plus the small library.
USER_PROGS := init
USER_ELFS := $(USER_PROGS:%=$(BUILD)/user/%.elf)
USER_LIB := $(BUILD)/user/start.S.o $(BUILD)/user/printf.c.o $(BUILD)/user/ulib.c.o

QEMU := qemu-system-riscv32
QEMUFLAGS := -machine virt -bios none -m 128M -nographic -kernel $(BUILD)/kernel.elf \
             -global virtio-mmio.force-legacy=false \
             -drive file=$(BUILD)/disk.img,if=none,format=raw,id=hd0 -device virtio-blk-device,drive=hd0

.PHONY: all run gdb clean

all: $(BUILD)/kernel.elf $(BUILD)/disk.img

$(BUILD)/kernel.elf: $(OBJS) kernel.ld
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $(OBJS)

# boot.S becomes boot.S.o and main.c becomes main.c.o, so the names never collide.
# -Wa,-I tells the assembler where .incbin finds the user programs.
$(BUILD)/%.o: % $(wildcard *.h user/*.h)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -Wa,-I,$(BUILD)/user -c -o $@ $<

$(BUILD)/user/%.elf: $(BUILD)/user/%.c.o $(USER_LIB) user/user.ld
	$(CC) $(CFLAGS) -nostdlib -static -T user/user.ld -o $@ $(filter %.o,$^)
	$(CROSS)strip $@

$(BUILD)/progs.S.o: $(USER_ELFS)

# A 1 MB disk with a line of text at the start of blocks 0 to 3.
$(BUILD)/disk.img:
	@mkdir -p $(@D)
	truncate -s 1M $@
	for i in 0 1 2 3; do echo "this is block $$i" | dd of=$@ bs=4096 seek=$$i conv=notrunc status=none; done

# Keep the object files of the user programs.
.SECONDARY:

run: all
	$(QEMU) $(QEMUFLAGS)

# QEMU stops before the first instruction and waits for gdb on port 1234.
gdb: all
	$(QEMU) $(QEMUFLAGS) -s -S

clean:
	rm -rf $(BUILD)
