#include "RTC.hpp"
#include "PLIC.hpp"
#include "MachineLog.hpp"
#include <chrono>
#include <poll.h>

RTC::RTC(PLIC* plic) : plic(plic)
{
}

Word RTC::now()
{
    auto now = std::chrono::steady_clock::now();
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count();
    return static_cast<Word>(ms & 0xFFFFFFFF);
}

int RTC::remainingMs() const
{
    // wrap safe: the difference is small either way
    int32_t left = static_cast<int32_t>(this->alarm - RTC::now());
    return left > 0 ? left : 0;
}

void RTC::wait(int ms) const
{
    ::poll(nullptr, 0, ms);
}

void RTC::checkAlarm()
{
    if (this->remainingMs() > 0) return;
    this->armed = false;
    this->isr = RTC_INT_ALARM;
    HWLOG("RTC", "alarm fired at %u ms", this->alarm);
    this->updateInterrupt();
}

void RTC::updateInterrupt()
{
    this->plic->setLine(IRQ_RTC, (this->ier & this->isr) != 0);
}

Word RTC::load(Addr offset, std::size_t)
{
    switch (offset)
    {
    case RTC_TIME_MS:
        return RTC::now();
    case RTC_ALARM:
        return this->alarm;
    case RTC_IER:
        return this->ier;
    case RTC_ISR:
        return this->isr;
    default:
        return 0;
    }
}

void RTC::store(Addr offset, std::size_t, Word value)
{
    switch (offset)
    {
    case RTC_ALARM:
        this->alarm = value;
        this->armed = true;
        HWLOG("RTC", "alarm set for %u ms, in %d ms", this->alarm, this->remainingMs());
        break;
    case RTC_IER:
        this->ier = value & RTC_INT_ALARM;
        this->updateInterrupt();
        break;
    case RTC_ISR:
        this->isr &= ~value;
        this->updateInterrupt();
        break;
    default:
        break;
    }
}
