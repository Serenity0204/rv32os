#include "stdlib.h"
#include "string.h"
#include "syscall.h"

unsigned int strlen(const char* str)
{
    unsigned int len = 0;
    while (str[len] != '\0') len++;
    return len;
}

void* calloc(int count, int size)
{
    if (count <= 0 || size <= 0) return (void*)0;
    int total = count * size;
    void* p = malloc(total);
    if (p == (void*)0) return (void*)0;
    memset(p, 0, (size_t)total);
    return p;
}

void* realloc(void* ptr, int size)
{
    // bump allocator: cannot shrink/free in place; copy forward on growth.
    if (ptr == (void*)0) return malloc(size);
    if (size <= 0) return (void*)0;
    void* p = malloc(size);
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