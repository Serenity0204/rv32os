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
#define MSTATUS_MIE (1u << 3)  // interrupts on (in M-mode)
#define MSTATUS_MPIE (1u << 7) // MIE before the trap, restored by mret
#define MSTATUS_MPP (3u << 11) // mode before the trap (0 = U), used by mret

// mie bits
#define MIE_MTIE (1u << 7)  // machine timer interrupt enable
#define MIE_MEIE (1u << 11) // machine external (device) interrupt enable

// mcause: the top bit says interrupt, the rest says which one
#define CAUSE_INTERRUPT (1u << 31)
#define IRQ_M_TIMER 7
#define IRQ_M_EXTERNAL 11

// mcause values (exceptions)
#define CAUSE_ILLEGAL_INSTRUCTION 2
#define CAUSE_BREAKPOINT 3
#define CAUSE_USER_ECALL 8

// satp: bit 31 turns Sv32 on, the low bits hold the page number of the table
#define SATP_SV32 (1u << 31)

// PMP configuration bits
#define PMP_R (1u << 0)
#define PMP_W (1u << 1)
#define PMP_X (1u << 2)
#define PMP_NAPOT (3u << 3) // the address register describes a power-of-two range
