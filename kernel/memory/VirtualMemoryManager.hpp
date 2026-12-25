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

    // a frame that no policy knows about, so it is never evicted until it is registered
    // the caller holds the address space lock of the process pid, the return is as for allocateFrame
    Addr takeFrame(int pid, bool zero = true);

private:
    bool handleSwapIn(Process* proc, Addr vpn);
    bool handleStackGrowth(Process* proc, Addr faultAddr, Addr vpn);
    bool handleHeapGrowth(Process* proc, Addr faultAddr, Addr vpn);
    bool handleLazyLoading(Process* proc, Addr faultAddr, Addr vpn);

    // 0 when there is no memory and the process (or the running thread's) is killed, by this call or before
    Addr allocateFrame(int pid, Addr vpn, bool zero = true);
    // false when no frame can be taken: locked address spaces, or swap is full; pid: the process the caller has locked
    bool evictPage(int pid);
    // into the slot, which is given back when the page is clean
    void evictFrame(size_t victimIndex, int slot);
    void killLargestProcess();
};