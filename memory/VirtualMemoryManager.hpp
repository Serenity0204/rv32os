#pragma once
#include "Process.hpp"

class VirtualMemoryManager
{
public:
    VirtualMemoryManager() = default;
    ~VirtualMemoryManager() = default;

    // Returns true if fault was handled, false if it was fatal
    // (thread is the one touching the page, not necessarily the running one)
    bool handlePageFault(Thread* thread, Addr faultAddr);

    // TLB maintenance through the TLB CSRs, the asid is the pid
    // W is only installed once the page is dirty, so the first store faults and marks it
    void refillTlb(Addr vpn, PTE& pte);
    void flushTlbPage(int pid, Addr vpn);
    void flushTlbAsid(int pid);

private:
    bool handleSwapIn(Process* proc, Addr vpn);
    bool handleStackGrowth(Process* proc, Addr faultAddr, Addr vpn);
    bool handleHeapGrowth(Process* proc, Addr faultAddr, Addr vpn);
    bool handleLazyLoading(Process* proc, Addr faultAddr, Addr vpn);

    Addr allocateFrame(int pid, Addr vpn, bool zero = true);
    void evictPage();
};