#pragma once
#include "Common.hpp"
#include "WaitQueue.hpp"

// threads in sleep_ms, ordered by wake time: the RTC alarm is set to the first
class Alarm
{
public:
    Alarm() = delete;

    // the current thread sleeps for ms of real time, a kill or a signal cuts it short
    static void sleep(Word ms);
    // the external interrupt: wakes the sleepers that are due
    static void handleInterrupt();
    // under the scheduler lock
    static inline bool hasSleepers() { return !Alarm::sleepers.empty(); }

private:
    static WaitQueue sleepers;

    static bool isBefore(Word time, Word other);
    static void arm();
};