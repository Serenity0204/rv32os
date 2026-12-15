// illegal instruction: mcause 2, mtval = the instruction, mepc = its address
#include "common.h"

test_main:
    EXPECT_TRAP 1f
ill_ones:
    .word 0xffffffff
1:
    CHECK s1, 2, 1
    CHECK s2, 0xffffffff, 2
    la t0, ill_ones
    CHECK_REG s3, t0, 3

    EXPECT_TRAP 1f
    .word 0x00000000
1:
    CHECK s1, 2, 4
    CHECK s2, 0, 5

    EXPECT_TRAP 1f
    .word 0x00004073
1:
    CHECK s1, 2, 6
    CHECK s2, 0x00004073, 7

    EXPECT_TRAP 1f
    .word 0x20000033
1:
    CHECK s1, 2, 8
    CHECK s2, 0x20000033, 9

    EXPECT_TRAP 1f
    .word 0x00200073
1:
    CHECK s1, 2, 10

    MAP_IMAGE
    EXPECT_TRAP 1f
    ENTER_USER user_csr
user_csr:
    csrr t0, mstatus
1:
    CHECK s1, 2, 11
    CHECK s2, 0x300022f3, 12
    la t0, user_csr
    CHECK_REG s3, t0, 13
    li t0, MSTATUS_MPP
    and t1, s5, t0
    CHECK t1, 0, 14

    EXPECT_TRAP 1f
    ENTER_USER user_mret
user_mret:
    mret
1:
    CHECK s1, 2, 15
    CHECK s2, 0x30200073, 16

    EXPECT_TRAP 1f
    ENTER_USER user_wfi
user_wfi:
    wfi
1:
    CHECK s1, 2, 17

    // U-mode: satp is a supervisor CSR (bits 9:8 = 1), above U
    EXPECT_TRAP 1f
    ENTER_USER user_satp
user_satp:
    csrr t0, satp
1:
    CHECK s1, 2, 18

    // U-mode: user counters are allowed, then ecall back
    EXPECT_TRAP 1f
    ENTER_USER user_ok
user_ok:
    csrr t0, cycle
    csrr t0, instret
    ecall
1:
    CHECK s1, 8, 19

    // U-mode: sfence.vma, mtval = the instruction
    EXPECT_TRAP 1f
    ENTER_USER user_sfence
user_sfence:
    sfence.vma a0, a1
1:
    CHECK s1, 2, 20
    CHECK s2, 0x12b50073, 21

    // sfence.vma encoding with rd != 0 is not an instruction
    EXPECT_TRAP 1f
    .word 0x120000f3
1:
    CHECK s1, 2, 22

    sfence.vma

    wfi

    PASS
