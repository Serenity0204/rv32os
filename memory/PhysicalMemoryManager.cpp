#include "PhysicalMemoryManager.hpp"
#include "KernelPanic.hpp"

void PhysicalMemoryManager::init(Memory* memory)
{
    this->memory = memory;
    for (Addr frame = FRAME_POOL_BASE; frame < FRAME_POOL_BASE + FRAME_POOL_SIZE; frame += KERNEL_PAGE_SIZE)
        this->freeFrames.push_back(frame);

    std::size_t totalFrames = FRAME_POOL_SIZE / KERNEL_PAGE_SIZE;
    this->frameTable.resize(totalFrames);
}

FrameAllocInfo PhysicalMemoryManager::allocateFrame()
{
    // status = false to trigger swap
    FrameAllocInfo info;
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
    std::size_t index = this->getFrameIndex(frame);
    if (frame < FRAME_POOL_BASE || index >= this->frameTable.size()) PANIC("PPN Out of Bound!");
    this->freeFrames.push_back(frame);
    this->frameTable[index].clear();
}

void PhysicalMemoryManager::registerFrameOwner(std::size_t index, Addr vpn, int ownerPid)
{
    if (index >= this->frameTable.size()) PANIC("PPN Out of Bound!");
    this->frameTable[index].allocated = true;
    this->frameTable[index].ownerPid = ownerPid;
    this->frameTable[index].vpn = vpn;
}

Word PhysicalMemoryManager::load(Addr paddr, std::size_t size)
{
    // RAM is a bus device addressed by offset
    return this->memory->load(paddr - MEMORY_BASE, size);
}

void PhysicalMemoryManager::store(Addr paddr, std::size_t size, Word value)
{
    this->memory->store(paddr - MEMORY_BASE, size, value);
}