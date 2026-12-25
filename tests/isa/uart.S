// UART receive: IER.ERBFI raises the line while a byte is buffered or stdin ended (LSR.EOF = bit 7, custom),
// the PLIC turns it into MEIP
// stdin is tests/isa/uart.in = "ab\n" (scripts/run_isa_tests.sh)
#include "common.h"

#define UART 0x10000000
#define UART_RBR 0
#define UART_IER 1
#define UART_LSR 5
#define LSR_DR 0x01
#define LSR_EOF 0x80
#define IER_ERBFI 1
#define MIP_MEIP 0x800
#define CAUSE_EXTERNAL 0x8000000b
#define PLIC 0x0c000000
#define PLIC_ENABLE 0x2000
#define PLIC_CLAIM 0x200004
#define IRQ_UART 10

test_main:
    la t0, uart_handler
    csrw mtvec, t0
    li s0, UART

    lbu t1, UART_IER(s0)
    CHECK t1, 0, 1
    csrr t1, mip
    li t2, MIP_MEIP
    and t1, t1, t2
    CHECK t1, 0, 2

    // MEIE on but IER off: nothing can wake wfi, it is a nop (no hang, stdin untouched)
    li t0, MIP_MEIP
    csrw mie, t0
    csrw mstatus, zero
    EXPECT_TRAP 1f
    wfi
    CHECK s1, -1, 3
    csrr t1, mip
    li t2, MIP_MEIP
    and t1, t1, t2
    CHECK t1, 0, 4
1:

    // IER on, but the source is not enabled at the PLIC: the UART still cannot wake, wfi is a nop
    li t1, IER_ERBFI
    sb t1, UART_IER(s0)
    lbu t1, UART_IER(s0)
    CHECK t1, IER_ERBFI, 5
    EXPECT_TRAP 1f
    wfi
    CHECK s1, -1, 25
    csrr t1, mip
    li t2, MIP_MEIP
    and t1, t1, t2
    CHECK t1, 0, 26
1:
    // source 10: priority 1, enabled in context 0 (threshold is 0 after reset)
    li t0, PLIC
    li t1, 1
    sw t1, 4 * IRQ_UART(t0)
    li t0, PLIC + PLIC_ENABLE
    li t1, 1 << IRQ_UART
    sw t1, 0(t0)

    // MIE = 0: wfi reads host stdin and wakes with MEIP pending, no trap
    EXPECT_TRAP 1f
    wfi
    CHECK s1, -1, 6
    csrr t1, mip
    li t2, MIP_MEIP
    and t1, t1, t2
    CHECK t1, MIP_MEIP, 7
1:

    // MIE on: the external interrupt is taken before the next instruction
    EXPECT_TRAP back1
    li t0, MSTATUS_MIE
    csrs mstatus, t0
after_enable:
    nop
    li a0, 8
    j fail
back1:
    li t0, CAUSE_EXTERNAL
    CHECK_REG s1, t0, 9
    la t0, after_enable
    CHECK_REG s3, t0, 10
    li t2, MIP_MEIP
    and t1, s6, t2
    CHECK t1, MIP_MEIP, 11
    CHECK s7, IRQ_UART, 27
    // the claim alone clears MEIP
    li t2, MIP_MEIP
    and t1, s8, t2
    CHECK t1, 0, 28
    // the handler masked the UART: completing raises nothing although the bytes are still buffered
    csrr t1, mip
    li t2, MIP_MEIP
    and t1, t1, t2
    CHECK t1, 0, 12
    csrw mstatus, zero

    lbu t1, UART_LSR(s0)
    andi t1, t1, (LSR_DR | LSR_EOF)
    CHECK t1, LSR_DR, 13
    lbu t1, UART_RBR(s0)
    CHECK t1, 97, 14
    lbu t1, UART_RBR(s0)
    CHECK t1, 98, 15
    lbu t1, UART_RBR(s0)
    CHECK t1, 10, 16

    // FIFO empty, IER on: wfi waits until host stdin ends, end of input raises MEIP too
    li t1, IER_ERBFI
    sb t1, UART_IER(s0)
    EXPECT_TRAP 1f
    wfi
    CHECK s1, -1, 17
    csrr t1, mip
    li t2, MIP_MEIP
    and t1, t1, t2
    CHECK t1, MIP_MEIP, 18
1:
    lbu t1, UART_LSR(s0)
    andi t1, t1, (LSR_DR | LSR_EOF)
    CHECK t1, LSR_EOF, 19
    lbu t1, UART_RBR(s0)
    CHECK t1, 0, 20
    lbu t1, UART_LSR(s0)
    andi t1, t1, (LSR_DR | LSR_EOF)
    CHECK t1, LSR_EOF, 21
    csrr t1, mip
    li t2, MIP_MEIP
    and t1, t1, t2
    CHECK t1, MIP_MEIP, 22
    // completed while the line is still high: pending again
    li t0, PLIC + PLIC_CLAIM
    lw t1, 0(t0)
    CHECK t1, IRQ_UART, 29
    li t1, IRQ_UART
    sw t1, 0(t0)
    csrr t1, mip
    li t2, MIP_MEIP
    and t1, t1, t2
    CHECK t1, MIP_MEIP, 30
    // the line drops, what is pending stays until claimed
    sb zero, UART_IER(s0)
    csrr t1, mip
    li t2, MIP_MEIP
    and t1, t1, t2
    CHECK t1, MIP_MEIP, 31
    li t0, PLIC + PLIC_CLAIM
    lw t1, 0(t0)
    CHECK t1, IRQ_UART, 32
    li t1, IRQ_UART
    sw t1, 0(t0)
    csrr t1, mip
    li t2, MIP_MEIP
    and t1, t1, t2
    CHECK t1, 0, 23
    EXPECT_TRAP 1f
    wfi
    CHECK s1, -1, 24
1:
    PASS

// s1 = mcause, s3 = mepc, s6 = mip, s7 = claimed source, s8 = mip after the claim
// claims, masks the UART so the source does not pend again, completes, resumes at s4
    .balign 4
uart_handler:
    csrr s1, mcause
    csrr s3, mepc
    csrr s6, mip
    li t6, PLIC + PLIC_CLAIM
    lw s7, 0(t6)
    csrr s8, mip
    li t0, UART
    sb zero, UART_IER(t0)
    sw s7, 0(t6)
    csrw mepc, s4
    li t6, MSTATUS_MPP
    csrs mstatus, t6
    mret
