#pragma once

#include "HAL.hpp"
#include "Loader.hpp"
#include "PageReplacementPolicy.hpp"
#include "PhysicalMemoryManager.hpp"
#include "ProcessManager.hpp"
#include "Scheduler.hpp"
#include "SwapManager.hpp"
#include "SyscallHandler.hpp"
#include "VFSInterface.hpp"
#include "VirtualMemoryManager.hpp"
#include <string>
#include <vector>

class HAL;

class Kernel
{
private:
    // kernel core components
    Scheduler* scheduler = nullptr;
    ProcessManager* procManager = nullptr;
    PhysicalMemoryManager* pmm = nullptr;
    SyscallHandler* syscalls = nullptr;
    VirtualMemoryManager* vmm = nullptr;
    SwapManager* swap = nullptr;

    // filesystem related
    PageReplacementPolicy* pageReplacementPolicy = nullptr;
    VFSInterface* vfs = nullptr;

    // hardware abstraction
    HAL* hal = nullptr;

public:
    Kernel() = default;
    ~Kernel() = default;

    static void initKernelSubsystem(Kernel* kernel, HAL* hal);
    static void destroyKernelSubsystem(Kernel* kernel);

    static void handleSyscall(SyscallID id);
    static void handlePageFault(Addr faultAddr);

    // Fault-aware guest memory access for syscall handlers.
    // Raw CPU_HAL->load/storeVirtualMemory inside a handler silently drops
    // the byte when the access faults (the next step() clears the trap),
    // so handlers must use these: on fault they run handlePageFault and
    // retry. Returns false when the access failed and the process was
    // killed (caller must return -1 WITHOUT setting result.error, or the
    // error path will try to kill an already-dead process and PANIC).
    static bool loadGuestByte(Addr addr, Byte& out);
    static bool storeGuestByte(Addr addr, Byte value);
    static bool storeGuestWord(Addr addr, Word value);
    static bool copyFromGuest(Addr addr, std::vector<Byte>& out, std::size_t n);
    static bool copyToGuest(Addr addr, const std::vector<Byte>& in);
    // also returns false (process alive) when no terminator is found within maxLen
    static bool readGuestString(Addr addr, std::string& out, std::size_t maxLen);

private:
    // Drains a trap left by a guest access above: handles page faults and
    // reports whether the current thread survived (retry is valid).
    static bool resolveGuestFault();
};
