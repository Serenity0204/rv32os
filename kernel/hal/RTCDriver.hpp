#pragma once
#include "Common.hpp"
#include "Device.hpp"

class RTCDriver : public Device
{
public:
    RTCDriver(Addr base, Word interrupt);
    ~RTCDriver() = default;

    Word nowMs();
    // one shot: raises the external interrupt once nowMs() reaches time
    void setAlarm(Word time);
    void disableAlarm();
    // the RTC's share of the external interrupt
    bool alarmPending();
    void acknowledgeAlarm();

    inline Word getInterrupt() const { return this->interrupt; }

    DeviceType getType() const override;

private:
    Addr base;
    Word interrupt;
};
