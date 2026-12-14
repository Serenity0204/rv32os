#pragma once
#include "Bus.hpp"
#include "Common.hpp"
#include <vector>

// block device backed by host memory (a disk image loaded at startup, written back only with -persist).
// a command moves one BLOCK_SIZE block between the disk and physical RAM at PADDR (DMA over the bus)
// and completes before the store returns, STATUS reports the result
class BlockDevice : public BusDevice
{
public:
    BlockDevice(Bus* bus, std::vector<Byte> image);
    ~BlockDevice() = default;

    Word load(Addr offset, std::size_t size) override;
    void store(Addr offset, std::size_t size, Word value) override;

    // the raw blocks, saved back to the image file
    inline const std::vector<Byte>& getData() const { return this->data; }

private:
    Bus* bus;
    std::vector<Byte> data;
    Word numBlocks;
    Word block = 0;
    Word paddr = 0;
    Word status = BLOCKDEV_STATUS_OK;

    bool runCommand(Word cmd);
};
