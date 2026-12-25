#include "kernel.h"

// There is no libc. gcc may also call these two by itself.
void *memset(void *dst, int c, size_t n)
{
    char *d = dst;
    for (size_t i = 0; i < n; i++)
    {
        d[i] = c;
    }
    return dst;
}

void *memcpy(void *dst, const void *src, size_t n)
{
    char *d = dst;
    const char *s = src;
    for (size_t i = 0; i < n; i++)
    {
        d[i] = s[i];
    }
    return dst;
}
