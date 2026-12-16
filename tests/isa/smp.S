// two harts: mhartid, shared AMO and lr/sc counters, per-hart timer, parked hart 1 (run with -cores 2, see smp.cores)
#include "common.h"

#define CLINT_MTIME 0x0200bff8
#define CLINT_MTIMECMP1 0x02004008
#define MIP_MTIP 0x80
#define CAUSE_TIMER 0x80000007
#define ITERATIONS 1000

// hart 1 failure: publish the code, release every wait of hart 0, park
.macro FAIL1 code
    li t0, \code
    la t1, h1_err
    sw t0, 0(t1)
    li t0, 1
    la t1, done_amo
    sw t0, 0(t1)
    la t1, done_lrsc
    sw t0, 0(t1)
    la t1, done_timer
    sw t0, 0(t1)
    j park1
.endm

// spin until the word at label is nonzero (clobbers t0, t1)
.macro WAIT label
    la t0, \label
1:
    lw t1, 0(t0)
    beqz t1, 1b
.endm

// fail unless hart 1 has not reported an error (clobbers t0, t1, a0)
.macro CHECK_H1
    la t0, h1_err
    lw t1, 0(t0)
    beqz t1, 1f
    mv a0, t1
    j fail
1:
.endm

test_main:
    csrr t0, mhartid
    bnez t0, hart1_main

    // hart 0
    CHECK t0, 0, 1
    WAIT h1_id
    lw t1, 0(t0)
    CHECK t1, 1, 2

    la s0, counter
    li s2, ITERATIONS
    li t1, 1
1:
    amoadd.w x0, t1, (s0)
    addi s2, s2, -1
    bnez s2, 1b
    WAIT done_amo
    CHECK_H1
    lw t1, 0(s0)
    CHECK t1, (2 * ITERATIONS), 3

    la s0, lrsc_counter
    li s2, ITERATIONS
1:
    lr.w t2, (s0)
    addi t2, t2, 1
    sc.w t3, t2, (s0)
    bnez t3, 1b
    addi s2, s2, -1
    bnez s2, 1b
    WAIT done_lrsc
    CHECK_H1
    lw t1, 0(s0)
    CHECK t1, (2 * ITERATIONS), 4

    // hart 1's timer must never show up in this hart's mip
    la t0, done_timer
2:
    csrr t1, mip
    andi t1, t1, MIP_MTIP
    CHECK t1, 0, 5
    lw t2, 0(t0)
    beqz t2, 2b
    CHECK_H1
    la t0, timer_cause
    lw t1, 0(t0)
    li t2, CAUSE_TIMER
    CHECK_REG t1, t2, 6
    csrr t1, mip
    andi t1, t1, MIP_MTIP
    CHECK t1, 0, 7

    PASS

hart1_main:
    CHECK t0, 1, 20
    la t1, h1_id
    sw t0, 0(t1)

    la s0, counter
    li s2, ITERATIONS
    li t1, 1
1:
    amoadd.w x0, t1, (s0)
    addi s2, s2, -1
    bnez s2, 1b
    li t0, 1
    la t1, done_amo
    sw t0, 0(t1)

    la s0, lrsc_counter
    li s2, ITERATIONS
1:
    lr.w t2, (s0)
    addi t2, t2, 1
    sc.w t3, t2, (s0)
    bnez t3, 1b
    addi s2, s2, -1
    bnez s2, 1b
    li t0, 1
    la t1, done_lrsc
    sw t0, 0(t1)

    // own mtimecmp, M-mode timer interrupt
    la t0, h1_handler
    csrw mtvec, t0
    li t0, CLINT_MTIME
    lw t1, 0(t0)
    addi t1, t1, 200
    li t0, CLINT_MTIMECMP1
    li t2, -1
    sw t2, 0(t0)
    sw zero, 4(t0)
    sw t1, 0(t0)
    li t0, MIP_MTIP
    csrw mie, t0
    li t0, MSTATUS_MIE
    csrs mstatus, t0
    li s2, 100000
    la s0, timer_cause
2:
    lw t1, 0(s0)
    bnez t1, 3f
    addi s2, s2, -1
    bnez s2, 2b
    FAIL1 21
3:
    li t2, CAUSE_TIMER
    beq t1, t2, 4f
    FAIL1 22
4:
    li t0, 1
    la t1, done_timer
    sw t0, 0(t1)

park1:
    li t0, MSTATUS_MIE
    csrc mstatus, t0
    csrw mie, zero
1:
    wfi
    j 1b

// records the cause, disarms this hart's timer, leaves mie = 0
    .balign 4
h1_handler:
    csrr t0, mcause
    la t1, timer_cause
    sw t0, 0(t1)
    li t0, CLINT_MTIMECMP1
    li t1, -1
    sw t1, 0(t0)
    sw t1, 4(t0)
    csrw mie, zero
    mret

    .data
    .balign 4
h1_id:
    .word 0
counter:
    .word 0
lrsc_counter:
    .word 0
done_amo:
    .word 0
done_lrsc:
    .word 0
done_timer:
    .word 0
timer_cause:
    .word 0
h1_err:
    .word 0
