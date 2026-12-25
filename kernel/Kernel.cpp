#include "Kernel.hpp"
#include "Alarm.hpp"
#include "BuddyAllocator.hpp"
#include "CSRAccess.hpp"
#include "Format.hpp"
#include "HAL.hpp"
#include "KernelAlias.hpp"
#include "KernelPanic.hpp"
#include "Logger.hpp"
#include "PhysMem.hpp"
#include "Stats.hpp"
#include "Spinlock.hpp"
#include "SystemConfig.hpp"
#include "Trap.hpp"
#include "Utility.hpp"

Scheduler* Kernel::scheduler = nullptr;
ProcessManager* Kernel::procManager = nullptr;
PhysicalMemoryManager* Kernel::pmm = nullptr;
SyscallHandler* Kernel::syscalls = nullptr;
VirtualMemoryManager* Kernel::vmm = nullptr;
SwapManager* Kernel::swap = nullptr;
PageReplacementPolicy* Kernel::pageReplacementPolicy = nullptr;
VFSInterface* Kernel::vfs = nullptr;
HAL* Kernel::hal = nullptr;
Word Kernel::numHarts = 1;
Word Kernel::idleMask = 0;
bool Kernel::quantumEnded[MAX_HARTS] = {};
Spinlock Kernel::consoleLock(LOCK_RANK_LEAF);
WaitQueue Kernel::consoleWaiters;

extern "C" TrapFrame* trapHandler(uint64_t userExitInstret)
{
    return Kernel::handleTrap(userExitInstret);
}

extern "C" void threadEntry()
{
    // the switch that started this thread left the lock held
    Scheduler::lock.release();
    trapReturn(Kernel::enterUser());
}

extern "C" void kernelTrapHandler()
{
    Kernel::handleKernelTrap();
}

void Kernel::initKernelSubsystem(HAL* hal, Addr ramSize)
{
    // init HAL
    Kernel::hal = hal;

    // init kernel subsystem
    Kernel::pmm = new PhysicalMemoryManager();
    Kernel::pmm->init(ramSize);
    LOG(KERNEL, INFO, "Memory: " + klib::toString(Kernel::pmm->getTotalFrames()) + " frames in the user pool, " + klib::toString(BuddyAllocator::freePages(BuddyAllocator::Zone::Kernel)) + " pages free in the kernel zone");

    Kernel::procManager = new ProcessManager();
    Kernel::scheduler = new Scheduler();
    Kernel::syscalls = new SyscallHandler();
    Kernel::vmm = new VirtualMemoryManager();

    // init filesystem and swap
    Kernel::pageReplacementPolicy = new PageReplacementPolicyImpl();
    Kernel::pageReplacementPolicy->init(Kernel::pmm->getTotalFrames());
    Kernel::vfs = new VFSImpl(DISK_HAL);
    if (!Kernel::vfs->mount()) PANIC("No filesystem on the disk!");
    LOG(KERNEL, INFO, "Filesystem mounted");
    Kernel::swap = new SwapManager(DISK_HAL, NUM_DISK_BLOCKS, NUM_SWAP_BLOCKS);
    LOG(KERNEL, INFO, "Swap: " + klib::toString(NUM_SWAP_BLOCKS) + " slots");
}

TrapFrame* Kernel::handleTrap(uint64_t userExitInstret)
{
    // CPU usage: instructions retired in U-mode since the last trap return
    uint64_t userInstructions = userExitInstret - userEntryInstret[CSRAccess::read<CSR_MHARTID>()];
    Thread* self = K_PROC_MANAGER->getCurrentThread();
    {
        SpinGuard guard(ProcessManager::lock);
        self->getProcess()->addInstructions(userInstructions);
    }
    STATS.addInstructions(userInstructions);

    Word cause = CSRAccess::read<CSR_MCAUSE>();
    Word tval = CSRAccess::read<CSR_MTVAL>();
    // the process was killed while this thread ran: only the interrupts are still handled
    bool dead = self->getProcess()->isKilled();
    if (cause == CAUSE_MACHINE_EXTERNAL_INT) Kernel::handleExternalInterrupt();
    else if (!dead)
        switch (cause)
        {
        case CAUSE_MACHINE_TIMER_INT:
            break;
        case CAUSE_ECALL_FROM_U:
            // Syscall handler advances the trap frame's pc as needed.
            Kernel::handleSyscall(static_cast<SyscallID>(self->getTrapFrame().regs[17])); // a7
            break;
        case CAUSE_INSTR_PAGE_FAULT:
            Kernel::handlePageFault(tval, AccessType::Execute);
            break;
        case CAUSE_LOAD_PAGE_FAULT:
            Kernel::handlePageFault(tval, AccessType::Read);
            break;
        case CAUSE_STORE_PAGE_FAULT:
            Kernel::handlePageFault(tval, AccessType::Write);
            break;
        default:
            Kernel::handleFatalTrap(cause, tval);
            break;
        }

    bool timerExpired = cause == CAUSE_MACHINE_TIMER_INT || (CSRAccess::read<CSR_MIP>() & MIP_MTIP);

    if (timerExpired)
    {
        Kernel::endQuantum();
        K_SCHEDULER->preempt();
    }

    // back to U-mode at the trap frame's pc: retries a faulting instruction, or the instruction after an ecall.
    return Kernel::enterUser();
}

