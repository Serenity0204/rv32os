#include "Tlb.hpp"
#include "Csr.hpp"

Tlb::Tlb()
{
    this->flushAll();
}

int Tlb::find(Word asid, Addr vpn) const
{
    for (std::size_t i = 0; i < NUM_ENTRIES; ++i)
    {
        const Entry& e = this->entries[i];
        if (e.valid && e.vpn == vpn && e.asid == asid) return static_cast<int>(i);
    }
    return -1;
}

bool Tlb::translate(Addr vaddr, Word asid, AccessType access, Addr& paddr)
{
    Addr vpn = vaddr >> 12;
    std::size_t& hint = (access == AccessType::Execute) ? this->lastFetchHit : this->lastDataHit;

    const Entry* e = &this->entries[hint];
    if (!(e->valid && e->vpn == vpn && e->asid == asid))
    {
        int index = this->find(asid, vpn);
        if (index == -1) return false;
        hint = static_cast<std::size_t>(index);
        e = &this->entries[hint];
    }

    bool allowed = e->canRead;
    if (access == AccessType::Execute) allowed = e->canExecute;
    else if (access == AccessType::Write) allowed = e->canWrite;
    if (!allowed) return false;

    paddr = (e->ppn << 12) | (vaddr & 0xFFF);
    return true;
}

void Tlb::write(Word asid, Addr vpn, Word data)
{
    // refill of an existing translation (e.g. adding W after a store fault) must not duplicate it
    int index = this->find(asid, vpn);

    // otherwise take an empty slot, round-robin only when the TLB is full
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
    e.valid = (data & TLB_V) != 0;
    e.asid = asid;
    e.vpn = vpn;
    e.ppn = data >> 12;
    e.canRead = (data & TLB_R) != 0;
    e.canWrite = (data & TLB_W) != 0;
    e.canExecute = (data & TLB_X) != 0;
}

void Tlb::flushPage(Word asid, Addr vpn)
{
    int index = this->find(asid, vpn);
    if (index != -1) this->entries[index].valid = false;
}

void Tlb::flushAsid(Word asid)
{
    for (Entry& e : this->entries)
    {
        if (e.asid == asid) e.valid = false;
    }
}

void Tlb::flushAll()
{
    for (Entry& e : this->entries) e.valid = false;
    this->nextVictim = 0;
}
