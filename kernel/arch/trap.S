// mscratch holds the current thread's TrapFrame* while U-mode runs and 0 while the kernel runs.
// TrapFrame (kernel/thread/TrapFrame.hpp): regs[32] at 0 (x<n> at n * 4), pc at 128

#define FRAME_PC 128

// straight-line instruction counts around the instret reads (keep in sync with the code below; the kernel's
// "User Instructions" equals the simulator's Total minus Kernel Instructions only when they are right)
// trapEntry instructions that retire before the instret read: csrrw, beqz, 30 sw, 2 x (csrr, sw), csrr instreth
#define ENTRY_INSTRUCTIONS 37
// trapReturn instructions from the instret read to mret, both included:
// 2 csrr, bne, addi, sltiu, add, 2 sw, 31 lw, mret
#define EXIT_INSTRUCTIONS 40

    .section .text
    .globl trapEntry
    .align 2
trapEntry:
    // sp <-> mscratch: sp = trap frame of the interrupted thread, mscratch = its sp
    csrrw sp, mscratch, sp
    beqz sp, kernelTrap

    // x1, x3 .. x31 into the frame (x0 is never restored, x2 comes from mscratch)
    .irp n, 1, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31
    sw x\n, (\n * 4)(sp)
    .endr
    csrr t0, mscratch
    sw t0, (2 * 4)(sp)
    csrr t0, mepc
    sw t0, FRAME_PC(sp)

    // a1:a0 = instret when U-mode stopped: the count read here minus the trapEntry instructions before the read
1:
    csrr a1, instreth
    csrr a0, instret
    csrr t0, instreth
    bne a1, t0, 1b
    li t0, ENTRY_INSTRUCTIONS
    sltu t1, a0, t0
    sub a0, a0, t0
    sub a1, a1, t1

    csrw mscratch, zero
    // kernel stack of this hart: _kstack_top - hartid * 64K
    csrr t0, mhartid
    slli t0, t0, 16
    la sp, _kstack_top
    sub sp, sp, t0
    call trapHandler

    .globl trapReturn
trapReturn:
    csrw mscratch, a0
    lw t0, FRAME_PC(a0)
    csrw mepc, t0
    mv sp, a0

    // t3 = &userEntryInstret[mhartid]
    csrr t3, mhartid
    slli t3, t3, 3
    la t2, userEntryInstret
    add t3, t3, t2

    // userEntryInstret = instret when U-mode starts: the count read here plus the instructions left until mret
2:
    csrr t1, instreth
    csrr t0, instret
    csrr t2, instreth
    bne t1, t2, 2b
    addi t0, t0, EXIT_INSTRUCTIONS
    sltiu t2, t0, EXIT_INSTRUCTIONS
    add t1, t1, t2
    sw t0, 0(t3)
    sw t1, 4(t3)

    .irp n, 1, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31
    lw x\n, (\n * 4)(sp)
    .endr
    lw sp, (2 * 4)(sp)
    mret

kernelTrap:
    // a trap inside the kernel: undo the swap (sp back, mscratch 0 again) and panic on the kernel's stack
    csrrw sp, mscratch, sp
    call kernelTrapHandler
3:
    j 3b

    .section .bss
    .align 3
    .globl userEntryInstret
userEntryInstret:
    .zero 8 * 4
