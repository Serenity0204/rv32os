#include "RTCDriver.hpp"
#include "MMIO.hpp"

RTCDriver::RTCDriver(Addr base) : base(base)
{
}

Word RTCDriver::nowMs()
{
    return MMIO::read32(this->base + RTC_TIME_MS);
}

DeviceType RTCDriver::getType() const
{
    return DeviceType::RTC;
}
