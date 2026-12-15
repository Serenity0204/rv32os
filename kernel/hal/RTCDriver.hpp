#pragma once
#include "Common.hpp"
#include "Device.hpp"

class RTCDriver : public Device
{
public:
    explicit RTCDriver(Addr base);
    ~RTCDriver() = default;

    Word nowMs();

    DeviceType getType() const override;

private:
    Addr base;
};
