#include "Machine.hpp"
#include "Cluster.hpp"
#include "Decoder.hpp"
#include "Executor.hpp"
#include "MachineLog.hpp"
#include <iostream>

Machine::Machine(std::size_t hartId, Cluster& cluster) : hartId(hartId), cluster(cluster), bus(cluster.getBus())
{
    // slot i holds i ^ 1, whose hash is itself, so no lookup can match an unfilled slot
    for (std::size_t i = 0; i < DECODE_CACHE_SIZE; i++) this->decodeCache[i] = {static_cast<Word>(i ^ 1), execIllegal};
    this->reset();
}

void Machine::reset()
{
    this->flushTLB(false, 0, false, 0);
    this->pc = MEMORY_BASE;
    this->nextPC = MEMORY_BASE;
    this->mode = PrivilegeMode::Machine;
    this->regs.reset();
    this->clearTrap();

    this->mstatus = 0;
    this->mtvec = 0;
    this->mepc = 0;
    this->mcause = 0;
    this->mtval = 0;
    this->mscratch = 0;
    this->mie = 0;
    this->mip = 0;
    this->satp = 0;
    this->cycle = 0;
    this->instret = 0;
    this->machineInstret = 0;
    this->pageWalks = 0;
    this->reservationValid = false;
    this->reservationAddr = 0;
    this->waiting = false;
}

Word Machine::fetch()
{
    if (this->pc & 3)
    {
        this->raiseTrap(CAUSE_INSTR_MISALIGNED, this->pc);
        return 0;
    }

    Addr paddr = 0;
    if (!this->translate(this->pc, AccessType::Execute, paddr)) return 0;

    Word instr = 0;
    if (!this->bus.load(paddr, 4, instr)) this->raiseTrap(CAUSE_INSTR_ACCESS_FAULT, this->pc);
    return instr;
}

void Machine::execIllegal(Machine& m, Word instr)
{
    m.raiseIllegal(instr);
}

void Machine::execNop(Machine&, Word)
{
}

void Machine::execEcall(Machine& m, Word)
{
    Executor::execECALL(m);
}

