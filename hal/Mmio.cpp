#include "Mmio.hpp"

#ifndef __riscv
#include "Bus.hpp"

Bus* Mmio::bus = nullptr;

void Mmio::attach(Bus* bus)
{
    Mmio::bus = bus;
}

// an unmapped register reads 0 and drops writes (the guest kernel would take an access fault)
Word Mmio::read32(Addr paddr)
{
    Word value = 0;
    if (Mmio::bus != nullptr) Mmio::bus->load(paddr, 4, value);
    return value;
}

void Mmio::write32(Addr paddr, Word value)
{
    if (Mmio::bus != nullptr) Mmio::bus->store(paddr, 4, value);
}

Byte Mmio::read8(Addr paddr)
{
    Word value = 0;
    if (Mmio::bus != nullptr) Mmio::bus->load(paddr, 1, value);
    return static_cast<Byte>(value);
}

void Mmio::write8(Addr paddr, Byte value)
{
    if (Mmio::bus != nullptr) Mmio::bus->store(paddr, 1, value);
}
#endif
