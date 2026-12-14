#include "Mem.hpp"

// guest kernel only: the C memory functions the compiler emits calls to (the host build uses the C library).
// loops must not be turned back into calls to these very functions
#ifdef __riscv
#define KLIB_NO_LIBCALL __attribute__((optimize("no-tree-loop-distribute-patterns")))

extern "C"
{
    KLIB_NO_LIBCALL void* memcpy(void* dst, const void* src, size_t n)
    {
        unsigned char* d = static_cast<unsigned char*>(dst);
        const unsigned char* s = static_cast<const unsigned char*>(src);
        for (size_t i = 0; i < n; ++i) d[i] = s[i];
        return dst;
    }

    KLIB_NO_LIBCALL void* memmove(void* dst, const void* src, size_t n)
    {
        unsigned char* d = static_cast<unsigned char*>(dst);
        const unsigned char* s = static_cast<const unsigned char*>(src);
        if (d == s || n == 0) return dst;

        // copy backwards when the destination overlaps the end of the source
        if (d < s)
        {
            for (size_t i = 0; i < n; ++i) d[i] = s[i];
        }
        else
        {
            for (size_t i = n; i > 0; --i) d[i - 1] = s[i - 1];
        }
        return dst;
    }

    KLIB_NO_LIBCALL void* memset(void* dst, int value, size_t n)
    {
        unsigned char* d = static_cast<unsigned char*>(dst);
        for (size_t i = 0; i < n; ++i) d[i] = static_cast<unsigned char>(value);
        return dst;
    }

    KLIB_NO_LIBCALL int memcmp(const void* a, const void* b, size_t n)
    {
        const unsigned char* x = static_cast<const unsigned char*>(a);
        const unsigned char* y = static_cast<const unsigned char*>(b);
        for (size_t i = 0; i < n; ++i)
        {
            if (x[i] != y[i]) return x[i] < y[i] ? -1 : 1;
        }
        return 0;
    }

    KLIB_NO_LIBCALL size_t strlen(const char* text)
    {
        size_t length = 0;
        while (text[length] != '\0') length++;
        return length;
    }
}
#endif
