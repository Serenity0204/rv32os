#include "kernel.h"

extern char kernel_end[]; // from kernel.ld

static int boot_count; // not initialized, so it lives in .bss

void kmain(void)
{
    // boot.S cleared .bss, so this must be zero.
    assert(boot_count == 0);
    boot_count++;

    kprintf("mini-rv32os\n");
    kprintf("Hello from the kernel!\n");
    kprintf("kernel ends at %p\n", kernel_end);
    kprintf("formats: %d %u %x %s %c %%\n", -42, 3000000000u, 0xbeefu, "string", 'A');

    shutdown(0);
}
