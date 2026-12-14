#pragma once
#include "Common.hpp"
#include "DiskInterface.hpp"
#include "FileHandleInterface.hpp"
#include <vector>

class DiskFileHandle : public FileHandleInterface
{
public:
    DiskFileHandle(DiskInterface* disk, std::size_t startBlock, std::size_t sizeBytes);
    ~DiskFileHandle() = default;

    int read(std::vector<Byte>& buffer, std::size_t size) override;
    int write(const std::vector<Byte>& buffer, std::size_t size) override;
    FileHandleInterface::Type type() override { return FileHandleInterface::Type::DiskFile; }

    int seek(int offset);
    int seekTo(int offset, int whence) override; // 0=SET, 1=CUR, 2=END; clamps to [0, size]
    int tell() override;
    int reset();
    bool eof();

private:
    DiskInterface* disk;
    std::size_t startBlockIndex;
    std::size_t fileSize;
    Addr cursor;
};