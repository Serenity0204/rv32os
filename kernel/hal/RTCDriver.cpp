#include "RTCDriver.hpp"
#include "MMIO.hpp"

RTCDriver::RTCDriver(Addr base, Word interrupt) : base(base), interrupt(interrupt)
{
}

Word RTCDriver::nowMs()
{
    return MMIO::read32(this->base + RTC_TIME_MS);
}

void RTCDriver::setAlarm(Word time)
{
    MMIO::write32(this->base + RTC_ALARM, time);
    MMIO::write32(this->base + RTC_IER, RTC_INT_ALARM);
}

void RTCDriver::disableAlarm()
{
    MMIO::write32(this->base + RTC_IER, 0);
}

bool RTCDriver::alarmPending()
{
    return (MMIO::read32(this->base + RTC_ISR) & RTC_INT_ALARM) != 0;
}

void RTCDriver::acknowledgeAlarm()
{
    MMIO::write32(this->base + RTC_ISR, RTC_INT_ALARM);
}

DeviceType RTCDriver::getType() const
{
    return DeviceType::RTC;
}
