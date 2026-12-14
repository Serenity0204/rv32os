#pragma once
#include "Common.hpp"
#include <array>

// software managed TLB: fully associative, ASID tagged, empty slot first then round-robin replacement.
// a miss or a permission failure is a page fault, the kernel refills through the TLB CSRs
class Tlb
{
public:
    static const std::size_t NUM_ENTRIES = 64;

    Tlb();
    ~Tlb() = default;

    // return false on miss or permission failure
    bool translate(Addr vaddr, Word asid, AccessType access, Addr& paddr);

    // data is ppn << 12 | V|R|W|X, an entry with the same vpn and asid is replaced in place
    void write(Word asid, Addr vpn, Word data);
    void flushPage(Word asid, Addr vpn);
    void flushAsid(Word asid);
    void flushAll();

private:
    struct Entry
    {
        bool valid = false;
        Word asid = 0;
        Addr vpn = 0;
        Addr ppn = 0;
        bool canRead = false;
        bool canWrite = false;
        bool canExecute = false;
    };

    std::array<Entry, NUM_ENTRIES> entries;
    std::size_t nextVictim = 0;

    // index of the last hit for fetch and data accesses, checked first (not architectural)
    std::size_t lastFetchHit = 0;
    std::size_t lastDataHit = 0;

    int find(Word asid, Addr vpn) const;
};
