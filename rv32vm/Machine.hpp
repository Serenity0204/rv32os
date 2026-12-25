#pragma once

#include "Bus.hpp"
#include "Platform.hpp"
#include "CSR.hpp"
#include "RegFile.hpp"
#include "TLB.hpp"

class Cluster;
class Executor;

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
    Machine(std::size_t hartId, Cluster& cluster);
    ~Machine() = default;

    void step();
    void reset();
    void dumpRegisters();

    // PC
    inline Addr getPC() { return this->pc; }
    inline void setPC(Addr newPC) { this->pc = newPC; }

    inline bool hasTrap() const { return this->trap.pending; }
    inline Trap getTrap() const { return this->trap; }
    inline void clearTrap()
    {
        this->trap.pending = false;
        this->trap.cause = 0;
        this->trap.value = 0;
    }

    inline PrivilegeMode getMode() const { return this->mode; }
    inline Word getSatp() const { return this->satp; }

    void setInterruptPending(Word bit, bool pending);
    // MEIP is the OR of the device lines (EXTERNAL_*): each device only moves its own
    static const Word EXTERNAL_UART = 1u << 0;
    static const Word EXTERNAL_DISK = 1u << 1;
    static const Word EXTERNAL_RTC = 1u << 2;
    void setExternalLine(Word source, bool raised);

    // wfi parks the hart until an enabled interrupt is pending, the cluster decides when to resume it
    inline bool isWaiting() const { return this->waiting; }
    inline void wake() { this->waiting = false; }
    inline Word pendingInterrupts() const { return this->mip & this->mie; }
    inline Word getInterruptEnable() const { return this->mie; }
    inline void flushTLB(bool hasAddr, Addr vaddr, bool hasASID, Word asid)
    {
        this->tlb.flush(hasAddr, vaddr, hasASID, asid);
        this->clearPageCache();
    }
    inline void clearReservation(Addr paddr)
    {
        if (this->reservationAddr == paddr) this->reservationValid = false;
    }

    inline bool hasReservation() const { return this->reservationValid; }

    inline uint64_t getInstret() const { return this->instret; }
    // instructions retired in M-mode (the kernel), the rest of instret ran in U-mode
    inline uint64_t getMachineInstret() const { return this->machineInstret; }
    inline uint64_t getPageWalks() const { return this->pageWalks; }

    // reg
    inline Word readReg(std::size_t index) { return this->regs[index]; }
    inline void writeReg(std::size_t index, Word value) { this->regs.write(index, value); }
    inline RegFile& getRegs() { return this->regs; }

    inline Bus& getBus() { return this->bus; }

private:
    RegFile regs;
    std::size_t hartId;
    Cluster& cluster;
    Bus& bus;
    TLB tlb;
    Addr pc;
    Addr nextPC;
    PrivilegeMode mode;
    Trap trap;
    bool waiting;

    Word mstatus;
    Word mtvec;
    Word mepc;
    Word mcause;
    Word mtval;
    Word mscratch;
    Word mie;
    Word mip;
    Word externalLines;
    Word satp;
    uint64_t cycle;
    uint64_t instret;
    uint64_t machineInstret;
    uint64_t pageWalks;
    bool reservationValid;
    Addr reservationAddr;

    Word fetch();
    void execute(Word instr);

    // decode depends on the instruction word only, so the cache is keyed by it and never invalidated
    using Handler = void (*)(Machine&, Word);
    static constexpr std::size_t DECODE_CACHE_SIZE = 4096;
    struct DecodeEntry
    {
        Word instr;
        Handler fn;
    };
    DecodeEntry decodeCache[DECODE_CACHE_SIZE];

    // recent TLB answers per access type, emptied whenever the TLB or satp may change
    static constexpr std::size_t PAGE_CACHE_SIZE = 64;
    static constexpr Addr NO_PAGE = ~static_cast<Addr>(0);
    struct PageEntry
    {
        Addr vpn;
        Addr page;
    };
    PageEntry pageCache[3][PAGE_CACHE_SIZE];
    void clearPageCache();

    static Handler decode(Word instr);
    static void execIllegal(Machine& m, Word instr);
    static void execNop(Machine& m, Word instr);
    static void execEcall(Machine& m, Word instr);

    // M and Bare are physical, U goes through satp and the TLB; faults raise a trap
    bool translate(Addr vaddr, AccessType access, Addr& paddr);
    bool translateSlow(Addr vaddr, AccessType access, Addr& paddr);
    bool walk(Addr vaddr, AccessType access, Addr& paddr);
    Word loadMemory(Addr vaddr, std::size_t size);
    void storeMemory(Addr vaddr, std::size_t size, Word value);
    // atomics trap on misalignment instead of splitting
    bool translateAtomic(Addr vaddr, AccessType access, Addr& paddr);

    // traps
    void raiseTrap(Word cause, Word value);
    inline void raiseIllegal(Word instr) { this->raiseTrap(CAUSE_ILLEGAL_INSTR, instr); }
    void enterTrap();
    bool checkInterrupts();
    Addr doMret();
    void waitForInterrupt();

    bool jumpTo(Addr target);

    bool csrRead(Word csr, Word& value);
    bool csrWrite(Word csr, Word value);
};
