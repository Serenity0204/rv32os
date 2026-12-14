#pragma once
#include "Common.hpp"
#include "Csr.hpp"

class Machine;

// CSR access for the kernel: csrr/csrw in the guest kernel (the CSR number is an immediate,
// hence the template), the machine's CSR API in the host build. named CsrAccess because the
// CSR numbers already live in common/Csr.hpp (shared with the simulator) and includes are flat
class CsrAccess
{
public:
    template <Word csr>
    static inline Word read();
    template <Word csr>
    static inline void write(Word value);

#ifndef __riscv
    // host build: the machine the kernel drives
    static void attach(Machine* cpu);

private:
    static Word readHost(Word csr);
    static void writeHost(Word csr, Word value);
    static Machine* cpu;
#endif
};

template <Word csr>
inline Word CsrAccess::read()
{
#ifdef __riscv
    Word value;
    asm volatile("csrr %0, %1" : "=r"(value) : "i"(csr));
    return value;
#else
    return CsrAccess::readHost(csr);
#endif
}

template <Word csr>
inline void CsrAccess::write(Word value)
{
#ifdef __riscv
    asm volatile("csrw %0, %1" : : "i"(csr), "r"(value));
#else
    CsrAccess::writeHost(csr, value);
#endif
}