void Kernel::handleKernelTrap()
{
    // on the stack: a broken heap may be what trapped
    char reason[96];
    klib::ksnprintf(reason, sizeof(reason), "Trap in the kernel: mcause 0x%lx mepc 0x%lx mtval 0x%lx", static_cast<unsigned long>(CSRAccess::read<CSR_MCAUSE>()), static_cast<unsigned long>(CSRAccess::read<CSR_MEPC>()), static_cast<unsigned long>(CSRAccess::read<CSR_MTVAL>()));
    PANIC(reason);
}

TrapFrame* Kernel::enterUser()
{
    // the one place where a thread of a killed process ends, and where signal handlers start
    K_PROC_MANAGER->deliverSignal();
    Process* process = K_PROC_MANAGER->getCurrentThread()->getProcess();
    if (process->isKilled()) K_PROC_MANAGER->exitThread(process->getExitCode());

    // the next quantum starts as late as possible, or the trap return could already find the timer pending
    Word hart = CSRAccess::read<CSR_MHARTID>();
    if (Kernel::quantumEnded[hart])
    {
        Kernel::quantumEnded[hart] = false;
        Kernel::handleTimerInterrupt();
    }
    return &K_PROC_MANAGER->getCurrentThread()->getTrapFrame();
}

void Kernel::endQuantum()
{
    CLINT_HAL->disarmTimer();
    Kernel::quantumEnded[CSRAccess::read<CSR_MHARTID>()] = true;
}

void Kernel::idle()
{
    Word self = CSRAccess::read<CSR_MHARTID>();
    bool console = Kernel::hasConsoleWaiters();
    if (console) LOG(KERNEL, INFO, "Idle: waiting for console input.");
    Kernel::idleMask |= 1u << self;
    CLINT_HAL->disarmTimer();
    // the console interrupt is armed by readConsole only: end of input keeps it pending for ever
    const Word wakeMask = MIP_MEIP | MIP_MTIP;
    Scheduler::lock.release();
    // MIE stays 0: wfi wakes on mip & mie anyway, taking the interrupt as a trap would panic (mscratch is 0)
    while (!(CSRAccess::read<CSR_MIP>() & wakeMask)) asm volatile("wfi" ::: "memory");
    // the handlers take their own locks
    if (CSRAccess::read<CSR_MIP>() & MIP_MEIP) Kernel::handleExternalInterrupt();
    Scheduler::lock.acquire();
    Kernel::idleMask &= ~(1u << self);
    Kernel::endQuantum();
}

void Kernel::wakeIdleHarts()
{
    for (Word h = 0; h < Kernel::numHarts; ++h)
        if (Kernel::idleMask & (1u << h)) CLINT_HAL->wakeHart(h);
}

void Kernel::shutdown(Word exitCode)
{
    LOG(KERNEL, INFO, "Shutting down with exit code " + klib::toString(exitCode));
    STATS.printSummary();
    SYSCON_HAL->halt(exitCode);
}

void Kernel::handleSyscall(SyscallID id)
{
    Thread* self = K_PROC_MANAGER->getCurrentThread();
    TrapFrame& frame = self->getTrapFrame();
    SyscallContext ctx;
    ctx.id = id;
    ctx.arg0 = frame.regs[10]; // a0
    ctx.arg1 = frame.regs[11]; // a1
    ctx.arg2 = frame.regs[12]; // a2
    ctx.arg3 = frame.regs[13]; // a3
    ctx.arg4 = frame.regs[14]; // a4
    ctx.arg5 = frame.regs[15]; // a5

    self->setInterrupted(false);
    SyscallResult result = K_SYSCALLS->dispatch(ctx);

    // interrupted by a signal: the frame stays, and the ecall runs again after the handler
    if (result.keepFrame || self->isInterrupted()) return;
    frame.regs[10] = result.returnValue;
    frame.pc += 4;
}

