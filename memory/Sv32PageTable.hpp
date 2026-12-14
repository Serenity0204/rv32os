#pragma once
#include "Common.hpp"
#include "Csr.hpp"

// the hardware (Sv32) page table of a process: the leaves of its resident pages, walked by the MMU in U-mode.
// the kernel PageTable (PTE.hpp) stays the bookkeeping, this one mirrors it. table pages come from a pool
// reserved by kernel.ld, M-mode pointers are physical addresses
class Sv32PageTable
{
public:
    // no page yet: the root is taken from the pool on first use (map, getSatp), it stays for the lifetime of the process slot
    Sv32PageTable();
    // clear(), then the root goes back to the pool when it exists
    ~Sv32PageTable();
    Sv32PageTable(const Sv32PageTable&) = delete;
    Sv32PageTable& operator=(const Sv32PageTable&) = delete;

    // leaf vpn -> ppn with U = 1, A = 1, D = 0 (W implies R: W without R is reserved), allocates the second level table when needed
    void map(Addr vpn, Addr ppn, bool canRead, bool canWrite, bool canExecute);
    // removes the leaf (nothing when absent), the second level table stays until clear()
    void unmap(Addr vpn);
    // D set by the hardware since map(), false when not mapped
    bool isDirty(Addr vpn) const;
    // removes every mapping and gives the second level tables back to the pool, the root (when it exists) stays
    void clear();
    // satp value: Sv32, asid, root ppn (takes the root from the pool when it does not exist yet)
    Word getSatp(Word asid);

private:
    // nullptr until first use: no root, nothing mapped
    Word* root;

    // takes the root from the pool when it does not exist yet
    void ensureRoot();
    // leaf slot of vpn, nullptr when its second level table does not exist
    Word* leafSlot(Addr vpn) const;

    // pool of 4KB table pages, zeroed when handed out
    static Word* allocTablePage();
    static void freeTablePage(Word* page);
};