Machine::Handler Machine::decode(Word instr)
{
    Opcode op = Decoder::opcode(instr);
    Func3 func3 = Decoder::func3(instr);
    Func7 func7 = Decoder::func7(instr);

    switch (op)
    {
    // R-Type Instructions (Register to Register)
    case Opcode::R_Type:
    {
        if (func7 == Func7::M_TYPE)
        {
            switch (func3)
            {
            case Func3::MUL:
                return Executor::execMUL;
            case Func3::MULH:
                return Executor::execMULH;
            case Func3::MULHSU:
                return Executor::execMULHSU;
            case Func3::MULHU:
                return Executor::execMULHU;
            case Func3::DIV:
                return Executor::execDIV;
            case Func3::DIVU:
                return Executor::execDIVU;
            case Func3::REM:
                return Executor::execREM;
            case Func3::REMU:
                return Executor::execREMU;
            default:
                return execIllegal;
            }
        }

        switch (func3)
        {
        case Func3::ADD_SUB:
            switch (func7)
            {
            case Func7::ADD_SRL:
                return Executor::execADD;
            case Func7::SUB_SRA:
                return Executor::execSUB;
            default:
                return execIllegal;
            }

        case Func3::SLL:
            if (func7 != Func7::ADD_SRL)
            {
                return execIllegal;
            }
            return Executor::execSLL;

        case Func3::SLT:
            if (func7 != Func7::ADD_SRL)
            {
                return execIllegal;
            }
            return Executor::execSLT;

        case Func3::SLTU:
            if (func7 != Func7::ADD_SRL)
            {
                return execIllegal;
            }
            return Executor::execSLTU;

        case Func3::XOR:
            if (func7 != Func7::ADD_SRL)
            {
                return execIllegal;
            }
            return Executor::execXOR;

        case Func3::SRL_SRA:
            switch (func7)
            {
            case Func7::ADD_SRL:
                return Executor::execSRL;
            case Func7::SUB_SRA:
                return Executor::execSRA;
            default:
                return execIllegal;
            }

        case Func3::OR:
            if (func7 != Func7::ADD_SRL)
            {
                return execIllegal;
            }
            return Executor::execOR;

        case Func3::AND:
            if (func7 != Func7::ADD_SRL)
            {
                return execIllegal;
            }
            return Executor::execAND;
        default:
            return execIllegal;
        }
    }

    // I-Type Instructions (Immediate)
    case Opcode::I_Type:
        switch (func3)
        {
        case Func3::ADD_SUB:
            return Executor::execADDI;

        case Func3::SLL:
            if (func7 != Func7::ADD_SRL)
            {
                return execIllegal;
            }
            return Executor::execSLLI;

        case Func3::SLT:
            return Executor::execSLTI;

        case Func3::SLTU:
            return Executor::execSLTIU;

        case Func3::XOR:
            return Executor::execXORI;

        case Func3::SRL_SRA:
            switch (func7)
            {
            case Func7::ADD_SRL:
                return Executor::execSRLI;
            case Func7::SUB_SRA:
                return Executor::execSRAI;
            default:
                return execIllegal;
            }

        case Func3::OR:
            return Executor::execORI;

        case Func3::AND:
            return Executor::execANDI;
        default:
            return execIllegal;
        }

    // S-Type Instructions (Store)
    case Opcode::STORE:
        switch (func3)
        {
        case Func3::SB:
            return Executor::execSB;
        case Func3::SH:
            return Executor::execSH;
        case Func3::SW:
            return Executor::execSW;
        default:
            return execIllegal;
        }

    // B-Type Instructions (Branch)
    case Opcode::B_Type:
        switch (func3)
        {
        case Func3::BEQ:
            return Executor::execBEQ;
        case Func3::BNE:
            return Executor::execBNE;
        case Func3::BLT:
            return Executor::execBLT;
        case Func3::BGE:
            return Executor::execBGE;
        case Func3::BLTU:
            return Executor::execBLTU;
        case Func3::BGEU:
            return Executor::execBGEU;
        default:
            return execIllegal;
        }

    // Load Instructions
    case Opcode::LOAD:
        switch (func3)
        {
        case Func3::LB:
            return Executor::execLB;
        case Func3::LH:
            return Executor::execLH;
        case Func3::LW:
            return Executor::execLW;
        case Func3::LBU:
            return Executor::execLBU;
        case Func3::LHU:
            return Executor::execLHU;
        default:
            return execIllegal;
        }

    // U-Type & J-Type (Direct Handlers)
    case Opcode::LUI:
        return Executor::execLUI;
    case Opcode::AUIPC:
        return Executor::execAUIPC;
    case Opcode::JAL:
        return Executor::execJAL;
    case Opcode::JALR:
        return Executor::execJALR;

    case Opcode::SYSTEM:
        switch (func3)
        {
        case Func3::ECALL_EBREAK:
            if (instr == INSTR_ECALL)
                return execEcall;
            else if (instr == INSTR_EBREAK)
                return Executor::execEBREAK;
            else if (instr == INSTR_MRET)
                return Executor::execMRET;
            else if (instr == INSTR_WFI)
                return Executor::execWFI;
            else if ((instr & SFENCE_VMA_MASK) == SFENCE_VMA_MATCH)
                return Executor::execSFENCEVMA;
            else
                return execIllegal;
        case Func3::CSRRW:
            return Executor::execCSRRW;
        case Func3::CSRRS:
            return Executor::execCSRRS;
        case Func3::CSRRC:
            return Executor::execCSRRC;
        case Func3::CSRRWI:
            return Executor::execCSRRWI;
        case Func3::CSRRSI:
            return Executor::execCSRRSI;
        case Func3::CSRRCI:
            return Executor::execCSRRCI;
        default:
            return execIllegal;
        }

    case Opcode::AMO:
        if (func3 != Func3::AMO_W)
        {
            return execIllegal;
        }
        switch (Decoder::func5(instr))
        {
        case Func5::LR:
            return Executor::execLR;
        case Func5::SC:
            return Executor::execSC;
        case Func5::AMOSWAP:
            return Executor::execAMOSWAP;
        case Func5::AMOADD:
            return Executor::execAMOADD;
        case Func5::AMOXOR:
            return Executor::execAMOXOR;
        case Func5::AMOAND:
            return Executor::execAMOAND;
        case Func5::AMOOR:
            return Executor::execAMOOR;
        case Func5::AMOMIN:
            return Executor::execAMOMIN;
        case Func5::AMOMAX:
            return Executor::execAMOMAX;
        case Func5::AMOMINU:
            return Executor::execAMOMINU;
        case Func5::AMOMAXU:
            return Executor::execAMOMAXU;
        default:
            return execIllegal;
        }

    // Memory Ordering Instructions (FENCE)
    case Opcode::MISC_MEM:
        switch (func3)
        {
        case Func3::FENCE:
            return execNop;
        case Func3::FENCE_I:
            return execNop;
        default:
            return execIllegal;
        }
    default:
        return execIllegal;
    }
}

