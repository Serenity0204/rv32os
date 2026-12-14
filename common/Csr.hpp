#pragma once
#include "Common.hpp"

// CSR numbers, bits and trap causes of the machine, shared by the simulator (rv32vm/) and the kernel

// privilege modes, only M and U are implemented
enum class PrivilegeMode : Word
{
    User = 0,
    Machine = 3
};

// CSR numbers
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

// custom M-mode CSRs for the software managed TLB
const Word CSR_MTLBVPN = 0x7C0;
const Word CSR_MTLBDATA = 0x7C1;
const Word CSR_MTLBCMD = 0x7C2;
const Word CSR_MASID = 0x7C3;

// mstatus bits
const Word MSTATUS_MIE = 1u << 3;
const Word MSTATUS_MPIE = 1u << 7;
const Word MSTATUS_MPP_SHIFT = 11;
const Word MSTATUS_MPP = 3u << MSTATUS_MPP_SHIFT;

// mie / mip bits
const Word MIP_MTIP = 1u << 7;
const Word MIP_MEIP = 1u << 11;

// misa: MXL=1 (32 bit), extensions I and M
const Word MISA_VALUE = (1u << 30) | (1u << ('I' - 'A')) | (1u << ('M' - 'A'));

// TLB page size, translation splits addresses into vpn (bits 31:12) and offset
const Addr TLB_PAGE_SIZE = 4096;

// mtlbdata layout: ppn << 12 | flags
const Word TLB_V = 1u << 0;
const Word TLB_R = 1u << 1;
const Word TLB_W = 1u << 2;
const Word TLB_X = 1u << 3;

// mtlbcmd commands
const Word TLB_CMD_WRITE = 1;
const Word TLB_CMD_FLUSH_PAGE = 2;
const Word TLB_CMD_FLUSH_ASID = 3;
const Word TLB_CMD_FLUSH_ALL = 4;

// mcause values, interrupts have the top bit set
const Word CAUSE_INTERRUPT = 1u << 31;
const Word CAUSE_INSTR_MISALIGNED = 0;
const Word CAUSE_INSTR_ACCESS_FAULT = 1;
const Word CAUSE_ILLEGAL_INSTR = 2;
const Word CAUSE_BREAKPOINT = 3;
const Word CAUSE_LOAD_ACCESS_FAULT = 5;
const Word CAUSE_STORE_ACCESS_FAULT = 7;
const Word CAUSE_ECALL_FROM_U = 8;
const Word CAUSE_ECALL_FROM_M = 11;
const Word CAUSE_INSTR_PAGE_FAULT = 12;
const Word CAUSE_LOAD_PAGE_FAULT = 13;
const Word CAUSE_STORE_PAGE_FAULT = 15;
const Word CAUSE_MACHINE_TIMER_INT = CAUSE_INTERRUPT | 7;
const Word CAUSE_MACHINE_EXTERNAL_INT = CAUSE_INTERRUPT | 11;
