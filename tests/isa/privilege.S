// M/U privilege: mret to U-mode, ecall from U, mstatus stacking on trap entry and mret,
// mret staying in M-mode
#include "common.h"

test_main:
    MAP_IMAGE

    // mret with MPP = U and MPIE = 1 -> U-mode with MIE = 1 (mie = 0, so no interrupt)
    li t0, MSTATUS_MPIE
    csrw mstatus, t0
    li a2, 7
    li a3, 0
    EXPECT_TRAP back1
    ENTER_USER user1

user1:
    // user code runs, counters are readable, stores work through the TLB
    csrr a4, cycle
    add a3, a2, a2
    la t0, result
    sw a3, 0(t0)
user1_ecall:
    ecall

back1:
    CHECK s1, 8, 1
    la t0, user1_ecall
    CHECK_REG s3, t0, 2
    CHECK a3, 14, 3
    la t0, result
    lw t1, 0(t0)
    CHECK t1, 14, 4
    // at the trap: MPP = U, MPIE = previous MIE (1), MIE = 0
    li t0, (MSTATUS_MPP | MSTATUS_MPIE | MSTATUS_MIE)
    and t1, s5, t0
    CHECK t1, MSTATUS_MPIE, 5
    // the handler mret restored MIE from MPIE and set MPIE
    csrr t1, mstatus
    and t1, t1, t0
    CHECK t1, (MSTATUS_MPIE | MSTATUS_MIE), 6

    // mret with MPP = M stays in M-mode: CSR access still works afterwards
    csrw mstatus, zero
    li t0, MSTATUS_MPP
    csrs mstatus, t0
    la t0, in_m
    csrw mepc, t0
    mret
    li a0, 7
    j fail
in_m:
    EXPECT_TRAP 1f
    csrr t1, mstatus
    // MPP becomes U after mret
    CHECK t1, MSTATUS_MPIE, 8
    // no trap happened
    CHECK s1, -1, 9
1:
    // ecall from U again, a second round trip works
    EXPECT_TRAP back2
    ENTER_USER user2
user2:
    ecall
back2:
    CHECK s1, 8, 10

    PASS

    .data
    .balign 4
result:
    .word 0
