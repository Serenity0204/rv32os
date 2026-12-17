#pragma once
#include "Common.hpp"
#include "Device.hpp"

class KeyboardDriver : public Device
{
public:
    explicit KeyboardDriver(Addr base);
    ~KeyboardDriver() = default;

    // next event (bit 8 pressed, low byte key code), -1 when the FIFO is empty
    int poll();

    DeviceType getType() const override;

private:
    Addr base;
};
