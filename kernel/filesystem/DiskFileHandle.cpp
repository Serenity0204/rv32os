#include "DiskFileHandle.hpp"
#include "Mem.hpp"
#include "Utility.hpp"

SleepLock DiskFileHandle::writeLock;

DiskFileHandle::DiskFileHandle(BlockDriver* disk, size_t start, size_t size)
    : disk(disk), startBlockIndex(start), fileSize(size), cursor(0)
{
}

int DiskFileHandle::read(klib::Vector<Byte>& buffer, size_t size)
{
    SleepGuard guard(this->lock);
    if (this->eof()) return 0;

    // truncate
    buffer.resize(klib::min(size, static_cast<size_t>(this->fileSize - this->cursor)));
    int bytesRead = this->readAt(this->cursor, buffer.data(), buffer.size());
    this->cursor += bytesRead;
    return bytesRead;
}

int DiskFileHandle::readAt(size_t offset, void* out, size_t size)
{
    if (offset >= this->fileSize) return 0;
    size_t toRead = klib::min(size, this->fileSize - offset);

    size_t bytesRead = 0;
    klib::Vector<Byte> temp(BLOCK_SIZE);
    while (bytesRead < toRead)
    {
        size_t position = offset + bytesRead;
        Addr absoluteBlock = this->startBlockIndex + position / BLOCK_SIZE;
        size_t offsetInBlock = position % BLOCK_SIZE;

        this->disk->readBlock(absoluteBlock, temp);

        size_t chunk = klib::min(static_cast<size_t>(BLOCK_SIZE - offsetInBlock), toRead - bytesRead);
        klib::memCopy(static_cast<Byte*>(out) + bytesRead, temp.data() + offsetInBlock, chunk);
        bytesRead += chunk;
    }
    return bytesRead;
}

int DiskFileHandle::write(const klib::Vector<Byte>& buffer, size_t size)
{
    SleepGuard guard(this->lock);
    if (this->eof()) return 0;
    size_t toWrite = size;

    // truncate
    if (this->cursor + toWrite > this->fileSize) toWrite = this->fileSize - this->cursor;
    size_t bytesWritten = 0;
    klib::Vector<Byte> temp(BLOCK_SIZE);
    while (bytesWritten < toWrite)
    {
        Addr relativeBlock = this->cursor / BLOCK_SIZE;
        Addr absoluteBlock = this->startBlockIndex + relativeBlock;
        Addr offsetInBlock = this->cursor % BLOCK_SIZE;

        // read the block, overwrite the portion, then write back
        SleepGuard blockGuard(DiskFileHandle::writeLock);
        this->disk->readBlock(absoluteBlock, temp);
        size_t bytesLeftInBlock = BLOCK_SIZE - offsetInBlock;
        size_t remainingNeeded = toWrite - bytesWritten;
        size_t chunk = klib::min(bytesLeftInBlock, remainingNeeded);

        klib::memCopy(temp.data() + offsetInBlock, buffer.data() + bytesWritten, chunk);
        this->disk->writeBlock(absoluteBlock, temp);
        this->cursor += chunk;
        bytesWritten += chunk;
    }
    return bytesWritten;
}

int DiskFileHandle::seek(int offset)
{
    return this->seekTo(offset, 1);
}

int DiskFileHandle::seekTo(int offset, int whence)
{
    SleepGuard guard(this->lock);
    long base;
    if (whence == 0) base = 0;
    else if (whence == 2) base = static_cast<long>(this->fileSize);
    else base = static_cast<long>(this->cursor);

    long pos = base + static_cast<long>(offset);
    if (pos < 0) pos = 0;
    if (pos > static_cast<long>(this->fileSize)) pos = static_cast<long>(this->fileSize);
    this->cursor = static_cast<Addr>(pos);
    return static_cast<int>(this->cursor);
}

int DiskFileHandle::tell()
{
    SleepGuard guard(this->lock);
    return static_cast<int>(this->cursor);
}

int DiskFileHandle::reset()
{
    this->cursor = 0;
    return this->cursor;
}

bool DiskFileHandle::eof()
{
    if (this->cursor >= this->fileSize) return true;
    return false;
}