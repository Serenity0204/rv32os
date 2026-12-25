#pragma once
#include "Bus.hpp"
#include "Platform.hpp"
#include <functional>

class Machine;

// mtime is the shared machine time, each hart has its own mtimecmp (resets to the maximum) and MTIP
class CLINT : public BusDevice
{
public:
    CLINT();
    ~CLINT() = default;

    Word load(Addr offset, std::size_t size) override;
    void store(Addr offset, std::size_t size, Word value) override;

    inline void attachHart(std::size_t hart, Machine* cpu) { this->harts[hart] = cpu; }

    inline void advance(uint64_t delta)
    {
        this->mtime += delta;
        if (this->mtime >= this->nextDeadline) this->updateTimers();
    }

    // every hart waits: jump ahead to the deadline
    inline void advanceTo(uint64_t time)
    {
        if (time > this->mtime) this->advance(time - this->mtime);
    }

    inline uint64_t getTime() const { return this->mtime; }
    inline bool isArmed(std::size_t hart) const { return this->mtimecmp[hart] != UINT64_MAX; }
    inline uint64_t getDeadline(std::size_t hart) const { return this->mtimecmp[hart]; }

    // one more deadline for a device, checked in the same comparison as the timers
    inline void setAlarmHandler(std::function<void()> handler) { this->alarmHandler = std::move(handler); }
    void setAlarm(uint64_t time);
    // UINT64_MAX when none is set
    inline uint64_t getAlarm() const { return this->alarm; }

private:
    Machine* harts[MAX_HARTS] = {};
    uint64_t mtime = 0;
    uint64_t mtimecmp[MAX_HARTS];
    bool timerPending[MAX_HARTS] = {};
    uint64_t alarm = UINT64_MAX;
    std::function<void()> alarmHandler;
    // earliest mtimecmp of a hart whose MTIP is not pending yet, or the alarm
    uint64_t nextDeadline = UINT64_MAX;

    void updateTimers();
};
