#include "kernel.h"

// The parts of the ELF format a loader needs (32-bit).
struct elf_header
{
    uint8_t ident[16]; // 0x7f 'E' 'L' 'F', class, byte order, ...
    uint16_t type, machine;
    uint32_t version, entry, phoff, shoff, flags;
    uint16_t ehsize, phentsize, phnum, shentsize, shnum, shstrndx;
};

struct program_header
{
    uint32_t type, offset, vaddr, paddr, filesz, memsz, flags, align;
};

#define ET_EXEC 2
#define EM_RISCV 243
#define PT_LOAD 1
#define PF_X 1
#define PF_W 2
#define MAX_PROGRAM_HEADERS 16

// Segments must end below the stack, leaving one unmapped page in between.
#define USER_LIMIT (USER_STACK_TOP - (USER_STACK_PAGES + 1) * PAGE_SIZE)

static int read_exact(int ino, void *buf, uint32_t off, uint32_t n)
{
    return prog_read(ino, buf, off, n) == (int)n ? 0 : -1;
}

// Every number here comes from the file, so none of them is trusted.
static int load_segment(uint32_t *pagetable, int ino, const struct program_header *ph)
{
    // Written so that no addition can overflow.
    if (ph->vaddr % PAGE_SIZE != 0 || ph->vaddr < USER_BASE || ph->vaddr > USER_LIMIT ||
        ph->memsz > USER_LIMIT - ph->vaddr || ph->filesz > ph->memsz)
    {
        return -1;
    }

    uint32_t perm = PTE_U | PTE_R;
    if (ph->flags & PF_W)
    {
        perm |= PTE_W;
    }
    if (ph->flags & PF_X)
    {
        perm |= PTE_X;
    }

    for (uint32_t off = 0; off < ph->memsz; off += PAGE_SIZE)
    {
        uint32_t va = ph->vaddr + off;
        if (vm_translate(pagetable, va, 0) != 0)
        {
            return -1; // two segments overlap
        }

        void *page = kalloc(); // zeroed, which takes care of .bss
        if (page == 0)
        {
            return -1;
        }
        if (vm_map(pagetable, va, (uint32_t)page, perm) < 0)
        {
            kfree(page);
            return -1;
        }

        // From here on the caller's vm_free() releases the page.
        if (off < ph->filesz)
        {
            uint32_t n = ph->filesz - off < PAGE_SIZE ? ph->filesz - off : PAGE_SIZE;
            if (read_exact(ino, page, ph->offset + off, n) < 0)
            {
                return -1;
            }
        }
    }
    return 0;
}

// Loads program ino into pagetable and stores its first instruction in *entry.
// Returns -1 if the file is not a program we can run.
int elf_load(uint32_t *pagetable, int ino, uint32_t *entry)
{
    struct elf_header eh;
    if (read_exact(ino, &eh, 0, sizeof(eh)) < 0)
    {
        return -1;
    }
    if (eh.ident[0] != 0x7f || eh.ident[1] != 'E' || eh.ident[2] != 'L' || eh.ident[3] != 'F' ||
        eh.ident[4] != 1 /* 32-bit */ || eh.ident[5] != 1 /* little endian */ ||
        eh.type != ET_EXEC || eh.machine != EM_RISCV ||
        eh.phentsize != sizeof(struct program_header) || eh.phnum > MAX_PROGRAM_HEADERS)
    {
        return -1;
    }

    for (int i = 0; i < eh.phnum; i++)
    {
        struct program_header ph;
        if (read_exact(ino, &ph, eh.phoff + i * sizeof(ph), sizeof(ph)) < 0)
        {
            return -1;
        }
        if (ph.type == PT_LOAD && ph.memsz > 0 && load_segment(pagetable, ino, &ph) < 0)
        {
            return -1;
        }
    }

    *entry = eh.entry;
    return 0;
}
