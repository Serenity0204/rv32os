#include "Pipe.hpp"
#include "KernelHeap.hpp"
#include "Utility.hpp"

size_t Pipe::pipes = 0;

Pipe* Pipe::create()
{
    if (Pipe::pipes == MAX_PIPES) return nullptr;
    // not new: a full heap fails the call instead of the kernel
    Byte* buffer = static_cast<Byte*>(KernelHeap::allocate(PIPE_SIZE));
    if (buffer == nullptr) return nullptr;
    Pipe::pipes++;
    return new Pipe(buffer);
}

int Pipe::read(Byte* data, size_t size)
{
    while (this->count == 0)
    {
        if (!this->writerOpen || !this->readers.sleep()) return 0;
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
    while (this->readerOpen && PIPE_SIZE - this->count < size)
    {
        if (!this->writers.sleep()) return -1;
    }
    if (!this->readerOpen) return -1;
    for (size_t i = 0; i < size; ++i) this->buffer[(this->head + this->count + i) % PIPE_SIZE] = data[i];
    this->count += size;
    this->readers.wakeAll(0);
    return static_cast<int>(size);
}

void Pipe::closeReader()
{
    this->readerOpen = false;
    this->writers.wakeAll(0);
    this->destroyIfClosed();
}

void Pipe::closeWriter()
{
    this->writerOpen = false;
    this->readers.wakeAll(0);
    this->destroyIfClosed();
}

void Pipe::destroyIfClosed()
{
    // nobody sleeps in it: a sleeper holds a reference to its end
    if (this->readerOpen || this->writerOpen) return;
    KernelHeap::free(this->buffer);
    Pipe::pipes--;
    delete this;
}
