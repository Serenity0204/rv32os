#include "kernel.h"

void kmain(void)
{
    trap_init();
    kprintf("mini-rv32os\n");

    kprintf("before ebreak\n");
    asm volatile("ebreak");
    kprintf("after ebreak\n");

    // All ones is not a valid instruction.
    asm volatile(".word 0xffffffff");
    kprintf("not reached\n");
}