void Kernel::killCurrentProcess()
{
    K_PROC_MANAGER->endProcess(K_PROC_MANAGER->getCurrentThread()->getProcess(), -1, ProcessEnd::Crash);
}

void Kernel::handleTimerInterrupt()
{
    CLINT_HAL->armTimer(SCHED_QUANTUM_INSTRUCTIONS);
}

int Kernel::readConsole(Byte* buffer, size_t size)
{
    SpinGuard guard(Kernel::consoleLock);
    while (!UART_HAL->readReady())
    {
        LOG(SYSCALL, DEBUG, "Read: PID " + klib::toString(K_PROC_MANAGER->getCurrentThread()->getProcess()->getPID()) + " waits for console input");
        // input that arrived meanwhile raises the interrupt right away, no wake-up is lost
        UART_HAL->setRxInterrupt(true);
        if (!Kernel::consoleWaiters.sleep(Kernel::consoleLock)) return 0;
    }
    return static_cast<int>(UART_HAL->read(buffer, size));
}

void Kernel::handleExternalInterrupt()
{
    for (Word source = PLIC_HAL->claim(); source != 0; source = PLIC_HAL->claim())
    {
        if (source == UART_HAL->getInterrupt()) Kernel::handleConsoleInterrupt();
        else if (source == DISK_HAL->getInterrupt()) DISK_HAL->handleInterrupt();
        else if (source == RTC_HAL->getInterrupt()) Alarm::handleInterrupt();
        // only now: the handler has lowered the line, or the source would pend again at once
        PLIC_HAL->complete(source);
    }
}

void Kernel::handleConsoleInterrupt()
{
    SpinGuard guard(Kernel::consoleLock);
    if (UART_HAL->rxInterruptPending())
    {
        // level-triggered: mask it; woken readers sleep again (re-enabling it) if another reader took the input
        UART_HAL->setRxInterrupt(false);
        Kernel::consoleWaiters.wakeAll(0);
    }
}

PTE* Kernel::resolvePage(Thread* current, Addr addr, AccessType access)
{
    Process* process = current->getProcess();
    PageTable* pageTable = process->getPageTable();
    Addr vpn = addr >> 12;

    // waiting for memory gives up the space lock: then nothing found before holds, look again
    while (true)
    {
        auto it = pageTable->find(vpn);
        if (it == pageTable->end() || !it->second.valid)
        {
            if (!K_VMM->handlePageFault(current, addr)) return nullptr;
            continue;
        }

        PTE& pte = it->second;
        bool allowed = pte.canRead;
        if (access == AccessType::Write) allowed = pte.canWrite;
        else if (access == AccessType::Execute) allowed = pte.canExecute;
        if (!allowed)
        {
            LOG(VMM, ERROR, "Protection Fault: Thread " + klib::toString(current->getTID()) + " tried to access protected " + klib::toHex(addr));
            return nullptr;
        }

        if (access == AccessType::Write && K_VMM->isShared(pte))
        {
            if (!K_VMM->breakSharing(process, vpn)) return nullptr;
            continue;
        }

        if (access == AccessType::Write) pte.dirty = true;
        return &pte;
    }
}

void Kernel::handlePageFault(Addr faultAddr, AccessType access)
{
    Thread* current = K_PROC_MANAGER->getCurrentThread();

    Process* process = current->getProcess();
    process->lockSpace();

    PTE* pte = Kernel::resolvePage(current, faultAddr, access);
    if (pte == nullptr) Kernel::killCurrentProcess();
    // it may have been resident already (another thread's, or a fork's): map it, keeping D, and retry the same pc
    else K_VMM->mapPage(process, faultAddr >> 12, *pte);
    process->unlockSpace();
}

void Kernel::handleFatalTrap(Word cause, Word tval)
{
    Thread* current = K_PROC_MANAGER->getCurrentThread();
    LOG(KERNEL, ERROR, "Thread " + klib::toString(current->getTID()) + " (PID " + klib::toString(current->getProcess()->getPID()) + ") trapped with cause " + klib::toString(cause) + " at " + klib::toHex(current->getPC()) + " (tval " + klib::toHex(tval) + ")");
    Kernel::killCurrentProcess();
}

