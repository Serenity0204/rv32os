#include "BuddyAllocator.hpp"
#include "KernelPanic.hpp"
#include "Spinlock.hpp"

extern "C" char _kzone_start[];
extern "C" char _kzone_end[];

BuddyAllocator::ZoneInfo BuddyAllocator::zones[2];
Byte BuddyAllocator::freeOrder[MEMORY_MAX_SIZE / KERNEL_PAGE_SIZE];
static Spinlock buddyLock(LOCK_RANK_BUDDY);

static size_t pageOf(Addr address)
{
    return (address - MEMORY_BASE) / KERNEL_PAGE_SIZE;
}

static Addr blockSize(size_t order)
{
    return KERNEL_PAGE_SIZE << order;
}

void BuddyAllocator::addZone(Zone zone, Addr start, Addr end)
{
    SpinGuard guard(buddyLock);
    BuddyAllocator::initZone(zone, start, end);
}

void* BuddyAllocator::allocatePages(size_t order)
{
    SpinGuard guard(buddyLock);
    // on the first allocation: static constructors may allocate
    if (BuddyAllocator::zones[static_cast<size_t>(Zone::Kernel)].end == 0)
        BuddyAllocator::initZone(Zone::Kernel, reinterpret_cast<Addr>(_kzone_start), reinterpret_cast<Addr>(_kzone_end));

    Addr address = BuddyAllocator::take(Zone::Kernel, order);
    if (address == 0) address = BuddyAllocator::take(Zone::User, order);
    return reinterpret_cast<void*>(address);
}

Addr BuddyAllocator::allocateUserPage()
{
    SpinGuard guard(buddyLock);
    return BuddyAllocator::take(Zone::User, 0);
}

void BuddyAllocator::free(Addr address, size_t order)
{
    SpinGuard guard(buddyLock);
    if (order > MAX_ORDER) PANIC("Freed block has a bad order");

    ZoneInfo* zone = nullptr;
    for (ZoneInfo& candidate : BuddyAllocator::zones)
        if (address >= candidate.start && address < candidate.end && blockSize(order) <= candidate.end - address) zone = &candidate;
    if (zone == nullptr) PANIC("Freed block is outside the zones");
    if ((address - MEMORY_BASE) & (blockSize(order) - 1)) PANIC("Freed block is misaligned");

    size_t page = pageOf(address);
    // free already: inside a free block (it may have been merged), or a part of it is free
    for (size_t o = order + 1; o <= MAX_ORDER; ++o)
        if (BuddyAllocator::freeOrder[page & ~((1u << o) - 1)] == o + 1) PANIC("Block freed twice");
    for (size_t i = 0; i < (1u << order); ++i)
        if (BuddyAllocator::freeOrder[page + i] != 0) PANIC("Block freed twice");

    while (order < MAX_ORDER)
    {
        Addr buddy = MEMORY_BASE + ((address - MEMORY_BASE) ^ blockSize(order));
        if (buddy < zone->start || buddy + blockSize(order) > zone->end || BuddyAllocator::freeOrder[pageOf(buddy)] != order + 1) break;
        BuddyAllocator::remove(*zone, buddy, order);
        if (buddy < address) address = buddy;
        order++;
    }
    BuddyAllocator::push(*zone, address, order);
}

size_t BuddyAllocator::freePages(Zone zone)
{
    SpinGuard guard(buddyLock);
    return BuddyAllocator::zones[static_cast<size_t>(zone)].freePages;
}

bool BuddyAllocator::hasBlock(size_t order)
{
    SpinGuard guard(buddyLock);
    for (const ZoneInfo& zone : BuddyAllocator::zones)
        for (size_t o = order; o <= MAX_ORDER; ++o)
            if (zone.freeLists[o] != nullptr) return true;
    return false;
}

void BuddyAllocator::initZone(Zone zone, Addr start, Addr end)
{
    ZoneInfo& info = BuddyAllocator::zones[static_cast<size_t>(zone)];
    info.start = start;
    info.end = end & ~(KERNEL_PAGE_SIZE - 1);

    // cut into the largest aligned blocks that fit
    for (Addr address = start; address < info.end;)
    {
        size_t order = MAX_ORDER;
        while (((address - MEMORY_BASE) & (blockSize(order) - 1)) || blockSize(order) > info.end - address) order--;
        BuddyAllocator::push(info, address, order);
        address += blockSize(order);
    }
}

Addr BuddyAllocator::take(Zone zone, size_t order)
{
    ZoneInfo& info = BuddyAllocator::zones[static_cast<size_t>(zone)];
    size_t found = order;
    while (found <= MAX_ORDER && info.freeLists[found] == nullptr) found++;
    if (found > MAX_ORDER) return 0;

    Addr address = reinterpret_cast<Addr>(info.freeLists[found]);
    BuddyAllocator::remove(info, address, found);
    // split: the lower halves stay free, frames go out from the top (Clock swaps more the other way round)
    while (found > order)
    {
        found--;
        BuddyAllocator::push(info, address, found);
        address += blockSize(found);
    }
    return address;
}

void BuddyAllocator::push(ZoneInfo& zone, Addr address, size_t order)
{
    FreeBlock* block = reinterpret_cast<FreeBlock*>(address);
    block->prev = nullptr;
    block->next = zone.freeLists[order];
    if (block->next != nullptr) block->next->prev = block;
    zone.freeLists[order] = block;
    BuddyAllocator::freeOrder[pageOf(address)] = static_cast<Byte>(order + 1);
    zone.freePages += 1u << order;
}

void BuddyAllocator::remove(ZoneInfo& zone, Addr address, size_t order)
{
    FreeBlock* block = reinterpret_cast<FreeBlock*>(address);
    if (block->prev != nullptr) block->prev->next = block->next;
    else zone.freeLists[order] = block->next;
    if (block->next != nullptr) block->next->prev = block->prev;
    BuddyAllocator::freeOrder[pageOf(address)] = 0;
    zone.freePages -= 1u << order;
}
