#include "Executor.hpp"
#include "Cluster.hpp"
#include "Decoder.hpp"
#include "Machine.hpp"
#include "Utils.hpp"
#include "MachineLog.hpp"
#include <limits>

// Immediates
void Executor::execLUI(Machine& cpu, Word instr)
{
    Word rd = Decoder::rd(instr);
    if (rd == 0) return;
    Word imm = Decoder::immU(instr);
    cpu.regs.write(rd, imm);
}
void Executor::execAUIPC(Machine& cpu, Word instr)
{
    Word rd = Decoder::rd(instr);
    if (rd == 0) return;
    Word imm = Decoder::immU(instr);
    Word currentPC = cpu.pc;
    cpu.regs.write(rd, currentPC + imm);
}

// I Type
void Executor::execADDI(Machine& cpu, Word instr)
{
    Word rd = Decoder::rd(instr);
    if (rd == 0) return;
    Word rs1 = Decoder::rs1(instr);
    Word imm = Decoder::immI(instr);
    Word val1 = cpu.regs[rs1];
    Word result = val1 + imm;
    cpu.regs.write(rd, result);
}

void Executor::execSLTI(Machine& cpu, Word instr)
{
    Word rd = Decoder::rd(instr);
    if (rd == 0) return;
    Word rs1 = Decoder::rs1(instr);

    Word imm = Decoder::immI(instr);
    int32_t val1 = static_cast<int32_t>(cpu.regs[rs1]);
    int32_t imm_signed = static_cast<int32_t>(imm);

    Word result = (val1 < imm_signed) ? 1 : 0;
    cpu.regs.write(rd, result);
}

void Executor::execSLTIU(Machine& cpu, Word instr)
{
    Word rd = Decoder::rd(instr);
    if (rd == 0) return;
    Word rs1 = Decoder::rs1(instr);

    Word imm = Decoder::immI(instr);
    Word val1 = cpu.regs[rs1];

    Word result = (val1 < imm) ? 1 : 0;
    cpu.regs.write(rd, result);
}

void Executor::execXORI(Machine& cpu, Word instr)
{
    Word rd = Decoder::rd(instr);
    if (rd == 0) return;
    Word rs1 = Decoder::rs1(instr);
    Word imm = Decoder::immI(instr);
    Word val1 = cpu.regs[rs1];
    Word result = val1 ^ imm;
    cpu.regs.write(rd, result);
}

void Executor::execORI(Machine& cpu, Word instr)
{
    Word rd = Decoder::rd(instr);
    if (rd == 0) return;
    Word rs1 = Decoder::rs1(instr);
    Word imm = Decoder::immI(instr);
    Word val1 = cpu.regs[rs1];
    Word result = val1 | imm;
    cpu.regs.write(rd, result);
}

void Executor::execANDI(Machine& cpu, Word instr)
{
    Word rd = Decoder::rd(instr);
    if (rd == 0) return;
    Word rs1 = Decoder::rs1(instr);
    Word imm = Decoder::immI(instr);
    Word val1 = cpu.regs[rs1];
    Word result = val1 & imm;
    cpu.regs.write(rd, result);
}
void Executor::execSLLI(Machine& cpu, Word instr)
{
    Word rd = Decoder::rd(instr);
    if (rd == 0) return;
    Word rs1 = Decoder::rs1(instr);

    Word val1 = cpu.regs[rs1];
    Word shamt = Decoder::shamtI(instr);
    Word result = val1 << shamt;
    cpu.regs.write(rd, result);
}
void Executor::execSRLI(Machine& cpu, Word instr)
{
    Word rd = Decoder::rd(instr);
    if (rd == 0) return;
    Word rs1 = Decoder::rs1(instr);

    Word val1 = cpu.regs[rs1];
    Word shamt = Decoder::shamtI(instr);
    Word result = val1 >> shamt;
    cpu.regs.write(rd, result);
}
void Executor::execSRAI(Machine& cpu, Word instr)
{
    Word rd = Decoder::rd(instr);
    if (rd == 0) return;
    Word rs1 = Decoder::rs1(instr);

    int32_t val1 = static_cast<int32_t>(cpu.regs[rs1]);
    Word shamt = Decoder::shamtI(instr);

    Word result = static_cast<Word>(val1 >> shamt);
    cpu.regs.write(rd, result);
}

