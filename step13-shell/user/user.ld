OUTPUT_ARCH(riscv)
ENTRY(_start)

PHDRS
{
    text PT_LOAD FLAGS(5);
    data PT_LOAD FLAGS(6);
}

SECTIONS
{
    /* USER_BASE in kernel.h */
    . = 0x00010000;

    .text :
    {
        *(.text.start)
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
        *(.sbss .sbss.* .bss .bss.* COMMON)
    } :data
}