void Machine::execute(Word instr)
{
    DecodeEntry& e = this->decodeCache[(instr ^ (instr >> 12)) & (DECODE_CACHE_SIZE - 1)];
    if (e.instr != instr)
    {
        e.instr = instr;
        e.fn = decode(instr);
    }
    e.fn(*this, instr);
}


void Machine::step()
{
    this->clearTrap();
    this->cycle++;

    if ((this->mip & this->mie) != 0 && this->checkInterrupts()) return;

    // the mode the instruction runs in (mret leaves M-mode but retires as a kernel instruction)
    PrivilegeMode executingMode = this->mode;
    Word instr = this->fetch();

    if (!this->trap.pending)
    {
        this->nextPC = this->pc + 4;
        this->execute(instr);
    }

    // the instruction did not retire, pc stays on it (mepc)
    if (this->trap.pending)
    {
        this->enterTrap();
        return;
    }

    this->pc = this->nextPC;
    this->instret++;
    if (executingMode == PrivilegeMode::Machine) this->machineInstret++;
}

static const char* trapName(Word cause)
{
    switch (cause)
    {
    case CAUSE_INSTR_MISALIGNED: return "instruction address misaligned";
    case CAUSE_INSTR_ACCESS_FAULT: return "instruction access fault";
    case CAUSE_ILLEGAL_INSTR: return "illegal instruction";
    case CAUSE_BREAKPOINT: return "breakpoint";
    case CAUSE_LOAD_MISALIGNED: return "load address misaligned";
    case CAUSE_LOAD_ACCESS_FAULT: return "load access fault";
    case CAUSE_STORE_MISALIGNED: return "store address misaligned";
    case CAUSE_STORE_ACCESS_FAULT: return "store access fault";
    case CAUSE_ECALL_FROM_U:
    case CAUSE_ECALL_FROM_M: return "ecall";
    case CAUSE_INSTR_PAGE_FAULT: return "instruction page fault";
    case CAUSE_LOAD_PAGE_FAULT: return "load page fault";
    case CAUSE_STORE_PAGE_FAULT: return "store page fault";
    case CAUSE_MACHINE_TIMER_INT: return "timer interrupt";
    case CAUSE_MACHINE_EXTERNAL_INT: return "external interrupt";
    default: return "unknown";
    }
}

static const char* accessName(AccessType access)
{
    if (access == AccessType::Write) return "store";
    if (access == AccessType::Execute) return "fetch";
    return "load";
}

