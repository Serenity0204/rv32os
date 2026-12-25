#include "kernel.h"

// Asks the page table what a U-mode access to va would reach.
static void show(uint32_t *pagetable, uint32_t va, uint32_t perm, const char *access)
{
    uint32_t pa = vm_translate(pagetable, va, perm | PTE_U);
    if (pa != 0)
    {
        kprintf("%s %p -> %p\n", access, (void *)va, (void *)pa);
    }
    else
    {
        kprintf("%s %p -> not allowed\n", access, (void *)va);
    }
}

void kmain(void)
{
    trap_init();
    kalloc_init();
    kprintf("mini-rv32os\n");

    uint32_t pages = free_pages();
    uint32_t *pagetable = vm_create();
    void *code = kalloc();
    void *stack = kalloc();
    assert(pagetable != 0 && code != 0 && stack != 0);
    assert(vm_map(pagetable, USER_BASE, (uint32_t)code, PTE_R | PTE_X | PTE_U) == 0);
    assert(vm_map(pagetable, USER_STACK_TOP - PAGE_SIZE, (uint32_t)stack,
                  PTE_R | PTE_W | PTE_U) == 0);

    kprintf("table %p, code page %p, stack page %p\n", pagetable, code, stack);
    kprintf("pages used: %u\n", pages - free_pages());

    show(pagetable, USER_BASE, PTE_X, "exec ");
    show(pagetable, USER_BASE + 0x123, PTE_R, "read ");
    show(pagetable, USER_BASE, PTE_W, "write");
    show(pagetable, USER_STACK_TOP - 4, PTE_W, "write");
    show(pagetable, USER_STACK_TOP, PTE_R, "read ");
    show(pagetable, 0x80000000, PTE_R, "read "); // the kernel

    vm_free(pagetable);
    kprintf("free pages: %u (at start: %u)\n", free_pages(), pages);
    shutdown(0);
}
