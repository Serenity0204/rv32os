#pragma once
#include "Bus.hpp"
#include "Platform.hpp"
#include <vector>

class CLINT;
class Machine;

// block device backed by host memory: a command DMAs one block between disk and RAM, BLOCKDEV_LATENCY ticks of mtime later
class BlockDevice : public BusDevice
{
public:
    // cpu takes the completion interrupt, clock times the transfer
    BlockDevice(Bus* bus, Machine* cpu, CLINT* clock, std::vector<Byte> image);
    ~BlockDevice() = default;

    Word load(Addr offset, std::size_t size) override;
    void store(Addr offset, std::size_t size, Word value) override;

    inline const std::vector<Byte>& getData() const { return this->data; }

private:
    Bus* bus;
    Machine* cpu;
    CLINT* clock;
    std::vector<Byte> data;
    Word numBlocks;
    Word block = 0;
    Word paddr = 0;
    Word status = BLOCKDEV_STATUS_OK;
    Word ier = 0;
    Word isr = 0;
    // of the running transfer, BLOCK and PADDR may be written meanwhile
    Word runningCmd = 0;
    Word runningBlock = 0;
    Word runningPaddr = 0;

    void complete();
    bool runCommand();
    void updateInterrupt();
};
