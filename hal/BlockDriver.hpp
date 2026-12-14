#pragma once
#include "Common.hpp"
#include "Device.hpp"
#include "Vector.hpp"
#include <cstddef>

// block device driver: one block per command, DMA through a physical buffer page
// (or straight to a frame for swap)
class BlockDriver : public Device
{
public:
    BlockDriver(Addr base, Addr dmaBuffer);
    ~BlockDriver() = default;

    void readBlock(size_t blockIndex, klib::Vector<Byte>& buffer);
    void writeBlock(size_t blockIndex, const klib::Vector<Byte>& buffer);
    // a whole block straight to / from a physical page (swap)
    void readBlockToPhys(size_t blockIndex, Addr paddr);
    void writeBlockFromPhys(size_t blockIndex, Addr paddr);
    size_t numBlocks() const;

    DeviceType getType() const override;

private:
    Addr base;
    Addr dmaBuffer;
    size_t totalBlocks;

    void transfer(Word cmd, size_t blockIndex, Addr paddr);
};
