// PLIC, context 0: priorities, threshold, enables, claim and complete, latched pending, order of two sources
// sources: the disk completion (1, mip is polled) and an RTC alarm that is already due (11, noticed by wfi)
#include "common.h"

#define PLIC 0x0c000000
#define PENDING 0x1000
#define ENABLE 0x2000
#define THRESHOLD 0x200000
#define CLAIM 0x200004
#define DISK 0x10001000
#define DISK_PADDR 0x04
#define DISK_CMD 0x08
#define DISK_STATUS 0x0c
#define DISK_IER 0x14
#define DISK_ISR 0x18
#define RTC 0x10003000
#define RTC_TIME 0x0
#define RTC_ALARM 0x4
#define RTC_IER 0x8
#define RTC_ISR 0xc
#define IRQ_DISK 1
#define IRQ_RTC 11
#define BIT_DISK (1 << IRQ_DISK)
#define BIT_RTC (1 << IRQ_RTC)
#define MIP_MEIP 0x800

.macro SET offset, value
    li t0, PLIC + \offset
    li t1, \value
    sw t1, 0(t0)
.endm

.macro GET reg, offset
    li t0, PLIC + \offset
    lw \reg, 0(t0)
.endm

.macro CHECK_PLIC offset, value, code
    GET t1, \offset
    CHECK t1, \value, \code
.endm

.macro CHECK_MEIP value, code
    csrr t1, mip
    li t2, MIP_MEIP
    and t1, t1, t2
    CHECK t1, \value, \code
.endm

// read block 0 and wait until the transfer is done
.macro DISK_READ
    li s0, DISK
    la t1, buffer
    sw t1, DISK_PADDR(s0)
    li t1, 1
    sw t1, DISK_CMD(s0)
.Lbusy\@:
    lw t1, DISK_STATUS(s0)
    li t2, 2
    beq t1, t2, .Lbusy\@
.endm

// drops the disk line
.macro DISK_ACK
    li s0, DISK
    li t1, 1
    sw t1, DISK_ISR(s0)
.endm

// alarm now + ms
.macro RTC_ARM ms
    li s0, RTC
    lw t1, RTC_TIME(s0)
    li t2, \ms
    add t1, t1, t2
    sw t1, RTC_ALARM(s0)
    li t1, 1
    sw t1, RTC_IER(s0)
.endm

.macro RTC_ACK
    li s0, RTC
    li t1, 1
    sw t1, RTC_ISR(s0)
.endm

