#include "BlockDriver.hpp"
#include "Format.hpp"
#include "KernelAlias.hpp"
#include "KernelPanic.hpp"
#include "MMIO.hpp"
#include "Stats.hpp"

BlockDriver::BlockDriver(Addr base) : base(base)
{
    this->totalBlocks = MMIO::read32(this->base + BLOCKDEV_NUM_BLOCKS);
    MMIO::write32(this->base + BLOCKDEV_IER, BLOCKDEV_INT_DONE);
}

void BlockDriver::issue(Word cmd, size_t blockIndex, Addr paddr)
{
    MMIO::write32(this->base + BLOCKDEV_BLOCK, static_cast<Word>(blockIndex));
    MMIO::write32(this->base + BLOCKDEV_PADDR, paddr);
    MMIO::write32(this->base + BLOCKDEV_CMD, cmd);
}

Word BlockDriver::finish()
{
    MMIO::write32(this->base + BLOCKDEV_ISR, BLOCKDEV_INT_DONE);
    return MMIO::read32(this->base + BLOCKDEV_STATUS);
}

void BlockDriver::enqueue(Request& request)
{
    SpinGuard guard(this->lock);
    request.next = nullptr;
    if (this->tail != nullptr) this->tail->next = &request;
    else this->head = &request;
    this->tail = &request;
    if (this->head == &request) this->issue(request.cmd, request.block, request.paddr);
}

BlockDriver::Request* BlockDriver::dequeue()
{
    Request* request = this->head;
    this->head = request->next;
    if (this->head == nullptr) this->tail = nullptr;
    return request;
}

void BlockDriver::handleInterrupt()
{
    this->lock.acquire();
    if (!(MMIO::read32(this->base + BLOCKDEV_ISR) & BLOCKDEV_INT_DONE))
    {
        this->lock.release();
        return;
    }

    Word status = this->finish();
    if (this->head == nullptr)
    {
        this->lock.release();
        return;
    }
    Request* request = this->dequeue();
    request->status = status;
    if (this->head != nullptr) this->issue(this->head->cmd, this->head->block, this->head->paddr);
    this->lock.release();
    // last: the request is gone once its thread runs
    request->waiter.wakeOne(0);
}

void BlockDriver::transfer(Word cmd, size_t blockIndex, Addr paddr)
{
    Word status;
    if (K_PROC_MANAGER->getCurrentThreadOrNull() == nullptr)
    {
        // boot: no thread to put to sleep, and none that could have queued a request
        this->issue(cmd, blockIndex, paddr);
        while (MMIO::read32(this->base + BLOCKDEV_STATUS) == BLOCKDEV_STATUS_BUSY)
        {
        }
        status = this->finish();
    }
    else
    {
        Request request = {cmd, blockIndex, paddr, BLOCKDEV_STATUS_OK, WaitQueue(), nullptr};
        this->enqueue(request);
        // a kill must not end it: the device still owns the buffer
        request.waiter.sleepUninterruptible();
        status = request.status;
    }
    if (status != BLOCKDEV_STATUS_OK) PANIC("Block device error on block " + klib::toString(blockIndex));
}

void BlockDriver::readBlock(size_t blockIndex, klib::Vector<Byte>& buffer)
{
    if (blockIndex >= this->totalBlocks) return;
    if (buffer.size() != BLOCK_SIZE) return;
    // M-mode: the address is the physical one, and heap blocks are aligned for the DMA
    this->readBlockToPhys(blockIndex, reinterpret_cast<Addr>(buffer.data()));
}

void BlockDriver::writeBlock(size_t blockIndex, const klib::Vector<Byte>& buffer)
{
    if (blockIndex >= this->totalBlocks) return;
    if (buffer.size() != BLOCK_SIZE) return;
    this->writeBlockFromPhys(blockIndex, reinterpret_cast<Addr>(buffer.data()));
}

void BlockDriver::readBlockToPhys(size_t blockIndex, Addr paddr)
{
    STATS.incDiskReads();
    this->transfer(BLOCKDEV_CMD_READ, blockIndex, paddr);
}

void BlockDriver::writeBlockFromPhys(size_t blockIndex, Addr paddr)
{
    STATS.incDiskWrites();
    this->transfer(BLOCKDEV_CMD_WRITE, blockIndex, paddr);
}

size_t BlockDriver::numBlocks() const
{
    return this->totalBlocks;
}

DeviceType BlockDriver::getType() const
{
    return DeviceType::Disk;
}
