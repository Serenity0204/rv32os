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
    int from_user = (tf->mstatus & MSTATUS_MPP) == 0;

    if (cause == (CAUSE_INTERRUPT | IRQ_M_TIMER))
    {
        timer_intr();
        if (from_user)
        {
            yield(); // the time slice is over
        }
        return;
    }

    if (cause == (CAUSE_INTERRUPT | IRQ_M_EXTERNAL))
    {
        plic_intr();
        return;
    }

    // The kernel itself must not cause exceptions: that is a kernel bug.
    if (!from_user)
    {
        panic("trap in the kernel: cause=%u pc=%p mtval=%p", cause, (void *)tf->mepc,
              (void *)csr_read(mtval));
    }

    if (cause == CAUSE_USER_ECALL)
    {
        tf->mepc += 4; // continue after the ecall
        syscall(tf);
        return;
    }

    kprintf("pid %d: killed: cause=%u pc=%p mtval=%p\n", current->pid, cause,
            (void *)tf->mepc, (void *)csr_read(mtval));
    proc_exit(-1);
}
