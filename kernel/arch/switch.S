// switchContext(Context* from, Context* to): saves the callee-saved registers in from, returns on to's stack
// Context (kernel/thread/Context.hpp): ra at 0, sp at 4, s0..s11 from 8

    .section .text
    .globl switchContext
    .align 2
switchContext:
    sw ra, 0(a0)
    sw sp, 4(a0)
    .irp n, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11
    sw s\n, (8 + \n * 4)(a0)
    .endr

    lw ra, 0(a1)
    lw sp, 4(a1)
    .irp n, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11
    lw s\n, (8 + \n * 4)(a1)
    .endr
    ret
