// Sv32: walk, megapages, PTE checks, hardware A/D, TLB caching, ASIDs, sfence.vma, G bit, TLB replacement
#include "common.h"

// 4KB leaves under V live in pt_l2; +0x9000 is the user code page
#define V 0x40000000
#define VRR 0x40100000
#define VMEGA 0x40800000
#define VMIS 0x40C00000
#define VBAD 0x41000000

.macro MAP addr, sym, flags
    li t1, \addr
    la t2, \sym
    MAP_PAGE t1, t2, \flags
.endm

// 64 leaves VRR + i * 4K -> sym (clobbers t0-t4, t6)
.macro MAP_RR sym
    li t1, VRR
    la t2, \sym
    li t0, 64
.Lrr\@:
    MAP_PAGE t1, t2, (PTE_V | PTE_R | PTE_U | PTE_A)
    lui t6, 1
    add t1, t1, t6
    addi t0, t0, -1
    bnez t0, .Lrr\@
.endm

.macro LEAF addr, rd
    li \rd, \addr
    srli t3, \rd, 12
    andi t3, t3, 0x3ff
    slli t3, t3, 2
    la \rd, pt_l2
    add \rd, \rd, t3
    lw \rd, 0(\rd)
.endm

.macro LEAF_PTR addr, rd
    li \rd, \addr
    srli t3, \rd, 12
    andi t3, t3, 0x3ff
    slli t3, t3, 2
    la \rd, pt_l2
    add \rd, \rd, t3
.endm

.macro ROOT addr, rd
    li \rd, \addr
    srli t3, \rd, 22
    slli t3, t3, 2
    la \rd, pt_root
    add \rd, \rd, t3
    lw \rd, 0(\rd)
.endm

.macro LEAF_BITS addr, mask, value, code
    LEAF \addr, t1
    andi t1, t1, \mask
    CHECK t1, \value, \code
.endm

.macro PROBE addr
    li a0, \addr
    li a2, 0
    EXPECT_TRAP .Lp\@
    ENTER_USER user_load
.Lp\@:
.endm

.macro PROBE_REG reg
    mv a0, \reg
    li a2, 0
    EXPECT_TRAP .Lp\@
    ENTER_USER user_load
.Lp\@:
.endm

.macro STORE addr, value
    li a0, \addr
    li a1, \value
    EXPECT_TRAP .Ls\@
    ENTER_USER user_store
.Ls\@:
.endm

.macro FETCH addr
    li a5, 0
    EXPECT_TRAP .Lf\@
    ENTER_USER \addr
.Lf\@:
.endm

.macro TOUCH addr, count
    li a0, \addr
    li a1, \count
    EXPECT_TRAP .Lt\@
    ENTER_USER user_touch
.Lt\@:
.endm

.macro LOAD_OK addr, value, code
    PROBE \addr
    CHECK s1, 8, \code
    CHECK a2, \value, \code
.endm

.macro LOAD_FAULT addr, cause, code
    PROBE \addr
    CHECK s1, \cause, \code
    CHECK s2, \addr, \code
.endm

.macro STORE_FAULT addr, cause, code
    STORE \addr, 0
    CHECK s1, \cause, \code
    CHECK s2, \addr, \code
.endm

test_main:
    la t0, page_a
    li t1, 0x5A5A
    sw t1, 0(t0)
    la t0, page_b
    li t1, 0x6B6B
    sw t1, 0(t0)
    la t0, page_c
    li t1, 0x7C7C
    sw t1, 0(t0)

    la a3, page_a
    PROBE_REG a3
    CHECK s1, 8, 1
    CHECK a2, 0x5A5A, 2
    LOAD_FAULT V, 5, 3

    MAP_IMAGE
    MAP V, page_a, (PTE_V | PTE_R | PTE_U | PTE_A)
    sfence.vma
    EXPECT_TRAP 1f
    li t0, V
    lw t1, 0(t0)
