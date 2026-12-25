#pragma once
#include "Common.hpp"
#include "Vector.hpp"
#include <cstddef>

class FileHandleInterface
{
public:
    enum class Type
    {
        Console = 0,
        DiskFile = 1,
        Pipe = 2,
    };

public:
    virtual ~FileHandleInterface() = default;

    // Returns number of bytes read/written
    virtual int read(klib::Vector<Byte>& buffer, size_t size) = 0;
    virtual int write(const klib::Vector<Byte>& buffer, size_t size) = 0;
    virtual void close() {}
    virtual FileHandleInterface::Type type() = 0;

    // Positioning: whence 0=SET, 1=CUR, 2=END. Returns new position or -1.
    // Default: not seekable (e.g. console).
    virtual int seekTo(int, int) { return -1; }
    virtual int tell() { return -1; }

    virtual bool wouldBlock() { return false; }

    // one reference for the fd (or whoever made the handle), one for each syscall that uses it
    inline void retain() { this->refs++; }
    // the last one closes and deletes the handle
    void release()
    {
        if (--this->refs != 0) return;
        this->close();
        delete this;
    }

private:
    int refs = 1;
};

// keeps a handle, if any, alive for the rest of the scope, another thread may close its fd meanwhile
class FileRef
{
public:
    explicit FileRef(FileHandleInterface* handle) : handle(handle)
    {
        if (this->handle != nullptr) this->handle->retain();
    }
    ~FileRef()
    {
        if (this->handle != nullptr) this->handle->release();
    }
    FileRef(const FileRef&) = delete;
    FileRef& operator=(const FileRef&) = delete;

private:
    FileHandleInterface* handle;
};