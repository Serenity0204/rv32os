#include "PhysicalMemoryManager.hpp"
#include "KernelPanic.hpp"

void PhysicalMemoryManager::init(Addr ramSize)
{
    Addr poolEnd = MEMORY_BASE + ramSize;
    for (Addr frame = FRAME_POOL_BASE; frame < poolEnd; frame += KERNEL_PAGE_SIZE)
        this->freeFrames.push_back(frame);

    size_t totalFrames = (poolEnd - FRAME_POOL_BASE) / KERNEL_PAGE_SIZE;
    this->frameTable.resize(totalFrames);
}

FrameAllocInfo PhysicalMemoryManager::allocateFrame()
{
    // status = false to trigger swap
    FrameAllocInfo info;
    SpinGuard guard(this->lock);
    if (this->freeFrames.empty())
    {
        info.paddr = 0;
        info.status = false;
        return info;
    }

    Addr frame = this->freeFrames.back();
    this->freeFrames.pop_back();
    info.paddr = frame;
    info.status = true;
    return info;
}

void PhysicalMemoryManager::freeFrame(Addr frame)
{
    size_t index = this->getFrameIndex(frame);
    if (frame < FRAME_POOL_BASE || index >= this->frameTable.size()) PANIC("PPN Out of Bound!");
    SpinGuard guard(this->lock);
    this->freeFrames.push_back(frame);
    this->frameTable[index].clear();
}

void PhysicalMemoryManager::registerFrameOwner(size_t index, Addr vpn, int ownerPID)
{
    if (index >= this->frameTable.size()) PANIC("PPN Out of Bound!");
    SpinGuard guard(this->lock);
    this->frameTable[index].allocated = true;
    this->frameTable[index].ownerPID = ownerPID;
    this->frameTable[index].vpn = vpn;
}
