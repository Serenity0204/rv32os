#include "RtcDriver.hpp"
#include "Mmio.hpp"

RtcDriver::RtcDriver(Addr base) : base(base)
{
}

Word RtcDriver::nowMs()
{
    return Mmio::read32(this->base + RTC_TIME_MS);
}

DeviceType RtcDriver::getType() const
{
    return DeviceType::Rtc;
}
