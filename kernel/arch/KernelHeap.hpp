#pragma once
#include "Common.hpp"

// first-fit allocator on an address ordered free list, grown with pages of the buddy allocator; backs global new/delete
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

    // 256 KB: what the heap grows by at least
    static const size_t GROW_ORDER = 6;

    static Block* freeList;
    static size_t freeBytes;

    static void* takeFirstFit(size_t needed);
    // false when the buddy allocator has no block large enough
    static bool grow(size_t needed);
    // merges with free neighbours
    static void insert(Block* block);
};
