#pragma once
#include "Common.hpp"
#include "PageReplacementPolicy.hpp"
#include "Vector.hpp"

struct FrameAllocInfo
{
public:
    Addr paddr;
    bool status;
};

class PhysicalMemoryManager
{
public:
    PhysicalMemoryManager() = default;
    ~PhysicalMemoryManager() = default;
    void init();
    FrameAllocInfo allocateFrame();
    void freeFrame(Addr frame);
    void registerFrameOwner(size_t index, Addr vpn, int ownerPID);

    inline size_t getTotalFrames() const { return this->frameTable.size(); }

    // frames live in [FRAME_POOL_BASE, FRAME_POOL_BASE + FRAME_POOL_SIZE), the frame table is indexed relative to the pool
    inline size_t getFrameIndex(Addr paddr) const { return (paddr - FRAME_POOL_BASE) / KERNEL_PAGE_SIZE; }
    inline Addr getFrameAddr(size_t index) const { return FRAME_POOL_BASE + static_cast<Addr>(index) * KERNEL_PAGE_SIZE; }
    inline const klib::Vector<FrameInfo>& getFrameTable() { return this->frameTable; }

private:
    klib::Vector<Addr> freeFrames;
    klib::Vector<FrameInfo> frameTable;
};
