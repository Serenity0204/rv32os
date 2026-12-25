#include "kernel.h"

void kmain(void)
{
    trap_init();
    kalloc_init();
    kprintf("mini-rv32os\n");
    kprintf("free pages: %u\n", free_pages());

    uint32_t *a = kalloc();
    uint32_t *b = kalloc();
    assert(a != 0 && b != 0);
    kprintf("a = %p, b = %p\n", a, b);
    kprintf("free pages: %u\n", free_pages());

    a[0] = 1234;
    kfree(a);
    uint32_t *c = kalloc(); // the page just freed comes back first
    kprintf("c = %p, c[0] = %u\n", c, c[0]);

    kfree(b);
    kfree(c);
    kprintf("free pages: %u\n", free_pages());

    shutdown(0);
}
