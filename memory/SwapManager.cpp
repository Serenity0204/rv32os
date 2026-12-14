#include "SwapManager.hpp"

SwapManager::SwapManager(DiskInterface* disk, size_t diskNumBlocks, size_t swapNumBlocks)
    : disk(disk), swapStartBlock(diskNumBlocks - swapNumBlocks), swapSize(swapNumBlocks)
{
    this->allocationMap.resize(this->swapSize, false);
}

int SwapManager::swapOut(Addr paddr)
{
    for (size_t i = 0; i < this->allocationMap.size(); ++i)
    {
        if (!this->allocationMap[i])
        {
            size_t realBlockIndex = this->swapStartBlock + i;
            this->disk->writeBlockFromPhys(realBlockIndex, paddr);
            this->allocationMap[i] = true;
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
    this->allocationMap[slot] = false;
}

void SwapManager::freeSlot(int slot)
{
    if (slot < 0 || static_cast<size_t>(slot) >= this->swapSize) return;
    this->allocationMap[slot] = false;
}