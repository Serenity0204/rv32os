#pragma once
#include "Common.hpp"
#include "Device.hpp"

class RTCDriver : public Device
{
public:
    explicit RTCDriver(Addr base);
    ~RTCDriver() = default;

    Word nowMs();
    // one shot: raises the external interrupt once nowMs() reaches time
    void setAlarm(Word time);
    void disableAlarm();
    // the RTC's share of the external interrupt
    bool alarmPending();
    void acknowledgeAlarm();

    DeviceType getType() const override;

private:
    Addr base;
};
