#pragma once
#include "Common.hpp"
#include "Device.hpp"

class SysConDriver : public Device
{
public:
    explicit SysConDriver(Addr base);
    ~SysConDriver() = default;

    void powerOff(Word code);
    [[noreturn]] void halt(Word code);

    DeviceType getType() const override;

private:
    Addr base;
};
