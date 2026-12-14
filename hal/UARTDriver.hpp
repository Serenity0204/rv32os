#pragma once
#include "Common.hpp"
#include "Device.hpp"

// console on the UART: non-blocking reads, the RX interrupt wakes threads waiting for input
class UARTDriver : public Device
{
public:
    explicit UARTDriver(Addr base);
    ~UARTDriver() = default;

    // THR never fills up on this machine, no THRE polling
    void putChar(char c);
    // next received byte, -1 when none is buffered (not arrived yet or end of input)
    int getChar();
    // a byte is buffered or the input ended: read() returns without waiting
    bool readReady();
    // IER.ERBFI: MEIP while input is buffered or ended
    void setRxInterrupt(bool enabled);

    // what is buffered now, up to size bytes, stops after a newline; 0 when nothing is buffered or at end of input
    size_t read(Byte* buffer, size_t size);
    size_t write(const Byte* buffer, size_t size);

    DeviceType getType() const override;

private:
    Addr base;
};
