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
    // reads at a position, without using or moving the cursor. Returns number of bytes read or -1.
    virtual int readAt(size_t, void*, size_t) { return -1; }

    // one reference for the fd (or whoever made the handle), one for each syscall that uses it
    inline void retain() { __atomic_add_fetch(&this->refs, 1, __ATOMIC_RELAXED); }
    // the last one closes and deletes the handle: it may sleep, so with no spinlock held
    void release()
    {
        if (__atomic_sub_fetch(&this->refs, 1, __ATOMIC_ACQ_REL) != 0) return;
        this->close();
        delete this;
    }

private:
    int refs = 1;
};

// gives back a reference, if any, at the end of the scope: the handle outlives a close of its fd by another thread
class FileRef
{
public:
    explicit FileRef(FileHandleInterface* handle) : handle(handle) {}
    ~FileRef()
    {
        if (this->handle != nullptr) this->handle->release();
    }
    FileRef(const FileRef&) = delete;
    FileRef& operator=(const FileRef&) = delete;

    inline FileHandleInterface* get() const { return this->handle; }

private:
    FileHandleInterface* handle;
};
