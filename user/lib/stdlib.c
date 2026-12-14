#include "stdlib.h"
#include "limits.h"
#include "string.h"
#include "syscall.h"

// K&R style first-fit free list allocator, every block has an 8-byte header
typedef union header
{
    struct
    {
        union header* next; // next free block (circular, sorted by address)
        unsigned int size;  // block size in header units, header included
    } s;
    long long align; // forces 8-byte alignment of blocks
} Header;

// grow the heap by at least this many units per sbrk
#define MIN_GROW_UNITS 1024

static Header base;
static Header* freeList = (Header*)0;

unsigned int strlen(const char* str)
{
    unsigned int len = 0;
    while (str[len] != '\0') len++;
    return len;
}

// ask the kernel for more heap and put it on the free list
static Header* growHeap(unsigned int units)
{
    if (units < MIN_GROW_UNITS) units = MIN_GROW_UNITS;
    if (units > (unsigned int)INT_MAX / sizeof(Header)) return (Header*)0;

    void* p = sbrk((int)(units * sizeof(Header)));
    if ((int)p == -1 || p == (void*)0) return (Header*)0;

    Header* block = (Header*)p;
    block->s.size = units;
    free((void*)(block + 1));
    return freeList;
}

void* malloc(int size)
{
    if (size <= 0) return (void*)0;

    // round up to whole headers, plus one for the header itself
    unsigned int units = ((unsigned int)size + sizeof(Header) - 1) / sizeof(Header) + 1;

    if (freeList == (Header*)0)
    {
        base.s.next = &base;
        base.s.size = 0;
        freeList = &base;
    }

    Header* prev = freeList;
    for (Header* p = prev->s.next;; prev = p, p = p->s.next)
    {
        if (p->s.size >= units)
        {
            if (p->s.size == units)
            {
                // exact fit, unlink
                prev->s.next = p->s.next;
            }
            else
            {
                // split, hand out the tail
                p->s.size -= units;
                p += p->s.size;
                p->s.size = units;
            }
            freeList = prev;
            return (void*)(p + 1);
        }

        // wrapped around the free list, need more memory
        if (p == freeList)
        {
            p = growHeap(units);
            if (p == (Header*)0) return (void*)0;
        }
    }
}

void free(void* ptr)
{
    if (ptr == (void*)0) return;

    Header* block = (Header*)ptr - 1;

    // find the free blocks around this one (list is sorted by address)
    Header* p = freeList;
    for (; !(block > p && block < p->s.next); p = p->s.next)
    {
        // at the end of the list, block is before the first or after the last
        if (p >= p->s.next && (block > p || block < p->s.next)) break;
    }

    // merge with the upper neighbour
    if (block + block->s.size == p->s.next)
    {
        block->s.size += p->s.next->s.size;
        block->s.next = p->s.next->s.next;
    }
    else
    {
        block->s.next = p->s.next;
    }

    // merge with the lower neighbour
    if (p + p->s.size == block)
    {
        p->s.size += block->s.size;
        p->s.next = block->s.next;
    }
    else
    {
        p->s.next = block;
    }

    freeList = p;
}

void* calloc(int count, int size)
{
    if (count <= 0 || size <= 0) return (void*)0;

    // count * size must not overflow
    if (count > INT_MAX / size) return (void*)0;
    int total = count * size;
    void* p = malloc(total);
    if (p == (void*)0) return (void*)0;
    memset(p, 0, (size_t)total);
    return p;
}

void* realloc(void* ptr, int size)
{
    if (ptr == (void*)0) return malloc(size);
    if (size <= 0)
    {
        free(ptr);
        return (void*)0;
    }

    // usable bytes of the old block
    Header* block = (Header*)ptr - 1;
    unsigned int oldSize = (block->s.size - 1) * sizeof(Header);

    // still fits, keep it in place
    if (oldSize >= (unsigned int)size) return ptr;

    void* p = malloc(size);
    if (p == (void*)0) return (void*)0;

    // copy min(old, new) bytes
    unsigned int n = (oldSize < (unsigned int)size) ? oldSize : (unsigned int)size;
    memcpy(p, ptr, n);
    free(ptr);
    return p;
}

int abs(int x)
{
    return (x < 0) ? -x : x;
}

int atoi(const char* str)
{
    int neg = 0;
    int v = 0;
    if (str == (const char*)0) return 0;
    while (*str == ' ' || *str == '\t') str++;
    if (*str == '-' || *str == '+')
    {
        if (*str == '-') neg = 1;
        str++;
    }
    while (*str >= '0' && *str <= '9')
    {
        v = v * 10 + (*str - '0');
        str++;
    }
    return neg ? -v : v;
}

char* getenv(const char* name)
{
    (void)name;
    return (char*)0;
}

void abort()
{
    exit(1);
    while (1);
}