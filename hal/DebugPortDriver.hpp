#pragma once
#include "Common.hpp"
#include "Device.hpp"
#include <string>

// kernel diagnostics (logs, stats, panics) on the debug port channels
class DebugPortDriver : public Device
{
public:
    explicit DebugPortDriver(Addr base);
    ~DebugPortDriver() = default;

    void write(Word channel, const std::string& text);

    DeviceType getType() const override;

private:
    Addr base;
};
