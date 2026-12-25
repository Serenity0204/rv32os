#include "kernel.h"
#include "riscv.h"

// Sv32 splits a virtual address into VPN[1] (10 bits), VPN[0] (10 bits) and
// the offset in the page (12 bits).
#define VPN1(va) ((va) >> 22)
#define VPN0(va) (((va) >> 12) & 0x3ff)
#define PTE_COUNT 1024

// A page table entry holds a physical page number from bit 10 up.
#define PA_TO_PTE(pa) (((pa) >> 12) << 10)
#define PTE_TO_PA(pte) (((pte) >> 10) << 12)

// Physical memory protection: by default U-mode may touch no physical address
// at all. One entry covering everything opens it; page tables do the rest.
void vm_init(void)
{
    csr_write(pmpaddr0, 0xffffffff);
    csr_write(pmpcfg0, PMP_NAPOT | PMP_R | PMP_W | PMP_X);
}

// Returns the address of the entry for va in the second-level table.
// Without that table: creates it if alloc is set, else returns 0.
static uint32_t *walk(uint32_t *pagetable, uint32_t va, int alloc)
{
    uint32_t *pte = &pagetable[VPN1(va)];
    if ((*pte & PTE_V) == 0)
    {
        if (!alloc)
        {
            return 0;
        }
        uint32_t *table = kalloc();
        if (table == 0)
        {
            return 0;
        }
        // R, W and X all clear: this entry points to the next table.
        *pte = PA_TO_PTE((uint32_t)table) | PTE_V;
    }

    uint32_t *table = (uint32_t *)PTE_TO_PA(*pte);
    return &table[VPN0(va)];
}

uint32_t *vm_create(void)
{
    return kalloc(); // all zero: every entry is invalid
}

// Maps the page at va to the page at pa. Returns -1 when memory is full.
int vm_map(uint32_t *pagetable, uint32_t va, uint32_t pa, uint32_t perm)
{
    assert(va % PAGE_SIZE == 0 && pa % PAGE_SIZE == 0);
    assert((perm & (PTE_R | PTE_W | PTE_X)) != 0);

    uint32_t *pte = walk(pagetable, va, 1);
    if (pte == 0)
    {
        return -1;
    }
    assert((*pte & PTE_V) == 0); // not mapped twice

    *pte = PA_TO_PTE(pa) | perm | PTE_V | PTE_A | PTE_D;
    return 0;
}

// Returns the physical address of va, or 0 if va is not mapped with all of
// the bits in perm.
uint32_t vm_translate(uint32_t *pagetable, uint32_t va, uint32_t perm)
{
    uint32_t *pte = walk(pagetable, va, 0);
    if (pte == 0 || (*pte & PTE_V) == 0 || (*pte & perm) != perm)
    {
        return 0;
    }
    return PTE_TO_PA(*pte) + va % PAGE_SIZE;
}

// Frees every mapped page, the second-level tables and the top table.
void vm_free(uint32_t *pagetable)
{
    for (int i = 0; i < PTE_COUNT; i++)
    {
        if ((pagetable[i] & PTE_V) == 0)
        {
            continue;
        }

        uint32_t *table = (uint32_t *)PTE_TO_PA(pagetable[i]);
        for (int j = 0; j < PTE_COUNT; j++)
        {
            if (table[j] & PTE_V)
            {
                kfree((void *)PTE_TO_PA(table[j]));
            }
        }
        kfree(table);
    }
    kfree(pagetable);
}
