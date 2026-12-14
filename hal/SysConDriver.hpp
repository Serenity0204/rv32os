#pragma once
#include "Common.hpp"
#include "Device.hpp"

// power control
class SysConDriver : public Device
{
public:
    explicit SysConDriver(Addr base);
    ~SysConDriver() = default;

    // the machine stops with exit code (host build: the simulator stops once the kernel returns)
    void powerOff(Word code);
    // power off and never return, for panics deep inside the kernel
    [[noreturn]] void halt(Word code);

    DeviceType getType() const override;

private:
    Addr base;
};
