#include "string.h"
#include "strings.h"
#include "stdlib.h"

// may_alias: these words overlay objects of any type
typedef unsigned int __attribute__((__may_alias__)) word_t;

void* memcpy(void* dest, const void* src, size_t n)
{
    unsigned char* d = (unsigned char*)dest;
    const unsigned char* s = (const unsigned char*)src;
    size_t i = 0;
    if (n >= 16 && (((size_t)d ^ (size_t)s) & 3) == 0)
    {
        for (; ((size_t)(d + i) & 3) != 0; ++i) d[i] = s[i];
        for (; n - i >= 16; i += 16)
        {
            const word_t* from = (const word_t*)(s + i);
            word_t* to = (word_t*)(d + i);
            word_t w0 = from[0];
            word_t w1 = from[1];
            word_t w2 = from[2];
            word_t w3 = from[3];
            to[0] = w0;
            to[1] = w1;
            to[2] = w2;
            to[3] = w3;
        }
        for (; n - i >= 4; i += 4) *(word_t*)(d + i) = *(const word_t*)(s + i);
    }
    for (; i < n; ++i) d[i] = s[i];
    return dest;
}

void* memmove(void* dest, const void* src, size_t n)
{
    unsigned char* d = (unsigned char*)dest;
    const unsigned char* s = (const unsigned char*)src;
    size_t i;
    if (d < s)
    {
        for (i = 0; i < n; ++i) d[i] = s[i];
    }
    else if (d > s)
    {
        for (i = n; i > 0; --i) d[i - 1] = s[i - 1];
    }
    return dest;
}

void* memset(void* s, int c, size_t n)
{
    unsigned char* p = (unsigned char*)s;
    unsigned char v = (unsigned char)(c & 0xFF);
    size_t i = 0;
    if (n >= 16)
    {
        word_t w = v * 0x01010101u;
        for (; ((size_t)(p + i) & 3) != 0; ++i) p[i] = v;
        for (; n - i >= 16; i += 16)
        {
            word_t* to = (word_t*)(p + i);
            to[0] = w;
            to[1] = w;
            to[2] = w;
            to[3] = w;
        }
        for (; n - i >= 4; i += 4) *(word_t*)(p + i) = w;
    }
    for (; i < n; ++i) p[i] = v;
    return s;
}

int memcmp(const void* a, const void* b, size_t n)
{
    const unsigned char* p = (const unsigned char*)a;
    const unsigned char* q = (const unsigned char*)b;
    size_t i;
    for (i = 0; i < n; ++i)
    {
        if (p[i] != q[i]) return (int)p[i] - (int)q[i];
    }
    return 0;
}

// NOTE: strlen lives in stdlib.c (historical); declared in string.h for users.

char* strcpy(char* dest, const char* src)
{
    size_t i = 0;
    while (src[i] != '\0')
    {
        dest[i] = src[i];
        i++;
    }
    dest[i] = '\0';
    return dest;
}

char* strncpy(char* dest, const char* src, size_t n)
{
    size_t i = 0;
    while (i < n && src[i] != '\0')
    {
        dest[i] = src[i];
        i++;
    }
    while (i < n) dest[i++] = '\0';
    return dest;
}

char* strcat(char* dest, const char* src)
{
    strcpy(dest + strlen(dest), src);
    return dest;
}

int strcmp(const char* a, const char* b)
{
    while (*a != '\0' && *a == *b)
    {
        a++;
        b++;
    }
    return (unsigned char)*a - (unsigned char)*b;
}

int strncmp(const char* a, const char* b, size_t n)
{
    size_t i;
    for (i = 0; i < n; ++i)
    {
        if (a[i] != b[i] || a[i] == '\0') return (unsigned char)a[i] - (unsigned char)b[i];
    }
    return 0;
}

char* strchr(const char* s, int c)
{
    char ch = (char)c;
    while (*s != '\0')
    {
        if (*s == ch) return (char*)s;
        s++;
    }
    return (ch == '\0') ? (char*)s : (char*)0;
}

char* strrchr(const char* s, int c)
{
    const char* last = (const char*)0;
    char ch = (char)c;
    while (*s != '\0')
    {
        if (*s == ch) last = s;
        s++;
    }
    if (ch == '\0') return (char*)s;
    return (char*)last;
}

char* strstr(const char* haystack, const char* needle)
{
    size_t nlen;
    if (haystack == (const char*)0 || needle == (const char*)0) return (char*)0;
    nlen = strlen(needle);
    if (nlen == 0) return (char*)haystack;
    while (*haystack != '\0')
    {
        if (strncmp(haystack, needle, nlen) == 0) return (char*)haystack;
        haystack++;
    }
    return (char*)0;
}

char* strdup(const char* s)
{
    if (s == (const char*)0) return (char*)0;
    size_t len = strlen(s) + 1;
    char* out = (char*)0;
    out = (char*)malloc((int)len);
    if (out == (char*)0) return (char*)0;
    memcpy(out, s, len);
    return out;
}

static int case_fold(char c, char d)
{
    if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
    if (d >= 'A' && d <= 'Z') d = (char)(d - 'A' + 'a');
    return (unsigned char)c - (unsigned char)d;
}

int strcasecmp(const char* a, const char* b)
{
    while (*a != '\0' && case_fold(*a, *b) == 0)
    {
        a++;
        b++;
    }
    return case_fold(*a, *b);
}

int strncasecmp(const char* a, const char* b, size_t n)
{
    size_t i;
    for (i = 0; i < n; ++i)
    {
        if (a[i] == '\0' || case_fold(a[i], b[i]) != 0)
            return case_fold(a[i], b[i]);
    }
    return 0;
}
