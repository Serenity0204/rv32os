#pragma once
#include "Platform.hpp"
#include <array>

// Sv32 walk cache: fully associative, ASID tagged (global entries match every ASID)
class TLB
{
public:
    static const std::size_t NUM_ENTRIES = 64;

    TLB();
    ~TLB() = default;

    // false on a miss, or on a hit that does not allow the access (the entry is dropped so the walker runs)
    bool translate(Addr vaddr, Word asid, AccessType access, Addr& paddr);

    void insert(Word asid, Addr vaddr, Word pte, bool megapage);

    // sfence.vma: hasAddr limits it to the page of vaddr, hasASID to the non-global entries of asid
    void flush(bool hasAddr, Addr vaddr, bool hasASID, Word asid);

private:
    struct Entry
    {
        bool valid = false;
        Word asid = 0;
        // vaddr >> 12, the low 10 bits are 0 for a megapage
        Addr vpn = 0;
        // bits of the vpn that must match: all, or all but the low 10 for a megapage
        Addr vpnMask = ~static_cast<Addr>(0);
        Addr ppn = 0;
        bool megapage = false;
        bool canRead = false;
        bool canWrite = false;
        bool canExecute = false;
        bool user = false;
        bool global = false;
        bool dirty = false;
    };

    std::array<Entry, NUM_ENTRIES> entries;
    std::size_t nextVictim = 0;

    // last hit, checked first (not architectural)
    std::size_t lastFetchHit = 0;
    std::size_t lastDataHit = 0;

    int find(Word asid, Addr vpn) const;

    static bool covers(const Entry& e, Addr vpn);

    static bool matches(const Entry& e, Word asid, Addr vpn);
};
