#pragma once
#include "Common.hpp"
#include "BlockDriver.hpp"
#include "FileHandleInterface.hpp"
#include "SleepLock.hpp"
#include "Vector.hpp"

class DiskFileHandle : public FileHandleInterface
{
public:
    DiskFileHandle(BlockDriver* disk, size_t startBlock, size_t sizeBytes);
    ~DiskFileHandle() = default;

    int read(klib::Vector<Byte>& buffer, size_t size) override;
    int write(const klib::Vector<Byte>& buffer, size_t size) override;
    FileHandleInterface::Type type() override { return FileHandleInterface::Type::DiskFile; }

    int seek(int offset);
    int seekTo(int offset, int whence) override; // 0=SET, 1=CUR, 2=END; clamps to [0, size]
    int tell() override;
    // start and size of the file never change: no lock
    int readAt(size_t offset, void* out, size_t size) override;
    int reset();
    bool eof();

private:
    BlockDriver* disk;
    size_t startBlockIndex;
    size_t fileSize;
    Addr cursor;
    // the cursor and the transfer
    SleepLock lock;
    // part of a block is read, changed and written back: one writer at a time, over all handles
    static SleepLock writeLock;
};