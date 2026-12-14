#pragma once
#include "Common.hpp"
#include "Device.hpp"
#include "String.hpp"

// kernel diagnostics (logs, stats, panics) on the debug port channels
class DebugPortDriver : public Device
{
public:
    explicit DebugPortDriver(Addr base);
    ~DebugPortDriver() = default;

    void write(Word channel, const char* text, size_t length);
    inline void write(Word channel, const klib::String& text) { this->write(channel, text.c_str(), text.size()); }

    DeviceType getType() const override;

private:
    Addr base;
};
