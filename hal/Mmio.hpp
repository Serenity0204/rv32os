#pragma once
#include "Common.hpp"

// device register access: volatile loads and stores, M-mode addresses are physical
class Mmio
{
public:
    static inline Word read32(Addr paddr);
    static inline void write32(Addr paddr, Word value);
    static inline Byte read8(Addr paddr);
    static inline void write8(Addr paddr, Byte value);
};

inline Word Mmio::read32(Addr paddr)
{
    return *reinterpret_cast<volatile Word*>(paddr);
}

inline void Mmio::write32(Addr paddr, Word value)
{
    *reinterpret_cast<volatile Word*>(paddr) = value;
}

inline Byte Mmio::read8(Addr paddr)
{
    return *reinterpret_cast<volatile Byte*>(paddr);
}

inline void Mmio::write8(Addr paddr, Byte value)
{
    *reinterpret_cast<volatile Byte*>(paddr) = value;
}
