#pragma once
#include "Common.hpp"
#include "Device.hpp"
#include "SleepLock.hpp"
#include "Vector.hpp"
#include <cstddef>

// one block per command, DMA through a physical buffer page
class BlockDriver : public Device
{
public:
    BlockDriver(Addr base, Addr dmaBuffer);
    ~BlockDriver() = default;

    void readBlock(size_t blockIndex, klib::Vector<Byte>& buffer);
    void writeBlock(size_t blockIndex, const klib::Vector<Byte>& buffer);
    void readBlockToPhys(size_t blockIndex, Addr paddr);
    void writeBlockFromPhys(size_t blockIndex, Addr paddr);
    size_t numBlocks() const;

    DeviceType getType() const override;

private:
    Addr base;
    Addr dmaBuffer;
    // every thread shares the one DMA buffer
    SleepLock dmaLock;
    size_t totalBlocks;

    void transfer(Word cmd, size_t blockIndex, Addr paddr);
};
