#include "CsrAccess.hpp"

#ifndef __riscv
#include "Machine.hpp"

Machine* CsrAccess::cpu = nullptr;

void CsrAccess::attach(Machine* cpu)
{
    CsrAccess::cpu = cpu;
}

Word CsrAccess::readHost(Word csr)
{
    return CsrAccess::cpu->readCSR(csr);
}

void CsrAccess::writeHost(Word csr, Word value)
{
    CsrAccess::cpu->writeCSR(csr, value);
}
#endif
