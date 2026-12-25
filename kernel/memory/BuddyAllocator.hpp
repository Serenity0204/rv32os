#pragma once
#include "Common.hpp"

// binary buddy allocator for physical pages: a block is 4KB << order and aligned to its size
// static and constant initialised: the kernel zone serves static constructors
class BuddyAllocator
{
public:
    BuddyAllocator() = delete;

    // 4 MB
    static const size_t MAX_ORDER = 10;

    // Kernel: between the image and the boot stacks. User: the frame pool
    enum class Zone
    {
        Kernel,
        User
    };

    static void addZone(Zone zone, Addr start, Addr end);
    // from the kernel zone, else from unused user frames; nullptr when neither has a block
    static void* allocatePages(size_t order);
    // one page of the user zone, 0 when there is none
    static Addr allocateUserPage();
    static void free(Addr address, size_t order);
    static size_t freePages(Zone zone);
    // a free block of that order or larger, in either zone
    static bool hasBlock(size_t order);

private:
    // links of a free block, kept in its first page
    struct FreeBlock
    {
        FreeBlock* prev;
        FreeBlock* next;
    };

    struct ZoneInfo
    {
        Addr start;
        Addr end;
        size_t freePages;
        FreeBlock* freeLists[MAX_ORDER + 1];
    };

    static ZoneInfo zones[2];
    // per page of RAM: order + 1 on the first page of a free block, else 0
    static Byte freeOrder[MEMORY_MAX_SIZE / KERNEL_PAGE_SIZE];

    static void initZone(Zone zone, Addr start, Addr end);
    static Addr take(Zone zone, size_t order);
    static void push(ZoneInfo& zone, Addr address, size_t order);
    static void remove(ZoneInfo& zone, Addr address, size_t order);
};
