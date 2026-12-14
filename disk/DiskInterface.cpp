#include "DiskInterface.hpp"

void DiskInterface::readBlock(size_t blockIndex, klib::Vector<Byte>& buffer)
{
    this->readBlockImpl(blockIndex, buffer);
}

void DiskInterface::writeBlock(size_t blockIndex, const klib::Vector<Byte>& buffer)
{
    this->writeBlockImpl(blockIndex, buffer);
}

void DiskInterface::readBlockToPhys(size_t blockIndex, Addr paddr)
{
    this->readBlockToPhysImpl(blockIndex, paddr);
}

void DiskInterface::writeBlockFromPhys(size_t blockIndex, Addr paddr)
{
    this->writeBlockFromPhysImpl(blockIndex, paddr);
}

DeviceType DiskInterface::getType() const
{
    return DeviceType::Disk;
}
