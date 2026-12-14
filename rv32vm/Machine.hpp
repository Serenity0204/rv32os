#pragma once

#include "Bus.hpp"
#include "Common.hpp"
#include "Csr.hpp"
#include "RegFile.hpp"
#include "Tlb.hpp"

class Clint;
class Executor;

// exception or interrupt raised by the last step, value goes to mtval
struct Trap
{
    bool pending = false;
    Word cause = 0;
    Word value = 0;
};

class Machine
{
public:
    friend class Executor;
    Machine();
    ~Machine() = default;

    void step();
    void reset();
    void dumpRegisters();

    // PC
    inline Addr getPC() { return this->pc; }
    inline void setPC(Addr newPc) { this->pc = newPc; }

    // trap taken by the last step (mepc/mcause/mtval are already updated)
    inline bool hasTrap() const { return this->trap.pending; }
    inline Trap getTrap() const { return this->trap; }
    inline void clearTrap()
    {
        this->trap.pending = false;
        this->trap.cause = 0;
        this->trap.value = 0;
    }

    // transitional host mode (removed in M4): a trap updates the CSRs but does not jump to mtvec,
    // step() returns and the host kernel finishes the trap with trapReturn()
    inline void setExternalTrapHandling(bool enabled) { this->externalTrapHandling = enabled; }
    // same as mret: pc = mepc, mode = mstatus.MPP
    void trapReturn();

    // host side CSR access, no privilege checks (unknown CSRs read 0 and ignore writes)
    Word readCSR(Word csr);
    void writeCSR(Word csr, Word value);
    inline PrivilegeMode getMode() const { return this->mode; }

    // interrupt lines of devices, bit is a mip bit (MIP_MTIP / MIP_MEIP)
    void setInterruptPending(Word bit, bool pending);

    // the CLINT derives mtime from instret and is told when an instruction retires
    inline void attachClint(Clint* timer) { this->clint = timer; }
    inline uint64_t getInstret() const { return this->instret; }

    // reg
    inline Word readReg(std::size_t index) { return this->regs[index]; }
    inline void writeReg(std::size_t index, Word value) { this->regs.write(index, value); }
    inline RegFile& getRegs() { return this->regs; }

    // physical address space
    inline Bus& getBus() { return this->bus; }

private:
    RegFile regs;
    Bus bus;
    Tlb tlb;
    Addr pc;
    // set by branches and jumps, step() moves pc to it when the instruction retires
    Addr nextPC;
    PrivilegeMode mode;
    Trap trap;
    bool externalTrapHandling = false;
    Clint* clint = nullptr;

    // CSRs
    Word mstatus;
    Word mtvec;
    Word mepc;
    Word mcause;
    Word mtval;
    Word mscratch;
    Word mie;
    Word mip;
    Word tlbVpn;
    Word tlbData;
    Word asid;
    uint64_t cycle;
    uint64_t instret;

    Word fetch();
    void execute(Word instr);

    // memory access for the current mode (M = physical, U = through the TLB), faults raise a trap
    bool translate(Addr vaddr, AccessType access, Addr& paddr);
    Word loadMemory(Addr vaddr, std::size_t size);
    void storeMemory(Addr vaddr, std::size_t size, Word value);

    // traps
    void raiseTrap(Word cause, Word value);
    inline void raiseIllegal(Word instr) { this->raiseTrap(CAUSE_ILLEGAL_INSTR, instr); }
    void enterTrap();
    bool checkInterrupts();
    Addr doMret();
    // wfi: with nothing pending the hart idles until the timer fires (when it is enabled)
    void waitForInterrupt();

    // return false (and raise a misaligned trap) when the target is not 4 byte aligned
    bool jumpTo(Addr target);

    // return false when the CSR does not exist (or is read-only for writes)
    bool csrRead(Word csr, Word& value);
    bool csrWrite(Word csr, Word value);
    void tlbCommand(Word cmd);
};
