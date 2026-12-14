#include "PhysMem.hpp"

#ifndef __riscv
Byte* PhysMem::ram = nullptr;
Addr PhysMem::base = 0;
Addr PhysMem::size = 0;

void PhysMem::attach(Byte* ram, Addr base, Addr size)
{
    PhysMem::ram = ram;
    PhysMem::base = base;
    PhysMem::size = size;
}
#endif
