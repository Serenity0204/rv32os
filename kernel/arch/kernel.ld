/* guest kernel: physical, loaded at the RAM base. image, heap and stack end below the user frame pool */
OUTPUT_ARCH(riscv)
ENTRY(_start)

/* FRAME_POOL_BASE in common/Common.hpp */
FRAME_POOL_BASE = 0x80400000;
KERNEL_STACK_SIZE = 64K;
/* hardware page table pages (memory/Sv32PageTable.cpp): PAGE_TABLE_POOL_PAGES in common/Common.hpp */
PAGE_TABLE_POOL_SIZE = 136 * 4K;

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

    /* static constructors, run by boot.S before kmain */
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

    /* zeroed by boot.S (the simulator also loads it as zeros) */
    .bss : ALIGN(16) {
        _bss_start = .;
        *(.sbss .sbss.*)
        *(.bss .bss.*)
        *(COMMON)
        . = ALIGN(16);
        _bss_end = .;
    }

    /* page table pool, page aligned, not zeroed at boot (pages are zeroed when handed out) */
    . = ALIGN(4096);
    _kpt_start = .;
    . += PAGE_TABLE_POOL_SIZE;
    _kpt_end = .;
    /* kernel heap: everything between the page table pool and the stack */
    _kheap_start = .;
    _kstack_top = FRAME_POOL_BASE;
    _kheap_end = _kstack_top - KERNEL_STACK_SIZE;

    /DISCARD/ : {
        *(.eh_frame .eh_frame_hdr .gcc_except_table .comment .note .note.*)
    }
}

ASSERT(_kheap_end >= _kheap_start + 1M, "kernel image leaves less than 1MB of heap below the frame pool")
