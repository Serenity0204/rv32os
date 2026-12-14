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

    // sfence.vma is not a CSR access but the only other privileged instruction the kernel needs.
    // operands go through "r": x0 is never allocated, so pid 0 stays ASID 0 and vaddr 0 stays page 0 (not "all")
    static inline void sfenceVma(Addr vaddr, Word asid);
    static inline void sfenceVmaAsid(Word asid);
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

inline void CsrAccess::sfenceVma(Addr vaddr, Word asid)
{
    asm volatile("sfence.vma %0, %1" : : "r"(vaddr), "r"(asid) : "memory");
}

inline void CsrAccess::sfenceVmaAsid(Word asid)
{
    asm volatile("sfence.vma zero, %0" : : "r"(asid) : "memory");
}
