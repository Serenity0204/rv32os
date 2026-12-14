// shared harness for the bare-metal ISA tests (include once at the top of a test .S)
// a test defines test_main, runs in M-mode and ends with PASS or a failing CHECK.
// pass = SysCon exit code 0, a failing CHECK exits with its code.

#define SYSCON 0x00100000

// Sv32 PTE bits and satp MODE (gas knows satp and sfence.vma)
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

// power off with exit code 0
.macro PASS
    li t0, SYSCON
    sw zero, 0(t0)
.Lhang\@:
    j .Lhang\@
.endm

// exit with code unless reg == value (clobbers t5, a0)
.macro CHECK reg, value, code
    li t5, \value
    beq \reg, t5, .Lok\@
    li a0, \code
    j fail
.Lok\@:
.endm

// same with the expected value in a register
.macro CHECK_REG reg, expected, code
    beq \reg, \expected, .Lok\@
    li a0, \code
    j fail
.Lok\@:
.endm

// the next trap resumes in M-mode at label, s1 = mcause is reset to -1 so a missing trap is visible
.macro EXPECT_TRAP label
    la s4, \label
    li s1, -1
.endm

// mret to label in U-mode
.macro ENTER_USER label
    la t0, \label
    csrw mepc, t0
    li t0, MSTATUS_MPP
    csrc mstatus, t0
    mret
.endm

// satp = Sv32, asid, root pt_root (clobbers t3, t4)
.macro SV32_ON asid
    la t3, pt_root
    srli t3, t3, 12
    li t4, (SATP_SV32 | ((\asid) << 22))
    or t3, t3, t4
    csrw satp, t3
.endm

// root PTE of vreg's 4MB region: a megapage leaf to the page of preg (4MB aligned for a valid one),
// or with no R/W/X a pointer to the table at preg (clobbers t3, t4)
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

// 4KB leaf vreg -> page of preg in pt_l2, the root PTE of vreg's region points at pt_l2:
// every MAP_PAGE of a test shares one 4MB region (clobbers t3, t4)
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

// identity map the test image (RWX, U, A and D set) with one megapage at the RAM base, Sv32 with asid 0, full fence (clobbers t1, t3, t4)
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

// records the trap in s1 = mcause, s2 = mtval, s3 = mepc, s5 = mstatus and resumes in M-mode at s4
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

// page tables of the Sv32 macros: a root and one second level table (zero at load)
    .bss
    .balign 4096
pt_root:
    .space 4096
pt_l2:
    .space 4096

    .text
