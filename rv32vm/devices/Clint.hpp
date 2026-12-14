#pragma once
#include "Bus.hpp"
#include "Common.hpp"

class Machine;

// core local interruptor: mtime counts retired instructions (plus time skipped by wfi),
// MTIP is raised while mtime >= mtimecmp. mtime is read-only, mtimecmp resets to the maximum
class Clint : public BusDevice
{
public:
    explicit Clint(Machine* cpu);
    ~Clint() = default;

    Word load(Addr offset, std::size_t size) override;
    void store(Addr offset, std::size_t size, Word value) override;

    // called by the machine after every retired instruction
    inline void tick(uint64_t instret)
    {
        if (!this->timerPending && instret + this->idleTime >= this->mtimecmp) this->updateTimer();
    }

    // a deadline that can fire
    inline bool isArmed() const { return this->mtimecmp != UINT64_MAX; }

    // wfi with the timer enabled: the idle hart jumps ahead to mtimecmp
    void idleUntilDeadline(uint64_t instret);

private:
    Machine* cpu;
    uint64_t mtimecmp = UINT64_MAX;
    // instructions wfi did not execute while waiting
    uint64_t idleTime = 0;
    bool timerPending = false;

    uint64_t getTime() const;
    // recompute MTIP from mtime and mtimecmp
    void updateTimer();
};
