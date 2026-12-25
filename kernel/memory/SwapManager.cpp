#include "SwapManager.hpp"

SwapManager::SwapManager(BlockDriver* disk, size_t diskNumBlocks, size_t swapNumBlocks)
    : disk(disk), swapStartBlock(diskNumBlocks - swapNumBlocks), swapSize(swapNumBlocks)
{
    this->allocationMap.resize(this->swapSize, false);
}

void SwapManager::writeSlot(int slot, Addr paddr)
{
    // outside the lock: the write sleeps
    this->disk->writeBlockFromPhys(this->swapStartBlock + static_cast<size_t>(slot), paddr);
}

int SwapManager::takeSlot()
{
    SpinGuard guard(this->lock);
    size_t size = this->allocationMap.size();
    for (size_t n = 0; n < size; ++n)
    {
        size_t i = this->nextFree + n;
        if (i >= size) i -= size;
        if (!this->allocationMap[i])
        {
            this->allocationMap[i] = true;
            this->usedSlots++;
            this->nextFree = i + 1 < size ? i + 1 : 0;
            return static_cast<int>(i);
        }
    }
    return -1;
}

void SwapManager::swapIn(Addr paddr, int slot)
{
    if (slot < 0 || static_cast<size_t>(slot) >= this->swapSize) return;
    size_t realBlockIndex = this->swapStartBlock + static_cast<size_t>(slot);
    this->disk->readBlockToPhys(realBlockIndex, paddr);
    this->freeSlot(slot);
}

void SwapManager::freeSlot(int slot)
{
    if (slot < 0 || static_cast<size_t>(slot) >= this->swapSize) return;
    SpinGuard guard(this->lock);
    this->allocationMap[slot] = false;
    this->usedSlots--;
    if (static_cast<size_t>(slot) < this->nextFree) this->nextFree = static_cast<size_t>(slot);
}