// R type
void Executor::execADD(Machine& cpu, Word instr)
{
    Word rd = Decoder::rd(instr);
    if (rd == 0) return;
    Word rs1 = Decoder::rs1(instr);
    Word rs2 = Decoder::rs2(instr);
    Word val1 = cpu.regs[rs1];
    Word val2 = cpu.regs[rs2];
    Word result = val1 + val2;
    cpu.regs.write(rd, result);
}

void Executor::execSUB(Machine& cpu, Word instr)
{
    Word rd = Decoder::rd(instr);
    if (rd == 0) return;
    Word rs1 = Decoder::rs1(instr);
    Word rs2 = Decoder::rs2(instr);
    Word val1 = cpu.regs[rs1];
    Word val2 = cpu.regs[rs2];
    Word result = val1 - val2;
    cpu.regs.write(rd, result);
}

void Executor::execSLL(Machine& cpu, Word instr)
{
    Word rd = Decoder::rd(instr);
    if (rd == 0) return;
    Word rs1 = Decoder::rs1(instr);
    Word rs2 = Decoder::rs2(instr);

    Word val1 = cpu.regs[rs1];
    Word val2 = cpu.regs[rs2];
    Word shamt = Decoder::shamtR(val2);
    Word result = val1 << shamt;

    cpu.regs.write(rd, result);
}

void Executor::execSLT(Machine& cpu, Word instr)
{
    Word rd = Decoder::rd(instr);
    if (rd == 0) return;
    Word rs1 = Decoder::rs1(instr);
    Word rs2 = Decoder::rs2(instr);

    int32_t val1 = static_cast<int32_t>(cpu.regs[rs1]);
    int32_t val2 = static_cast<int32_t>(cpu.regs[rs2]);

    Word result = (val1 < val2) ? 1 : 0;

    cpu.regs.write(rd, result);
}

void Executor::execSLTU(Machine& cpu, Word instr)
{
    Word rd = Decoder::rd(instr);
    if (rd == 0) return;
    Word rs1 = Decoder::rs1(instr);
    Word rs2 = Decoder::rs2(instr);

    Word val1 = cpu.regs[rs1];
    Word val2 = cpu.regs[rs2];
    Word result = (val1 < val2) ? 1 : 0;

    cpu.regs.write(rd, result);
}

void Executor::execXOR(Machine& cpu, Word instr)
{
    Word rd = Decoder::rd(instr);
    if (rd == 0) return;
    Word rs1 = Decoder::rs1(instr);
    Word rs2 = Decoder::rs2(instr);
    Word val1 = cpu.regs[rs1];
    Word val2 = cpu.regs[rs2];
    Word result = val1 ^ val2;
    cpu.regs.write(rd, result);
}
void Executor::execSRL(Machine& cpu, Word instr)
{
    Word rd = Decoder::rd(instr);
    if (rd == 0) return;
    Word rs1 = Decoder::rs1(instr);
    Word rs2 = Decoder::rs2(instr);
    Word val1 = cpu.regs[rs1];
    Word val2 = cpu.regs[rs2];
    Word shamt = Decoder::shamtR(val2);
    Word result = val1 >> shamt;
    cpu.regs.write(rd, result);
}

void Executor::execSRA(Machine& cpu, Word instr)
{
    Word rd = Decoder::rd(instr);
    if (rd == 0) return;
    Word rs1 = Decoder::rs1(instr);
    Word rs2 = Decoder::rs2(instr);

    int32_t val1 = static_cast<int32_t>(cpu.regs[rs1]);
    Word val2 = cpu.regs[rs2];
    Word shamt = Decoder::shamtR(val2);
    Word result = static_cast<Word>(val1 >> shamt);
    cpu.regs.write(rd, result);
}

