#pragma once
#include "BlockDriver.hpp"
#include "Spinlock.hpp"
#include "Vector.hpp"

class SwapManager
{
public:
    SwapManager(BlockDriver* disk, size_t diskNumBlocks, size_t swapNumBlocks);

    // a free slot, now with one user, -1 when there is none
    int takeSlot();
    void shareSlot(int slot, int extraUsers);
    void writeSlot(int slot, Addr paddr);
    void swapIn(Addr paddr, int slot);
    // one user less: the slot is free when none is left
    void freeSlot(int slot);
    inline bool isFull() const { return this->usedSlots == this->swapSize; }

private:
    BlockDriver* disk;
    size_t swapStartBlock;
    size_t swapSize;
    // users of each slot, 0: free
    klib::Vector<Byte> slotUsers;
    size_t nextFree = 0;
    size_t usedSlots = 0;
    Spinlock lock{LOCK_RANK_LEAF};
};