#pragma once
#include "FileHandleInterface.hpp"
#include "SleepLock.hpp"
#include "String.hpp"

class VFSInterface
{
public:
    virtual ~VFSInterface() = default;

    bool mount();
    FileHandleInterface* open(const klib::String& filename);
    bool createFile(const klib::String& filename, size_t sizeBytes);
    bool removeFile(const klib::String& filename);

    virtual bool mountImpl() = 0;
    virtual FileHandleInterface* openImpl(const klib::String& filename) = 0;
    virtual bool createFileImpl(const klib::String& filename, size_t sizeBytes) = 0;
    virtual bool removeFileImpl(const klib::String& filename) = 0;

private:
    // the directory, the file table and extent allocation
    SleepLock lock;
};