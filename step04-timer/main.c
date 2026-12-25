#include "kernel.h"
#include "riscv.h"

void kmain(void)
{
    trap_init();
    kprintf("mini-rv32os\n");

    timer_init();
    csr_set(mstatus, MSTATUS_MIE); // interrupts on

    for (uint32_t second = 1; second <= 3; second++)
    {
        while (ticks < second * TICK_HZ)
        {
            asm volatile("wfi"); // sleep until an interrupt
        }
        kprintf("second %u: ticks = %u\n", second, ticks);
    }

    shutdown(0);
}
