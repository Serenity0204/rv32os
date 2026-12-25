#include "kernel.h"

void kmain(void)
{
    trap_init();
    kalloc_init();
    vm_init();
    kprintf("mini-rv32os\n");

    uint32_t pages = free_pages();
    for (int ino = 0; ino < prog_count(); ino++)
    {
        int pid = proc_create(ino);
        if (pid < 0)
        {
            kprintf("cannot load %s\n", prog_name(ino));
            continue;
        }
        kprintf("pid %d: %s\n", pid, prog_name(ino));
    }

    timer_init();
    scheduler();

    kprintf("all processes done, free pages: %u (at start: %u)\n", free_pages(), pages);
    shutdown(0);
}
