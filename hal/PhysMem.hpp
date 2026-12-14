#pragma once
#include "Common.hpp"

// kernel access to physical RAM (frames, DMA buffers, BootInfo): M-mode is untranslated,
// so a physical address is a pointer
class PhysMem
{
public:
    // RAM <- kernel
    static inline void copyIn(Addr paddr, const void* src, size_t n);
    // kernel <- RAM
    static inline void copyOut(Addr paddr, void* dst, size_t n);
    static inline void zero(Addr paddr, size_t n);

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
