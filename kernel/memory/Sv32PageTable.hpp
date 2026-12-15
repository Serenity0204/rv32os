#pragma once
#include "Common.hpp"
#include "CSR.hpp"

// the hardware (Sv32) page table of a process, mirroring the kernel PageTable; table pages come from the pool reserved by kernel.ld
class Sv32PageTable
{
public:
    Sv32PageTable();
    ~Sv32PageTable();
    Sv32PageTable(const Sv32PageTable&) = delete;
    Sv32PageTable& operator=(const Sv32PageTable&) = delete;

    // leaf vpn -> ppn with U = 1, A = 1, D = 0 (W implies R)
    void map(Addr vpn, Addr ppn, bool canRead, bool canWrite, bool canExecute);
    void unmap(Addr vpn);
    bool isDirty(Addr vpn) const;
    void clear();
    Word getSATP(Word asid);

private:
    Word* root;

    void ensureRoot();
    Word* leafSlot(Addr vpn) const;

    static Word* allocTablePage();
    static void freeTablePage(Word* page);
};
