#pragma once
#include "Common.hpp"

// the kernel's dynamic memory on [_kheap_start, _kheap_end) (kernel/arch/kernel.ld):
// first-fit on an address ordered free list, freed blocks merge with their free neighbours.
// global operator new/delete allocate here
class KernelHeap
{
public:
    KernelHeap() = delete;

    // nullptr when no free block is large enough
    static void* allocate(size_t size);
    static void free(void* ptr);

    inline static size_t getFreeBytes() { return KernelHeap::freeBytes; }

private:
    // a free block, or the header of an allocated one (only size is used then)
    struct Block
    {
        // whole block, header included
        size_t size;
        Block* next;
    };

    // header size and block granularity, keeps every payload aligned for new
    static const size_t ALIGNMENT = __STDCPP_DEFAULT_NEW_ALIGNMENT__;

    static Block* freeList;
    static size_t freeBytes;
    static bool initialized;

    // one free block over the whole heap, on the first allocation (static constructors may allocate)
    static void init();
};
