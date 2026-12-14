// misaligned accesses: allowed inside a page, split into per byte translations across pages;
// misaligned jump targets trap with cause 0
#include "common.h"

#define V0 0x40000000
#define V1 0x40001000
#define V2 0x40002000

test_main:
    // M-mode misaligned word inside a page
    la t0, page_a
    li t1, 0x11223344
    sw t1, 5(t0)
    lw t2, 5(t0)
    CHECK t2, 0x11223344, 1
    lbu t2, 5(t0)
    CHECK t2, 0x44, 2
    lhu t2, 7(t0)
    CHECK t2, 0x1122, 3

    // misaligned jalr target: cause 0, mtval = target, mepc = the jump, rd not written
    li ra, 0x55
    la t0, jump_target
    addi t0, t0, 2
    EXPECT_TRAP 1f
bad_jalr:
    jalr ra, 0(t0)
1:
    CHECK s1, 0, 4
    CHECK_REG s2, t0, 5
    la t1, bad_jalr
    CHECK_REG s3, t1, 6
    CHECK ra, 0x55, 7

    // misaligned jal target (jal x0, +2)
    EXPECT_TRAP 1f
bad_jal:
    .word 0x0020006f
1:
    CHECK s1, 0, 8
    la t1, bad_jal
    addi t1, t1, 2
    CHECK_REG s2, t1, 9

    // U-mode: V0 -> page_b, V1 -> page_a (physically reversed), V2 unmapped
    MAP_IMAGE
    li t1, V0
    la t2, page_b
    MAP_PAGE t1, t2, (PTE_V | PTE_R | PTE_W | PTE_U)
    li t1, V1
    la t2, page_a
    MAP_PAGE t1, t2, (PTE_V | PTE_R | PTE_W | PTE_U)
    sfence.vma

    // word store/load crossing V0/V1
    EXPECT_TRAP back1
    ENTER_USER user1
user1:
    li t0, V1 - 2
    li t1, 0xAABBCCDD
    sw t1, 0(t0)
    lw a2, 0(t0)
    lhu a3, 1(t0)
    ecall
back1:
    CHECK s1, 8, 10
    CHECK a2, 0xAABBCCDD, 11
    CHECK a3, 0xBBCC, 12
    // bytes landed in the right physical pages
    la t0, page_b
    li t1, 4094
    add t0, t0, t1
    lbu t1, 0(t0)
    CHECK t1, 0xDD, 13
    lbu t1, 1(t0)
    CHECK t1, 0xCC, 14
    la t0, page_a
    lbu t1, 0(t0)
    CHECK t1, 0xBB, 15
    lbu t1, 1(t0)
    CHECK t1, 0xAA, 16

    // crossing into the unmapped V2: load page fault on the second page
    EXPECT_TRAP 1f
    ENTER_USER user2
user2:
    li t0, V2 - 2
    lw t1, 0(t0)
1:
    CHECK s1, 13, 17
    CHECK s2, V2, 18

    // store crossing into V2 faults before writing any byte
    la t0, page_a
    li t1, 4094
    add t0, t0, t1
    sh zero, 0(t0)
    EXPECT_TRAP 1f
    ENTER_USER user3
user3:
    li t0, V2 - 2
    li t1, -1
    sw t1, 0(t0)
1:
    CHECK s1, 15, 19
    CHECK s2, V2, 20
    la t0, page_a
    li t1, 4094
    add t0, t0, t1
    lhu t1, 0(t0)
    CHECK t1, 0, 21

    PASS

    .balign 4
jump_target:
    nop
    nop

    .bss
    .balign 4096
page_a:
    .space 4096
page_b:
    .space 4096
