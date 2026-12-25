#pragma once

#include <stdint.h>

// Control and status registers (CSRs) have their own instructions.
// The register name is part of the instruction, so these must be macros.
#define csr_read(csr)                                  \
    ({                                                 \
        uint32_t value_;                               \
        asm volatile("csrr %0, " #csr : "=r"(value_)); \
        value_;                                        \
    })
#define csr_write(csr, value) asm volatile("csrw " #csr ", %0" : : "r"(value))
#define csr_set(csr, bits) asm volatile("csrs " #csr ", %0" : : "r"(bits))
#define csr_clear(csr, bits) asm volatile("csrc " #csr ", %0" : : "r"(bits))

// mstatus bits
#define MSTATUS_MIE (1u << 3) // interrupts on (in M-mode)

// mie bits
#define MIE_MTIE (1u << 7) // machine timer interrupt enable

// mcause: the top bit says interrupt, the rest says which one
#define CAUSE_INTERRUPT (1u << 31)
#define IRQ_M_TIMER 7

// mcause values (exceptions)
#define CAUSE_ILLEGAL_INSTRUCTION 2
#define CAUSE_BREAKPOINT 3
