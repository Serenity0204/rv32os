#include "Machine.hpp"
#include "Clint.hpp"
#include "Decoder.hpp"
#include "Executor.hpp"
#include "Uart.hpp"
#include <iostream>

Machine::Machine()
{
    this->reset();
}

void Machine::reset()
{
    // reset vector is the RAM base, in M-mode with every CSR cleared
    this->tlb.flushAll();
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
    this->tlbVpn = 0;
    this->tlbData = 0;
    this->asid = 0;
    this->cycle = 0;
    this->instret = 0;
    this->machineInstret = 0;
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

void Machine::execute(Word instr)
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
                Executor::execMUL(*this, instr);
                break;
            case Func3::MULH:
                Executor::execMULH(*this, instr);
                break;
            case Func3::MULHSU:
                Executor::execMULHSU(*this, instr);
                break;
            case Func3::MULHU:
                Executor::execMULHU(*this, instr);
                break;
            case Func3::DIV:
                Executor::execDIV(*this, instr);
                break;
            case Func3::DIVU:
                Executor::execDIVU(*this, instr);
                break;
            case Func3::REM:
                Executor::execREM(*this, instr);
                break;
            case Func3::REMU:
                Executor::execREMU(*this, instr);
                break;
            default:
                this->raiseIllegal(instr);
                break;
            }
            break;
        }

        switch (func3)
        {
        case Func3::ADD_SUB:
            switch (func7)
            {
            case Func7::ADD_SRL:
                Executor::execADD(*this, instr);
                break;
            case Func7::SUB_SRA:
                Executor::execSUB(*this, instr);
                break;
            default:
                this->raiseIllegal(instr);
                break;
            }
            break;

        case Func3::SLL:
            if (func7 != Func7::ADD_SRL)
            {
                this->raiseIllegal(instr);
                break;
            }
            Executor::execSLL(*this, instr);
            break;

        case Func3::SLT:
            if (func7 != Func7::ADD_SRL)
            {
                this->raiseIllegal(instr);
                break;
            }
            Executor::execSLT(*this, instr);
            break;

        case Func3::SLTU:
            if (func7 != Func7::ADD_SRL)
            {
                this->raiseIllegal(instr);
                break;
            }
            Executor::execSLTU(*this, instr);
            break;

        case Func3::XOR:
            if (func7 != Func7::ADD_SRL)
            {
                this->raiseIllegal(instr);
                break;
            }
            Executor::execXOR(*this, instr);
            break;

        case Func3::SRL_SRA:
            switch (func7)
            {
            case Func7::ADD_SRL:
                Executor::execSRL(*this, instr);
                break;
            case Func7::SUB_SRA:
                Executor::execSRA(*this, instr);
                break;
            default:
                this->raiseIllegal(instr);
                break;
            }

            break;

        case Func3::OR:
            if (func7 != Func7::ADD_SRL)
            {
                this->raiseIllegal(instr);
                break;
            }
            Executor::execOR(*this, instr);
            break;

        case Func3::AND:
            if (func7 != Func7::ADD_SRL)
            {
                this->raiseIllegal(instr);
                break;
            }
            Executor::execAND(*this, instr);
            break;
        default:
            this->raiseIllegal(instr);
            break;
        }
        break;
    }

    // I-Type Instructions (Immediate)
    case Opcode::I_Type:
        switch (func3)
        {
        case Func3::ADD_SUB:
            Executor::execADDI(*this, instr);
            break;

        case Func3::SLL:
            if (func7 != Func7::ADD_SRL)
            {
                this->raiseIllegal(instr);
                break;
            }
            Executor::execSLLI(*this, instr);
            break;

        case Func3::SLT:
            Executor::execSLTI(*this, instr);
            break;

        case Func3::SLTU:
            Executor::execSLTIU(*this, instr);
            break;

        case Func3::XOR:
            Executor::execXORI(*this, instr);
            break;

        case Func3::SRL_SRA:
            switch (func7)
            {
            case Func7::ADD_SRL:
                Executor::execSRLI(*this, instr);
                break;
            case Func7::SUB_SRA:
                Executor::execSRAI(*this, instr);
                break;
            default:
                this->raiseIllegal(instr);
                break;
            }
            break;

        case Func3::OR:
            Executor::execORI(*this, instr);
            break;

        case Func3::AND:
            Executor::execANDI(*this, instr);
            break;
        default:
            this->raiseIllegal(instr);
            break;
        }
        break;

    // S-Type Instructions (Store)
    case Opcode::STORE:
        switch (func3)
        {
        case Func3::SB:
            Executor::execSB(*this, instr);
            break;
        case Func3::SH:
            Executor::execSH(*this, instr);
            break;
        case Func3::SW:
            Executor::execSW(*this, instr);
            break;
        default:
            this->raiseIllegal(instr);
            break;
        }
        break;

    // B-Type Instructions (Branch)
    case Opcode::B_Type:
        switch (func3)
        {
        case Func3::BEQ:
            Executor::execBEQ(*this, instr);
            break;
        case Func3::BNE:
            Executor::execBNE(*this, instr);
            break;
        case Func3::BLT:
            Executor::execBLT(*this, instr);
            break;
        case Func3::BGE:
            Executor::execBGE(*this, instr);
            break;
        case Func3::BLTU:
            Executor::execBLTU(*this, instr);
            break;
        case Func3::BGEU:
            Executor::execBGEU(*this, instr);
            break;
        default:
            this->raiseIllegal(instr);
            break;
        }
        break;

    // Load Instructions
    case Opcode::LOAD:
        switch (func3)
        {
        case Func3::LB:
            Executor::execLB(*this, instr);
            break;
        case Func3::LH:
            Executor::execLH(*this, instr);
            break;
        case Func3::LW:
            Executor::execLW(*this, instr);
            break;
        case Func3::LBU:
            Executor::execLBU(*this, instr);
            break;
        case Func3::LHU:
            Executor::execLHU(*this, instr);
            break;
        default:
            this->raiseIllegal(instr);
            break;
        }
        break;

    // U-Type & J-Type (Direct Handlers)
    case Opcode::LUI:
        Executor::execLUI(*this, instr);
        break;
    case Opcode::AUIPC:
        Executor::execAUIPC(*this, instr);
        break;
    case Opcode::JAL:
        Executor::execJAL(*this, instr);
        break;
    case Opcode::JALR:
        Executor::execJALR(*this, instr);
        break;

    // System Instructions (ECALL, EBREAK, MRET, WFI, CSR)
    case Opcode::SYSTEM:
        switch (func3)
        {
        case Func3::ECALL_EBREAK:
            // the whole word is fixed for these
            if (instr == INSTR_ECALL)
                Executor::execECALL(*this);
            else if (instr == INSTR_EBREAK)
                Executor::execEBREAK(*this, instr);
            else if (instr == INSTR_MRET)
                Executor::execMRET(*this, instr);
            else if (instr == INSTR_WFI)
                Executor::execWFI(*this, instr);
            else
                this->raiseIllegal(instr);
            break;
        case Func3::CSRRW:
            Executor::execCSRRW(*this, instr);
            break;
        case Func3::CSRRS:
            Executor::execCSRRS(*this, instr);
            break;
        case Func3::CSRRC:
            Executor::execCSRRC(*this, instr);
            break;
        case Func3::CSRRWI:
            Executor::execCSRRWI(*this, instr);
            break;
        case Func3::CSRRSI:
            Executor::execCSRRSI(*this, instr);
            break;
        case Func3::CSRRCI:
            Executor::execCSRRCI(*this, instr);
            break;
        default:
            this->raiseIllegal(instr);
            break;
        }
        break;

    // Memory Ordering Instructions (FENCE)
    case Opcode::MISC_MEM:
        switch (func3)
        {
        case Func3::FENCE:
            // NOP for this simulator
            break;
        case Func3::FENCE_I:
            // NOP for this simulator
            break;
        default:
            this->raiseIllegal(instr);
            break;
        }
        break;
    default:
        this->raiseIllegal(instr);
        break;
    }
}

