#pragma once
#include "Bus.hpp"
#include "Platform.hpp"

class Machine;

// mtime counts retired instructions (plus time skipped by wfi), mtimecmp resets to the maximum
class CLINT : public BusDevice
{
public:
    explicit CLINT(Machine* cpu);
    ~CLINT() = default;

    Word load(Addr offset, std::size_t size) override;
    void store(Addr offset, std::size_t size, Word value) override;

    inline void tick(uint64_t instret)
    {
        if (!this->timerPending && instret + this->idleTime >= this->mtimecmp) this->updateTimer();
    }

    inline bool isArmed() const { return this->mtimecmp != UINT64_MAX; }

    // wfi with the timer enabled: the idle hart jumps ahead to mtimecmp
    void idleUntilDeadline(uint64_t instret);

private:
    Machine* cpu;
    uint64_t mtimecmp = UINT64_MAX;
    uint64_t idleTime = 0;
    bool timerPending = false;

    uint64_t getTime() const;
    void updateTimer();
};
