#include "kernel.h"
#include "riscv.h"

void trap_vector(void); // trap.S

void trap_init(void)
{
    csr_write(mtvec, (uint32_t)trap_vector);
}

void trap_handler(struct trapframe *tf)
{
    uint32_t cause = csr_read(mcause);

    if (cause == (CAUSE_INTERRUPT | IRQ_M_TIMER))
    {
        timer_intr();
        if (current != 0)
        {
            yield(); // the time slice is over
        }
        return;
    }

    if (cause == CAUSE_BREAKPOINT)
    {
        kprintf("breakpoint at %p, skipping it\n", (void *)tf->mepc);
        // mepc points at the ebreak itself. Without this we would loop forever.
        tf->mepc += 4;
        return;
    }

    panic("unexpected trap: cause=%u pc=%p mtval=%p", cause, (void *)tf->mepc,
          (void *)csr_read(mtval));
}
