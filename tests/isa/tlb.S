// software TLB: permissions, in place refill, flush page / asid / all, ASID tagging,
// round-robin replacement of 64 entries, empty slots used first, 9 bit masid
#include "common.h"

#define V 0x40000000
#define VX 0x40100000

// U-mode load of V into a2, then back to M (s1 = 8 on success, 13 on a fault)
.macro USER_LOAD_V label
    EXPECT_TRAP .Lback\@
    li a2, 0
    ENTER_USER \label
.Lback\@:
.endm

test_main:
    // page contents to tell the mappings apart
    la t0, page_a
    li t1, 0x5A5A
    sw t1, 0(t0)
    la t0, page_b
    li t1, 0x6B6B
    sw t1, 0(t0)

    // asid 1: V -> page_a read only
    csrwi masid, 1
    MAP_IMAGE
    li t1, V
    la t2, page_a
    TLB_WRITE t1, t2, (TLB_V | TLB_R)
    USER_LOAD_V load_v
    CHECK s1, 8, 1
    CHECK a2, 0x5A5A, 2

    // store to a read-only entry: store page fault, mtval = vaddr
    EXPECT_TRAP 1f
    ENTER_USER store_v
1:
    CHECK s1, 15, 3
    CHECK s2, V + 8, 4

    // refill of the same vpn/asid replaces the entry: now writable
    li t1, V
    la t2, page_a
    TLB_WRITE t1, t2, (TLB_V | TLB_R | TLB_W)
    EXPECT_TRAP 1f
    ENTER_USER store_v
1:
    CHECK s1, 8, 5
    la t0, page_a
    lw t1, 8(t0)
    CHECK t1, 0x77, 6

    // execute permission: VX -> code page of user_code without X faults on fetch
    li t1, VX
    la t2, user_code
    TLB_WRITE t1, t2, (TLB_V | TLB_R)
    EXPECT_TRAP 1f
    ENTER_USER VX
1:
    CHECK s1, 12, 7
    CHECK s2, VX, 8
    CHECK s3, VX, 9
    li t1, VX
    la t2, user_code
    TLB_WRITE t1, t2, (TLB_V | TLB_R | TLB_X)
    EXPECT_TRAP 1f
    ENTER_USER VX
1:
    CHECK s1, 8, 10
    CHECK a5, 0x99, 11

    // asid 2 does not see the asid 1 entry
    csrwi masid, 2
    MAP_IMAGE
    USER_LOAD_V load_v
    CHECK s1, 13, 12
    CHECK s2, V, 13

    // same vpn, different asid, different page
    li t1, V
    la t2, page_b
    TLB_WRITE t1, t2, (TLB_V | TLB_R)
    USER_LOAD_V load_v
    CHECK s1, 8, 14
    CHECK a2, 0x6B6B, 15

    // back to asid 1
    csrwi masid, 1
    USER_LOAD_V load_v
    CHECK s1, 8, 16
    CHECK a2, 0x5A5A, 17

    // flush asid 1: its V entry is gone, asid 2 keeps its own
    li t0, TLB_CMD_FLUSH_ASID
    csrw mtlbcmd, t0
    MAP_IMAGE
    USER_LOAD_V load_v
    CHECK s1, 13, 18
    csrwi masid, 2
    USER_LOAD_V load_v
    CHECK s1, 8, 19
    CHECK a2, 0x6B6B, 20

    // flush page V in asid 2 (the code pages stay)
    li t0, V >> 12
    csrw mtlbvpn, t0
    li t0, TLB_CMD_FLUSH_PAGE
    csrw mtlbcmd, t0
    USER_LOAD_V load_v
    CHECK s1, 13, 21

    // flush all: even the code pages fault (instruction page fault on entry)
    li t1, V
    la t2, page_b
    TLB_WRITE t1, t2, (TLB_V | TLB_R)
    li t0, TLB_CMD_FLUSH_ALL
    csrw mtlbcmd, t0
    USER_LOAD_V load_v
    CHECK s1, 12, 22

    // round-robin: 64 writes of distinct pages fill the TLB, the 65th (rr_code page) evicts the first
    csrwi masid, 3
    li t1, V
    la t2, page_a
    li t4, 64
2:
    TLB_WRITE t1, t2, (TLB_V | TLB_R)
    li t0, 4096
    add t1, t1, t0
    addi t4, t4, -1
    bnez t4, 2b
    la t1, rr_code
    TLB_WRITE t1, t1, (TLB_V | TLB_R | TLB_X)
    EXPECT_TRAP 1f
    ENTER_USER rr_code
1:
    // the second entry (V + 4K) survived, the first (V) was the victim
    CHECK s1, 13, 23
    CHECK s2, V, 24
    CHECK a2, 0x5A5A, 25

    // empty slot first: asid 4 fills slots 0-31, asid 5 slots 32-63, then asid 5 is flushed.
    // the next 32 asid 4 writes must take the freed slots, round-robin would evict asid 4's own V first
    li t0, TLB_CMD_FLUSH_ALL
    csrw mtlbcmd, t0
    csrwi masid, 4
    li t1, V
    la t2, page_a
    li t4, 32
2:
    TLB_WRITE t1, t2, (TLB_V | TLB_R)
    li t0, 4096
    add t1, t1, t0
    addi t4, t4, -1
    bnez t4, 2b
    csrwi masid, 5
    li t1, V
    li t4, 32
2:
    TLB_WRITE t1, t2, (TLB_V | TLB_R)
    li t0, 4096
    add t1, t1, t0
    addi t4, t4, -1
    bnez t4, 2b
    li t0, TLB_CMD_FLUSH_ASID
    csrw mtlbcmd, t0
    csrwi masid, 4
    la t1, empty_code
    TLB_WRITE t1, t1, (TLB_V | TLB_R | TLB_X)
    li t1, V + 32 * 4096
    li t4, 31
2:
    TLB_WRITE t1, t2, (TLB_V | TLB_R)
    li t0, 4096
    add t1, t1, t0
    addi t4, t4, -1
    bnez t4, 2b
    EXPECT_TRAP 1f
    ENTER_USER empty_code
1:
    // the first and last of the original asid 4 entries still hit
    CHECK s1, 8, 26
    CHECK a2, 0x5A5A, 27
    CHECK a3, 0x5A5A, 28

    // masid is WARL, only the low 9 bits are kept
    li t0, 0x12345
    csrw masid, t0
    csrr t1, masid
    CHECK t1, 0x145, 29

    PASS

load_v:
    li t0, V
    lw a2, 0(t0)
    ecall

store_v:
    li t0, V
    li t1, 0x77
    sw t1, 8(t0)
    ecall

    // own pages so a single TLB entry covers each
    .balign 4096
user_code:
    li a5, 0x99
    ecall

    .balign 4096
rr_code:
    li t0, V + 4096
    lw a2, 0(t0)
    li t0, V
    lw t1, 0(t0)
    ecall

    .balign 4096
empty_code:
    li t0, V
    lw a2, 0(t0)
    li t0, V + 31 * 4096
    lw a3, 0(t0)
    ecall

    .bss
    .balign 4096
page_a:
    .space 4096
page_b:
    .space 4096
