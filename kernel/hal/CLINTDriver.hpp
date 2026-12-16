#pragma once
#include "Common.hpp"
#include "Device.hpp"

// machine timer: mtime counts retired instructions, MTIP fires once mtime >= mtimecmp
class CLINTDriver : public Device
{
public:
    explicit CLINTDriver(Addr base);
    ~CLINTDriver() = default;

    uint64_t readTime();
    void setTimeCmp(uint64_t value);
    void armTimer(uint64_t delta);
    void disarmTimer();
    // parked hart: mtimecmp = 0 makes its timer pending at once
    void wakeHart(Word hart);

    DeviceType getType() const override;

private:
    Addr base;
};
