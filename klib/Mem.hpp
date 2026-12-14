#pragma once
#include <cstddef>

// byte helpers for kernel code: compiler builtins, which become calls to the C functions when
// not inlined (the host C library, or klib/Mem.cpp in the guest kernel)
namespace klib
{
    inline void* memCopy(void* dst, const void* src, size_t n)
    {
        return __builtin_memcpy(dst, src, n);
    }

    inline void* memMove(void* dst, const void* src, size_t n)
    {
        return __builtin_memmove(dst, src, n);
    }

    inline void* memSet(void* dst, int value, size_t n)
    {
        return __builtin_memset(dst, value, n);
    }

    inline int memCompare(const void* a, const void* b, size_t n)
    {
        return __builtin_memcmp(a, b, n);
    }

    inline size_t strLength(const char* text)
    {
        return __builtin_strlen(text);
    }
}
