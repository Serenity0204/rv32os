#pragma once
#include "Common.hpp"

// kernel access to physical RAM (frames, DMA buffers, BootInfo): M-mode is untranslated, so in the
// guest kernel a physical address is a pointer; the host build maps it onto the machine's RAM bytes
class PhysMem
{
public:
    // RAM <- kernel
    static inline void copyIn(Addr paddr, const void* src, std::size_t n);
    // kernel <- RAM
    static inline void copyOut(Addr paddr, void* dst, std::size_t n);
    static inline void zero(Addr paddr, std::size_t n);

#ifndef __riscv
    // host build: ram holds the bytes of [base, base + size)
    static void attach(Byte* ram, Addr base, Addr size);

private:
    static Byte* ram;
    static Addr base;
    static Addr size;
#endif

private:
    static inline Byte* toPointer(Addr paddr);
};

inline Byte* PhysMem::toPointer(Addr paddr)
{
#ifdef __riscv
    return reinterpret_cast<Byte*>(paddr);
#else
    return PhysMem::ram + (paddr - PhysMem::base);
#endif
}

inline void PhysMem::copyIn(Addr paddr, const void* src, std::size_t n)
{
    __builtin_memcpy(PhysMem::toPointer(paddr), src, n);
}

inline void PhysMem::copyOut(Addr paddr, void* dst, std::size_t n)
{
    __builtin_memcpy(dst, PhysMem::toPointer(paddr), n);
}

inline void PhysMem::zero(Addr paddr, std::size_t n)
{
    __builtin_memset(PhysMem::toPointer(paddr), 0, n);
}
