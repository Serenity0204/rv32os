#pragma once
#include "Common.hpp"
#include "FileHandleInterface.hpp"
#include "Vector.hpp"

class ConsoleHandle : public FileHandleInterface
{
public:
    ConsoleHandle(int fd);
    ~ConsoleHandle() = default;

    int read(klib::Vector<Byte>& buffer, size_t size) override;
    int write(const klib::Vector<Byte>& buffer, size_t size) override;
    FileHandleInterface::Type type() override { return FileHandleInterface::Type::Console; }
    bool wouldBlock() override;

private:
    int hostFD;
};