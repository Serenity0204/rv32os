#pragma once
#include "Process.hpp"

class VirtualMemoryManager
{
public:
    VirtualMemoryManager() = default;
    ~VirtualMemoryManager() = default;

    // Returns true if the page is resident and mapped for the MMU, false if the fault was fatal
    // (thread is the one touching the page, not necessarily the running one)
    bool handlePageFault(Thread* thread, Addr faultAddr);

    // hardware page table maintenance, the asid is the pid; every leaf change is followed by sfence.vma of that page and asid
    // leaf of a resident page (the old hardware D is kept in pte.dirty first: a re-map must not lose a store)
    void mapPage(Process* process, Addr vpn, PTE& pte);
    // removes the leaf, the hardware D bit goes into pte.dirty first (stores through the MMU only set D in the leaf)
    void unmapPage(Process* process, Addr vpn, PTE& pte);

private:
    bool handleSwapIn(Process* proc, Addr vpn);
    bool handleStackGrowth(Process* proc, Addr faultAddr, Addr vpn);
    bool handleHeapGrowth(Process* proc, Addr faultAddr, Addr vpn);
    bool handleLazyLoading(Process* proc, Addr faultAddr, Addr vpn);

    Addr allocateFrame(int pid, Addr vpn, bool zero = true);
    void evictPage();
};