1:
    CHECK s1, 5, 4

    LOAD_OK V, 0x5A5A, 5

    // D. hardware A/D: a read sets A, a store to the clean cached entry re-walks and sets D
    MAP V + 0x5000, page_b, (PTE_V | PTE_R | PTE_W | PTE_U)
    sfence.vma
    LOAD_OK V + 0x5000, 0x6B6B, 6
    LEAF_BITS V + 0x5000, (PTE_A | PTE_D), PTE_A, 7
    STORE V + 0x5010, 0x1234
    CHECK s1, 8, 8
    LEAF_BITS V + 0x5000, (PTE_A | PTE_D), (PTE_A | PTE_D), 9
    la t0, page_b
    lw t1, 0x10(t0)
    CHECK t1, 0x1234, 10
    srli t0, t0, 12
    slli t0, t0, 10
    ori t0, t0, (PTE_V | PTE_R | PTE_W | PTE_U | PTE_A | PTE_D)
    LEAF V + 0x5000, t1
    CHECK_REG t1, t0, 11

    // E. store to a read only page: store page fault, the leaf stays clean
    STORE_FAULT V + 8, 15, 12
    LEAF_BITS V, PTE_D, 0, 13

    MAP V + 0xA000, page_a, (PTE_V | PTE_W | PTE_U)
    sfence.vma
    LOAD_FAULT V + 0xA000, 13, 14
    STORE_FAULT V + 0xA000, 15, 15

    LOAD_FAULT V + 0xE000, 13, 16
    MAP V + 0xE000, page_a, (PTE_R | PTE_W | PTE_U | PTE_A)
    LOAD_FAULT V + 0xE000, 13, 17

    MAP V + 0xB000, page_a, (PTE_V | PTE_R | PTE_A)
    LOAD_FAULT V + 0xB000, 13, 18

    MAP V + 0xC000, page_a, (PTE_V | PTE_U)
    LOAD_FAULT V + 0xC000, 13, 19

    // J. execute needs X (the failed fetch does not set A), then the fetch runs the code and sets A
    MAP V + 0x9000, user_code, (PTE_V | PTE_R | PTE_U)
    sfence.vma
    FETCH V + 0x9000
    CHECK s1, 12, 20
    CHECK s2, V + 0x9000, 21
    MAP V + 0x9000, user_code, (PTE_V | PTE_R | PTE_X | PTE_U)
    li t1, V + 0x9000
    sfence.vma t1, zero
    FETCH V + 0x9000
    CHECK s1, 8, 22
    CHECK a5, 0x99, 23
    LEAF_BITS V + 0x9000, (PTE_A | PTE_D), PTE_A, 24

    MAP V + 0xD000, page_a, (PTE_V | PTE_X | PTE_U | PTE_A)
    LOAD_FAULT V + 0xD000, 13, 25

    // L. megapage: the root PTE is the leaf, the low 22 bits pass through, A is set in the root
    li t1, VMEGA
    li t2, 0x80000000
    MAP_MEGA t1, t2, (PTE_V | PTE_R | PTE_U)
    sfence.vma
    la a3, page_a
    li t0, 0x3FFFFF
    and a3, a3, t0
    li t0, VMEGA
    add a3, a3, t0
    PROBE_REG a3
    CHECK s1, 8, 26
    CHECK a2, 0x5A5A, 27
    ROOT VMEGA, t1
    andi t1, t1, PTE_A
    CHECK t1, PTE_A, 28

    // M. a misaligned superpage is a page fault
    li t1, VMIS
    la t2, page_a
    MAP_MEGA t1, t2, (PTE_V | PTE_R | PTE_U | PTE_A)
    sfence.vma
    LOAD_FAULT VMIS, 13, 29

    // N. the walker cannot read a table outside RAM: access fault of the original access
    li t1, VBAD
    MAP_MEGA t1, zero, PTE_V
    sfence.vma
    LOAD_FAULT VBAD, 5, 30
    STORE_FAULT VBAD, 7, 31
    FETCH VBAD
    CHECK s1, 1, 32
    CHECK s2, VBAD, 33

    // O. a physical address above 32 bits is an access fault
    LEAF_PTR V + 0x8000, t1
    li t2, (0x40000000 | PTE_V | PTE_R | PTE_U | PTE_A)
    sw t2, 0(t1)
    sfence.vma
    LOAD_FAULT V + 0x8000, 5, 34

    MAP V, page_a, (PTE_V | PTE_R | PTE_U | PTE_A)
    sfence.vma
    SV32_ON 1
    LOAD_OK V, 0x5A5A, 35
    // P2. the leaf changes without a fence: the cached translation stays
    MAP V, page_b, (PTE_V | PTE_R | PTE_U | PTE_A)
    LOAD_OK V, 0x5A5A, 36
    csrr t0, satp
    csrw satp, t0
    LOAD_OK V, 0x5A5A, 37
    SV32_ON 2
    LOAD_OK V, 0x6B6B, 38
    SV32_ON 1
    LOAD_OK V, 0x5A5A, 39
    // P5. sfence.vma page, asid 2: only asid 2 re-walks
    MAP V, page_c, (PTE_V | PTE_R | PTE_U | PTE_A)
    li t1, V
    li t0, 2
    sfence.vma t1, t0
    SV32_ON 2
    LOAD_OK V, 0x7C7C, 40
    SV32_ON 1
    LOAD_OK V, 0x5A5A, 41
    MAP V, page_b, (PTE_V | PTE_R | PTE_U | PTE_A)
    li t0, 1
    sfence.vma zero, t0
    LOAD_OK V, 0x6B6B, 42
    SV32_ON 2
    LOAD_OK V, 0x7C7C, 43
    // P7. sfence.vma page, every asid: V is gone everywhere, V + 0x1000 stays cached
    SV32_ON 1
    MAP V + 0x1000, page_b, (PTE_V | PTE_R | PTE_U | PTE_A)
    LOAD_OK V + 0x1000, 0x6B6B, 44
    MAP V, page_a, (PTE_V | PTE_R | PTE_U | PTE_A)
    MAP V + 0x1000, page_c, (PTE_V | PTE_R | PTE_U | PTE_A)
    li t1, V
    sfence.vma t1, zero
    LOAD_OK V, 0x5A5A, 45
    SV32_ON 2
    LOAD_OK V, 0x5A5A, 46
    SV32_ON 1
    LOAD_OK V + 0x1000, 0x6B6B, 47
    MAP V, page_b, (PTE_V | PTE_R | PTE_U | PTE_A)
    sfence.vma
    LOAD_OK V, 0x6B6B, 48
    LOAD_OK V + 0x1000, 0x7C7C, 49
    // P9. x0 means all, a register holding 0 means asid 0 / page 0
    SV32_ON 0
    LOAD_OK V, 0x6B6B, 50
    SV32_ON 1
    LOAD_OK V, 0x6B6B, 51
    MAP V, page_c, (PTE_V | PTE_R | PTE_U | PTE_A)
    li t0, 0
    sfence.vma zero, t0
    SV32_ON 0
    LOAD_OK V, 0x7C7C, 52
    SV32_ON 1
    LOAD_OK V, 0x6B6B, 53
    li t1, 0
    sfence.vma t1, zero
    LOAD_OK V, 0x6B6B, 54
    sfence.vma
    // P10. global entries survive an asid fence and an asid + page fence, a page fence removes them
    MAP V + 0x2000, page_a, (PTE_V | PTE_R | PTE_U | PTE_A | PTE_G)
    sfence.vma
    SV32_ON 1
    LOAD_OK V + 0x2000, 0x5A5A, 55
    MAP V + 0x2000, page_b, (PTE_V | PTE_R | PTE_U | PTE_A | PTE_G)
    SV32_ON 2
    LOAD_OK V + 0x2000, 0x5A5A, 56
    li t0, 2
    sfence.vma zero, t0
    LOAD_OK V + 0x2000, 0x5A5A, 57
    li t1, V + 0x2000
    li t0, 2
    sfence.vma t1, t0
    LOAD_OK V + 0x2000, 0x5A5A, 58
    sfence.vma t1, zero
    LOAD_OK V + 0x2000, 0x6B6B, 59

    LOAD_FAULT V + 0x3000, 13, 60
    MAP V + 0x3000, page_a, (PTE_V | PTE_R | PTE_U | PTE_A)
    LOAD_OK V + 0x3000, 0x5A5A, 61

    // R. a hit that does not allow the access walks again: W added without a fence works, D is set
    MAP V + 0x4000, page_a, (PTE_V | PTE_R | PTE_U | PTE_A)
    sfence.vma
    LOAD_OK V + 0x4000, 0x5A5A, 62
    MAP V + 0x4000, page_a, (PTE_V | PTE_R | PTE_W | PTE_U | PTE_A)
    STORE V + 0x4100, 0x4321
    CHECK s1, 8, 63
    la t0, page_a
    lw t1, 0x100(t0)
    CHECK t1, 0x4321, 64
    LEAF_BITS V + 0x4000, PTE_D, PTE_D, 65

    // S. a misaligned access crossing two pages translates both: A on both for a load, D on both for a store
    MAP V + 0x6000, page_b, (PTE_V | PTE_R | PTE_W | PTE_U)
    MAP V + 0x7000, page_c, (PTE_V | PTE_R | PTE_W | PTE_U)
    sfence.vma
    PROBE V + 0x7000 - 2
    CHECK s1, 8, 66
    LEAF_BITS V + 0x6000, (PTE_A | PTE_D), PTE_A, 67
    LEAF_BITS V + 0x7000, (PTE_A | PTE_D), PTE_A, 68
    STORE V + 0x7000 - 2, 0x11223344
    CHECK s1, 8, 69
    LEAF_BITS V + 0x6000, (PTE_A | PTE_D), (PTE_A | PTE_D), 70
    LEAF_BITS V + 0x7000, (PTE_A | PTE_D), (PTE_A | PTE_D), 71
    la t0, page_b
    li t1, 4094
    add t0, t0, t1
    lbu t1, 0(t0)
    CHECK t1, 0x44, 72
    la t0, page_c
    lbu t1, 1(t0)
    CHECK t1, 0x11, 73

    // T. round-robin: code is slot 0, VRR + 0..62 slots 1..63; VRR + 63 evicts the code, the code walk evicts VRR + 0
    MAP_RR page_a
    sfence.vma
    SV32_ON 3
    TOUCH VRR, 64
    CHECK s1, 8, 74
    MAP_RR page_b
    LOAD_OK VRR + 0x2000, 0x5A5A, 75
    LOAD_OK VRR + 0x3F000, 0x5A5A, 76
    LOAD_OK VRR + 0x1000, 0x5A5A, 77
    LOAD_OK VRR, 0x6B6B, 78
    // this walk took slot 2 (VRR + 1)
    LOAD_OK VRR + 0x1000, 0x6B6B, 79

    // U. empty slots are used before round-robin: freeing asid 5 and walking 31 more asid 4 pages evicts no asid 4 entry
    MAP_RR page_a
    sfence.vma
    SV32_ON 4
    TOUCH VRR, 31
    CHECK s1, 8, 80
    SV32_ON 5
    TOUCH VRR + 0x20000, 31
    CHECK s1, 8, 81
    li t0, 5
    sfence.vma zero, t0
    SV32_ON 4
    TOUCH VRR + 0x1F000, 31
    CHECK s1, 8, 82
    MAP_RR page_b
    LOAD_OK VRR, 0x5A5A, 83
    LOAD_OK VRR + 0x1E000, 0x5A5A, 84
    LOAD_OK VRR + 0x3D000, 0x5A5A, 85

    PASS

user_load:
    lw a2, 0(a0)
    ecall

user_store:
    sw a1, 0(a0)
    ecall

user_touch:
1:
    lw t0, 0(a0)
    lui t1, 1
    add a0, a0, t1
    addi a1, a1, -1
    bnez a1, 1b
    ecall

    .balign 4096
user_code:
    li a5, 0x99
    ecall

    .bss
    .balign 4096
page_a:
    .space 4096
page_b:
    .space 4096
page_c:
    .space 4096
