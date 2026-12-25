#include "Sv32PageTable.hpp"
#include "BuddyAllocator.hpp"
#include "KernelPanic.hpp"
#include "Mem.hpp"

static Word tablePTE(Word* table)
{
    return ((reinterpret_cast<Addr>(table) / SV32_PAGE_SIZE) << PTE_PPN_SHIFT) | PTE_V;
}

static Word* tableOf(Word pte)
{
    return reinterpret_cast<Word*>((pte >> PTE_PPN_SHIFT) * SV32_PAGE_SIZE);
}

Word* Sv32PageTable::allocTablePage()
{
    Word* page = static_cast<Word*>(BuddyAllocator::allocatePages(0));
    if (page == nullptr) PANIC("Out of memory for a page table");
    klib::memSet(page, 0, SV32_PAGE_SIZE);
    return page;
}

void Sv32PageTable::freeTablePage(Word* page)
{
    BuddyAllocator::free(reinterpret_cast<Addr>(page), 0);
}

Sv32PageTable::Sv32PageTable() : root(Sv32PageTable::allocTablePage())
{
}

Sv32PageTable::~Sv32PageTable()
{
    this->clear();
    Sv32PageTable::freeTablePage(this->root);
}

Word* Sv32PageTable::leafSlot(Addr vpn) const
{
    Word rootPTE = this->root[vpn >> 10];
    if (!(rootPTE & PTE_V)) return nullptr;
    return &tableOf(rootPTE)[vpn & SV32_VPN_MASK];
}

Word Sv32PageTable::map(Addr vpn, Addr ppn, bool canRead, bool canWrite, bool canExecute)
{
    Word& rootPTE = this->root[vpn >> 10];
    if (!(rootPTE & PTE_V)) rootPTE = tablePTE(Sv32PageTable::allocTablePage());

    // A preset: the walker never writes back for it; D stays clear until the first store
    Word leaf = (ppn << PTE_PPN_SHIFT) | PTE_V | PTE_U | PTE_A;
    if (canRead || canWrite) leaf |= PTE_R;
    if (canWrite) leaf |= PTE_W;
    if (canExecute) leaf |= PTE_X;
    return __atomic_exchange_n(&tableOf(rootPTE)[vpn & SV32_VPN_MASK], leaf, __ATOMIC_ACQ_REL);
}

Word Sv32PageTable::unmap(Addr vpn)
{
    Word* slot = this->leafSlot(vpn);
    if (slot == nullptr) return 0;
    // atomic: another hart's walker may set D at any time, the old leaf carries it
    return __atomic_exchange_n(slot, static_cast<Word>(0), __ATOMIC_ACQ_REL);
}

void Sv32PageTable::clear()
{
    // map() never writes megapages: every valid root entry is a second level table
    for (Word i = 0; i < SV32_PTES_PER_TABLE; ++i)
    {
        if (!(this->root[i] & PTE_V)) continue;
        Sv32PageTable::freeTablePage(tableOf(this->root[i]));
        this->root[i] = 0;
    }
}

bool Sv32PageTable::clearAccessed(Addr vpn)
{
    Word* slot = this->leafSlot(vpn);
    // atomic: another hart's walker may set D at the same time
    return slot != nullptr && (__atomic_fetch_and(slot, ~static_cast<Word>(PTE_A), __ATOMIC_ACQ_REL) & PTE_A);
}

Word Sv32PageTable::getSATP(Word asid)
{
    return SATP_MODE_SV32 | ((asid & SATP_ASID_MASK) << SATP_ASID_SHIFT) | (reinterpret_cast<Addr>(this->root) / SV32_PAGE_SIZE);
}
