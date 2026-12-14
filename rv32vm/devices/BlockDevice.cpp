#include "BlockDevice.hpp"

BlockDevice::BlockDevice(Bus* bus, std::vector<Byte> image) : bus(bus), data(std::move(image))
{
    // whole blocks only
    this->numBlocks = static_cast<Word>(this->data.size() / BLOCK_SIZE);
}

Word BlockDevice::load(Addr offset, std::size_t)
{
    switch (offset)
    {
    case BLOCKDEV_BLOCK:
        return this->block;
    case BLOCKDEV_PADDR:
        return this->paddr;
    case BLOCKDEV_STATUS:
        return this->status;
    case BLOCKDEV_NUM_BLOCKS:
        return this->numBlocks;
    default:
        return 0;
    }
}

void BlockDevice::store(Addr offset, std::size_t, Word value)
{
    switch (offset)
    {
    case BLOCKDEV_BLOCK:
        this->block = value;
        break;
    case BLOCKDEV_PADDR:
        this->paddr = value;
        break;
    case BLOCKDEV_CMD:
        this->status = this->runCommand(value) ? BLOCKDEV_STATUS_OK : BLOCKDEV_STATUS_ERROR;
        break;
    default:
        break;
    }
}

bool BlockDevice::runCommand(Word cmd)
{
    if (this->block >= this->numBlocks || (this->paddr & 3)) return false;
    Byte* disk = this->data.data() + static_cast<std::size_t>(this->block) * BLOCK_SIZE;

    // word sized DMA, a target outside RAM fails the command (part of the block may be moved)
    for (Addr i = 0; i < BLOCK_SIZE; i += 4)
    {
        if (cmd == BLOCKDEV_CMD_READ)
        {
            Word value = disk[i] | (disk[i + 1] << 8) | (disk[i + 2] << 16) | (static_cast<Word>(disk[i + 3]) << 24);
            if (!this->bus->store(this->paddr + i, 4, value)) return false;
        }
        else if (cmd == BLOCKDEV_CMD_WRITE)
        {
            Word value = 0;
            if (!this->bus->load(this->paddr + i, 4, value)) return false;
            disk[i] = static_cast<Byte>(value);
            disk[i + 1] = static_cast<Byte>(value >> 8);
            disk[i + 2] = static_cast<Byte>(value >> 16);
            disk[i + 3] = static_cast<Byte>(value >> 24);
        }
        else
        {
            return false;
        }
    }
    return true;
}
