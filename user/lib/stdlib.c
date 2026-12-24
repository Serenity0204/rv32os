#include "stdlib.h"
#include "limits.h"
#include "string.h"
#include "sync.h"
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

#define MIN_GROW_UNITS 1024

static Header base;
static Header* freeList = (Header*)0;
static int heapLock = 0;

static void freeLocked(void* ptr);

unsigned int strlen(const char* str)
{
    unsigned int len = 0;
    while (str[len] != '\0') len++;
    return len;
}

static Header* growHeap(unsigned int units)
{
    if (units < MIN_GROW_UNITS) units = MIN_GROW_UNITS;
    if (units > (unsigned int)INT_MAX / sizeof(Header)) return (Header*)0;

    void* p = sbrk((int)(units * sizeof(Header)));
    if ((int)p == -1 || p == (void*)0) return (Header*)0;

    Header* block = (Header*)p;
    block->s.size = units;
    freeLocked((void*)(block + 1));
    return freeList;
}

static void* mallocLocked(int size)
{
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
                prev->s.next = p->s.next;
            }
            else
            {
                p->s.size -= units;
                p += p->s.size;
                p->s.size = units;
            }
            freeList = prev;
            return (void*)(p + 1);
        }

        if (p == freeList)
        {
            p = growHeap(units);
            if (p == (Header*)0) return (void*)0;
        }
    }
}

static void freeLocked(void* ptr)
{
    Header* block = (Header*)ptr - 1;

    Header* p = freeList;
    for (; !(block > p && block < p->s.next); p = p->s.next)
    {
        if (p >= p->s.next && (block > p || block < p->s.next)) break;
    }

    if (block + block->s.size == p->s.next)
    {
        block->s.size += p->s.next->s.size;
        block->s.next = p->s.next->s.next;
    }
    else
    {
        block->s.next = p->s.next;
    }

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

void* malloc(int size)
{
    if (size <= 0) return (void*)0;

    word_lock(&heapLock);
    void* ptr = mallocLocked(size);
    word_unlock(&heapLock);
    return ptr;
}

void free(void* ptr)
{
    if (ptr == (void*)0) return;

    word_lock(&heapLock);
    freeLocked(ptr);
    word_unlock(&heapLock);
}

void* calloc(int count, int size)
{
    if (count <= 0 || size <= 0) return (void*)0;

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

    Header* block = (Header*)ptr - 1;
    unsigned int oldSize = (block->s.size - 1) * sizeof(Header);

    if (oldSize >= (unsigned int)size) return ptr;

    void* p = malloc(size);
    if (p == (void*)0) return (void*)0;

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

int system(const char* cmd)
{
    (void)cmd;
    return -1;
}

double atof(const char* str)
{
    double v = 0.0;
    double scale = 1.0;
    int neg = 0;
    if (str == (const char*)0) return 0.0;
    while (*str == ' ' || *str == '\t') str++;
    if (*str == '-' || *str == '+')
    {
        if (*str == '-') neg = 1;
        str++;
    }
    while (*str >= '0' && *str <= '9') v = v * 10.0 + (*str++ - '0');
    if (*str == '.')
    {
        str++;
        while (*str >= '0' && *str <= '9')
        {
            scale /= 10.0;
            v += (*str++ - '0') * scale;
        }
    }
    return neg ? -v : v;
}
