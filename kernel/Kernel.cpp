#include "Kernel.hpp"
#include "HAL.hpp"
#include "KernelAlias.hpp"
#include "KernelPanic.hpp"
#include "KernelService.hpp"
#include "Logger.hpp"
#include "Stats.hpp"
#include "SystemConfig.hpp"
#include "Utils.hpp"

void Kernel::initKernelSubsystem(Kernel* kernel, HAL* hal)
{
    // init HAL
    kernel->hal = hal;
    KernelService::registerService("hal", kernel->hal);

    // init kernel subsystem
    kernel->pmm = new PhysicalMemoryManager();
    kernel->pmm->init(MEMORY_HAL);

    kernel->procManager = new ProcessManager();
    kernel->scheduler = new Scheduler();
    kernel->syscalls = new SyscallHandler();
    kernel->vmm = new VirtualMemoryManager();

    KernelService::registerService("pmm", kernel->pmm);
    KernelService::registerService("procManager", kernel->procManager);
    KernelService::registerService("scheduler", kernel->scheduler);
    KernelService::registerService("syscalls", kernel->syscalls);
    KernelService::registerService("vmm", kernel->vmm);

    // init filesystem and swap
    kernel->pageReplacementPolicy = new PageReplacementPolicyImpl();
    kernel->pageReplacementPolicy->init(kernel->pmm->getTotalFrames());
    kernel->vfs = new VFSImpl(DISK_HAL);
    kernel->swap = new SwapManager(DISK_HAL, NUM_DISK_BLOCKS, NUM_SWAP_BLOCKS);

    KernelService::registerService("prp", kernel->pageReplacementPolicy);
    KernelService::registerService("vfs", kernel->vfs);
    KernelService::registerService("swap", kernel->swap);

    // register itself
    KernelService::registerService("kernel", kernel);
}

void Kernel::destroyKernelSubsystem(Kernel* kernel)
{
    delete kernel->swap;
    delete kernel->vfs;
    delete kernel->pageReplacementPolicy;

    delete kernel->vmm;
    delete kernel->syscalls;
    delete kernel->scheduler;
    delete kernel->procManager;
    delete kernel->pmm;

    KernelService::clear();
}

void Kernel::handleSyscall(SyscallID id)
{
    SyscallContext ctx;
    ctx.id = id;
    ctx.arg0 = CPU_HAL->readReg(10); // a0
    ctx.arg1 = CPU_HAL->readReg(11); // a1
    ctx.arg2 = CPU_HAL->readReg(12); // a2
    ctx.arg3 = CPU_HAL->readReg(13); // a3
    ctx.arg4 = CPU_HAL->readReg(14); // a4
    ctx.arg5 = CPU_HAL->readReg(15); // a5

    SyscallResult result = K_SYSCALLS->dispatch(ctx);

    if (result.hasReturnValue)
        CPU_HAL->writeReg(10, result.returnValue);

    // step over the ecall, the trap return resumes at mepc
    if (result.advancePC)
        CPU_HAL->writeCSR(CSR_MEPC, CPU_HAL->readCSR(CSR_MEPC) + 4);

    if (result.error)
    {
        bool killed = K_PROC_MANAGER->killProcess(K_PROC_MANAGER->getCurrentThread()->getProcess()->getPid());
        if (!killed) PANIC("Failed to kill process after Syscall Error!");
        // No preempt here: synchronous quantum loop in RV32UMOS::start()
        // will observe TERMINATED state and schedule next thread.
    }
    // No preempt here either: main loop checks BLOCKED/TERMINATED and
    // quantum expiry to decide when to call Scheduler::preempt().
}

void Kernel::killCurrentProcess()
{
    bool killed = K_PROC_MANAGER->killProcess(K_PROC_MANAGER->getCurrentThread()->getProcess()->getPid());
    if (!killed) PANIC("KERNEL PANIC: Failed to kill process after fatal trap!");
}

