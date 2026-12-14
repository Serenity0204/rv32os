#pragma once
#include "DiskInterface.hpp"
#include "Vector.hpp"

class SwapManager
{
public:
    SwapManager(DiskInterface* disk, size_t diskNumBlocks, size_t swapNumBlocks);

    // DMA a whole frame to a free slot / a slot back into a frame
    int swapOut(Addr paddr);
    void swapIn(Addr paddr, int slot);
    void freeSlot(int slot);

private:
    DiskInterface* disk;
    size_t swapStartBlock;
    size_t swapSize;
    klib::Vector<bool> allocationMap;
    // next-free search starts here; every slot below it is in use
    size_t nextFree = 0;
};