#pragma once
#include "Common.hpp"

class MMIO
{
public:
    static inline Word read32(Addr paddr);
    static inline void write32(Addr paddr, Word value);
    static inline Byte read8(Addr paddr);
    static inline void write8(Addr paddr, Byte value);
};

inline Word MMIO::read32(Addr paddr)
{
    return *reinterpret_cast<volatile Word*>(paddr);
}

inline void MMIO::write32(Addr paddr, Word value)
{
    *reinterpret_cast<volatile Word*>(paddr) = value;
}

inline Byte MMIO::read8(Addr paddr)
{
    return *reinterpret_cast<volatile Byte*>(paddr);
}

inline void MMIO::write8(Addr paddr, Byte value)
{
    *reinterpret_cast<volatile Byte*>(paddr) = value;
}
