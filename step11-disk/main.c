#include "kernel.h"

void kmain(void)
{
    trap_init();
    kalloc_init();
    vm_init();
    plic_init();
    uart_init();
    virtio_init();
    kprintf("mini-rv32os\n");

    // No process runs yet, so this read is polled.
    char *block = kalloc();
    if (disk_rw(0, block, 0) == 0)
    {
        kprintf("block 0: %s", block);
    }
    kfree(block);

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