void Machine::step()
{
    this->clearTrap();
    this->cycle++;

    // an enabled pending interrupt is taken before the next instruction
    if ((this->mip & this->mie) != 0 && this->checkInterrupts()) return;

    // the mode the instruction runs in (mret leaves M-mode but retires as a kernel instruction)
    PrivilegeMode executingMode = this->mode;
    Word instr = this->fetch();

    // a faulting fetch does not execute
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

    // mtime advanced, the CLINT compares it with mtimecmp
    if (this->clint != nullptr) this->clint->tick(this->instret);
}

void Machine::raiseTrap(Word cause, Word value)
{
    // the first fault of an instruction wins
    if (this->trap.pending) return;
    this->trap.pending = true;
    this->trap.cause = cause;
    this->trap.value = value;
}

void Machine::enterTrap()
{
    this->mepc = this->pc;
    this->mcause = this->trap.cause;
    this->mtval = this->trap.value;

    // MPIE <- MIE, MIE <- 0, MPP <- mode
    Word previousMie = (this->mstatus & MSTATUS_MIE) ? MSTATUS_MPIE : 0;
    this->mstatus &= ~(MSTATUS_MIE | MSTATUS_MPIE | MSTATUS_MPP);
    this->mstatus |= previousMie | (static_cast<Word>(this->mode) << MSTATUS_MPP_SHIFT);
    this->mode = PrivilegeMode::Machine;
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

    // pc has not executed yet, mepc points at it
    this->enterTrap();
    return true;
}

