#include "kernel.h"

void kmain(void)
{
    trap_init();
    kalloc_init();
    vm_init();
    kprintf("mini-rv32os\n");

    uint32_t pages = free_pages();
    // The kernel creates one process. All others come from fork.
    if (proc_create(0) < 0)
    {
        panic("cannot load %s", prog_name(0));
    }

    timer_init();
    scheduler();

    kprintf("all processes done, free pages: %u (at start: %u)\n", free_pages(), pages);
    shutdown(0);
}
