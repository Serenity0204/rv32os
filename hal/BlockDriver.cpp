#include "BlockDriver.hpp"
#include "KernelPanic.hpp"
#include "Mmio.hpp"
#include "PhysMem.hpp"
#include "Stats.hpp"

BlockDriver::BlockDriver(Addr base, Addr dmaBuffer) : base(base), dmaBuffer(dmaBuffer)
{
    this->totalBlocks = Mmio::read32(this->base + BLOCKDEV_NUM_BLOCKS);
}

void BlockDriver::transfer(Word cmd, std::size_t blockIndex, Addr paddr)
{
    Mmio::write32(this->base + BLOCKDEV_BLOCK, static_cast<Word>(blockIndex));
    Mmio::write32(this->base + BLOCKDEV_PADDR, paddr);
    // synchronous: the command is done when the store returns
    Mmio::write32(this->base + BLOCKDEV_CMD, cmd);
    if (Mmio::read32(this->base + BLOCKDEV_STATUS) != BLOCKDEV_STATUS_OK) PANIC("Block device error on block " + std::to_string(blockIndex));
}

void BlockDriver::readBlockImpl(std::size_t blockIndex, std::vector<Byte>& buffer)
{
    if (blockIndex >= this->totalBlocks) return;
    if (buffer.size() != BLOCK_SIZE) return;
    this->readBlockToPhysImpl(blockIndex, this->dmaBuffer);
    PhysMem::copyOut(this->dmaBuffer, buffer.data(), BLOCK_SIZE);
}

void BlockDriver::writeBlockImpl(std::size_t blockIndex, const std::vector<Byte>& buffer)
{
    if (blockIndex >= this->totalBlocks) return;
    if (buffer.size() != BLOCK_SIZE) return;
    PhysMem::copyIn(this->dmaBuffer, buffer.data(), BLOCK_SIZE);
    this->writeBlockFromPhysImpl(blockIndex, this->dmaBuffer);
}

void BlockDriver::readBlockToPhysImpl(std::size_t blockIndex, Addr paddr)
{
    STATS.incDiskReads();
    this->transfer(BLOCKDEV_CMD_READ, blockIndex, paddr);
}

void BlockDriver::writeBlockFromPhysImpl(std::size_t blockIndex, Addr paddr)
{
    STATS.incDiskWrites();
    this->transfer(BLOCKDEV_CMD_WRITE, blockIndex, paddr);
}

std::size_t BlockDriver::numBlocks() const
{
    return this->totalBlocks;
}
