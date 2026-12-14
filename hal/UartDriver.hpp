#pragma once
#include "Common.hpp"
#include "Device.hpp"

// console on the UART, polled
class UartDriver : public Device
{
public:
    explicit UartDriver(Addr base);
    ~UartDriver() = default;

    // THR never fills up on this machine, no THRE polling
    void putChar(char c);
    // next received byte, -1 at end of input (host stage: polling LSR blocks until a byte arrives)
    int getChar();

    // up to size bytes, stops after a newline; 0 at end of input
    std::size_t read(Byte* buffer, std::size_t size);
    std::size_t write(const Byte* buffer, std::size_t size);

    DeviceType getType() const override;

private:
    Addr base;
};
