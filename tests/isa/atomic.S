// RV32A: every AMO returns the old value, lr/sc reservation, misaligned atomics trap (cause 4 load, 6 store/AMO)
#include "common.h"

.macro AMO_TEST op, init, operand, expect, code
    la t0, data
    li t1, \init
    sw t1, 0(t0)
    li t2, \operand
    \op a2, t2, (t0)
    CHECK a2, \init, \code
    lw t3, 0(t0)
    CHECK t3, \expect, \code + 1
.endm

test_main:
    csrr t0, misa
    andi t0, t0, 1
    CHECK t0, 1, 1

    AMO_TEST amoswap.w, 0x11111111, 0x22222222, 0x22222222, 2
    AMO_TEST amoadd.w, 0xFFFFFFFF, 3, 2, 4
    AMO_TEST amoxor.w, 0xF0F0F0F0, 0xFF00FF00, 0x0FF00FF0, 6
    AMO_TEST amoand.w, 0xF0F0F0F0, 0xFF00FF00, 0xF000F000, 8
    AMO_TEST amoor.w, 0xF0F0F0F0, 0x0F000F00, 0xFFF0FFF0, 10
    AMO_TEST amomin.w, 0xFFFFFFFE, 5, 0xFFFFFFFE, 12
    AMO_TEST amomax.w, 0xFFFFFFFE, 5, 5, 14
    AMO_TEST amominu.w, 0xFFFFFFFE, 5, 5, 16
    AMO_TEST amomaxu.w, 0xFFFFFFFE, 5, 0xFFFFFFFE, 18
    AMO_TEST amoadd.w.aqrl, 7, 8, 15, 20

    // rd = x0: memory still updated
    la t0, data
    li t1, 9
    sw t1, 0(t0)
    li t2, 4
    amoadd.w x0, t2, (t0)
    lw t3, 0(t0)
    CHECK t3, 13, 22

    // lr/sc success, then the reservation is gone
    la t0, data
    li t1, 0x1234
    sw t1, 0(t0)
    lr.w a2, (t0)
    CHECK a2, 0x1234, 23
    li t2, 0x5678
    sc.w a3, t2, (t0)
    CHECK a3, 0, 24
    lw t3, 0(t0)
    CHECK t3, 0x5678, 25
    li t2, 0x9999
    sc.w a3, t2, (t0)
    CHECK a3, 1, 26
    lw t3, 0(t0)
    CHECK t3, 0x5678, 27

    // sc to another address than the reserved one fails
    la t0, data
    lr.w a2, (t0)
    addi t4, t0, 4
    sc.w a3, t2, (t4)
    CHECK a3, 1, 28
    sc.w a3, t2, (t0)
    CHECK a3, 1, 29

    // intervening store to the reserved address
    lr.w a2, (t0)
    li t1, 0x42
    sw t1, 0(t0)
    li t2, 0x9999
    sc.w a3, t2, (t0)
    CHECK a3, 1, 30
    lw t3, 0(t0)
    CHECK t3, 0x42, 31

    // misaligned amo: cause 6, mtval = address, rd untouched
    la t0, data
    addi t0, t0, 2
    li a2, 0x77
    li t2, 1
    EXPECT_TRAP 1f
    amoadd.w a2, t2, (t0)
1:
    CHECK s1, 6, 32
    CHECK_REG s2, t0, 33
    CHECK a2, 0x77, 34

    // misaligned sc: cause 6
    EXPECT_TRAP 1f
    sc.w a2, t2, (t0)
1:
    CHECK s1, 6, 35

    // misaligned lr: cause 4
    EXPECT_TRAP 1f
    lr.w a2, (t0)
1:
    CHECK s1, 4, 36
    CHECK_REG s2, t0, 37
    CHECK a2, 0x77, 38

    PASS

    .bss
    .balign 16
data:
    .space 16
