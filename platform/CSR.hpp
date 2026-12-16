#pragma once
#include "Platform.hpp"

// privilege modes, only M and U are implemented
enum class PrivilegeMode : Word
{
    User = 0,
    Machine = 3
};

// CSR numbers
// supervisor address translation and protection: the only S-mode CSR, it translates U-mode accesses on this M/U machine
const Word CSR_SATP = 0x180;
const Word CSR_MSTATUS = 0x300;
const Word CSR_MISA = 0x301;
const Word CSR_MIE = 0x304;
const Word CSR_MTVEC = 0x305;
const Word CSR_MSCRATCH = 0x340;
const Word CSR_MEPC = 0x341;
const Word CSR_MCAUSE = 0x342;
const Word CSR_MTVAL = 0x343;
const Word CSR_MIP = 0x344;
const Word CSR_MCYCLE = 0xB00;
const Word CSR_MINSTRET = 0xB02;
const Word CSR_MCYCLEH = 0xB80;
const Word CSR_MINSTRETH = 0xB82;
const Word CSR_CYCLE = 0xC00;
const Word CSR_INSTRET = 0xC02;
const Word CSR_CYCLEH = 0xC80;
const Word CSR_INSTRETH = 0xC82;
const Word CSR_MHARTID = 0xF14;

// mstatus bits
const Word MSTATUS_MIE = 1u << 3;
const Word MSTATUS_MPIE = 1u << 7;
const Word MSTATUS_MPP_SHIFT = 11;
const Word MSTATUS_MPP = 3u << MSTATUS_MPP_SHIFT;

// mie / mip bits
const Word MIP_MTIP = 1u << 7;
const Word MIP_MEIP = 1u << 11;

// misa: MXL=1 (32 bit), extensions A, I and M
const Word MISA_VALUE = (1u << 30) | (1u << ('A' - 'A')) | (1u << ('I' - 'A')) | (1u << ('M' - 'A'));

// satp: MODE (bit 31, 0 = Bare, 1 = Sv32), ASID (bits 30:22), PPN of the root page table (bits 21:0)
const Word SATP_MODE_SV32 = 1u << 31;
const Word SATP_ASID_SHIFT = 22;
const Word SATP_ASID_MASK = 0x1FF;
const Word SATP_PPN_MASK = 0x3FFFFF;

// Sv32: two levels of 1024 PTEs, vpn[1] = vaddr[31:22] indexes the root, vpn[0] = vaddr[21:12] the second level
const Addr SV32_PAGE_SIZE = 4096;
const Addr SV32_MEGAPAGE_SIZE = 4096 * 1024;
const Word SV32_PTES_PER_TABLE = 1024;
const Word SV32_VPN_MASK = 0x3FF;

// Sv32 PTE: PPN[31:10] | RSW[9:8] | D A G U X W R V, shared by the walker and the kernel's hardware page table
const Word PTE_V = 1u << 0;
const Word PTE_R = 1u << 1;
const Word PTE_W = 1u << 2;
const Word PTE_X = 1u << 3;
const Word PTE_U = 1u << 4;
const Word PTE_G = 1u << 5;
const Word PTE_A = 1u << 6;
const Word PTE_D = 1u << 7;
const Word PTE_PPN_SHIFT = 10;

// mcause values, interrupts have the top bit set
const Word CAUSE_INTERRUPT = 1u << 31;
const Word CAUSE_INSTR_MISALIGNED = 0;
const Word CAUSE_INSTR_ACCESS_FAULT = 1;
const Word CAUSE_ILLEGAL_INSTR = 2;
const Word CAUSE_BREAKPOINT = 3;
const Word CAUSE_LOAD_MISALIGNED = 4;
const Word CAUSE_LOAD_ACCESS_FAULT = 5;
const Word CAUSE_STORE_MISALIGNED = 6;
const Word CAUSE_STORE_ACCESS_FAULT = 7;
const Word CAUSE_ECALL_FROM_U = 8;
const Word CAUSE_ECALL_FROM_M = 11;
const Word CAUSE_INSTR_PAGE_FAULT = 12;
const Word CAUSE_LOAD_PAGE_FAULT = 13;
const Word CAUSE_STORE_PAGE_FAULT = 15;
const Word CAUSE_MACHINE_TIMER_INT = CAUSE_INTERRUPT | 7;
const Word CAUSE_MACHINE_EXTERNAL_INT = CAUSE_INTERRUPT | 11;
