#pragma once
#include "Process.hpp"
#include "SleepLock.hpp"

class VirtualMemoryManager
{
public:
    VirtualMemoryManager() = default;
    ~VirtualMemoryManager() = default;

    // true if the page is resident and mapped for the MMU, or no frame could be had and the caller looks again;
    // false if the fault was fatal
    // the caller holds the address space lock of the thread's process, as for mapPage and unmapPage
    bool handlePageFault(Thread* thread, Addr faultAddr);
    // copy-on-write: gives the process its own copy of a resident, shared page; the caller looks again
    // false when there is no memory for it and the process is dying
    bool breakSharing(Process* process, Addr vpn);
    bool isShared(const PTE& pte) const;
    // killed, or the thread that runs this is: it gets no more memory once there is none
    static bool isDying(const Process* process);

    // every leaf change is followed by sfence.vma of that page and asid (asid = pid)
    // the old hardware D is kept in pte.dirty first: a re-map must not lose a store
    void mapPage(Process* process, Addr vpn, PTE& pte);
    // the hardware D bit goes into pte.dirty first
    void unmapPage(Process* process, Addr vpn, PTE& pte);

    // a frame that no policy knows about, so it is never evicted until it is registered
    // the caller holds the address space lock of the process pid, the return is as for allocateFrame
    // that lock may be given up and taken again when 0 is returned, never otherwise
    Addr takeFrame(int pid, bool zero = true);

private:
    enum class Fault
    {
        NotMine,
        Done,
        NoFrame
    };

    // one thread at a time waits for memory; taken with no address space lock held
    SleepLock roomLock;

    Fault handleSwapIn(Process* proc, Addr vpn);
    Fault handleStackGrowth(Process* proc, Addr faultAddr, Addr vpn);
    Fault handleHeapGrowth(Process* proc, Addr faultAddr, Addr vpn);
    Fault handleLazyLoading(Process* proc, Addr faultAddr, Addr vpn);
    Fault handleMapping(Process* proc, Addr faultAddr, Addr vpn);

    // 0: the process is dying and there is no memory, or else look again (isDying tells which)
    Addr allocateFrame(int pid, Addr vpn, bool zero = true);
    // returns after something was evicted, a frame is free or the process is dying
    void makeRoom(Process* process);
    // false when no frame can be taken: locked address spaces, or swap is full
    bool evictPage();
    // into the slot, which is given back when the page is clean
    void evictFrame(size_t victimIndex, int slot);
    void killLargestProcess();
};