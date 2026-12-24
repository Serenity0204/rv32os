#include "SwapManager.hpp"

SwapManager::SwapManager(BlockDriver* disk, size_t diskNumBlocks, size_t swapNumBlocks)
    : disk(disk), swapStartBlock(diskNumBlocks - swapNumBlocks), swapSize(swapNumBlocks)
{
    this->allocationMap.resize(this->swapSize, false);
}

int SwapManager::swapOut(Addr paddr)
{
    size_t size = this->allocationMap.size();
    for (size_t n = 0; n < size; ++n)
    {
        size_t i = this->nextFree + n;
        if (i >= size) i -= size;
        if (!this->allocationMap[i])
        {
            size_t realBlockIndex = this->swapStartBlock + i;
            // taken before the write: it can sleep, and nobody else may pick this slot
            this->allocationMap[i] = true;
            this->nextFree = i + 1 < size ? i + 1 : 0;
            this->disk->writeBlockFromPhys(realBlockIndex, paddr);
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
    if (static_cast<size_t>(slot) < this->nextFree) this->nextFree = static_cast<size_t>(slot);
}

void SwapManager::freeSlot(int slot)
{
    if (slot < 0 || static_cast<size_t>(slot) >= this->swapSize) return;
    this->allocationMap[slot] = false;
    if (static_cast<size_t>(slot) < this->nextFree) this->nextFree = static_cast<size_t>(slot);
}