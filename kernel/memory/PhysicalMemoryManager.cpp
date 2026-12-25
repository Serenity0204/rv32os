#include "PhysicalMemoryManager.hpp"
#include "BuddyAllocator.hpp"
#include "KernelPanic.hpp"

void PhysicalMemoryManager::init(Addr ramSize)
{
    Addr poolEnd = MEMORY_BASE + ramSize;
    size_t totalFrames = (poolEnd - FRAME_POOL_BASE) / KERNEL_PAGE_SIZE;
    this->frameTable.resize(totalFrames);
    BuddyAllocator::addZone(BuddyAllocator::Zone::User, FRAME_POOL_BASE, poolEnd);
}

FrameAllocInfo PhysicalMemoryManager::allocateFrame()
{
    // status = false to trigger swap
    FrameAllocInfo info;
    info.paddr = BuddyAllocator::allocateUserPage();
    info.status = info.paddr != 0;
    return info;
}

void PhysicalMemoryManager::freeFrame(Addr frame)
{
    size_t index = this->getFrameIndex(frame);
    if (frame < FRAME_POOL_BASE || index >= this->frameTable.size()) PANIC("PPN Out of Bound!");
    SpinGuard guard(this->lock);
    // cleared first: once freed, another hart may take the frame and register it
    this->frameTable[index].clear();
    BuddyAllocator::free(frame, 0);
}

void PhysicalMemoryManager::addFrameOwner(size_t index, Addr vpn, int pid)
{
    if (index >= this->frameTable.size()) PANIC("PPN Out of Bound!");
    SpinGuard guard(this->lock);
    this->frameTable[index].allocated = true;
    this->frameTable[index].owners |= 1u << pid;
    this->frameTable[index].vpn = vpn;
}

bool PhysicalMemoryManager::removeFrameOwner(size_t index, int pid)
{
    if (index >= this->frameTable.size()) PANIC("PPN Out of Bound!");
    SpinGuard guard(this->lock);
    this->frameTable[index].owners &= ~(1u << pid);
    return this->frameTable[index].owners == 0;
}

bool PhysicalMemoryManager::isShared(size_t index)
{
    if (index >= this->frameTable.size()) PANIC("PPN Out of Bound!");
    SpinGuard guard(this->lock);
    Word owners = this->frameTable[index].owners;
    return (owners & (owners - 1)) != 0;
}

bool PhysicalMemoryManager::hasFreeFrame() const
{
    return BuddyAllocator::freePages(BuddyAllocator::Zone::User) != 0;
}
