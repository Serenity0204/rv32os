#pragma once
#include "Common.hpp"

// M-mode is untranslated: a physical address is a pointer
class PhysMem
{
public:
    static inline void copyIn(Addr paddr, const void* src, size_t n);
    static inline void copyOut(Addr paddr, void* dst, size_t n);
    static inline void zero(Addr paddr, size_t n);
    static inline void copy(Addr to, Addr from, size_t n);

private:
    static inline Byte* toPointer(Addr paddr);
};

inline Byte* PhysMem::toPointer(Addr paddr)
{
    return reinterpret_cast<Byte*>(paddr);
}

inline void PhysMem::copyIn(Addr paddr, const void* src, size_t n)
{
    __builtin_memcpy(PhysMem::toPointer(paddr), src, n);
}

inline void PhysMem::copyOut(Addr paddr, void* dst, size_t n)
{
    __builtin_memcpy(dst, PhysMem::toPointer(paddr), n);
}

inline void PhysMem::zero(Addr paddr, size_t n)
{
    __builtin_memset(PhysMem::toPointer(paddr), 0, n);
}

inline void PhysMem::copy(Addr to, Addr from, size_t n)
{
    __builtin_memcpy(PhysMem::toPointer(to), PhysMem::toPointer(from), n);
}