void Executor::execOR(Machine& cpu, Word instr)
{
    Word rd = Decoder::rd(instr);
    if (rd == 0) return;
    Word rs1 = Decoder::rs1(instr);
    Word rs2 = Decoder::rs2(instr);
    Word val1 = cpu.regs[rs1];
    Word val2 = cpu.regs[rs2];
    Word result = val1 | val2;
    cpu.regs.write(rd, result);
}
void Executor::execAND(Machine& cpu, Word instr)
{
    Word rd = Decoder::rd(instr);
    if (rd == 0) return;
    Word rs1 = Decoder::rs1(instr);
    Word rs2 = Decoder::rs2(instr);
    Word val1 = cpu.regs[rs1];
    Word val2 = cpu.regs[rs2];
    Word result = val1 & val2;
    cpu.regs.write(rd, result);
}

// CSR
void Executor::accessCSR(Machine& cpu, Word instr, Word operand, CSROp op)
{
    Word csr = instr >> 20;
    Word rd = Decoder::rd(instr);

    bool writes = (op == CSROp::Write) || Decoder::rs1(instr) != 0;

    // csr bits 9:8 hold the lowest privilege allowed, bits 11:10 == 3 mean read-only
    Word minMode = (csr >> 8) & 3;
    bool readOnly = ((csr >> 10) & 3) == 3;
    if (minMode > static_cast<Word>(cpu.mode) || (writes && readOnly))
    {
        cpu.raiseIllegal(instr);
        return;
    }

    Word oldValue = 0;
    if (!cpu.csrRead(csr, oldValue))
    {
        cpu.raiseIllegal(instr);
        return;
    }

    if (writes)
    {
        Word newValue = operand;
        if (op == CSROp::Set) newValue = oldValue | operand;
        else if (op == CSROp::Clear) newValue = oldValue & ~operand;
        if (!cpu.csrWrite(csr, newValue))
        {
            cpu.raiseIllegal(instr);
            return;
        }
    }
    cpu.regs.write(rd, oldValue);
}

void Executor::execCSRRW(Machine& cpu, Word instr)
{
    Executor::accessCSR(cpu, instr, cpu.regs[Decoder::rs1(instr)], CSROp::Write);
}
void Executor::execCSRRS(Machine& cpu, Word instr)
{
    Executor::accessCSR(cpu, instr, cpu.regs[Decoder::rs1(instr)], CSROp::Set);
}
void Executor::execCSRRC(Machine& cpu, Word instr)
{
    Executor::accessCSR(cpu, instr, cpu.regs[Decoder::rs1(instr)], CSROp::Clear);
}
void Executor::execCSRRWI(Machine& cpu, Word instr)
{
    Executor::accessCSR(cpu, instr, Decoder::rs1(instr), CSROp::Write);
}
void Executor::execCSRRSI(Machine& cpu, Word instr)
{
    Executor::accessCSR(cpu, instr, Decoder::rs1(instr), CSROp::Set);
}
void Executor::execCSRRCI(Machine& cpu, Word instr)
{
    Executor::accessCSR(cpu, instr, Decoder::rs1(instr), CSROp::Clear);
}

// System
void Executor::execECALL(Machine& cpu)
{
    Word cause = (cpu.mode == PrivilegeMode::User) ? CAUSE_ECALL_FROM_U : CAUSE_ECALL_FROM_M;
    cpu.raiseTrap(cause, 0);
}

void Executor::execEBREAK(Machine& cpu, Word)
{
    cpu.raiseTrap(CAUSE_BREAKPOINT, cpu.pc);
}

void Executor::execMRET(Machine& cpu, Word instr)
{
    if (cpu.mode != PrivilegeMode::Machine)
    {
        cpu.raiseIllegal(instr);
        return;
    }
    cpu.nextPC = cpu.doMret();
}

void Executor::execWFI(Machine& cpu, Word instr)
{
    if (cpu.mode != PrivilegeMode::Machine)
    {
        cpu.raiseIllegal(instr);
        return;
    }
    cpu.waitForInterrupt();
}

