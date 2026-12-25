#pragma once
#include "Common.hpp"
#include "Device.hpp"
#include "Spinlock.hpp"
#include "Vector.hpp"
#include "WaitQueue.hpp"
#include <cstddef>

// one block per command, DMA straight into the caller's buffer
// a thread sleeps until the completion interrupt, requests queue up in order; at boot the status is polled
class BlockDriver : public Device
{
public:
    BlockDriver(Addr base, Word interrupt);
    ~BlockDriver() = default;

    void readBlock(size_t blockIndex, klib::Vector<Byte>& buffer);
    void writeBlock(size_t blockIndex, const klib::Vector<Byte>& buffer);
    void readBlockToPhys(size_t blockIndex, Addr paddr);
    void writeBlockFromPhys(size_t blockIndex, Addr paddr);
    size_t numBlocks() const;

    // the external interrupt: finishes the request on the device if it is done
    void handleInterrupt();
    // a thread waits for the disk
    inline bool isBusy() const { return this->head != nullptr; }

    inline Word getInterrupt() const { return this->interrupt; }

    DeviceType getType() const override;

private:
    // lives on the kernel stack of the thread that waits for it
    struct Request
    {
        Word cmd;
        size_t block;
        Addr paddr;
        Word status;
        WaitQueue waiter;
        Request* next;
    };

    Addr base;
    Word interrupt;
    size_t totalBlocks;
    // FIFO, the head is on the device
    Request* head = nullptr;
    Request* tail = nullptr;
    Spinlock lock{LOCK_RANK_LEAF};

    void transfer(Word cmd, size_t blockIndex, Addr paddr);
    void issue(Word cmd, size_t blockIndex, Addr paddr);
    // the status of the finished command, its interrupt acknowledged
    Word finish();
    void enqueue(Request& request);
    void dequeue();
};
