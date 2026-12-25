    .section .text.boot
    .globl _start
_start:
    # C code needs a stack.
    la sp, stack_top

    # C code expects uninitialized globals to be zero.
    la t0, bss_start
    la t1, bss_end
1:
    bgeu t0, t1, 2f
    sw zero, 0(t0)
    addi t0, t0, 4
    j 1b
2:
    call kmain

    # kmain has nothing to return to: sleep forever.
3:
    wfi
    j 3b
