#pragma once
#include "BlockDriver.hpp"
#include "Spinlock.hpp"
#include "Vector.hpp"

class SwapManager
{
public:
    SwapManager(BlockDriver* disk, size_t diskNumBlocks, size_t swapNumBlocks);

    // marks a free slot as used, -1 when there is none
    int takeSlot();
    void writeSlot(int slot, Addr paddr);
    void swapIn(Addr paddr, int slot);
    void freeSlot(int slot);
    inline bool isFull() const { return this->usedSlots == this->swapSize; }

private:
    BlockDriver* disk;
    size_t swapStartBlock;
    size_t swapSize;
    klib::Vector<bool> allocationMap;
    size_t nextFree = 0;
    size_t usedSlots = 0;
    Spinlock lock{LOCK_RANK_LEAF};
};