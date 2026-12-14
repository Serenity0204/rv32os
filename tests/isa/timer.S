// CLINT timer: mtime counts retired instructions, MTIP follows mtime >= mtimecmp,
// the interrupt needs mie.MTIE (and mstatus.MIE in M-mode, never in U-mode), mcause has the
// interrupt bit, wfi sleeps until the timer fires even with interrupts globally disabled
#include "common.h"

#define CLINT_MTIMECMP 0x02004000
#define CLINT_MTIME 0x0200bff8
#define MIP_MTIP 0x80
#define CAUSE_TIMER 0x80000007

// mtimecmp = mtime + delta (clobbers t0, t1, t2): low = max first so no early interrupt
.macro ARM_TIMER delta
    li t0, CLINT_MTIME
    lw t1, 0(t0)
    addi t1, t1, \delta
    li t0, CLINT_MTIMECMP
    li t2, -1
    sw t2, 0(t0)
    sw zero, 4(t0)
    sw t1, 0(t0)
.endm

// mtimecmp = max, MTIP clears (clobbers t0, t1)
.macro DISARM_TIMER
    li t0, CLINT_MTIMECMP
    li t1, -1
    sw t1, 0(t0)
    sw t1, 4(t0)
.endm

test_main:
    // the timer handler replaces the common one: it must silence the timer before mret
    la t0, timer_handler
    csrw mtvec, t0

    // mtime advances by one per retired instruction
    li t0, CLINT_MTIME
    lw t1, 0(t0)
    nop
    nop
    lw t2, 0(t0)
    sub t3, t2, t1
    CHECK t3, 3, 1

    // reset: mtimecmp is the maximum, nothing pending
    li t0, CLINT_MTIMECMP
    lw t1, 0(t0)
    CHECK t1, -1, 2
    lw t1, 4(t0)
    CHECK t1, -1, 3
    csrr t1, mip
    andi t1, t1, MIP_MTIP
    CHECK t1, 0, 4

    // a deadline in the past raises MTIP at once, but with mie = 0 nothing is taken
    EXPECT_TRAP 1f
    li t0, CLINT_MTIMECMP
    sw zero, 4(t0)
    sw zero, 0(t0)
    csrr t1, mip
    andi t1, t1, MIP_MTIP
    CHECK t1, MIP_MTIP, 5
    li t0, MSTATUS_MIE
    csrs mstatus, t0
    nop
    nop
    CHECK s1, -1, 6
    csrc mstatus, t0
    // writing mtimecmp back to the maximum clears MTIP
    DISARM_TIMER
    csrr t1, mip
    andi t1, t1, MIP_MTIP
    CHECK t1, 0, 7
1:

    // M-mode interrupt: MTIE + mstatus.MIE, taken while the loop runs
    li a1, 0
    EXPECT_TRAP back1
    ARM_TIMER 50
    li t0, MIP_MTIP
    csrw mie, t0
    li t0, MSTATUS_MIE
    csrs mstatus, t0
loop1:
    addi a1, a1, 1
    j loop1
loop1_end:
back1:
    li t0, CAUSE_TIMER
    CHECK_REG s1, t0, 8
    // MTIP was pending in the handler, and cleared by it
    andi t1, s6, MIP_MTIP
    CHECK t1, MIP_MTIP, 9
    csrr t1, mip
    andi t1, t1, MIP_MTIP
    CHECK t1, 0, 10
    // mepc is inside the loop, the loop really ran
    la t0, loop1
    bltu s3, t0, bad_mepc
    la t0, loop1_end
    bgeu s3, t0, bad_mepc
    beqz a1, bad_count
    // trap entry: MPIE = 1 (MIE was on), MIE = 0, MPP = M
    li t0, (MSTATUS_MPP | MSTATUS_MPIE | MSTATUS_MIE)
    and t1, s5, t0
    CHECK t1, (MSTATUS_MPP | MSTATUS_MPIE), 11
    // the interrupt came at the deadline: mtime >= mtimecmp when the handler ran
    bltu s7, s8, bad_time

    // U-mode: taken with mstatus.MIE = 0 (M-mode interrupts are always enabled below M)
    MAP_IMAGE
    csrw mstatus, zero
    li a1, 0
    EXPECT_TRAP back2
    ARM_TIMER 40
    ENTER_USER loop2
loop2:
    addi a1, a1, 1
    j loop2
loop2_end:
back2:
    li t0, CAUSE_TIMER
    CHECK_REG s1, t0, 12
    la t0, loop2
    bltu s3, t0, bad_mepc
    la t0, loop2_end
    bgeu s3, t0, bad_mepc
    beqz a1, bad_count
    // MPP = U
    li t0, MSTATUS_MPP
    and t1, s5, t0
    CHECK t1, 0, 13

    // wfi with MTIE but MIE = 0: sleeps until MTIP, no trap, execution goes on after wfi
    csrw mstatus, zero
    EXPECT_TRAP back3
    ARM_TIMER 1000
    li t0, CLINT_MTIME
    lw s9, 0(t0)
    wfi
    li t0, CLINT_MTIME
    lw s10, 0(t0)
    CHECK s1, -1, 14
    csrr t1, mip
    andi t1, t1, MIP_MTIP
    CHECK t1, MIP_MTIP, 15
    // time jumped ahead to the deadline while the hart slept (armed a few instructions before s9)
    sub t1, s10, s9
    li t2, 990
    bltu t1, t2, bad_time
    // enabling MIE now takes the pending interrupt before the next instruction
    li t0, MSTATUS_MIE
    csrs mstatus, t0
after_enable:
    nop
    li a0, 16
    j fail
back3:
    li t0, CAUSE_TIMER
    CHECK_REG s1, t0, 17
    la t0, after_enable
    CHECK_REG s3, t0, 18

    // wfi with the timer disabled (mie = 0) is a nop, it must not hang
    csrw mie, zero
    csrw mstatus, zero
    EXPECT_TRAP 1f
    wfi
    CHECK s1, -1, 19
1:

    PASS

bad_mepc:
    li a0, 20
    j fail
bad_count:
    li a0, 21
    j fail
bad_time:
    li a0, 22
    j fail

// records s1 = mcause, s2 = mtval, s3 = mepc, s5 = mstatus, s6 = mip, s7 = mtime, s8 = mtimecmp,
// disarms the timer and resumes in M-mode at s4
    .balign 4
timer_handler:
    csrr s1, mcause
    csrr s2, mtval
    csrr s3, mepc
    csrr s5, mstatus
    csrr s6, mip
    li t0, CLINT_MTIME
    lw s7, 0(t0)
    li t0, CLINT_MTIMECMP
    lw s8, 0(t0)
    DISARM_TIMER
    csrw mepc, s4
    li t6, MSTATUS_MPP
    csrs mstatus, t6
    mret
