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

    // No process runs yet, so these disk reads are polled.
    if (fs_init() < 0)
    {
        panic("no file system on the disk");
    }

    uint32_t pages = free_pages();
    // The kernel creates one process. All others come from fork.
    fs_lock();
    int ino = fs_lookup("init");
    fs_unlock();
    if (proc_create(ino) < 0)
    {
        panic("cannot start init");
    }

    timer_init();
    scheduler();

    kprintf("all processes done, free pages: %u (at start: %u)\n", free_pages(), pages);
    shutdown(0);
}
