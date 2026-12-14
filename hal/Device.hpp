#pragma once
#include <cstddef>

// kernel drivers, one per type (the index into the device map)
enum class DeviceType
{
    Disk,
    SysCon,
    Uart,
    Clint,
    Rtc,
    DebugPort,
    Count
};

const std::size_t NUM_DEVICE_TYPES = static_cast<std::size_t>(DeviceType::Count);

class Device
{
public:
    virtual ~Device() = default;
    virtual DeviceType getType() const = 0;
};
