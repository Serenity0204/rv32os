#include "Mem.hpp"
#include <cstdint>

// the C memory functions the compiler emits calls to.
// loops must not be turned back into calls to these very functions
#define KLIB_NO_LIBCALL __attribute__((optimize("no-tree-loop-distribute-patterns")))

extern "C"
{
    KLIB_NO_LIBCALL void* memcpy(void* dst, const void* src, size_t n)
    {
        unsigned char* d = static_cast<unsigned char*>(dst);
        const unsigned char* s = static_cast<const unsigned char*>(src);
        size_t i = 0;

        // pages and blocks: a word at a time once both sides are word aligned
        if (((reinterpret_cast<size_t>(d) ^ reinterpret_cast<size_t>(s)) & 3) == 0)
        {
            for (; i < n && (reinterpret_cast<size_t>(d + i) & 3) != 0; ++i) d[i] = s[i];
            for (; i + 16 <= n; i += 16)
            {
                uint32_t* dw = reinterpret_cast<uint32_t*>(d + i);
                const uint32_t* sw = reinterpret_cast<const uint32_t*>(s + i);
                dw[0] = sw[0];
                dw[1] = sw[1];
                dw[2] = sw[2];
                dw[3] = sw[3];
            }
            for (; i + 4 <= n; i += 4) *reinterpret_cast<uint32_t*>(d + i) = *reinterpret_cast<const uint32_t*>(s + i);
        }
        for (; i < n; ++i) d[i] = s[i];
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
            // a forward copy never overwrites source bytes it still has to read
            return memcpy(dst, src, n);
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
        unsigned char byte = static_cast<unsigned char>(value);
        size_t i = 0;

        // frames: a word at a time once aligned
        for (; i < n && (reinterpret_cast<size_t>(d + i) & 3) != 0; ++i) d[i] = byte;
        uint32_t word = byte * 0x01010101u;
        for (; i + 16 <= n; i += 16)
        {
            uint32_t* dw = reinterpret_cast<uint32_t*>(d + i);
            dw[0] = word;
            dw[1] = word;
            dw[2] = word;
            dw[3] = word;
        }
        for (; i + 4 <= n; i += 4) *reinterpret_cast<uint32_t*>(d + i) = word;
        for (; i < n; ++i) d[i] = byte;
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
