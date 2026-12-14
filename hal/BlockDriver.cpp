#include "BlockDriver.hpp"
#include "Format.hpp"
#include "KernelPanic.hpp"
#include "Mmio.hpp"
#include "PhysMem.hpp"
#include "Stats.hpp"
#include "Vector.hpp"

BlockDriver::BlockDriver(Addr base, Addr dmaBuffer) : base(base), dmaBuffer(dmaBuffer)
{
    this->totalBlocks = Mmio::read32(this->base + BLOCKDEV_NUM_BLOCKS);
}

void BlockDriver::transfer(Word cmd, size_t blockIndex, Addr paddr)
{
    Mmio::write32(this->base + BLOCKDEV_BLOCK, static_cast<Word>(blockIndex));
    Mmio::write32(this->base + BLOCKDEV_PADDR, paddr);
    // synchronous: the command is done when the store returns
    Mmio::write32(this->base + BLOCKDEV_CMD, cmd);
    if (Mmio::read32(this->base + BLOCKDEV_STATUS) != BLOCKDEV_STATUS_OK) PANIC("Block device error on block " + klib::toString(blockIndex));
}

void BlockDriver::readBlockImpl(size_t blockIndex, klib::Vector<Byte>& buffer)
{
    if (blockIndex >= this->totalBlocks) return;
    if (buffer.size() != BLOCK_SIZE) return;
    this->readBlockToPhysImpl(blockIndex, this->dmaBuffer);
    PhysMem::copyOut(this->dmaBuffer, buffer.data(), BLOCK_SIZE);
}

void BlockDriver::writeBlockImpl(size_t blockIndex, const klib::Vector<Byte>& buffer)
{
    if (blockIndex >= this->totalBlocks) return;
    if (buffer.size() != BLOCK_SIZE) return;
    PhysMem::copyIn(this->dmaBuffer, buffer.data(), BLOCK_SIZE);
    this->writeBlockFromPhysImpl(blockIndex, this->dmaBuffer);
}

void BlockDriver::readBlockToPhysImpl(size_t blockIndex, Addr paddr)
{
    STATS.incDiskReads();
    this->transfer(BLOCKDEV_CMD_READ, blockIndex, paddr);
}

void BlockDriver::writeBlockFromPhysImpl(size_t blockIndex, Addr paddr)
{
    STATS.incDiskWrites();
    this->transfer(BLOCKDEV_CMD_WRITE, blockIndex, paddr);
}

size_t BlockDriver::numBlocks() const
{
    return this->totalBlocks;
}
