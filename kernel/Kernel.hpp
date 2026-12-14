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
    // page fault trap: refill the TLB, demand page through the VMM first when the page is not resident
    static void handlePageFault(Addr faultAddr, AccessType access);
    // illegal instruction, misaligned, access fault, ebreak from U-mode: kill the process
    static void handleFatalTrap(Word cause, Word tval);

    // Fault-aware guest memory access for syscall handlers.
    // These walk the current process page table in software (the CPU TLB is
    // not involved); a non resident page goes through the VMM like a page
    // fault. Returns false when the access failed and the process was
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
    // makes the page of addr resident with the access allowed and returns its PTE,
    // nullptr when the access is invalid and the current process was killed
    static PTE* resolvePage(Addr addr, AccessType access);
    // physical address of a guest byte, false when the process was killed
    static bool translateGuest(Addr addr, AccessType access, Addr& paddr);
    static void killCurrentProcess();
};