void Executor::execSFENCEVMA(Machine& cpu, Word instr)
{
    if (cpu.mode != PrivilegeMode::Machine)
    {
        cpu.raiseIllegal(instr);
        return;
    }
    // x0 as rs1 / rs2 means every address / every ASID: the register number decides, not the value in it
    Word rs1 = Decoder::rs1(instr);
    Word rs2 = Decoder::rs2(instr);
    HWLOG("CPU", "hart %zu: sfence.vma, %s, %s, TLB flush on every hart", cpu.hartId,
          rs1 != 0 ? "one page" : "every page", rs2 != 0 ? "one asid" : "every asid");
    cpu.cluster.flushTLBs(rs1 != 0, cpu.regs[rs1], rs2 != 0, cpu.regs[rs2] & SATP_ASID_MASK);
}

// Load
void Executor::execLB(Machine& cpu, Word instr)
{
    // x0 still performs the access so it can fault
    Word rd = Decoder::rd(instr);
    Word rs1 = Decoder::rs1(instr);
    Word imm = Decoder::immI(instr);
    Addr addr = cpu.regs[rs1] + imm;

    Word val = cpu.loadMemory(addr, 1);
    if (cpu.hasTrap()) return;

    int32_t signedVal = static_cast<int32_t>(static_cast<int8_t>(val));
    cpu.regs.write(rd, signedVal);
}
void Executor::execLH(Machine& cpu, Word instr)
{
    Word rd = Decoder::rd(instr);
    Word rs1 = Decoder::rs1(instr);
    Word imm = Decoder::immI(instr);
    Addr addr = cpu.regs[rs1] + imm;

    Word val = cpu.loadMemory(addr, 2);
    if (cpu.hasTrap()) return;
    int32_t signedVal = static_cast<int32_t>(static_cast<int16_t>(val));
    cpu.regs.write(rd, signedVal);
}

void Executor::execLW(Machine& cpu, Word instr)
{
    Word rd = Decoder::rd(instr);
    Word rs1 = Decoder::rs1(instr);
    Word imm = Decoder::immI(instr);
    Addr addr = cpu.regs[rs1] + imm;

    Word val = cpu.loadMemory(addr, 4);
    if (cpu.hasTrap()) return;
    cpu.regs.write(rd, val);
}
void Executor::execLBU(Machine& cpu, Word instr)
{
    Word rd = Decoder::rd(instr);
    Word rs1 = Decoder::rs1(instr);
    Word imm = Decoder::immI(instr);
    Addr addr = cpu.regs[rs1] + imm;

    Word val = cpu.loadMemory(addr, 1);
    if (cpu.hasTrap()) return;
    cpu.regs.write(rd, val & 0xFF);
}
void Executor::execLHU(Machine& cpu, Word instr)
{
    Word rd = Decoder::rd(instr);
    Word rs1 = Decoder::rs1(instr);
    Word imm = Decoder::immI(instr);
    Addr addr = cpu.regs[rs1] + imm;

    Word val = cpu.loadMemory(addr, 2);
    if (cpu.hasTrap()) return;
    cpu.regs.write(rd, val & 0xFFFF);
}

// Store
void Executor::execSB(Machine& cpu, Word instr)
{
    Word rs1 = Decoder::rs1(instr);
    Word rs2 = Decoder::rs2(instr);
    Word imm = Decoder::immS(instr);

    Addr addr = cpu.regs[rs1] + imm;
    Word val = cpu.regs[rs2];
    cpu.storeMemory(addr, 1, val);
}
void Executor::execSH(Machine& cpu, Word instr)
{
    Word rs1 = Decoder::rs1(instr);
    Word rs2 = Decoder::rs2(instr);
    Word imm = Decoder::immS(instr);

    Addr addr = cpu.regs[rs1] + imm;
    Word val = cpu.regs[rs2];
    cpu.storeMemory(addr, 2, val);
}
void Executor::execSW(Machine& cpu, Word instr)
{
    Word rs1 = Decoder::rs1(instr);
    Word rs2 = Decoder::rs2(instr);
    Word imm = Decoder::immS(instr);

    Addr addr = cpu.regs[rs1] + imm;
    Word val = cpu.regs[rs2];
    cpu.storeMemory(addr, 4, val);
}

