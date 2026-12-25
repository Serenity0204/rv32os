#pragma once
#include "Common.hpp"

// slab allocator: objects of power of two sizes in blocks of the buddy allocator, a larger request gets a block of its own
// backs global new/delete. static and constant initialised: static constructors may allocate
class KernelHeap
{
public:
    KernelHeap() = delete;

    static void* allocate(size_t size);
    static void free(void* ptr);

private:
    // linked through the free objects themselves
    struct FreeObject
    {
        FreeObject* next;
    };

    // at the start of a slab, in the place of its first object
    struct Slab
    {
        // links in its class's list of slabs with a free object
        Slab* prev;
        Slab* next;
        FreeObject* freeObjects;
        size_t used;
    };

    // class c holds objects of MIN_OBJECT << c bytes: 16 to 2048
    static const size_t NUM_CLASSES = 8;
    // every object is a multiple of it from the start of a page aligned slab, which keeps it aligned for new
    static const size_t MIN_OBJECT = __STDCPP_DEFAULT_NEW_ALIGNMENT__;
    static const size_t MAX_OBJECT = MIN_OBJECT << (NUM_CLASSES - 1);
    // in pageUse: LARGE + order of a large block
    static const Byte LARGE = 0x10;

    static Slab* partial[NUM_CLASSES];
    // per page of RAM: class + 1 on the pages of a slab, LARGE + order on the first page of a large block, else 0
    static Byte pageUse[MEMORY_MAX_SIZE / KERNEL_PAGE_SIZE];

    // up to 512 bytes one page, then 1024 in two and 2048 in four: a slab holds 7 objects or more
    static size_t slabOrder(size_t c) { return c > 5 ? c - 5 : 0; }

    static void* takeObject(size_t c);
    static void* takeLarge(size_t size);
    static bool addSlab(size_t c);
    static void freeObject(Addr address, size_t c);
    static void link(size_t c, Slab* slab);
    static void unlink(size_t c, Slab* slab);
};
