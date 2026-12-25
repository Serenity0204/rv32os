#include "kernel.h"
#include "riscv.h"

// CLINT: the timer of the QEMU virt machine. mtime counts up at 10 MHz.
// A timer interrupt is pending while mtime >= mtimecmp.
#define CLINT_MTIMECMP ((volatile uint32_t *)0x02004000) // hart 0
#define CLINT_MTIME ((volatile uint32_t *)0x0200bff8)
#define MTIME_HZ 10000000
#define TICK_INTERVAL (MTIME_HZ / TICK_HZ)

volatile uint32_t ticks;
static uint64_t next_tick; // the mtime value of the next interrupt

// Both registers are 64 bits wide, and we can only access 32 bits at a time.
static uint64_t read_mtime(void)
{
    uint32_t high, low;

    // Try again if the low half overflowed between the two reads.
    do
    {
        high = CLINT_MTIME[1];
        low = CLINT_MTIME[0];
    } while (CLINT_MTIME[1] != high);

    return ((uint64_t)high << 32) | low;
}

static void write_mtimecmp(uint64_t value)
{
    // Make the high half huge first, so no half-written value is in the past.
    CLINT_MTIMECMP[1] = 0xffffffff;
    CLINT_MTIMECMP[0] = (uint32_t)value;
    CLINT_MTIMECMP[1] = (uint32_t)(value >> 32);
}

void timer_init(void)
{
    next_tick = read_mtime() + TICK_INTERVAL;
    write_mtimecmp(next_tick);
    csr_set(mie, MIE_MTIE);
}

void timer_intr(void)
{
    ticks++;
    wakeup((void *)&ticks); // for sys_sleep

    // Moving mtimecmp into the future also clears the pending interrupt.
    next_tick += TICK_INTERVAL;
    write_mtimecmp(next_tick);
}
