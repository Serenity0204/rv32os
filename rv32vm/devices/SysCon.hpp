#pragma once
#include "Bus.hpp"
#include "Common.hpp"
#include "Device.hpp"

// system controller: a store to offset 0 powers the machine off, the stored value is the exit code
class SysCon : public Device, public BusDevice
{
public:
    SysCon() = default;
    ~SysCon() = default;

    Word load(Addr offset, std::size_t size) override;
    void store(Addr offset, std::size_t size, Word value) override;

    inline bool isPoweredOff() const { return this->poweredOff; }
    inline Word getExitCode() const { return this->exitCode; }

    DeviceType getType() const override;

private:
    bool poweredOff = false;
    Word exitCode = 0;
};