// Jump
void Executor::execJAL(Machine& cpu, Word instr)
{
    Word rd = Decoder::rd(instr);
    Word imm = Decoder::immJ(instr);

    Addr returnAddrPC = cpu.pc + 4;

    if (!cpu.jumpTo(cpu.pc + imm)) return;
    if (rd != 0) cpu.regs.write(rd, returnAddrPC);
}

void Executor::execJALR(Machine& cpu, Word instr)
{
    Word rd = Decoder::rd(instr);
    Word rs1 = Decoder::rs1(instr);
    // JALR is I type
    Word imm = Decoder::immI(instr);
    Word val1 = cpu.regs[rs1];

    Addr returnAddrPC = cpu.pc + 4;

    // target uses rs1 before rd is written (rd may be rs1)
    if (!cpu.jumpTo((val1 + imm) & ~1u)) return;
    if (rd != 0) cpu.regs.write(rd, returnAddrPC);
}

// Branch
void Executor::execBEQ(Machine& cpu, Word instr)
{
    Word rs1 = Decoder::rs1(instr);
    Word rs2 = Decoder::rs2(instr);
    Word imm = Decoder::immB(instr);
    Word val1 = cpu.regs[rs1];
    Word val2 = cpu.regs[rs2];

    if (val1 == val2) cpu.jumpTo(cpu.pc + imm);
}
void Executor::execBNE(Machine& cpu, Word instr)
{
    Word rs1 = Decoder::rs1(instr);
    Word rs2 = Decoder::rs2(instr);
    Word imm = Decoder::immB(instr);
    Word val1 = cpu.regs[rs1];
    Word val2 = cpu.regs[rs2];

    if (val1 != val2) cpu.jumpTo(cpu.pc + imm);
}
void Executor::execBLT(Machine& cpu, Word instr)
{
    Word rs1 = Decoder::rs1(instr);
    Word rs2 = Decoder::rs2(instr);
    Word imm = Decoder::immB(instr);

    int32_t val1 = static_cast<int32_t>(cpu.regs[rs1]);
    int32_t val2 = static_cast<int32_t>(cpu.regs[rs2]);

    if (val1 < val2) cpu.jumpTo(cpu.pc + imm);
}
void Executor::execBGE(Machine& cpu, Word instr)
{
    Word rs1 = Decoder::rs1(instr);
    Word rs2 = Decoder::rs2(instr);
    Word imm = Decoder::immB(instr);

    int32_t val1 = static_cast<int32_t>(cpu.regs[rs1]);
    int32_t val2 = static_cast<int32_t>(cpu.regs[rs2]);

    if (val1 >= val2) cpu.jumpTo(cpu.pc + imm);
}
void Executor::execBLTU(Machine& cpu, Word instr)
{
    Word rs1 = Decoder::rs1(instr);
    Word rs2 = Decoder::rs2(instr);
    Word imm = Decoder::immB(instr);
    Word val1 = cpu.regs[rs1];
    Word val2 = cpu.regs[rs2];

    if (val1 < val2) cpu.jumpTo(cpu.pc + imm);
}
void Executor::execBGEU(Machine& cpu, Word instr)
{
    Word rs1 = Decoder::rs1(instr);
    Word rs2 = Decoder::rs2(instr);
    Word imm = Decoder::immB(instr);
    Word val1 = cpu.regs[rs1];
    Word val2 = cpu.regs[rs2];

    if (val1 >= val2) cpu.jumpTo(cpu.pc + imm);
}

// M Extension
void Executor::execMUL(Machine& cpu, Word instr)
{
    Word rd = Decoder::rd(instr);
    if (rd == 0) return;
    Word rs1 = Decoder::rs1(instr);
    Word rs2 = Decoder::rs2(instr);

    Word result = cpu.regs[rs1] * cpu.regs[rs2];
    cpu.regs.write(rd, result);
}

void Executor::execMULH(Machine& cpu, Word instr)
{
    Word rd = Decoder::rd(instr);
    if (rd == 0) return;
    Word rs1 = Decoder::rs1(instr);
    Word rs2 = Decoder::rs2(instr);

    int64_t op1 = static_cast<int32_t>(cpu.regs[rs1]);
    int64_t op2 = static_cast<int32_t>(cpu.regs[rs2]);
    int64_t result = op1 * op2;

    cpu.regs.write(rd, static_cast<Word>(result >> 32));
}

