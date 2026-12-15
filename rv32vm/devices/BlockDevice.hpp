#pragma once
#include "Bus.hpp"
#include "Platform.hpp"
#include <vector>

// block device backed by host memory: a command DMAs one block between disk and RAM, completes before the store returns
class BlockDevice : public BusDevice
{
public:
    BlockDevice(Bus* bus, std::vector<Byte> image);
    ~BlockDevice() = default;

    Word load(Addr offset, std::size_t size) override;
    void store(Addr offset, std::size_t size, Word value) override;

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
