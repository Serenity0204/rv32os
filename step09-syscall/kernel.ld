OUTPUT_ARCH(riscv)
ENTRY(_start)

/* Two loadable segments: code is read-only and executable, data is writable. */
PHDRS
{
    text PT_LOAD FLAGS(5);
    data PT_LOAD FLAGS(6);
}

SECTIONS
{
    /* QEMU virt: RAM starts here, and so does execution. */
    . = 0x80000000;

    .text :
    {
        KEEP(*(.text.boot))
        *(.text .text.*)
    } :text

    .rodata :
    {
        *(.rodata .rodata.* .srodata .srodata.*)
    } :text

    . = ALIGN(4096);

    .data :
    {
        *(.data .data.* .sdata .sdata.*)
    } :data

    .bss :
    {
        . = ALIGN(16);
        bss_start = .;
        *(.sbss .sbss.* .bss .bss.* COMMON)
        . = ALIGN(16);
        bss_end = .;
    } :data

    /* 16 KB boot stack. It grows down from stack_top. */
    .stack (NOLOAD) :
    {
        . = ALIGN(16);
        . += 0x4000;
        stack_top = .;
    } :data

    /* First free address after the kernel. */
    . = ALIGN(4096);
    kernel_end = .;
}
