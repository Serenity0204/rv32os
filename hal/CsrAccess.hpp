#pragma once
#include "Common.hpp"
#include "Csr.hpp"

// CSR access for the kernel: csrr/csrw (the CSR number is an immediate, hence the template).
// named CsrAccess because the CSR numbers already live in common/Csr.hpp (shared with the simulator)
// and includes are flat
class CsrAccess
{
public:
    template <Word csr>
    static inline Word read();
    template <Word csr>
    static inline void write(Word value);
};

template <Word csr>
inline Word CsrAccess::read()
{
    Word value;
    asm volatile("csrr %0, %1" : "=r"(value) : "i"(csr));
    return value;
}

template <Word csr>
inline void CsrAccess::write(Word value)
{
    asm volatile("csrw %0, %1" : : "i"(csr), "r"(value));
}
