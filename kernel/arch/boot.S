// guest kernel entry: the simulator starts the hart here in M-mode
// a0 = hart id, a1 = physical address of BootInfo

    .section .text.init
    .globl _start
_start:
    // the single kernel stack (kernel.ld)
    la sp, _kstack_top

    // zero bss (word aligned, kernel.ld pads it to 16 bytes)
    la t0, _bss_start
    la t1, _bss_end
1:
    bgeu t0, t1, 2f
    sw zero, 0(t0)
    addi t0, t0, 4
    j 1b
2:

    // every trap goes to trap.S, mscratch = 0 marks traps taken by the kernel itself
    la t0, trapEntry
    csrw mtvec, t0
    csrw mscratch, zero

    // static constructors, a0/a1 kept in callee-saved registers
    mv s0, a0
    mv s1, a1
    la s2, __init_array_start
    la s3, __init_array_end
3:
    bgeu s2, s3, 4f
    lw t0, 0(s2)
    jalr t0
    addi s2, s2, 4
    j 3b
4:

    // kmain(hartid, bootinfo) does not return
    mv a0, s0
    mv a1, s1
    call kmain
5:
    wfi
    j 5b