void Executor::execMULHSU(Machine& cpu, Word instr)
{
    Word rd = Decoder::rd(instr);
    if (rd == 0) return;
    Word rs1 = Decoder::rs1(instr);
    Word rs2 = Decoder::rs2(instr);

    int64_t op1 = static_cast<int32_t>(cpu.regs[rs1]);
    uint64_t op2 = static_cast<Word>(cpu.regs[rs2]);

    int64_t result = op1 * static_cast<int64_t>(op2);
    cpu.regs.write(rd, static_cast<Word>(result >> 32));
}

void Executor::execMULHU(Machine& cpu, Word instr)
{
    Word rd = Decoder::rd(instr);
    if (rd == 0) return;
    Word rs1 = Decoder::rs1(instr);
    Word rs2 = Decoder::rs2(instr);

    uint64_t op1 = static_cast<Word>(cpu.regs[rs1]);
    uint64_t op2 = static_cast<Word>(cpu.regs[rs2]);
    uint64_t result = op1 * op2;

    cpu.regs.write(rd, static_cast<Word>(result >> 32));
}

void Executor::execDIV(Machine& cpu, Word instr)
{
    Word rd = Decoder::rd(instr);
    if (rd == 0) return;
    Word rs1 = Decoder::rs1(instr);
    Word rs2 = Decoder::rs2(instr);

    int32_t dividend = static_cast<int32_t>(cpu.regs[rs1]);
    int32_t divisor = static_cast<int32_t>(cpu.regs[rs2]);

    // Corner Case 1: Division by Zero
    if (divisor == 0)
    {
        cpu.regs.write(rd, -1);
        return;
    }

    // Corner Case 2: Signed Overflow (INT_MIN / -1)
    if (dividend == std::numeric_limits<int32_t>::min() && divisor == -1)
    {
        cpu.regs.write(rd, static_cast<Word>(dividend));
        return;
    }

    cpu.regs.write(rd, static_cast<Word>(dividend / divisor));
}

void Executor::execDIVU(Machine& cpu, Word instr)
{
    Word rd = Decoder::rd(instr);
    if (rd == 0) return;
    Word rs1 = Decoder::rs1(instr);
    Word rs2 = Decoder::rs2(instr);

    Word dividend = cpu.regs[rs1];
    Word divisor = cpu.regs[rs2];

    // Corner Case: Division by Zero
    if (divisor == 0)
    {
        cpu.regs.write(rd, 0xFFFFFFFF);
        return;
    }

    cpu.regs.write(rd, dividend / divisor);
}

void Executor::execREM(Machine& cpu, Word instr)
{
    Word rd = Decoder::rd(instr);
    if (rd == 0) return;
    Word rs1 = Decoder::rs1(instr);
    Word rs2 = Decoder::rs2(instr);

    int32_t dividend = static_cast<int32_t>(cpu.regs[rs1]);
    int32_t divisor = static_cast<int32_t>(cpu.regs[rs2]);

    // Corner Case 1: Division by Zero
    if (divisor == 0)
    {
        cpu.regs.write(rd, static_cast<Word>(dividend));
        return;
    }

    // Corner Case 2: Signed Overflow (INT_MIN / -1)
    if (dividend == std::numeric_limits<int32_t>::min() && divisor == -1)
    {
        cpu.regs.write(rd, 0);
        return;
    }

    cpu.regs.write(rd, static_cast<Word>(dividend % divisor));
}

void Executor::execREMU(Machine& cpu, Word instr)
{
    Word rd = Decoder::rd(instr);
    if (rd == 0) return;
    Word rs1 = Decoder::rs1(instr);
    Word rs2 = Decoder::rs2(instr);

    Word dividend = cpu.regs[rs1];
    Word divisor = cpu.regs[rs2];

    // Corner Case: Division by Zero
    if (divisor == 0)
    {
        cpu.regs.write(rd, dividend);
        return;
    }

    cpu.regs.write(rd, dividend % divisor);
}

