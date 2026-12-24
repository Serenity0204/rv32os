#pragma once
#include "Process.hpp"

class VirtualMemoryManager
{
public:
    VirtualMemoryManager() = default;
    ~VirtualMemoryManager() = default;

    // true if the page is resident and mapped for the MMU, false if the fault was fatal
    // the caller holds the address space lock of the thread's process, as for mapPage and unmapPage
    bool handlePageFault(Thread* thread, Addr faultAddr);

    // every leaf change is followed by sfence.vma of that page and asid (asid = pid)
    // the old hardware D is kept in pte.dirty first: a re-map must not lose a store
    void mapPage(Process* process, Addr vpn, PTE& pte);
    // the hardware D bit goes into pte.dirty first
    void unmapPage(Process* process, Addr vpn, PTE& pte);

private:
    bool handleSwapIn(Process* proc, Addr vpn);
    bool handleStackGrowth(Process* proc, Addr faultAddr, Addr vpn);
    bool handleHeapGrowth(Process* proc, Addr faultAddr, Addr vpn);
    bool handleLazyLoading(Process* proc, Addr faultAddr, Addr vpn);

    Addr allocateFrame(int pid, Addr vpn, bool zero = true);
    // false when every candidate belongs to a locked address space; pid: the process the caller has locked
    bool evictPage(int pid);
    void evictFrame(size_t victimIndex);
};