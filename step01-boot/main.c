#include "kernel.h"

void kmain(void)
{
    uart_puts("mini-rv32os\n");
    uart_puts("Hello from the kernel!\n");
}
