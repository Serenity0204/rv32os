#pragma once
#include "Common.hpp"
#include "Device.hpp"
#include "Spinlock.hpp"

class UARTDriver : public Device
{
public:
    UARTDriver(Addr base, Word interrupt);
    ~UARTDriver() = default;

    // THR never fills up on this machine, no THRE polling
    void putChar(char c);
    int getChar();
    bool readReady();
    void setRxInterrupt(bool enabled);
    // the UART's share of the external interrupt
    bool rxInterruptPending();

    // what is buffered now, up to size bytes, stops after a newline; 0 when nothing is buffered or at end of input
    size_t read(Byte* buffer, size_t size);
    size_t write(const Byte* buffer, size_t size);

    inline Word getInterrupt() const { return this->interrupt; }

    DeviceType getType() const override;

private:
    Addr base;
    Word interrupt;
    Spinlock lock{LOCK_RANK_OUTPUT};
};
