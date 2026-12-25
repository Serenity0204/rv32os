#include "Alarm.hpp"
#include "HAL.hpp"
#include "KernelAlias.hpp"
#include "Scheduler.hpp"
#include "Thread.hpp"
#include "Utility.hpp"

WaitQueue Alarm::sleepers;

void Alarm::sleep(Word ms)
{
    Word wakeTime = RTC_HAL->nowMs() + klib::min(ms, MAX_SLEEP_MS);
    Thread* self = K_PROC_MANAGER->getCurrentThread();
    self->setWakeTime(wakeTime);
    // the sleepers are under the scheduler lock
    Scheduler::lock.acquire();
    // behind those that wake at the same time
    Thread* later = Alarm::sleepers.front();
    while (later != nullptr && !Alarm::isBefore(wakeTime, later->getWakeTime())) later = later->getQueueNext();
    // the alarm is set before the thread is in the queue: nothing runs in between
    if (later == Alarm::sleepers.front()) RTC_HAL->setAlarm(wakeTime);
    // a killed or signalled thread left the queue without the alarm knowing
    if (Alarm::sleepers.sleepScheduled(nullptr, later)) return;
    SpinGuard guard(Scheduler::lock);
    Alarm::arm();
}

void Alarm::handleInterrupt()
{
    SpinGuard guard(Scheduler::lock);
    if (!RTC_HAL->alarmPending()) return;
    RTC_HAL->acknowledgeAlarm();
    Word now = RTC_HAL->nowMs();
    while (!Alarm::sleepers.empty() && !Alarm::isBefore(now, Alarm::sleepers.front()->getWakeTime())) Alarm::sleepers.wake(Alarm::sleepers.front(), 0);
    Alarm::arm();
}

bool Alarm::isBefore(Word time, Word other)
{
    // wrap safe: the clock is 32 bit and no two times are 2^31 ms apart
    return static_cast<int32_t>(time - other) < 0;
}

void Alarm::arm()
{
    if (Alarm::sleepers.empty()) RTC_HAL->disableAlarm();
    else RTC_HAL->setAlarm(Alarm::sleepers.front()->getWakeTime());
}
