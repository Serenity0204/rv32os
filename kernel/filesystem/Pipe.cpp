#include "Pipe.hpp"
#include "KernelHeap.hpp"
#include "Utility.hpp"

size_t Pipe::pipes = 0;
Spinlock Pipe::countLock(LOCK_RANK_LEAF);

Pipe* Pipe::create()
{
    SpinGuard guard(Pipe::countLock);
    if (Pipe::pipes == MAX_PIPES) return nullptr;
    // not new: a full heap fails the call instead of the kernel
    Byte* buffer = static_cast<Byte*>(KernelHeap::allocate(PIPE_SIZE));
    if (buffer == nullptr) return nullptr;
    Pipe::pipes++;
    return new Pipe(buffer);
}

int Pipe::read(Byte* data, size_t size)
{
    SpinGuard guard(this->lock);
    while (this->count == 0)
    {
        if (!this->writerOpen || !this->readers.sleep(this->lock)) return 0;
    }
    size_t n = klib::min(size, this->count);
    for (size_t i = 0; i < n; ++i) data[i] = this->buffer[(this->head + i) % PIPE_SIZE];
    this->head = (this->head + n) % PIPE_SIZE;
    this->count -= n;
    this->writers.wakeAll(0);
    return static_cast<int>(n);
}

int Pipe::write(const Byte* data, size_t size)
{
    SpinGuard guard(this->lock);
    while (this->readerOpen && PIPE_SIZE - this->count < size)
    {
        if (!this->writers.sleep(this->lock)) return -1;
    }
    if (!this->readerOpen) return -1;
    for (size_t i = 0; i < size; ++i) this->buffer[(this->head + this->count + i) % PIPE_SIZE] = data[i];
    this->count += size;
    this->readers.wakeAll(0);
    return static_cast<int>(size);
}

void Pipe::closeReader()
{
    this->close(this->readerOpen, this->writers);
}

void Pipe::closeWriter()
{
    this->close(this->writerOpen, this->readers);
}

void Pipe::close(bool& end, WaitQueue& others)
{
    this->lock.acquire();
    end = false;
    others.wakeAll(0);
    bool last = !this->readerOpen && !this->writerOpen;
    this->lock.release();
    // nobody sleeps in it: a sleeper holds a reference to its end
    if (!last) return;
    KernelHeap::free(this->buffer);
    {
        SpinGuard guard(Pipe::countLock);
        Pipe::pipes--;
    }
    delete this;
}
