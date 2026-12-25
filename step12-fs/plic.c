#include "kernel.h"
#include "riscv.h"

// PLIC: collects the interrupts of the devices and hands them to a hart.
// These are the registers for M-mode of hart 0.
#define PLIC_BASE 0x0c000000
#define PLIC_REG(offset) (*(volatile uint32_t *)(PLIC_BASE + (offset)))
#define PLIC_PRIORITY(irq) PLIC_REG(4 * (irq))
#define PLIC_ENABLE PLIC_REG(0x2000)      // one bit per interrupt, 0 to 31
#define PLIC_THRESHOLD PLIC_REG(0x200000) // lower priorities are ignored
#define PLIC_CLAIM PLIC_REG(0x200004)

void plic_init(void)
{
    PLIC_THRESHOLD = 0;
    csr_set(mie, MIE_MEIE);
}

void plic_enable(int irq)
{
    PLIC_PRIORITY(irq) = 1; // 0 would mean never
    PLIC_ENABLE |= 1u << irq;
}

void plic_intr(void)
{
    // Claim: which device is it? 0 means none.
    int irq = PLIC_CLAIM;
    if (irq == 0)
    {
        return;
    }

    if (irq == UART_IRQ)
    {
        uart_intr();
    }
    else if (irq == virtio_irq)
    {
        virtio_intr();
    }

    // Complete: the device may interrupt again.
    PLIC_CLAIM = irq;
}
