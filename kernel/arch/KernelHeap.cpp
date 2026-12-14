#include "KernelHeap.hpp"
#include "Format.hpp"
#include "KernelPanic.hpp"
#include <new>

// kernel/arch/kernel.ld
extern "C" char _kheap_start[];
extern "C" char _kheap_end[];

KernelHeap::Block* KernelHeap::freeList = nullptr;
size_t KernelHeap::freeBytes = 0;
bool KernelHeap::initialized = false;

void KernelHeap::init()
{
    Block* block = reinterpret_cast<Block*>(_kheap_start);
    block->size = static_cast<size_t>(_kheap_end - _kheap_start) & ~(KernelHeap::ALIGNMENT - 1);
    block->next = nullptr;
    KernelHeap::freeList = block;
    KernelHeap::freeBytes = block->size;
    KernelHeap::initialized = true;
}

void* KernelHeap::allocate(size_t size)
{
    if (!KernelHeap::initialized) KernelHeap::init();

    // header + payload rounded up to the granularity (a free block must fit its header)
    if (size > KernelHeap::freeBytes) return nullptr;
    size_t needed = (size + KernelHeap::ALIGNMENT + KernelHeap::ALIGNMENT - 1) & ~(KernelHeap::ALIGNMENT - 1);

    Block** link = &KernelHeap::freeList;
    for (Block* block = KernelHeap::freeList; block != nullptr; link = &block->next, block = block->next)
    {
        if (block->size < needed) continue;

        if (block->size - needed >= 2 * KernelHeap::ALIGNMENT)
        {
            // split, the tail stays free in the same list position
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
    Block* block = reinterpret_cast<Block*>(static_cast<char*>(ptr) - KernelHeap::ALIGNMENT);
    KernelHeap::freeBytes += block->size;

    // address ordered insert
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

    // merge with the following, then with the preceding free block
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
    if (ptr == nullptr) PANIC("Kernel heap exhausted (" + klib::toString(static_cast<unsigned long>(size)) + " bytes requested, " + klib::toString(static_cast<unsigned long>(KernelHeap::getFreeBytes())) + " free)");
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