Addr Machine::doMret()
{
    // mode <- MPP, MIE <- MPIE, MPIE <- 1, MPP <- U
    Word mpp = (this->mstatus & MSTATUS_MPP) >> MSTATUS_MPP_SHIFT;
    this->mode = (mpp == static_cast<Word>(PrivilegeMode::Machine)) ? PrivilegeMode::Machine : PrivilegeMode::User;

    Word restoredMie = (this->mstatus & MSTATUS_MPIE) ? MSTATUS_MIE : 0;
    this->mstatus &= ~(MSTATUS_MIE | MSTATUS_MPP);
    this->mstatus |= restoredMie | MSTATUS_MPIE;
    return this->mepc;
}

void Machine::waitForInterrupt()
{
    // an enabled interrupt is already pending (MIE does not matter for wfi): nothing to wait for
    if ((this->mip & this->mie) != 0) return;

    bool timerWake = this->clint != nullptr && (this->mie & MIP_MTIP) && this->clint->isArmed();
    bool inputWake = this->uart != nullptr && (this->mie & MIP_MEIP) && this->uart->canInterrupt();
    if (inputWake)
    {
        // input that is already there wakes the hart now
        this->uart->readHostInput(0);
        if ((this->mip & this->mie) != 0) return;
    }
    // the timer is the nearer event: the idle hart jumps ahead to mtimecmp (stdin is checked again by the next wfi or the run loop)
    if (timerWake) this->clint->idleUntilDeadline(this->instret);
    // only the UART can wake the hart: block on host stdin (returns with a byte or end of input, MEIP pending)
    else if (inputWake) this->uart->readHostInput(-1);
    // nothing enabled can ever fire: wfi is a nop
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

bool Machine::translate(Addr vaddr, AccessType access, Addr& paddr)
{
    // M-mode accesses are physical
    if (this->mode == PrivilegeMode::Machine)
    {
        paddr = vaddr;
        return true;
    }

    if (this->tlb.translate(vaddr, this->asid, access, paddr)) return true;

    // TLB miss or permission failure
    Word cause = CAUSE_LOAD_PAGE_FAULT;
    if (access == AccessType::Write) cause = CAUSE_STORE_PAGE_FAULT;
    else if (access == AccessType::Execute) cause = CAUSE_INSTR_PAGE_FAULT;
    this->raiseTrap(cause, vaddr);
    return false;
}

Word Machine::loadMemory(Addr vaddr, std::size_t size)
{
    // a misaligned access crossing a page is split into bytes, each byte translated on its own
    if ((vaddr & (TLB_PAGE_SIZE - 1)) + size > TLB_PAGE_SIZE)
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
    // same split as loads, every byte is translated before anything is written
    if ((vaddr & (TLB_PAGE_SIZE - 1)) + size > TLB_PAGE_SIZE)
    {
        Addr paddrs[4];
        for (std::size_t i = 0; i < size; ++i)
        {
            if (!this->translate(vaddr + i, AccessType::Write, paddrs[i])) return;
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
    if (!this->bus.store(paddr, size, value)) this->raiseTrap(CAUSE_STORE_ACCESS_FAULT, vaddr);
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
        value = 0;
        return true;
    case CSR_MTLBVPN:
        value = this->tlbVpn;
        return true;
    case CSR_MTLBDATA:
        value = this->tlbData;
        return true;
    case CSR_MTLBCMD:
        // commands complete immediately
        value = 0;
        return true;
    case CSR_MASID:
        value = this->asid;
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
        // fixed, writes are ignored
        return true;
    case CSR_MIE:
        this->mie = value & (MIP_MTIP | MIP_MEIP);
        return true;
    case CSR_MTVEC:
        // direct mode only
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
    case CSR_MTLBVPN:
        this->tlbVpn = value & 0xFFFFF;
        return true;
    case CSR_MTLBDATA:
        this->tlbData = value;
        return true;
    case CSR_MTLBCMD:
        this->tlbCommand(value);
        return true;
    case CSR_MASID:
        // WARL, 9 bits like Sv32
        this->asid = value & 0x1FF;
        return true;
    default:
        // unknown or read-only
        return false;
    }
}

void Machine::tlbCommand(Word cmd)
{
    switch (cmd)
    {
    case TLB_CMD_WRITE:
        this->tlb.write(this->asid, this->tlbVpn, this->tlbData);
        break;
    case TLB_CMD_FLUSH_PAGE:
        this->tlb.flushPage(this->asid, this->tlbVpn);
        break;
    case TLB_CMD_FLUSH_ASID:
        this->tlb.flushAsid(this->asid);
        break;
    case TLB_CMD_FLUSH_ALL:
        this->tlb.flushAll();
        break;
    default:
        // unknown commands are ignored
        break;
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
