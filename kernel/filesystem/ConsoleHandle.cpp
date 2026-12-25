#include "ConsoleHandle.hpp"
#include "HAL.hpp"
#include "Kernel.hpp"

ConsoleHandle::ConsoleHandle(int fd) : hostFD(fd) {}

int ConsoleHandle::read(klib::Vector<Byte>& buffer, size_t size)
{
    if (this->hostFD == FileDescriptor::STDIN)
    {
        if (buffer.size() < size) buffer.resize(size);
        return Kernel::readConsole(buffer.data(), size);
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