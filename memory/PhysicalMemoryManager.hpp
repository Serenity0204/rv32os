#pragma once
#include "Common.hpp"
#include "Memory.hpp"
#include "PageReplacementPolicy.hpp"
#include <vector>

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
    void init(Memory* memory);
    FrameAllocInfo allocateFrame();
    void freeFrame(Addr frame);
    void registerFrameOwner(std::size_t index, Addr vpn, int ownerPid);

    inline std::size_t getTotalFrames() const { return this->frameTable.size(); }

    // frames live in [FRAME_POOL_BASE, FRAME_POOL_BASE + FRAME_POOL_SIZE), the frame table is indexed relative to the pool
    inline std::size_t getFrameIndex(Addr paddr) const { return (paddr - FRAME_POOL_BASE) / KERNEL_PAGE_SIZE; }
    inline Addr getFrameAddr(std::size_t index) const { return FRAME_POOL_BASE + static_cast<Addr>(index) * KERNEL_PAGE_SIZE; }
    inline const std::vector<FrameInfo>& getFrameTable() { return this->frameTable; }

    // OS-level direct RAM access
    Word load(Addr paddr, std::size_t size);
    void store(Addr paddr, std::size_t size, Word value);

private:
    std::vector<Addr> freeFrames;
    std::vector<FrameInfo> frameTable;
    Memory* memory = nullptr;
};
