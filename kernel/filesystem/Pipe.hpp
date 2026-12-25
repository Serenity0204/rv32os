#pragma once
#include "Common.hpp"
#include "FileHandleInterface.hpp"
#include "Vector.hpp"
#include "WaitQueue.hpp"

// a ring buffer between a read end and a write end, gone when both are closed
class Pipe
{
public:
    // nullptr when there are MAX_PIPES already or no memory
    static Pipe* create();

    // sleeps while the pipe is empty and can be written: what is there, 0 at the end, on a kill or a signal
    int read(Byte* data, size_t size);
    // sleeps until all of size (at most PIPE_SIZE) fits, so it is never interleaved: size, -1 without a reader, on a kill or a signal
    int write(const Byte* data, size_t size);
    void closeReader();
    void closeWriter();

private:
    explicit Pipe(Byte* buffer) : buffer(buffer) {}
    // the last end to close destroys the pipe
    void close(bool& end, WaitQueue& others);

    static size_t pipes;
    static Spinlock countLock;
    // guards the ring and the ends
    Spinlock lock{LOCK_RANK_LEAF};
    Byte* buffer;
    // the oldest byte, and how many there are
    size_t head = 0;
    size_t count = 0;
    bool readerOpen = true;
    bool writerOpen = true;
    WaitQueue readers;
    WaitQueue writers;
};

// an end is open as long as its handle: fds and syscalls that use it hold references
class PipeReadHandle : public FileHandleInterface
{
public:
    explicit PipeReadHandle(Pipe* pipe) : pipe(pipe) {}

    int read(klib::Vector<Byte>& data, size_t size) override { return this->pipe->read(data.data(), size); }
    int write(const klib::Vector<Byte>&, size_t) override { return -1; }
    void close() override { this->pipe->closeReader(); }
    FileHandleInterface::Type type() override { return FileHandleInterface::Type::Pipe; }

private:
    Pipe* pipe;
};

class PipeWriteHandle : public FileHandleInterface
{
public:
    explicit PipeWriteHandle(Pipe* pipe) : pipe(pipe) {}

    int read(klib::Vector<Byte>&, size_t) override { return -1; }
    int write(const klib::Vector<Byte>& data, size_t size) override { return this->pipe->write(data.data(), size); }
    void close() override { this->pipe->closeWriter(); }
    FileHandleInterface::Type type() override { return FileHandleInterface::Type::Pipe; }

private:
    Pipe* pipe;
};
