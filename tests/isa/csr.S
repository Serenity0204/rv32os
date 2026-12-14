// CSR instructions: read/write/set/clear and immediate forms, WARL fields, counters,
// unknown and read-only CSRs, ecall from M, ebreak
#include "common.h"

test_main:
    // csrrw / csrr
    li t0, 0x12345678
    csrw mscratch, t0
    csrr t1, mscratch
    CHECK t1, 0x12345678, 1

    // csrrs returns the old value and sets bits
    li t2, 0xF0000000
    csrrs t1, mscratch, t2
    CHECK t1, 0x12345678, 2
    csrr t1, mscratch
    CHECK t1, 0xF2345678, 3

    // csrrc clears bits
    csrrc t1, mscratch, t2
    csrr t1, mscratch
    CHECK t1, 0x02345678, 4

    // immediate forms
    csrrwi t1, mscratch, 21
    CHECK t1, 0x02345678, 5
    csrrsi t1, mscratch, 8
    csrr t1, mscratch
    CHECK t1, 29, 6
    csrrci t1, mscratch, 1
    csrr t1, mscratch
    CHECK t1, 28, 7

    // fixed id registers
    csrr t1, mhartid
    CHECK t1, 0, 8
    csrr t1, misa
    CHECK t1, 0x40001100, 9

    // mtvec is direct mode only
    csrr t2, mtvec
    ori t0, t2, 3
    csrw mtvec, t0
    csrr t1, mtvec
    CHECK_REG t1, t2, 10

    // mstatus.MPP only holds M or U
    li t0, 0x800
    csrw mstatus, t0
    csrr t1, mstatus
    CHECK t1, 0, 11
    li t0, 0x1888
    csrw mstatus, t0
    csrr t1, mstatus
    CHECK t1, 0x1888, 12
    csrw mstatus, zero

    // mepc is 4 byte aligned
    li t0, 0x80000003
    csrw mepc, t0
    csrr t1, mepc
    CHECK t1, 0x80000000, 13

    // instret counts retired instructions (the reading one is not counted yet)
    csrr t0, minstret
    nop
    csrr t1, minstret
    sub t1, t1, t0
    CHECK t1, 2, 14

    // cycle moves, the user counter shadows the machine one
    csrr t0, cycle
    csrr t1, cycle
    bgeu t0, t1, cycle_bad
    csrr t1, cycleh
    CHECK t1, 0, 15
    csrr t1, instreth
    CHECK t1, 0, 16

    // satp: reset Bare, MODE / 9 bit ASID / 22 bit PPN all implemented (WARL, every value reads back)
    csrr t1, satp
    CHECK t1, 0, 17
    li t0, 0xFFFFFFFF
    csrw satp, t0
    csrr t1, satp
    CHECK t1, 0xFFFFFFFF, 18
    li t0, 0x12345678
    csrrw t1, satp, t0
    csrr t1, satp
    CHECK t1, 0x12345678, 19
    li t0, SATP_SV32
    csrrs t1, satp, t0
    csrr t1, satp
    CHECK t1, 0x92345678, 20
    csrw satp, zero

    // unknown CSR is an illegal instruction, mtval = the instruction
    EXPECT_TRAP 1f
unknown_csr:
    csrr t0, 0x7ff
1:
    CHECK s1, 2, 21
    CHECK s2, 0x7ff022f3, 22
    la t0, unknown_csr
    CHECK_REG s3, t0, 23

    // writing a read-only CSR is illegal, reading it is fine
    EXPECT_TRAP 1f
    csrw mhartid, t0
1:
    CHECK s1, 2, 24
    csrrs t0, mhartid, zero
    csrrs t0, cycle, zero

    // ecall from M
    EXPECT_TRAP 1f
ecall_m:
    ecall
1:
    CHECK s1, 11, 25
    la t0, ecall_m
    CHECK_REG s3, t0, 26
    // MPP = M at trap entry
    li t0, MSTATUS_MPP
    and t1, s5, t0
    CHECK t1, MSTATUS_MPP, 27

    // ebreak, mtval = pc
    EXPECT_TRAP 1f
ebreak_m:
    ebreak
1:
    CHECK s1, 3, 28
    la t0, ebreak_m
    CHECK_REG s2, t0, 29

    PASS

cycle_bad:
    li a0, 30
    j fail
