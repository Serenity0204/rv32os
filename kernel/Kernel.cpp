#include "Kernel.hpp"
#include "CsrAccess.hpp"
#include "Format.hpp"
#include "HAL.hpp"
#include "KernelAlias.hpp"
#include "KernelPanic.hpp"
#include "Logger.hpp"
#include "PhysMem.hpp"
#include "Stats.hpp"
#include "SystemConfig.hpp"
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

void Kernel::initKernelSubsystem(HAL* hal)
{
    // init HAL
    Kernel::hal = hal;

    // init kernel subsystem
    Kernel::pmm = new PhysicalMemoryManager();
    Kernel::pmm->init();

    Kernel::procManager = new ProcessManager();
    Kernel::scheduler = new Scheduler();
    Kernel::syscalls = new SyscallHandler();
    Kernel::vmm = new VirtualMemoryManager();

    // init filesystem and swap
    Kernel::pageReplacementPolicy = new PageReplacementPolicyImpl();
    Kernel::pageReplacementPolicy->init(Kernel::pmm->getTotalFrames());
    Kernel::vfs = new VFSImpl(DISK_HAL);
    if (!Kernel::vfs->mount()) PANIC("No filesystem on the disk!");
    Kernel::swap = new SwapManager(DISK_HAL, NUM_DISK_BLOCKS, NUM_SWAP_BLOCKS);
}

void Kernel::destroyKernelSubsystem()
{
    delete Kernel::swap;
    delete Kernel::vfs;
    delete Kernel::pageReplacementPolicy;

    delete Kernel::vmm;
    delete Kernel::syscalls;
    delete Kernel::scheduler;
    delete Kernel::procManager;
    delete Kernel::pmm;

    Kernel::swap = nullptr;
    Kernel::vfs = nullptr;
    Kernel::pageReplacementPolicy = nullptr;
    Kernel::vmm = nullptr;
    Kernel::syscalls = nullptr;
    Kernel::scheduler = nullptr;
    Kernel::procManager = nullptr;
    Kernel::pmm = nullptr;
    Kernel::hal = nullptr;
}

void Kernel::handleSyscall(SyscallID id)
{
    // arguments and results live in the caller's trap frame
    TrapFrame& frame = K_PROC_MANAGER->getCurrentThread()->getTrapFrame();
    SyscallContext ctx;
    ctx.id = id;
    ctx.arg0 = frame.regs[10]; // a0
    ctx.arg1 = frame.regs[11]; // a1
    ctx.arg2 = frame.regs[12]; // a2
    ctx.arg3 = frame.regs[13]; // a3
    ctx.arg4 = frame.regs[14]; // a4
    ctx.arg5 = frame.regs[15]; // a5

    SyscallResult result = K_SYSCALLS->dispatch(ctx);

    if (result.hasReturnValue)
        frame.regs[10] = result.returnValue;

    // step over the ecall, the trap return resumes at the frame's pc
    if (result.advancePC)
        frame.pc += 4;

    if (result.error)
    {
        bool killed = K_PROC_MANAGER->killProcess(K_PROC_MANAGER->getCurrentThread()->getProcess()->getPid());
        if (!killed) PANIC("Failed to kill process after Syscall Error!");
    }
    // no preempt here: the trap return path switches away from a blocked or terminated thread
}

void Kernel::killCurrentProcess()
{
    bool killed = K_PROC_MANAGER->killProcess(K_PROC_MANAGER->getCurrentThread()->getProcess()->getPid());
    if (!killed) PANIC("KERNEL PANIC: Failed to kill process after fatal trap!");
}

void Kernel::handleTimerInterrupt()
{
    // next quantum, the trap return path preempts the current thread
    CLINT_HAL->armTimer(SCHED_QUANTUM_INSTRUCTIONS);
}

PTE* Kernel::resolvePage(Thread* current, Addr addr, AccessType access)
{
    PageTable* pageTable = current->getProcess()->getPageTable();
    Addr vpn = addr >> 12;

    // not resident: demand paging (swap in, stack/heap growth, lazy load) or segfault
    auto it = pageTable->find(vpn);
    if (it == pageTable->end() || !it->second.valid)
    {
        if (!K_VMM->handlePageFault(current, addr)) return nullptr;
        it = pageTable->find(vpn);
    }

    PTE& pte = it->second;
    bool allowed = pte.canRead;
    if (access == AccessType::Write) allowed = pte.canWrite;
    else if (access == AccessType::Execute) allowed = pte.canExecute;
    if (!allowed)
    {
        LOG(KERNEL, ERROR, "Protection Fault: Thread " + klib::toString(current->getTid()) + " tried to access protected " + klib::toHex(addr));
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
    PTE* pte = Kernel::resolvePage(K_PROC_MANAGER->getCurrentThread(), faultAddr, access);
    if (pte == nullptr)
    {
        Kernel::killCurrentProcess();
        return;
    }

    // first write sets dirty and re-installs W, anything else resident is a plain refill
    if (resident && access == AccessType::Write && !wasDirty) STATS.incDirtyFaults();
    else if (resident) STATS.incTlbMisses();

    // Retry same PC (mepc) with the translation in the TLB.
    K_VMM->refillTlb(faultAddr >> 12, *pte);
}

void Kernel::handleFatalTrap(Word cause, Word tval)
{
    Thread* current = K_PROC_MANAGER->getCurrentThread();
    LOG(KERNEL, ERROR, "Thread " + klib::toString(current->getTid()) + " (PID " + klib::toString(current->getProcess()->getPid()) + ") trapped with cause " + klib::toString(cause) + " at " + klib::toHex(current->getPC()) + " (tval " + klib::toHex(tval) + ")");
    Kernel::killCurrentProcess();
}

bool Kernel::translateGuest(Thread* thread, Addr addr, AccessType access, Addr& paddr)
{
    PTE* pte = Kernel::resolvePage(thread, addr, access);
    if (pte == nullptr) return false;
    pte->referenced = true;
    paddr = (pte->ppn << 12) | (addr & 0xFFF);
    return true;
}

bool Kernel::copyGuest(Thread* thread, Addr addr, Byte* data, size_t n, bool toGuest)
{
    // one translation per page, then a straight copy of the part inside it
    size_t done = 0;
    while (done < n)
    {
        Addr vaddr = addr + static_cast<Addr>(done);
        size_t chunk = klib::min(n - done, static_cast<size_t>(KERNEL_PAGE_SIZE - (vaddr & 0xFFF)));
        Addr paddr = 0;
        if (!Kernel::translateGuest(thread, vaddr, toGuest ? AccessType::Write : AccessType::Read, paddr)) return false;

        if (toGuest) PhysMem::copyIn(paddr, data + done, chunk);
        else PhysMem::copyOut(paddr, data + done, chunk);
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
    // little endian
    Byte bytes[4];
    for (int i = 0; i < 4; ++i) bytes[i] = static_cast<Byte>((value >> (i * 8)) & 0xFF);
    return Kernel::copyGuest(thread, addr, bytes, 4, true);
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

    // the terminator may be at offset maxLen at the latest, scanned in chunks that stay inside a page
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

    // no terminator within maxLen, do not hand out a truncated string
    return false;
}
