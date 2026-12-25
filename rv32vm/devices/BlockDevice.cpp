#include "BlockDevice.hpp"
#include "CLINT.hpp"
#include "PLIC.hpp"
#include "MachineLog.hpp"

BlockDevice::BlockDevice(Bus* bus, PLIC* plic, CLINT* clock, std::vector<Byte> image) : bus(bus), plic(plic), clock(clock), data(std::move(image))
{
    this->numBlocks = static_cast<Word>(this->data.size() / BLOCK_SIZE);
    this->clock->setAlarmHandler([this]() { this->complete(); });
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
    case BLOCKDEV_IER:
        return this->ier;
    case BLOCKDEV_ISR:
        return this->isr;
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
        if (this->status == BLOCKDEV_STATUS_BUSY) break;
        this->runningCmd = value;
        this->runningBlock = this->block;
        this->runningPaddr = this->paddr;
        this->status = BLOCKDEV_STATUS_BUSY;
        this->isr = 0;
        this->updateInterrupt();
        HWLOG("DISK", "%s block %u, %u bytes at 0x%08x", value == BLOCKDEV_CMD_READ ? "read" : value == BLOCKDEV_CMD_WRITE ? "write" : "unknown command on",
              this->runningBlock, static_cast<unsigned>(BLOCK_SIZE), this->runningPaddr);
        this->clock->setAlarm(this->clock->getTime() + BLOCKDEV_LATENCY);
        break;
    case BLOCKDEV_IER:
        this->ier = value & BLOCKDEV_INT_DONE;
        this->updateInterrupt();
        break;
    case BLOCKDEV_ISR:
        this->isr &= ~value;
        this->updateInterrupt();
        break;
    default:
        break;
    }
}

void BlockDevice::complete()
{
    this->status = this->runCommand() ? BLOCKDEV_STATUS_OK : BLOCKDEV_STATUS_ERROR;
    this->isr = BLOCKDEV_INT_DONE;
    HWLOG("DISK", "block %u %s", this->runningBlock, this->status == BLOCKDEV_STATUS_OK ? "done" : "failed");
    this->updateInterrupt();
}

void BlockDevice::updateInterrupt()
{
    this->plic->setLine(IRQ_DISK, (this->ier & this->isr) != 0);
}

bool BlockDevice::runCommand()
{
    Word cmd = this->runningCmd;
    if (this->runningBlock >= this->numBlocks || (this->runningPaddr & 3)) return false;
    Byte* disk = this->data.data() + static_cast<std::size_t>(this->runningBlock) * BLOCK_SIZE;

    // word sized DMA, a target outside RAM fails the command (part of the block may be moved)
    for (Addr i = 0; i < BLOCK_SIZE; i += 4)
    {
        if (cmd == BLOCKDEV_CMD_READ)
        {
            Word value = disk[i] | (disk[i + 1] << 8) | (disk[i + 2] << 16) | (static_cast<Word>(disk[i + 3]) << 24);
            if (!this->bus->store(this->runningPaddr + i, 4, value)) return false;
        }
        else if (cmd == BLOCKDEV_CMD_WRITE)
        {
            Word value = 0;
            if (!this->bus->load(this->runningPaddr + i, 4, value)) return false;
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
