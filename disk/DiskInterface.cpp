#include "DiskInterface.hpp"

void DiskInterface::readBlock(std::size_t blockIndex, std::vector<Byte>& buffer)
{
    this->readBlockImpl(blockIndex, buffer);
}

void DiskInterface::writeBlock(std::size_t blockIndex, const std::vector<Byte>& buffer)
{
    this->writeBlockImpl(blockIndex, buffer);
}

void DiskInterface::readBlockToPhys(std::size_t blockIndex, Addr paddr)
{
    this->readBlockToPhysImpl(blockIndex, paddr);
}

void DiskInterface::writeBlockFromPhys(std::size_t blockIndex, Addr paddr)
{
    this->writeBlockFromPhysImpl(blockIndex, paddr);
}

DeviceType DiskInterface::getType() const
{
    return DeviceType::Disk;
}