// A Extension
void Executor::execLR(Machine& cpu, Word instr)
{
    Word rd = Decoder::rd(instr);
    Addr addr = cpu.regs[Decoder::rs1(instr)];

    Addr paddr = 0;
    if (!cpu.translateAtomic(addr, AccessType::Read, paddr)) return;

    Word val = 0;
    if (!cpu.bus.load(paddr, 4, val))
    {
        cpu.raiseTrap(CAUSE_LOAD_ACCESS_FAULT, addr);
        return;
    }
    cpu.reservationValid = true;
    cpu.reservationAddr = paddr;
    cpu.cluster.noteReservation();
    cpu.regs.write(rd, val);
}

void Executor::execSC(Machine& cpu, Word instr)
{
    Word rd = Decoder::rd(instr);
    Addr addr = cpu.regs[Decoder::rs1(instr)];
    Word src = cpu.regs[Decoder::rs2(instr)];

    Addr paddr = 0;
    if (!cpu.translateAtomic(addr, AccessType::Write, paddr)) return;

    bool success = cpu.reservationValid && cpu.reservationAddr == paddr;
    cpu.reservationValid = false;
    if (success && !cpu.bus.store(paddr, 4, src))
    {
        cpu.raiseTrap(CAUSE_STORE_ACCESS_FAULT, addr);
        return;
    }
    if (success) cpu.cluster.invalidateReservation(paddr);
    cpu.regs.write(rd, success ? 0 : 1);
}

void Executor::execAMO(Machine& cpu, Word instr, Word (*combine)(Word old, Word operand))
{
    Word rd = Decoder::rd(instr);
    Addr addr = cpu.regs[Decoder::rs1(instr)];
    Word src = cpu.regs[Decoder::rs2(instr)];

    Addr paddr = 0;
    if (!cpu.translateAtomic(addr, AccessType::Write, paddr)) return;

    Word old = 0;
    if (!cpu.bus.load(paddr, 4, old))
    {
        cpu.raiseTrap(CAUSE_STORE_ACCESS_FAULT, addr);
        return;
    }
    if (!cpu.bus.store(paddr, 4, combine(old, src)))
    {
        cpu.raiseTrap(CAUSE_STORE_ACCESS_FAULT, addr);
        return;
    }
    cpu.cluster.invalidateReservation(paddr);
    cpu.regs.write(rd, old);
}

void Executor::execAMOSWAP(Machine& cpu, Word instr)
{
    execAMO(cpu, instr, [](Word, Word operand) { return operand; });
}

void Executor::execAMOADD(Machine& cpu, Word instr)
{
    execAMO(cpu, instr, [](Word old, Word operand) { return old + operand; });
}

void Executor::execAMOXOR(Machine& cpu, Word instr)
{
    execAMO(cpu, instr, [](Word old, Word operand) { return old ^ operand; });
}

void Executor::execAMOAND(Machine& cpu, Word instr)
{
    execAMO(cpu, instr, [](Word old, Word operand) { return old & operand; });
}

void Executor::execAMOOR(Machine& cpu, Word instr)
{
    execAMO(cpu, instr, [](Word old, Word operand) { return old | operand; });
}

void Executor::execAMOMIN(Machine& cpu, Word instr)
{
    execAMO(cpu, instr, [](Word old, Word operand) { return static_cast<int32_t>(old) < static_cast<int32_t>(operand) ? old : operand; });
}

void Executor::execAMOMAX(Machine& cpu, Word instr)
{
    execAMO(cpu, instr, [](Word old, Word operand) { return static_cast<int32_t>(old) > static_cast<int32_t>(operand) ? old : operand; });
}

void Executor::execAMOMINU(Machine& cpu, Word instr)
{
    execAMO(cpu, instr, [](Word old, Word operand) { return old < operand ? old : operand; });
}

void Executor::execAMOMAXU(Machine& cpu, Word instr)
{
    execAMO(cpu, instr, [](Word old, Word operand) { return old > operand ? old : operand; });
}
