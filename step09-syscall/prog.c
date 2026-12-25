#include "kernel.h"

// The programs are files in a table: number ino, with a name and bytes.
// The rest of the kernel only reads them through the functions below, so a
// disk can take the place of this table later.
extern const char prog_hello_start[], prog_hello_end[]; // progs.S
extern const char prog_sleeper_start[], prog_sleeper_end[];
extern const char prog_badptr_start[], prog_badptr_end[];

static const struct
{
    const char *name;
    const char *start, *end;
} progs[] = {
    {"hello", prog_hello_start, prog_hello_end},
    {"sleeper", prog_sleeper_start, prog_sleeper_end},
    {"badptr", prog_badptr_start, prog_badptr_end},
};

int prog_count(void)
{
    return sizeof(progs) / sizeof(progs[0]);
}

const char *prog_name(int ino)
{
    return progs[ino].name;
}

// Copies up to n bytes of file ino, starting at off. Returns how many bytes
// were copied, or -1 if there is no such file.
int prog_read(int ino, void *buf, uint32_t off, uint32_t n)
{
    if (ino < 0 || ino >= prog_count())
    {
        return -1;
    }

    uint32_t size = progs[ino].end - progs[ino].start;
    if (off >= size)
    {
        return 0;
    }
    if (n > size - off)
    {
        n = size - off;
    }
    memcpy(buf, progs[ino].start + off, n);
    return n;
}
