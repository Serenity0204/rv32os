#include "Kernel.hpp"
#include "HAL.hpp"
#include "KernelAlias.hpp"
#include "KernelPanic.hpp"
#include "KernelService.hpp"
#include "SystemConfig.hpp"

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

    if (result.advancePC)
        CPU_HAL->advancePC();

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

void Kernel::handlePageFault(Addr faultAddr)
{
    bool handled = K_VMM->handlePageFault(faultAddr);
    if (!handled)
    {
        bool killed = K_PROC_MANAGER->killProcess(K_PROC_MANAGER->getCurrentThread()->getProcess()->getPid());
        if (!killed) PANIC("KERNEL PANIC: Failed to kill process after Segfault!");
    }
    // Retry same PC on success (no advance); main loop continues.
    // On failure the process threads are TERMINATED; main loop schedules.
}

bool Kernel::resolveGuestFault()
{
    if (!CPU_HAL->hasTrap()) return true;
    Trap trap = CPU_HAL->getTrap();
    CPU_HAL->clearTrap();
    if (trap.type != TrapType::PageFault) return false;
    Kernel::handlePageFault(trap.value);
    return K_PROC_MANAGER->getCurrentThread()->getState() != ThreadState::TERMINATED;
}

bool Kernel::loadGuestByte(Addr addr, Byte& out)
{
    for (int attempt = 0; attempt < 2; ++attempt)
    {
        out = static_cast<Byte>(CPU_HAL->loadVirtualMemory(addr, 1));
        if (!CPU_HAL->hasTrap()) return true;
        if (!Kernel::resolveGuestFault()) return false;
    }
    return false;
}

bool Kernel::storeGuestByte(Addr addr, Byte value)
{
    for (int attempt = 0; attempt < 2; ++attempt)
    {
        CPU_HAL->storeVirtualMemory(addr, 1, static_cast<Word>(value));
        if (!CPU_HAL->hasTrap()) return true;
        if (!Kernel::resolveGuestFault()) return false;
    }
    return false;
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