void Machine::raiseTrap(Word cause, Word value)
{
    if (this->trap.pending) return;
    this->trap.pending = true;
    this->trap.cause = cause;
    this->trap.value = value;
}

void Machine::enterTrap()
{
    HWLOG("CPU", "hart %zu: trap from %c: %s, pc 0x%08x, tval 0x%08x", this->hartId, this->mode == PrivilegeMode::Machine ? 'M' : 'U',
          trapName(this->trap.cause), this->pc, this->trap.value);
    this->mepc = this->pc;
    this->mcause = this->trap.cause;
    this->mtval = this->trap.value;

    Word previousMie = (this->mstatus & MSTATUS_MIE) ? MSTATUS_MPIE : 0;
    this->mstatus &= ~(MSTATUS_MIE | MSTATUS_MPIE | MSTATUS_MPP);
    this->mstatus |= previousMie | (static_cast<Word>(this->mode) << MSTATUS_MPP_SHIFT);
    this->mode = PrivilegeMode::Machine;
    this->reservationValid = false;
    this->pc = this->mtvec;
}

bool Machine::checkInterrupts()
{
    // M-mode interrupts are always enabled in U-mode, in M-mode only with mstatus.MIE
    if (this->mode == PrivilegeMode::Machine && !(this->mstatus & MSTATUS_MIE)) return false;

    Word pending = this->mip & this->mie;
    if (pending & MIP_MEIP)
        this->raiseTrap(CAUSE_MACHINE_EXTERNAL_INT, 0);
    else if (pending & MIP_MTIP)
        this->raiseTrap(CAUSE_MACHINE_TIMER_INT, 0);
    else
        return false;

    this->enterTrap();
    return true;
}

Addr Machine::doMret()
{
    Word mpp = (this->mstatus & MSTATUS_MPP) >> MSTATUS_MPP_SHIFT;
    this->mode = (mpp == static_cast<Word>(PrivilegeMode::Machine)) ? PrivilegeMode::Machine : PrivilegeMode::User;
    this->reservationValid = false;

    Word restoredMie = (this->mstatus & MSTATUS_MPIE) ? MSTATUS_MIE : 0;
    this->mstatus &= ~(MSTATUS_MIE | MSTATUS_MPP);
    this->mstatus |= restoredMie | MSTATUS_MPIE;
    return this->mepc;
}

void Machine::waitForInterrupt()
{
    if ((this->mip & this->mie) == 0) this->waiting = true;
}

bool Machine::jumpTo(Addr target)
{
    // no compressed instructions, targets must be 4 byte aligned
    if (target & 3)
    {
        this->raiseTrap(CAUSE_INSTR_MISALIGNED, target);
        return false;
    }
    this->nextPC = target;
    return true;
}

void Machine::setInterruptPending(Word bit, bool pending)
{
    if (pending)
        this->mip |= bit & (MIP_MTIP | MIP_MEIP);
    else
        this->mip &= ~bit;
}

static Word pageFaultCause(AccessType access)
{
    if (access == AccessType::Write) return CAUSE_STORE_PAGE_FAULT;
    if (access == AccessType::Execute) return CAUSE_INSTR_PAGE_FAULT;
    return CAUSE_LOAD_PAGE_FAULT;
}

static Word accessFaultCause(AccessType access)
{
    if (access == AccessType::Write) return CAUSE_STORE_ACCESS_FAULT;
    if (access == AccessType::Execute) return CAUSE_INSTR_ACCESS_FAULT;
    return CAUSE_LOAD_ACCESS_FAULT;
}

void Machine::clearPageCache()
{
    for (auto& cache : this->pageCache)
    {
        for (PageEntry& e : cache) e.vpn = NO_PAGE;
    }
}

