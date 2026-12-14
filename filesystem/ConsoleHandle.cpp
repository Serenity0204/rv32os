#include "ConsoleHandle.hpp"
#include "HAL.hpp"

ConsoleHandle::ConsoleHandle(int fd) : hostFD(fd) {}

int ConsoleHandle::read(klib::Vector<Byte>& buffer, size_t size)
{
    if (this->hostFD == FileDescriptor::STDIN)
    {
        // the console is the UART, a line at a time (polled for now: an empty input blocks the whole machine)
        if (buffer.size() < size) buffer.resize(size);
        return static_cast<int>(UART_HAL->read(buffer.data(), size));
    }
    return -1;
}

int ConsoleHandle::write(const klib::Vector<Byte>& buffer, size_t size)
{
    if (this->hostFD == FileDescriptor::STDOUT || this->hostFD == FileDescriptor::STDERR)
    {
        return static_cast<int>(UART_HAL->write(buffer.data(), size));
    }
    return -1;
}