// illegal instruction traps: mcause 2, mtval = the instruction, mepc = its address.
// covers bad encodings in M-mode and privileged instructions / M CSRs from U-mode
#include "common.h"

test_main:
    // all ones
    EXPECT_TRAP 1f
ill_ones:
    .word 0xffffffff
1:
    CHECK s1, 2, 1
    CHECK s2, 0xffffffff, 2
    la t0, ill_ones
    CHECK_REG s3, t0, 3

    // all zeros
    EXPECT_TRAP 1f
    .word 0x00000000
1:
    CHECK s1, 2, 4
    CHECK s2, 0, 5

    // SYSTEM with funct3 = 4
    EXPECT_TRAP 1f
    .word 0x00004073
1:
    CHECK s1, 2, 6
    CHECK s2, 0x00004073, 7

    // add with a bad funct7 (0x10)
    EXPECT_TRAP 1f
    .word 0x20000033
1:
    CHECK s1, 2, 8
    CHECK s2, 0x20000033, 9

    // SYSTEM funct3 = 0 with an unknown word
    EXPECT_TRAP 1f
    .word 0x00200073
1:
    CHECK s1, 2, 10

    // U-mode: reading an M CSR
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
    // the trap came from U
    li t0, MSTATUS_MPP
    and t1, s5, t0
    CHECK t1, 0, 14

    // U-mode: mret
    EXPECT_TRAP 1f
    ENTER_USER user_mret
user_mret:
    mret
1:
    CHECK s1, 2, 15
    CHECK s2, 0x30200073, 16

    // U-mode: wfi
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

    // sfence.vma in M-mode does not trap
    sfence.vma

    // wfi in M-mode is a nop
    wfi

    PASS