inline bool Machine::translate(Addr vaddr, AccessType access, Addr& paddr)
{
    // M-mode accesses are physical (no MPRV), so are U-mode ones while satp is Bare
    if (this->mode == PrivilegeMode::Machine || !(this->satp & SATP_MODE_SV32))
    {
        paddr = vaddr;
        return true;
    }

    Addr vpn = vaddr >> 12;
    PageEntry& e = this->pageCache[static_cast<std::size_t>(access)][vpn % PAGE_CACHE_SIZE];
    if (e.vpn == vpn)
    {
        paddr = e.page | (vaddr & (SV32_PAGE_SIZE - 1));
        return true;
    }

    return this->translateSlow(vaddr, access, paddr);
}

__attribute__((noinline)) bool Machine::translateSlow(Addr vaddr, AccessType access, Addr& paddr)
{
    Word asid = (this->satp >> SATP_ASID_SHIFT) & SATP_ASID_MASK;
    if (this->tlb.translate(vaddr, asid, access, paddr))
    {
        Addr vpn = vaddr >> 12;
        this->pageCache[static_cast<std::size_t>(access)][vpn % PAGE_CACHE_SIZE] = {vpn, paddr & ~(SV32_PAGE_SIZE - 1)};
        return true;
    }

    // the TLB may have dropped an entry, and the walk may insert one
    this->clearPageCache();
    if (this->walk(vaddr, access, paddr)) return true;
    HWLOG("MMU", "hart %zu: walk for %s of va 0x%08x: %s", this->hartId, accessName(access), vaddr, trapName(this->trap.cause));
    return false;
}

bool Machine::walk(Addr vaddr, AccessType access, Addr& paddr)
{
    this->pageWalks++;
    Word asid = (this->satp >> SATP_ASID_SHIFT) & SATP_ASID_MASK;

    uint64_t table = static_cast<uint64_t>(this->satp & SATP_PPN_MASK) << 12;
    int level = 1;
    Word pte = 0;
    Addr pteAddr = 0;
    while (true)
    {
        Word index = (level == 1) ? (vaddr >> 22) : ((vaddr >> 12) & SV32_VPN_MASK);
        uint64_t address = table + static_cast<uint64_t>(index) * 4;

        // the walker reads page tables from RAM only, anything else is an access fault of the original access
        if (address < MEMORY_BASE || address + 4 > static_cast<uint64_t>(MEMORY_BASE) + this->cluster.getRamSize() || !this->bus.load(static_cast<Addr>(address), 4, pte))
        {
            this->raiseTrap(accessFaultCause(access), vaddr);
            return false;
        }
        pteAddr = static_cast<Addr>(address);

        // step 3: invalid, or W without R (reserved)
        if (!(pte & PTE_V) || (!(pte & PTE_R) && (pte & PTE_W)))
        {
            this->raiseTrap(pageFaultCause(access), vaddr);
            return false;
        }

        if (pte & (PTE_R | PTE_X)) break;
        if (level == 0)
        {
            this->raiseTrap(pageFaultCause(access), vaddr);
            return false;
        }
        level--;
        table = static_cast<uint64_t>(pte >> PTE_PPN_SHIFT) << 12;
    }

    // U-mode needs U, then R / W / X (no MXR, no SUM: there is no S-mode)
    Word needed = PTE_R;
    if (access == AccessType::Execute) needed = PTE_X;
    else if (access == AccessType::Write) needed = PTE_W;
    if (!(pte & PTE_U) || !(pte & needed))
    {
        this->raiseTrap(pageFaultCause(access), vaddr);
        return false;
    }

    Word ppn = pte >> PTE_PPN_SHIFT;
    if (level == 1 && (ppn & SV32_VPN_MASK) != 0)
    {
        this->raiseTrap(pageFaultCause(access), vaddr);
        return false;
    }

    // the bus is 32 bit: a physical address above 4GB is an access fault
    if ((ppn >> 20) != 0)
    {
        this->raiseTrap(accessFaultCause(access), vaddr);
        return false;
    }

    // the hardware sets A, and D on a store, and writes the PTE back
    Word updated = pte | PTE_A;
    if (access == AccessType::Write) updated |= PTE_D;
    if (updated != pte)
    {
        if (!this->bus.store(pteAddr, 4, updated))
        {
            this->raiseTrap(accessFaultCause(access), vaddr);
            return false;
        }
        pte = updated;
    }

    this->tlb.insert(asid, vaddr, pte, level == 1);

    Addr offsetMask = (level == 1) ? SV32_MEGAPAGE_SIZE - 1 : SV32_PAGE_SIZE - 1;
    paddr = (ppn << 12) | (vaddr & offsetMask);
    HWLOG("MMU", "hart %zu: walk for %s of va 0x%08x -> pa 0x%08x, %c%c%c%c, %s", this->hartId, accessName(access), vaddr, paddr,
          (pte & PTE_R) ? 'r' : '-', (pte & PTE_W) ? 'w' : '-', (pte & PTE_X) ? 'x' : '-', (pte & PTE_U) ? 'u' : '-',
          level == 1 ? "4 MB megapage" : "4 KB page");
    return true;
}