PTE* Kernel::resolvePage(Addr addr, AccessType access)
{
    Thread* current = K_PROC_MANAGER->getCurrentThread();
    PageTable* pageTable = current->getProcess()->getPageTable();
    Addr vpn = addr >> 12;

    // not resident: demand paging (swap in, stack/heap growth, lazy load) or segfault
    auto it = pageTable->find(vpn);
    if (it == pageTable->end() || !it->second.valid)
    {
        if (!K_VMM->handlePageFault(addr))
        {
            Kernel::killCurrentProcess();
            return nullptr;
        }
        it = pageTable->find(vpn);
    }

    PTE& pte = it->second;
    bool allowed = pte.canRead;
    if (access == AccessType::Write) allowed = pte.canWrite;
    else if (access == AccessType::Execute) allowed = pte.canExecute;
    if (!allowed)
    {
        LOG(KERNEL, ERROR, "Protection Fault: Thread " + std::to_string(current->getTid()) + " tried to access protected " + Utils::toHex(addr));
        Kernel::killCurrentProcess();
        return nullptr;
    }

    // first write marks the page dirty
    if (access == AccessType::Write) pte.dirty = true;
    return &pte;
}

void Kernel::handlePageFault(Addr faultAddr, AccessType access)
{
    // classify before resolving, demand paging is counted by the VMM as a page fault
    PageTable* pageTable = K_PROC_MANAGER->getCurrentThread()->getProcess()->getPageTable();
    auto it = pageTable->find(faultAddr >> 12);
    bool resident = it != pageTable->end() && it->second.valid;
    bool wasDirty = resident && it->second.dirty;

    // On failure the process threads are TERMINATED; main loop schedules.
    PTE* pte = Kernel::resolvePage(faultAddr, access);
    if (pte == nullptr) return;

    // first write sets dirty and re-installs W, anything else resident is a plain refill
    if (resident && access == AccessType::Write && !wasDirty) STATS.incDirtyFaults();
    else if (resident) STATS.incTlbMisses();

    // Retry same PC (mepc) with the translation in the TLB.
    K_VMM->refillTlb(faultAddr >> 12, *pte);
}

void Kernel::handleFatalTrap(Word cause, Word tval)
{
    Thread* current = K_PROC_MANAGER->getCurrentThread();
    LOG(KERNEL, ERROR, "Thread " + std::to_string(current->getTid()) + " (PID " + std::to_string(current->getProcess()->getPid()) + ") trapped with cause " + std::to_string(cause) + " at " + Utils::toHex(CPU_HAL->readCSR(CSR_MEPC)) + " (tval " + Utils::toHex(tval) + ")");
    Kernel::killCurrentProcess();
}

bool Kernel::translateGuest(Addr addr, AccessType access, Addr& paddr)
{
    PTE* pte = Kernel::resolvePage(addr, access);
    if (pte == nullptr) return false;
    pte->referenced = true;
    paddr = (pte->ppn << 12) | (addr & 0xFFF);
    return true;
}

bool Kernel::loadGuestByte(Addr addr, Byte& out)
{
    Addr paddr = 0;
    if (!Kernel::translateGuest(addr, AccessType::Read, paddr)) return false;
    out = static_cast<Byte>(K_PMM->load(paddr, 1));
    return true;
}

bool Kernel::storeGuestByte(Addr addr, Byte value)
{
    Addr paddr = 0;
    if (!Kernel::translateGuest(addr, AccessType::Write, paddr)) return false;
    K_PMM->store(paddr, 1, static_cast<Word>(value));
    return true;
}
bool Kernel::storeGuestWord(Addr addr, Word value)
{
    for (int i = 0; i < 4; ++i)
    {
        Byte b = static_cast<Byte>((value >> (i * 8)) & 0xFF);
        if (!Kernel::storeGuestByte(addr + static_cast<Addr>(i), b)) return false;
    }
    return true;
}

bool Kernel::copyFromGuest(Addr addr, std::vector<Byte>& out, std::size_t n)
{
    out.resize(n);
    for (std::size_t i = 0; i < n; ++i)
    {
        if (!Kernel::loadGuestByte(addr + static_cast<Addr>(i), out[i])) return false;
    }
    return true;
}

bool Kernel::copyToGuest(Addr addr, const std::vector<Byte>& in)
{
    for (std::size_t i = 0; i < in.size(); ++i)
    {
        if (!Kernel::storeGuestByte(addr + static_cast<Addr>(i), in[i])) return false;
    }
    return true;
}

bool Kernel::readGuestString(Addr addr, std::string& out, std::size_t maxLen)
{
    out.clear();
    for (std::size_t offset = 0; offset <= maxLen; ++offset)
    {
        Byte b;
        if (!Kernel::loadGuestByte(addr + static_cast<Addr>(offset), b)) return false;
        char c = static_cast<char>(b);
        if (c == 0) return true;
        out += c;
    }

    // no terminator within maxLen, do not hand out a truncated string
    return false;
}
