// access faults: physical addresses no bus device claims (load 5, store 7, fetch 1),
// also through a U-mode translation to an unmapped physical page; SysCon reads 0
#include "common.h"

#define RAM_END 0x80800000
#define V 0x40000000

test_main:
    // load from address 0
    EXPECT_TRAP 1f
    lw t0, 0(zero)
1:
    CHECK s1, 5, 1
    CHECK s2, 0, 2

    // store to address 0
    EXPECT_TRAP 1f
    sw t0, 0(zero)
1:
    CHECK s1, 7, 3
    CHECK s2, 0, 4

    // just past the RAM
    li t1, RAM_END
    EXPECT_TRAP 1f
    lb t0, 0(t1)
1:
    CHECK s1, 5, 5
    CHECK s2, RAM_END, 6

    // misaligned word straddling the RAM end: the byte past the end faults
    li t1, RAM_END - 2
    EXPECT_TRAP 1f
    lw t0, 0(t1)
1:
    CHECK s1, 5, 7
    CHECK s2, RAM_END, 8

    // the last RAM word is fine
    li t1, RAM_END - 4
    sw t1, 0(t1)
    lw t0, 0(t1)
    CHECK_REG t0, t1, 9

    // fetch from address 0: mepc = mtval = 0
    EXPECT_TRAP 1f
    jalr zero, 0(zero)
1:
    CHECK s1, 1, 10
    CHECK s2, 0, 11
    CHECK s3, 0, 12

    // SysCon reads 0 and does not fault
    li t1, SYSCON
    lw t0, 0(t1)
    CHECK t0, 0, 13

    // U-mode: V -> physical page 0 (nothing there), mtval = vaddr
    MAP_IMAGE
    li t1, V
    li t2, 0
    MAP_PAGE t1, t2, (PTE_V | PTE_R | PTE_W | PTE_U)
    sfence.vma
    EXPECT_TRAP 1f
    ENTER_USER user_load
user_load:
    li t0, V + 16
    lw t1, 0(t0)
1:
    CHECK s1, 5, 14
    CHECK s2, V + 16, 15
    EXPECT_TRAP 1f
    ENTER_USER user_store
user_store:
    li t0, V + 20
    sw t1, 0(t0)
1:
    CHECK s1, 7, 16
    CHECK s2, V + 20, 17

    PASS