Word Machine::loadMemory(Addr vaddr, std::size_t size)
{
    // a misaligned access crossing a page is split into bytes, each byte translated on its own
    if ((vaddr & (SV32_PAGE_SIZE - 1)) + size > SV32_PAGE_SIZE)
    {
        Addr paddrs[4];
        for (std::size_t i = 0; i < size; ++i)
        {
            if (!this->translate(vaddr + i, AccessType::Read, paddrs[i])) return 0;
        }

        Word value = 0;
        for (std::size_t i = 0; i < size; ++i)
        {
            Word byte = 0;
            if (!this->bus.load(paddrs[i], 1, byte))
            {
                this->raiseTrap(CAUSE_LOAD_ACCESS_FAULT, vaddr + i);
                return 0;
            }
            value |= byte << (i * 8);
        }
        return value;
    }

    Addr paddr = 0;
    if (!this->translate(vaddr, AccessType::Read, paddr)) return 0;

    Word value = 0;
    if (!this->bus.load(paddr, size, value)) this->raiseTrap(CAUSE_LOAD_ACCESS_FAULT, vaddr);
    return value;
}

void Machine::storeMemory(Addr vaddr, std::size_t size, Word value)
{
    if ((vaddr & (SV32_PAGE_SIZE - 1)) + size > SV32_PAGE_SIZE)
    {
        Addr paddrs[4];
        for (std::size_t i = 0; i < size; ++i)
        {
            if (!this->translate(vaddr + i, AccessType::Write, paddrs[i])) return;
            this->cluster.invalidateReservation(paddrs[i]);
        }

        for (std::size_t i = 0; i < size; ++i)
        {
            if (!this->bus.store(paddrs[i], 1, (value >> (i * 8)) & 0xFF))
            {
                this->raiseTrap(CAUSE_STORE_ACCESS_FAULT, vaddr + i);
                return;
            }
        }
        return;
    }

    Addr paddr = 0;
    if (!this->translate(vaddr, AccessType::Write, paddr)) return;
    this->cluster.invalidateReservation(paddr);
    if (!this->bus.store(paddr, size, value)) this->raiseTrap(CAUSE_STORE_ACCESS_FAULT, vaddr);
}

bool Machine::translateAtomic(Addr vaddr, AccessType access, Addr& paddr)
{
    if (vaddr & 3)
    {
        this->raiseTrap(access == AccessType::Write ? CAUSE_STORE_MISALIGNED : CAUSE_LOAD_MISALIGNED, vaddr);
        return false;
    }
    return this->translate(vaddr, access, paddr);
}

