#pragma once
#include "Common.hpp"
#include "Device.hpp"

// machine timer: mtime counts retired instructions, MTIP fires once mtime >= mtimecmp
class ClintDriver : public Device
{
public:
    explicit ClintDriver(Addr base);
    ~ClintDriver() = default;

    uint64_t readTime();
    void setTimeCmp(uint64_t value);
    // timer interrupt delta ticks from now (also clears a pending one)
    void armTimer(uint64_t delta);
    // no deadline, MTIP clears
    void disarmTimer();

    DeviceType getType() const override;

private:
    Addr base;
};
