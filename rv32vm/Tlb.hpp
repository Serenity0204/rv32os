#pragma once
#include "Common.hpp"
#include <array>

// cache of successful Sv32 walks: fully associative, ASID tagged (global entries match every ASID),
// empty slot first then round-robin replacement. a miss or a hit that does not allow the access goes to the walker
class Tlb
{
public:
    static const std::size_t NUM_ENTRIES = 64;

    Tlb();
    ~Tlb() = default;

    // false on a miss; a hit that does not allow the access (or a store to a clean page) drops the entry so the walker runs again
    bool translate(Addr vaddr, Word asid, AccessType access, Addr& paddr);

    // caches a successful walk: the leaf pte after the A/D update, megapage for a level 1 leaf
    void insert(Word asid, Addr vaddr, Word pte, bool megapage);

    // sfence.vma: hasAddr limits it to the page of vaddr, hasAsid to the non-global entries of asid
    void flush(bool hasAddr, Addr vaddr, bool hasAsid, Word asid);

private:
    struct Entry
    {
        bool valid = false;
        Word asid = 0;
        // vaddr >> 12, the low 10 bits are 0 for a megapage
        Addr vpn = 0;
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

    // index of the last hit for fetch and data accesses, checked first (not architectural)
    std::size_t lastFetchHit = 0;
    std::size_t lastDataHit = 0;

    int find(Word asid, Addr vpn) const;

    // the entry maps the page vpn (a megapage covers 1024 of them)
    static bool covers(const Entry& e, Addr vpn);

    // valid, translates vpn and belongs to asid or is global
    static bool matches(const Entry& e, Word asid, Addr vpn);
};
