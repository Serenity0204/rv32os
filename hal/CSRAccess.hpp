#pragma once
#include "Common.hpp"
#include "CSR.hpp"

// CSR access for the kernel: csrr/csrw (the CSR number is an immediate, hence the template).
// named CSRAccess because the CSR numbers already live in common/CSR.hpp (shared with the simulator)
// and includes are flat
class CSRAccess
{
public:
    template <Word csr>
    static inline Word read();
    template <Word csr>
    static inline void write(Word value);

    // sfence.vma is not a CSR access but the only other privileged instruction the kernel needs.
    // operands go through "r": x0 is never allocated, so pid 0 stays ASID 0 and vaddr 0 stays page 0 (not "all")
    static inline void sfenceVMA(Addr vaddr, Word asid);
    static inline void sfenceVMAASID(Word asid);
};

template <Word csr>
inline Word CSRAccess::read()
{
    Word value;
    asm volatile("csrr %0, %1" : "=r"(value) : "i"(csr));
    return value;
}

template <Word csr>
inline void CSRAccess::write(Word value)
{
    asm volatile("csrw %0, %1" : : "i"(csr), "r"(value));
}

inline void CSRAccess::sfenceVMA(Addr vaddr, Word asid)
{
    asm volatile("sfence.vma %0, %1" : : "r"(vaddr), "r"(asid) : "memory");
}

inline void CSRAccess::sfenceVMAASID(Word asid)
{
    asm volatile("sfence.vma zero, %0" : : "r"(asid) : "memory");
}
