#pragma once
#include "Common.hpp"
#include "DiskInterface.hpp"
#include "Vector.hpp"

// block device driver: one block per command, DMA through a physical buffer page
// (or straight to a frame for swap)
class BlockDriver : public DiskInterface
{
public:
    BlockDriver(Addr base, Addr dmaBuffer);
    ~BlockDriver() = default;

    void readBlockImpl(size_t blockIndex, klib::Vector<Byte>& buffer) override;
    void writeBlockImpl(size_t blockIndex, const klib::Vector<Byte>& buffer) override;
    void readBlockToPhysImpl(size_t blockIndex, Addr paddr) override;
    void writeBlockFromPhysImpl(size_t blockIndex, Addr paddr) override;
    size_t numBlocks() const override;

private:
    Addr base;
    Addr dmaBuffer;
    size_t totalBlocks;

    void transfer(Word cmd, size_t blockIndex, Addr paddr);
};
