#pragma once
#include "Common.hpp"

class Bus;

// device register access: volatile loads and stores in the guest kernel,
// accesses on the machine's physical bus in the host build (same driver code in both)
class Mmio
{
public:
    static Word read32(Addr paddr);
    static void write32(Addr paddr, Word value);
    static Byte read8(Addr paddr);
    static void write8(Addr paddr, Byte value);

#ifndef __riscv
    // host build: the bus of the machine the kernel drives
    static void attach(Bus* bus);

private:
    static Bus* bus;
#endif
};

#ifdef __riscv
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
#endif
