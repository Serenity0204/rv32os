#include "KernelHeap.hpp"
#include "BuddyAllocator.hpp"
#include "Format.hpp"
#include "KernelPanic.hpp"
#include "Spinlock.hpp"
#include "Utility.hpp"
#include <new>

KernelHeap::Block* KernelHeap::freeList = nullptr;
size_t KernelHeap::freeBytes = 0;
static Spinlock heapLock(LOCK_RANK_HEAP);

bool KernelHeap::grow(size_t needed)
{
    size_t order = 0;
    while (order <= BuddyAllocator::MAX_ORDER && (KERNEL_PAGE_SIZE << order) < needed) order++;
    if (order > BuddyAllocator::MAX_ORDER) return false;

    size_t taken = klib::max(order, KernelHeap::GROW_ORDER);
    void* pages = BuddyAllocator::allocatePages(taken);
    if (pages == nullptr && taken > order)
    {
        taken = order;
        pages = BuddyAllocator::allocatePages(taken);
    }
    if (pages == nullptr) return false;

    Block* block = static_cast<Block*>(pages);
    block->size = KERNEL_PAGE_SIZE << taken;
    KernelHeap::insert(block);
    return true;
}

void* KernelHeap::allocate(size_t size)
{
    SpinGuard guard(heapLock);
    // no block is that large, and the rounding below must not overflow
    if (size > (KERNEL_PAGE_SIZE << BuddyAllocator::MAX_ORDER)) return nullptr;
    size_t needed = (size + KernelHeap::ALIGNMENT + KernelHeap::ALIGNMENT - 1) & ~(KernelHeap::ALIGNMENT - 1);

    void* ptr = KernelHeap::takeFirstFit(needed);
    if (ptr == nullptr && KernelHeap::grow(needed)) ptr = KernelHeap::takeFirstFit(needed);
    return ptr;
}

void* KernelHeap::takeFirstFit(size_t needed)
{
    Block** link = &KernelHeap::freeList;
    for (Block* block = KernelHeap::freeList; block != nullptr; link = &block->next, block = block->next)
    {
        if (block->size < needed) continue;

        if (block->size - needed >= 2 * KernelHeap::ALIGNMENT)
        {
            Block* rest = reinterpret_cast<Block*>(reinterpret_cast<char*>(block) + needed);
            rest->size = block->size - needed;
            rest->next = block->next;
            *link = rest;
            block->size = needed;
        }
        else
        {
            *link = block->next;
        }
        KernelHeap::freeBytes -= block->size;
        return reinterpret_cast<char*>(block) + KernelHeap::ALIGNMENT;
    }
    return nullptr;
}

void KernelHeap::free(void* ptr)
{
    if (ptr == nullptr) return;
    SpinGuard guard(heapLock);
    KernelHeap::insert(reinterpret_cast<Block*>(static_cast<char*>(ptr) - KernelHeap::ALIGNMENT));
}

void KernelHeap::insert(Block* block)
{
    KernelHeap::freeBytes += block->size;

    Block* prev = nullptr;
    Block* next = KernelHeap::freeList;
    while (next != nullptr && next < block)
    {
        prev = next;
        next = next->next;
    }
    block->next = next;
    if (prev != nullptr) prev->next = block;
    else KernelHeap::freeList = block;

    if (next != nullptr && reinterpret_cast<char*>(block) + block->size == reinterpret_cast<char*>(next))
    {
        block->size += next->size;
        block->next = next->next;
    }
    if (prev != nullptr && reinterpret_cast<char*>(prev) + prev->size == reinterpret_cast<char*>(block))
    {
        prev->size += block->size;
        prev->next = block->next;
    }
}

// new never returns nullptr without exceptions: running out of kernel heap is fatal
static void* allocateOrPanic(size_t size)
{
    void* ptr = KernelHeap::allocate(size);
    if (ptr == nullptr)
    {
        char reason[96];
        klib::ksnprintf(reason, sizeof(reason), "Kernel heap exhausted (%zu bytes requested, %zu free)", size, KernelHeap::getFreeBytes());
        PANIC(reason);
    }
    return ptr;
}

void* operator new(size_t size)
{
    return allocateOrPanic(size);
}

void* operator new[](size_t size)
{
    return allocateOrPanic(size);
}

void operator delete(void* ptr) noexcept
{
    KernelHeap::free(ptr);
}

void operator delete[](void* ptr) noexcept
{
    KernelHeap::free(ptr);
}

void operator delete(void* ptr, size_t) noexcept
{
    KernelHeap::free(ptr);
}

void operator delete[](void* ptr, size_t) noexcept
{
    KernelHeap::free(ptr);
}
