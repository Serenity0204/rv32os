#pragma once
#include "Bus.hpp"
#include "Platform.hpp"

class Machine;

// real time clock: milliseconds of the host monotonic clock, low 32 bits, with one alarm
// reading the host clock is slow: a due alarm is only noticed by poll()
class RTC : public BusDevice
{
public:
    explicit RTC(Machine* cpu);
    ~RTC() = default;

    Word load(Addr offset, std::size_t size) override;
    void store(Addr offset, std::size_t size, Word value) override;

    // raises the line once the alarm is due
    inline void poll()
    {
        if (this->armed) this->checkAlarm();
    }
    // the alarm can still raise an interrupt
    inline bool canInterrupt() const { return this->armed && this->ier != 0; }
    // of an armed alarm, 0 when it is due
    int remainingMs() const;
    // the host sleeps
    void wait(int ms) const;

private:
    Machine* cpu;
    Word alarm = 0;
    Word ier = 0;
    Word isr = 0;
    bool armed = false;

    static Word now();
    void checkAlarm();
    void updateInterrupt();
};