test_main:
    // reset: all zero, nothing to claim
    CHECK_PLIC 4 * IRQ_DISK, 0, 1
    CHECK_PLIC PENDING, 0, 2
    CHECK_PLIC ENABLE, 0, 3
    CHECK_PLIC THRESHOLD, 0, 4
    CHECK_PLIC CLAIM, 0, 5
    // three priority bits
    SET 4 * IRQ_DISK, 0xff
    CHECK_PLIC 4 * IRQ_DISK, 7, 6
    SET 4 * IRQ_DISK, 0

    // priority 0 never interrupts, pending shows it all the same
    SET ENABLE, BIT_DISK
    li t0, DISK
    li t1, 1
    sw t1, DISK_IER(t0)
    DISK_READ
    CHECK_PLIC PENDING, BIT_DISK, 7
    CHECK_MEIP 0, 8
    CHECK_PLIC CLAIM, 0, 9
    // the pending words are read-only
    SET PENDING, 0
    CHECK_PLIC PENDING, BIT_DISK, 10

    // the priority has to be above the threshold
    SET 4 * IRQ_DISK, 1
    CHECK_MEIP MIP_MEIP, 11
    SET THRESHOLD, 1
    CHECK_MEIP 0, 12
    SET THRESHOLD, 0
    CHECK_MEIP MIP_MEIP, 13
    // enable bits
    SET ENABLE, 0
    CHECK_MEIP 0, 14
    CHECK_PLIC CLAIM, 0, 15
    SET ENABLE, BIT_DISK
    CHECK_MEIP MIP_MEIP, 16

    // claim ignores the threshold and clears pending and MEIP
    SET THRESHOLD, 7
    CHECK_PLIC CLAIM, IRQ_DISK, 17
    SET THRESHOLD, 0
    CHECK_PLIC PENDING, 0, 18
    // the line is still high: nothing new before complete
    CHECK_MEIP 0, 19
    CHECK_PLIC CLAIM, 0, 20
    // complete: pending again
    SET CLAIM, IRQ_DISK
    CHECK_PLIC PENDING, BIT_DISK, 21
    CHECK_MEIP MIP_MEIP, 22

    // complete is ignored while the source is not enabled
    CHECK_PLIC CLAIM, IRQ_DISK, 23
    SET ENABLE, 0
    SET CLAIM, IRQ_DISK
    SET ENABLE, BIT_DISK
    CHECK_PLIC PENDING, 0, 24
    CHECK_MEIP 0, 25
    // the line dropped before complete: not pending
    DISK_ACK
    SET CLAIM, IRQ_DISK
    CHECK_PLIC PENDING, 0, 26

    // pending latches: it stays when the line drops, until claimed
    DISK_READ
    DISK_ACK
    CHECK_PLIC PENDING, BIT_DISK, 27
    CHECK_MEIP MIP_MEIP, 28
    CHECK_PLIC CLAIM, IRQ_DISK, 29
    SET CLAIM, IRQ_DISK
    CHECK_PLIC PENDING, 0, 30
    CHECK_MEIP 0, 31

    // wfi does not wait for a source the PLIC would not deliver (an alarm a minute ahead would time the test out)
    li t0, MIP_MEIP
    csrw mie, t0
    RTC_ARM 60000
    wfi
    SET ENABLE, BIT_RTC
    wfi
    SET 4 * IRQ_RTC, 1
    SET THRESHOLD, 1
    wfi
    SET THRESHOLD, 0
    CHECK_MEIP 0, 32

    // two sources, same priority: the lower id first
    RTC_ARM 0
    wfi
    CHECK_MEIP MIP_MEIP, 33
    SET ENABLE, (BIT_DISK | BIT_RTC)
    DISK_READ
    DISK_ACK
    RTC_ACK
    CHECK_PLIC PENDING, (BIT_DISK | BIT_RTC), 34
    CHECK_PLIC CLAIM, IRQ_DISK, 35
    CHECK_MEIP MIP_MEIP, 36
    CHECK_PLIC CLAIM, IRQ_RTC, 37
    CHECK_PLIC CLAIM, 0, 38
    CHECK_MEIP 0, 39
    SET CLAIM, IRQ_DISK
    SET CLAIM, IRQ_RTC

    // the higher priority first
    SET 4 * IRQ_RTC, 2
    SET ENABLE, BIT_RTC
    RTC_ARM 0
    wfi
    SET ENABLE, (BIT_DISK | BIT_RTC)
    DISK_READ
    DISK_ACK
    RTC_ACK
    // only the higher one is above the threshold
    SET THRESHOLD, 1
    CHECK_MEIP MIP_MEIP, 40
    CHECK_PLIC CLAIM, IRQ_RTC, 41
    CHECK_MEIP 0, 42
    CHECK_PLIC CLAIM, IRQ_DISK, 43
    SET CLAIM, IRQ_RTC
    SET CLAIM, IRQ_DISK
    CHECK_PLIC PENDING, 0, 44

    // a source in service cannot wake wfi either
    SET THRESHOLD, 0
    RTC_ARM 0
    wfi
    CHECK_PLIC CLAIM, IRQ_RTC, 45
    RTC_ACK
    RTC_ARM 60000
    wfi
    CHECK_MEIP 0, 46
    PASS

    .bss
    .balign 4
buffer:
    .space 4096
