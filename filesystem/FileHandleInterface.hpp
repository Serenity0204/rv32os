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

    // read would have to wait for input (only the console can)
    virtual bool wouldBlock() { return false; }
};