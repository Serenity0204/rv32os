CROSS ?= riscv64-unknown-elf-
CC := $(CROSS)gcc
HOSTCC ?= cc
BUILD ?= build

# Newer toolchains need _zicsr for the CSR instructions; older ones have them in rv32ima and reject mixing.
MARCH := $(shell echo 'csrr a0, mcause' | $(CC) -march=rv32ima -mabi=ilp32 -c -x assembler -o /dev/null - 2>/dev/null && echo rv32ima || echo rv32ima_zicsr)
CFLAGS := -march=$(MARCH) -mabi=ilp32 -mcmodel=medany -std=gnu11 -ffreestanding -fno-pic \
          -fno-stack-protector -fno-tree-loop-distribute-patterns -Og -g -Wall -Wextra
LDFLAGS := -nostdlib -static -T kernel.ld

SRCS := $(wildcard *.S *.c)
OBJS := $(SRCS:%=$(BUILD)/%.o)

# User programs: each is user/NAME.c plus the small library.
USER_PROGS := init sh ls cat echo free rm
USER_ELFS := $(USER_PROGS:%=$(BUILD)/user/%.elf)
USER_LIB := $(BUILD)/user/start.S.o $(BUILD)/user/printf.c.o $(BUILD)/user/ulib.c.o

QEMU := qemu-system-riscv32
QEMUFLAGS := -machine virt -bios none -m 128M -nographic -kernel $(BUILD)/kernel.elf \
             -global virtio-mmio.force-legacy=false \
             -drive file=$(BUILD)/disk.img,if=none,format=raw,id=hd0 -device virtio-blk-device,drive=hd0

# Other files that go on the disk.
DISK_FILES := motd $(BUILD)/numbers
DISK_BLOCKS := 1024

.PHONY: all run gdb clean resetdisk

all: $(BUILD)/kernel.elf $(BUILD)/disk.img

$(BUILD)/kernel.elf: $(OBJS) kernel.ld
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $(OBJS)

# boot.S becomes boot.S.o and main.c becomes main.c.o, so the names never collide.
$(BUILD)/%.o: % $(wildcard *.h user/*.h)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c -o $@ $<

$(BUILD)/user/%.elf: $(BUILD)/user/%.c.o $(USER_LIB) user/user.ld
	$(CC) $(CFLAGS) -nostdlib -static -T user/user.ld -o $@ $(filter %.o,$^)
	$(CROSS)strip $@

$(BUILD)/mkfs: tools/mkfs.c fs.h
	@mkdir -p $(@D)
	$(HOSTCC) -Wall -Wextra -O2 -o $@ $<

$(BUILD)/numbers:
	@mkdir -p $(@D)
	seq 1 2000 > $@

# The disk is made again only when a program or file on it changes, so what the
# system writes to it survives a restart.
$(BUILD)/disk.img: $(BUILD)/mkfs $(USER_ELFS) $(DISK_FILES)
	$(BUILD)/mkfs $@ $(DISK_BLOCKS) $(USER_ELFS) $(DISK_FILES)

# Keep the object files of the user programs.
.SECONDARY:

run: all
	$(QEMU) $(QEMUFLAGS)

# QEMU stops before the first instruction and waits for gdb on port 1234.
gdb: all
	$(QEMU) $(QEMUFLAGS) -s -S

# Throws away everything written to the disk.
resetdisk:
	rm -f $(BUILD)/disk.img
	$(MAKE) $(BUILD)/disk.img

clean:
	rm -rf $(BUILD)
