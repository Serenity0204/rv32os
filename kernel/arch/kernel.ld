/* guest kernel: physical, loaded at the RAM base. image, kernel zone and stacks end below the user frame pool */
OUTPUT_ARCH(riscv)
ENTRY(_start)

/* FRAME_POOL_BASE in kernel/common/Common.hpp */
FRAME_POOL_BASE = 0x80400000;
KERNEL_STACK_SIZE = 64K;
/* one stack per hart: MAX_HARTS in platform/Platform.hpp */
KERNEL_STACKS = 4;

SECTIONS
{
    . = 0x80000000;

    .text : {
        *(.text.init)
        *(.text .text.*)
    }

    .rodata : ALIGN(16) {
        *(.rodata .rodata.*)
        *(.srodata .srodata.*)
    }

    .init_array : ALIGN(4) {
        __init_array_start = .;
        KEEP(*(SORT_BY_INIT_PRIORITY(.init_array.*) SORT_BY_INIT_PRIORITY(.ctors.*)))
        KEEP(*(.init_array .ctors))
        __init_array_end = .;
    }

    .data : ALIGN(16) {
        *(.data.rel.ro .data.rel.ro.*)
        *(.data .data.*)
        *(.sdata .sdata.*)
    }

    .bss : ALIGN(16) {
        _bss_start = .;
        *(.sbss .sbss.*)
        *(.bss .bss.*)
        *(COMMON)
        . = ALIGN(16);
        _bss_end = .;
    }

    /* kernel zone of the buddy allocator (kernel/memory/BuddyAllocator.cpp): page tables and the kernel heap */
    . = ALIGN(4096);
    _kzone_start = .;
    _kstack_top = FRAME_POOL_BASE;
    _kzone_end = _kstack_top - KERNEL_STACKS * KERNEL_STACK_SIZE;

    /DISCARD/ : {
        *(.eh_frame .eh_frame_hdr .gcc_except_table .comment .note .note.*)
        /* the kernel never exits, static destructors never run */
        *(.fini_array .fini_array.* .dtors .dtors.*)
    }
}

ASSERT(_kzone_end >= _kzone_start + 1M, "kernel image leaves less than 1MB for the kernel zone below the frame pool")
