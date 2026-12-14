#pragma once
#include <cstddef>

// kernel drivers, one per type (the index into the device map)
enum class DeviceType
{
    Disk,
    SysCon,
    UART,
    CLINT,
    RTC,
    DebugPort,
    Count
};

const size_t NUM_DEVICE_TYPES = static_cast<size_t>(DeviceType::Count);

class Device
{
public:
    virtual ~Device() = default;
    virtual DeviceType getType() const = 0;
};
