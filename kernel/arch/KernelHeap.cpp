#include "KernelHeap.hpp"
#include "BuddyAllocator.hpp"
#include "Format.hpp"
#include "KernelPanic.hpp"
#include "Spinlock.hpp"
#include <new>

KernelHeap::Slab* KernelHeap::partial[NUM_CLASSES];
Byte KernelHeap::pageUse[MEMORY_MAX_SIZE / KERNEL_PAGE_SIZE];
static Spinlock heapLock(LOCK_RANK_HEAP);

static size_t pageOf(Addr address)
{
    return (address - MEMORY_BASE) / KERNEL_PAGE_SIZE;
}

void* KernelHeap::allocate(size_t size)
{
    SpinGuard guard(heapLock);
    if (size > KernelHeap::MAX_OBJECT) return KernelHeap::takeLarge(size);

    size_t c = 0;
    while ((KernelHeap::MIN_OBJECT << c) < size) c++;
    return KernelHeap::takeObject(c);
}

void KernelHeap::free(void* ptr)
{
    if (ptr == nullptr) return;
    SpinGuard guard(heapLock);
    Addr address = reinterpret_cast<Addr>(ptr);
    if (address < MEMORY_BASE || address - MEMORY_BASE >= MEMORY_MAX_SIZE) PANIC("Freed pointer is not from the kernel heap");

    Byte use = KernelHeap::pageUse[pageOf(address)];
    if (use == 0) PANIC("Freed pointer is not in use");
    if (use < KernelHeap::LARGE)
    {
        KernelHeap::freeObject(address, use - 1);
        return;
    }
    if (address % KERNEL_PAGE_SIZE != 0) PANIC("Freed pointer is inside a block");
    KernelHeap::pageUse[pageOf(address)] = 0;
    BuddyAllocator::free(address, use - KernelHeap::LARGE);
}

void* KernelHeap::takeObject(size_t c)
{
    if (KernelHeap::partial[c] == nullptr && !KernelHeap::addSlab(c)) return nullptr;

    Slab* slab = KernelHeap::partial[c];
    FreeObject* object = slab->freeObjects;
    slab->freeObjects = object->next;
    slab->used++;
    if (slab->freeObjects == nullptr) KernelHeap::unlink(c, slab);
    return object;
}

void* KernelHeap::takeLarge(size_t size)
{
    // no block is that large
    if (size > (KERNEL_PAGE_SIZE << BuddyAllocator::MAX_ORDER)) return nullptr;
    size_t order = 0;
    while ((KERNEL_PAGE_SIZE << order) < size) order++;

    void* block = BuddyAllocator::allocatePages(order);
    if (block != nullptr) KernelHeap::pageUse[pageOf(reinterpret_cast<Addr>(block))] = static_cast<Byte>(KernelHeap::LARGE + order);
    return block;
}

bool KernelHeap::addSlab(size_t c)
{
    static_assert(sizeof(Slab) <= MIN_OBJECT, "the header must fit in the smallest object");
    size_t order = KernelHeap::slabOrder(c);
    char* start = static_cast<char*>(BuddyAllocator::allocatePages(order));
    if (start == nullptr) return false;
    for (size_t i = 0; i < (1u << order); ++i) KernelHeap::pageUse[pageOf(reinterpret_cast<Addr>(start)) + i] = static_cast<Byte>(c + 1);

    Slab* slab = reinterpret_cast<Slab*>(start);
    slab->freeObjects = nullptr;
    slab->used = 0;
    size_t objectSize = KernelHeap::MIN_OBJECT << c;
    // from the top down, so that they go out from the bottom up
    for (size_t offset = (KERNEL_PAGE_SIZE << order) - objectSize; offset >= objectSize; offset -= objectSize)
    {
        FreeObject* object = reinterpret_cast<FreeObject*>(start + offset);
        object->next = slab->freeObjects;
        slab->freeObjects = object;
    }
    KernelHeap::link(c, slab);
    return true;
}

void KernelHeap::freeObject(Addr address, size_t c)
{
    size_t order = KernelHeap::slabOrder(c);
    // a slab is aligned to its size
    Addr start = address & ~((KERNEL_PAGE_SIZE << order) - 1);
    Addr offset = address - start;
    if (offset == 0 || offset % (KernelHeap::MIN_OBJECT << c) != 0) PANIC("Freed pointer is not an object");

    Slab* slab = reinterpret_cast<Slab*>(start);
    FreeObject* object = reinterpret_cast<FreeObject*>(address);
    if (object == slab->freeObjects) PANIC("Object freed twice");
    if (slab->freeObjects == nullptr) KernelHeap::link(c, slab);
    object->next = slab->freeObjects;
    slab->freeObjects = object;

    if (--slab->used != 0) return;
    KernelHeap::unlink(c, slab);
    for (size_t i = 0; i < (1u << order); ++i) KernelHeap::pageUse[pageOf(start) + i] = 0;
    BuddyAllocator::free(start, order);
}

void KernelHeap::link(size_t c, Slab* slab)
{
    slab->prev = nullptr;
    slab->next = KernelHeap::partial[c];
    if (slab->next != nullptr) slab->next->prev = slab;
    KernelHeap::partial[c] = slab;
}

void KernelHeap::unlink(size_t c, Slab* slab)
{
    if (slab->prev != nullptr) slab->prev->next = slab->next;
    else KernelHeap::partial[c] = slab->next;
    if (slab->next != nullptr) slab->next->prev = slab->prev;
}

// new never returns nullptr without exceptions: running out of kernel heap is fatal
static void* allocateOrPanic(size_t size)
{
    void* ptr = KernelHeap::allocate(size);
    if (ptr == nullptr)
    {
        char reason[96];
        klib::ksnprintf(reason, sizeof(reason), "Kernel heap exhausted (%zu bytes requested)", size);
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
