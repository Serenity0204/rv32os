#include "kernel.h"

extern char kernel_end[]; // from kernel.ld

// A free page stores the link to the next free page in its own first bytes,
// so the list needs no memory of its own.
struct free_page
{
    struct free_page *next;
};

static struct free_page *free_list;
static uint32_t free_count;

void kalloc_init(void)
{
    for (uint32_t addr = (uint32_t)kernel_end; addr < RAM_END; addr += PAGE_SIZE)
    {
        kfree((void *)addr);
    }
}

void kfree(void *page)
{
    uint32_t addr = (uint32_t)page;
    assert(addr % PAGE_SIZE == 0);
    assert(addr >= (uint32_t)kernel_end && addr < RAM_END);

    struct free_page *p = page;
    p->next = free_list;
    free_list = p;
    free_count++;
}

void *kalloc(void)
{
    struct free_page *p = free_list;
    if (p == 0)
    {
        return 0;
    }
    free_list = p->next;
    free_count--;

    // Cleared here, when a page is used, not for all of RAM at boot.
    memset(p, 0, PAGE_SIZE);
    return p;
}

uint32_t free_pages(void)
{
    return free_count;
}
