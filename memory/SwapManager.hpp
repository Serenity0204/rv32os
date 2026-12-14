#pragma once
#include "DiskInterface.hpp"
#include <vector>

class SwapManager
{
public:
    SwapManager(DiskInterface* disk, std::size_t diskNumBlocks, std::size_t swapNumBlocks);

    // DMA a whole frame to a free slot / a slot back into a frame
    int swapOut(Addr paddr);
    void swapIn(Addr paddr, int slot);
    void freeSlot(int slot);

private:
    DiskInterface* disk;
    std::size_t swapStartBlock;
    std::size_t swapSize;
    std::vector<bool> allocationMap;
};