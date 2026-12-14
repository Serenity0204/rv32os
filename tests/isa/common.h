// shared harness for the bare-metal ISA tests (include once at the top of a test .S)
// a test defines test_main, runs in M-mode and ends with PASS or a failing CHECK.
// pass = SysCon exit code 0, a failing CHECK exits with its code.

#define SYSCON 0x00100000

// custom TLB CSRs
#define mtlbvpn 0x7c0
#define mtlbdata 0x7c1
#define mtlbcmd 0x7c2
#define masid 0x7c3

#define TLB_V 1
#define TLB_R 2
#define TLB_W 4
#define TLB_X 8
#define TLB_CMD_WRITE 1
#define TLB_CMD_FLUSH_PAGE 2
#define TLB_CMD_FLUSH_ASID 3
#define TLB_CMD_FLUSH_ALL 4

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

// TLB entry for the page of vreg -> page of preg with flags, in the current masid (clobbers t3)
.macro TLB_WRITE vreg, preg, flags
    srli t3, \vreg, 12
    csrw mtlbvpn, t3
    srli t3, \preg, 12
    slli t3, t3, 12
    ori t3, t3, \flags
    csrw mtlbdata, t3
    li t3, TLB_CMD_WRITE
    csrw mtlbcmd, t3
.endm

// identity map every page of the test image RWX in the current masid (clobbers t1, t3, t4)
.macro MAP_IMAGE
    la t1, _start
    la t4, _end
.Lmap\@:
    TLB_WRITE t1, t1, (TLB_V | TLB_R | TLB_W | TLB_X)
    li t3, 4096
    add t1, t1, t3
    bltu t1, t4, .Lmap\@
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

    .text
