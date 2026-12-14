#pragma once

enum class DeviceType
{
    CPU,
    Memory,
    Disk,
    SysCon,
};

class Device
{
public:
    virtual ~Device() = default;
    virtual DeviceType getType() const = 0;
};
