#pragma once
#include "Common.hpp"
#include "DiskInterface.hpp"

// block device driver: one block per command, DMA through a physical buffer page
// (or straight to a frame for swap)
class BlockDriver : public DiskInterface
{
public:
    BlockDriver(Addr base, Addr dmaBuffer);
    ~BlockDriver() = default;

    void readBlockImpl(std::size_t blockIndex, std::vector<Byte>& buffer) override;
    void writeBlockImpl(std::size_t blockIndex, const std::vector<Byte>& buffer) override;
    void readBlockToPhysImpl(std::size_t blockIndex, Addr paddr) override;
    void writeBlockFromPhysImpl(std::size_t blockIndex, Addr paddr) override;
    std::size_t numBlocks() const override;

private:
    Addr base;
    Addr dmaBuffer;
    std::size_t totalBlocks;

    void transfer(Word cmd, std::size_t blockIndex, Addr paddr);
};
