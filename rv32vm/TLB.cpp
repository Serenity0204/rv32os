#include "TLB.hpp"
#include "CSR.hpp"

TLB::TLB()
{
    this->flush(false, 0, false, 0);
}

bool TLB::covers(const Entry& e, Addr vpn)
{
    return ((e.vpn ^ vpn) & e.vpnMask) == 0;
}

bool TLB::matches(const Entry& e, Word asid, Addr vpn)
{
    return TLB::covers(e, vpn) && e.valid && (e.global || e.asid == asid);
}

int TLB::find(Word asid, Addr vpn) const
{
    for (std::size_t i = 0; i < NUM_ENTRIES; ++i)
    {
        if (TLB::matches(this->entries[i], asid, vpn)) return static_cast<int>(i);
    }
    return -1;
}

bool TLB::translate(Addr vaddr, Word asid, AccessType access, Addr& paddr)
{
    Addr vpn = vaddr >> 12;
    std::size_t& hint = (access == AccessType::Execute) ? this->lastFetchHit : this->lastDataHit;

    Entry* e = &this->entries[hint];
    if (!TLB::matches(*e, asid, vpn))
    {
        int index = this->find(asid, vpn);
        if (index == -1) return false;
        hint = static_cast<std::size_t>(index);
        e = &this->entries[hint];
    }

    bool allowed = e->canRead;
    if (access == AccessType::Execute) allowed = e->canExecute;
    // a store to a clean page re-walks so the walker sets D
    else if (access == AccessType::Write) allowed = e->canWrite && e->dirty;
    if (!allowed || !e->user)
    {
        e->valid = false;
        return false;
    }

    Addr offsetMask = e->megapage ? SV32_MEGAPAGE_SIZE - 1 : SV32_PAGE_SIZE - 1;
    paddr = (e->ppn << 12) | (vaddr & offsetMask);
    return true;
}

void TLB::insert(Word asid, Addr vaddr, Word pte, bool megapage)
{
    Addr vpn = vaddr >> 12;
    int index = this->find(asid, vpn);
    if (megapage) vpn &= ~static_cast<Addr>(SV32_VPN_MASK);

    if (index == -1)
    {
        for (std::size_t i = 0; i < NUM_ENTRIES; ++i)
        {
            if (!this->entries[i].valid)
            {
                index = static_cast<int>(i);
                break;
            }
        }
    }
    if (index == -1)
    {
        index = static_cast<int>(this->nextVictim);
        this->nextVictim = (this->nextVictim + 1) % NUM_ENTRIES;
    }

    Entry& e = this->entries[index];
    e.valid = true;
    e.asid = asid;
    e.vpn = vpn;
    e.ppn = pte >> PTE_PPN_SHIFT;
    e.megapage = megapage;
    e.vpnMask = megapage ? ~static_cast<Addr>(SV32_VPN_MASK) : ~static_cast<Addr>(0);
    e.canRead = (pte & PTE_R) != 0;
    e.canWrite = (pte & PTE_W) != 0;
    e.canExecute = (pte & PTE_X) != 0;
    e.user = (pte & PTE_U) != 0;
    e.global = (pte & PTE_G) != 0;
    e.dirty = (pte & PTE_D) != 0;
}

void TLB::flush(bool hasAddr, Addr vaddr, bool hasASID, Word asid)
{
    for (Entry& e : this->entries)
    {
        if (!e.valid) continue;
        if (hasAddr && !TLB::covers(e, vaddr >> 12)) continue;
        if (hasASID && (e.global || e.asid != asid)) continue;
        e.valid = false;
    }

    if (!hasAddr && !hasASID) this->nextVictim = 0;
}
