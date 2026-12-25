#pragma once
#include "Common.hpp"
#include "PageReplacementPolicy.hpp"
#include "Spinlock.hpp"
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
    void init(Addr ramSize);
    FrameAllocInfo allocateFrame();
    void freeFrame(Addr frame);
    void addFrameOwner(size_t index, Addr vpn, int pid);
    // true when no owner is left
    bool removeFrameOwner(size_t index, int pid);
    // more than one owner
    bool isShared(size_t index);
    bool hasFreeFrame() const;

    inline size_t getTotalFrames() const { return this->frameTable.size(); }

    inline size_t getFrameIndex(Addr paddr) const { return (paddr - FRAME_POOL_BASE) / KERNEL_PAGE_SIZE; }
    inline Addr getFrameAddr(size_t index) const { return FRAME_POOL_BASE + static_cast<Addr>(index) * KERNEL_PAGE_SIZE; }
    inline const klib::Vector<FrameInfo>& getFrameTable() { return this->frameTable; }

private:
    klib::Vector<FrameInfo> frameTable;
    Spinlock lock{LOCK_RANK_LEAF};
};
