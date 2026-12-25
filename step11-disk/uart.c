#include "kernel.h"

// The 16550 UART of the QEMU virt machine. Its registers are one byte each.
#define UART_BASE 0x10000000
#define UART_REG(offset) (*(volatile uint8_t *)(UART_BASE + (offset)))

#define UART_THR 0           // transmit holding register (write)
#define UART_RBR 0           // receive buffer register (read)
#define UART_IER 1           // interrupt enable register
#define UART_IER_RX 0x01     // interrupt when a byte has arrived
#define UART_LSR_DR 0x01     // RBR holds a byte
#define UART_LSR 5           // line status register (read)
#define UART_LSR_THRE 0x20   // THR is empty

void uart_init(void)
{
    UART_REG(UART_IER) = UART_IER_RX;
    plic_enable(UART_IRQ);
}

void uart_putc(char c)
{
    while ((UART_REG(UART_LSR) & UART_LSR_THRE) == 0)
    {
    }
    UART_REG(UART_THR) = c;
}

void uart_puts(const char *s)
{
    while (*s != '\0')
    {
        uart_putc(*s++);
    }
}

void uart_intr(void)
{
    while (UART_REG(UART_LSR) & UART_LSR_DR)
    {
        console_input(UART_REG(UART_RBR));
    }
}
