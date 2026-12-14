#include "ConsoleHandle.hpp"
#include "HAL.hpp"

ConsoleHandle::ConsoleHandle(int fd) : hostFD(fd) {}

int ConsoleHandle::read(klib::Vector<Byte>& buffer, size_t size)
{
    if (this->hostFD == FileDescriptor::STDIN)
    {
        // the console is the UART: what is buffered, a line at a time (the read syscall blocks the thread while nothing is)
        if (buffer.size() < size) buffer.resize(size);
        return static_cast<int>(UART_HAL->read(buffer.data(), size));
    }
    return -1;
}

bool ConsoleHandle::wouldBlock()
{
    return this->hostFD == FileDescriptor::STDIN && !UART_HAL->readReady();
}

int ConsoleHandle::write(const klib::Vector<Byte>& buffer, size_t size)
{
    if (this->hostFD == FileDescriptor::STDOUT || this->hostFD == FileDescriptor::STDERR)
    {
        return static_cast<int>(UART_HAL->write(buffer.data(), size));
    }
    return -1;
}