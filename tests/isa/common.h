// bare-metal ISA test harness: test_main runs in M-mode, PASS exits SysCon 0, a failing CHECK exits with its code

#define SYSCON 0x00100000

#define PTE_V 0x01
#define PTE_R 0x02
#define PTE_W 0x04
#define PTE_X 0x08
#define PTE_U 0x10
#define PTE_G 0x20
#define PTE_A 0x40
#define PTE_D 0x80
#define SATP_SV32 0x80000000

#define MSTATUS_MIE 0x8
#define MSTATUS_MPIE 0x80
#define MSTATUS_MPP 0x1800

.macro PASS
    li t0, SYSCON
    sw zero, 0(t0)
.Lhang\@:
    j .Lhang\@
.endm

// fail with code unless reg == value (clobbers t5, a0)
.macro CHECK reg, value, code
    li t5, \value
    beq \reg, t5, .Lok\@
    li a0, \code
    j fail
.Lok\@:
.endm

.macro CHECK_REG reg, expected, code
    beq \reg, \expected, .Lok\@
    li a0, \code
    j fail
.Lok\@:
.endm

// next trap resumes in M-mode at label; s1 = -1 shows a missing trap
.macro EXPECT_TRAP label
    la s4, \label
    li s1, -1
.endm

.macro ENTER_USER label
    la t0, \label
    csrw mepc, t0
    li t0, MSTATUS_MPP
    csrc mstatus, t0
    mret
.endm

// satp = Sv32, asid, pt_root (clobbers t3, t4)
.macro SV32_ON asid
    la t3, pt_root
    srli t3, t3, 12
    li t4, (SATP_SV32 | ((\asid) << 22))
    or t3, t3, t4
    csrw satp, t3
.endm

// root PTE of vreg's 4MB region -> preg: megapage leaf, or table pointer if no R/W/X (clobbers t3, t4)
.macro MAP_MEGA vreg, preg, flags
    srli t3, \vreg, 22
    slli t3, t3, 2
    la t4, pt_root
    add t4, t4, t3
    srli t3, \preg, 12
    slli t3, t3, 10
    ori t3, t3, \flags
    sw t3, 0(t4)
.endm

// 4KB leaf vreg -> preg in pt_l2 (all MAP_PAGEs of a test share one 4MB region; clobbers t3, t4)
.macro MAP_PAGE vreg, preg, flags
    srli t3, \vreg, 22
    slli t3, t3, 2
    la t4, pt_root
    add t4, t4, t3
    la t3, pt_l2
    srli t3, t3, 12
    slli t3, t3, 10
    ori t3, t3, PTE_V
    sw t3, 0(t4)
    srli t3, \vreg, 12
    andi t3, t3, 0x3ff
    slli t3, t3, 2
    la t4, pt_l2
    add t4, t4, t3
    srli t3, \preg, 12
    slli t3, t3, 10
    ori t3, t3, \flags
    sw t3, 0(t4)
.endm

// identity map the image with one RWX+U megapage, Sv32 asid 0 (clobbers t1, t3, t4)
.macro MAP_IMAGE
    la t1, _start
    MAP_MEGA t1, t1, (PTE_V | PTE_R | PTE_W | PTE_X | PTE_U | PTE_A | PTE_D)
    SV32_ON 0
    sfence.vma
.endm

    .section .text.init
    .globl _start
_start:
    la t0, trap_handler
    csrw mtvec, t0
    j test_main

// trap: s1 = mcause, s2 = mtval, s3 = mepc, s5 = mstatus, resume in M-mode at s4
    .balign 4
trap_handler:
    csrr s1, mcause
    csrr s2, mtval
    csrr s3, mepc
    csrr s5, mstatus
    csrw mepc, s4
    li t6, MSTATUS_MPP
    csrs mstatus, t6
    mret

// a0 = failing check code
fail:
    li t0, SYSCON
    sw a0, 0(t0)
.Lfail_hang:
    j .Lfail_hang

    .bss
    .balign 4096
pt_root:
    .space 4096
pt_l2:
    .space 4096

    .text
