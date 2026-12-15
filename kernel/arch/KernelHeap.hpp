#pragma once
#include "Common.hpp"

// first-fit allocator on an address ordered free list over [_kheap_start, _kheap_end); backs global new/delete
class KernelHeap
{
public:
    KernelHeap() = delete;

    static void* allocate(size_t size);
    static void free(void* ptr);

    inline static size_t getFreeBytes() { return KernelHeap::freeBytes; }

private:
    struct Block
    {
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