bool Machine::csrRead(Word csr, Word& value)
{
    switch (csr)
    {
    case CSR_MSTATUS:
        value = this->mstatus;
        return true;
    case CSR_MISA:
        value = MISA_VALUE;
        return true;
    case CSR_MIE:
        value = this->mie;
        return true;
    case CSR_MTVEC:
        value = this->mtvec;
        return true;
    case CSR_MSCRATCH:
        value = this->mscratch;
        return true;
    case CSR_MEPC:
        value = this->mepc;
        return true;
    case CSR_MCAUSE:
        value = this->mcause;
        return true;
    case CSR_MTVAL:
        value = this->mtval;
        return true;
    case CSR_MIP:
        value = this->mip;
        return true;
    case CSR_MCYCLE:
    case CSR_CYCLE:
        value = static_cast<Word>(this->cycle);
        return true;
    case CSR_MCYCLEH:
    case CSR_CYCLEH:
        value = static_cast<Word>(this->cycle >> 32);
        return true;
    case CSR_MINSTRET:
    case CSR_INSTRET:
        value = static_cast<Word>(this->instret);
        return true;
    case CSR_MINSTRETH:
    case CSR_INSTRETH:
        value = static_cast<Word>(this->instret >> 32);
        return true;
    case CSR_MHARTID:
        value = static_cast<Word>(this->hartId);
        return true;
    case CSR_SATP:
        value = this->satp;
        return true;
    default:
        return false;
    }
}

bool Machine::csrWrite(Word csr, Word value)
{
    switch (csr)
    {
    case CSR_MSTATUS:
    {
        // only MIE, MPIE and MPP exist, MPP holds M or U (anything else becomes U)
        Word mpp = (value & MSTATUS_MPP) >> MSTATUS_MPP_SHIFT;
        if (mpp != static_cast<Word>(PrivilegeMode::Machine)) mpp = static_cast<Word>(PrivilegeMode::User);
        this->mstatus = (value & (MSTATUS_MIE | MSTATUS_MPIE)) | (mpp << MSTATUS_MPP_SHIFT);
        return true;
    }
    case CSR_MISA:
        return true;
    case CSR_MIE:
        this->mie = value & (MIP_MTIP | MIP_MEIP);
        return true;
    case CSR_MTVEC:
        this->mtvec = value & ~3u;
        return true;
    case CSR_MSCRATCH:
        this->mscratch = value;
        return true;
    case CSR_MEPC:
        this->mepc = value & ~3u;
        return true;
    case CSR_MCAUSE:
        this->mcause = value;
        return true;
    case CSR_MTVAL:
        this->mtval = value;
        return true;
    case CSR_MIP:
        // MTIP and MEIP are driven by devices, writes are ignored
        return true;
    case CSR_MCYCLE:
        this->cycle = (this->cycle & 0xFFFFFFFF00000000ULL) | value;
        return true;
    case CSR_MCYCLEH:
        this->cycle = (this->cycle & 0xFFFFFFFFULL) | (static_cast<uint64_t>(value) << 32);
        return true;
    case CSR_MINSTRET:
        this->instret = (this->instret & 0xFFFFFFFF00000000ULL) | value;
        return true;
    case CSR_MINSTRETH:
        this->instret = (this->instret & 0xFFFFFFFFULL) | (static_cast<uint64_t>(value) << 32);
        return true;
    case CSR_SATP:
        // WARL: MODE Bare/Sv32, 9 bit ASID, 22 bit PPN; no TLB flush, entries carry the ASID
        this->clearPageCache();
        if (value != this->satp)
            HWLOG("CPU", "hart %zu: satp: %s, asid %u, root table 0x%08x", this->hartId, (value & SATP_MODE_SV32) ? "Sv32" : "Bare",
                  (value >> SATP_ASID_SHIFT) & SATP_ASID_MASK, (value & SATP_PPN_MASK) << 12);
        this->satp = value;
        return true;
    default:
        return false;
    }
}

void Machine::dumpRegisters()
{
    std::cout << "PC: 0x" << std::hex << this->pc << "\n";
    for (int i = 0; i < 32; ++i)
    {
        std::cout << "x" << std::dec << i << ": " << std::hex << this->regs[i] << "\n";
    }
}