bool Kernel::translateGuest(Thread* thread, Addr addr, AccessType access, Addr& paddr)
{
    PTE* pte = Kernel::resolvePage(thread, addr, access);
    if (pte == nullptr) return false;
    paddr = (pte->ppn << 12) | (addr & 0xFFF);
    return true;
}

bool Kernel::translateCurrentRead(Addr addr, Addr& paddr)
{
    if (Kernel::translateGuest(K_PROC_MANAGER->getCurrentThread(), addr, AccessType::Read, paddr)) return true;
    Kernel::killCurrentProcess();
    return false;
}

bool Kernel::copyGuest(Thread* thread, Addr addr, Byte* data, size_t n, bool toGuest)
{
    size_t done = 0;
    while (done < n)
    {
        Addr vaddr = addr + static_cast<Addr>(done);
        size_t chunk = klib::min(n - done, static_cast<size_t>(KERNEL_PAGE_SIZE - (vaddr & 0xFFF)));
        Addr paddr = 0;
        // held from the lookup until the bytes are copied: the page stays where it is
        Process* process = thread->getProcess();
        process->lockSpace();
        bool mapped = Kernel::translateGuest(thread, vaddr, toGuest ? AccessType::Write : AccessType::Read, paddr);
        if (mapped && toGuest) PhysMem::copyIn(paddr, data + done, chunk);
        else if (mapped) PhysMem::copyOut(paddr, data + done, chunk);
        process->unlockSpace();
        if (!mapped) return false;
        done += chunk;
    }
    return true;
}

bool Kernel::loadGuestByte(Addr addr, Byte& out)
{
    if (Kernel::copyGuest(K_PROC_MANAGER->getCurrentThread(), addr, &out, 1, false)) return true;
    Kernel::killCurrentProcess();
    return false;
}

bool Kernel::storeGuestByte(Addr addr, Byte value)
{
    if (Kernel::copyGuest(K_PROC_MANAGER->getCurrentThread(), addr, &value, 1, true)) return true;
    Kernel::killCurrentProcess();
    return false;
}

bool Kernel::storeGuestWord(Addr addr, Word value)
{
    if (Kernel::storeThreadWord(K_PROC_MANAGER->getCurrentThread(), addr, value)) return true;
    Kernel::killCurrentProcess();
    return false;
}

bool Kernel::storeThreadWord(Thread* thread, Addr addr, Word value)
{
    Byte bytes[4];
    for (int i = 0; i < 4; ++i) bytes[i] = static_cast<Byte>((value >> (i * 8)) & 0xFF);
    return Kernel::copyGuest(thread, addr, bytes, 4, true);
}

bool Kernel::storeThreadBytes(Thread* thread, Addr addr, const Byte* data, size_t n)
{
    return Kernel::copyGuest(thread, addr, const_cast<Byte*>(data), n, true);
}

bool Kernel::copyFromGuest(Addr addr, klib::Vector<Byte>& out, size_t n)
{
    out.resize(n);
    if (Kernel::copyGuest(K_PROC_MANAGER->getCurrentThread(), addr, out.data(), n, false)) return true;
    Kernel::killCurrentProcess();
    return false;
}

bool Kernel::copyToGuest(Addr addr, const klib::Vector<Byte>& in)
{
    // copyGuest only reads data when copying to the guest
    Byte* data = const_cast<Byte*>(in.data());
    if (Kernel::copyGuest(K_PROC_MANAGER->getCurrentThread(), addr, data, in.size(), true)) return true;
    Kernel::killCurrentProcess();
    return false;
}

bool Kernel::readGuestString(Addr addr, klib::String& out, size_t maxLen)
{
    out.clear();
    Thread* current = K_PROC_MANAGER->getCurrentThread();
    Byte chunkBytes[256];

    size_t offset = 0;
    while (offset <= maxLen)
    {
        Addr vaddr = addr + static_cast<Addr>(offset);
        size_t chunk = klib::min(maxLen + 1 - offset, static_cast<size_t>(KERNEL_PAGE_SIZE - (vaddr & 0xFFF)));
        chunk = klib::min(chunk, sizeof(chunkBytes));
        if (!Kernel::copyGuest(current, vaddr, chunkBytes, chunk, false))
        {
            Kernel::killCurrentProcess();
            return false;
        }

        for (size_t i = 0; i < chunk; ++i)
        {
            char c = static_cast<char>(chunkBytes[i]);
            if (c == 0) return true;
            out += c;
        }
        offset += chunk;
    }

    return false;
}
