#pragma once
#include "Common.hpp"
#include "Device.hpp"
#include "Vector.hpp"
#include <cstddef>
#include <cstdint>
class DiskInterface : public Device
{
public:
    virtual ~DiskInterface() = default;
    void readBlock(size_t blockIndex, klib::Vector<Byte>& buffer);
    void writeBlock(size_t blockIndex, const klib::Vector<Byte>& buffer);
    // a whole block straight to / from a physical page (swap)
    void readBlockToPhys(size_t blockIndex, Addr paddr);
    void writeBlockFromPhys(size_t blockIndex, Addr paddr);
    virtual size_t numBlocks() const = 0;

    virtual void readBlockImpl(size_t blockIndex, klib::Vector<Byte>& buffer) = 0;
    virtual void writeBlockImpl(size_t blockIndex, const klib::Vector<Byte>& buffer) = 0;
    virtual void readBlockToPhysImpl(size_t blockIndex, Addr paddr) = 0;
    virtual void writeBlockFromPhysImpl(size_t blockIndex, Addr paddr) = 0;

    DeviceType getType() const override;
};
