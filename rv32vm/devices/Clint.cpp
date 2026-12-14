#include "Clint.hpp"
#include "Machine.hpp"

Clint::Clint(Machine* cpu) : cpu(cpu)
{
}

uint64_t Clint::getTime() const
{
    return this->cpu->getInstret() + this->idleTime;
}

void Clint::updateTimer()
{
    this->timerPending = this->getTime() >= this->mtimecmp;
    this->cpu->setInterruptPending(MIP_MTIP, this->timerPending);
}

void Clint::idleUntilDeadline(uint64_t instret)
{
    // a timer that never fires would sleep forever, treat wfi as a nop then
    if (this->mtimecmp == UINT64_MAX) return;
    uint64_t now = instret + this->idleTime;
    if (now < this->mtimecmp) this->idleTime += this->mtimecmp - now;
    this->updateTimer();
}

Word Clint::load(Addr offset, std::size_t)
{
    switch (offset)
    {
    case CLINT_MTIMECMP:
        return static_cast<Word>(this->mtimecmp);
    case CLINT_MTIMECMPH:
        return static_cast<Word>(this->mtimecmp >> 32);
    case CLINT_MTIME:
        return static_cast<Word>(this->getTime());
    case CLINT_MTIMEH:
        return static_cast<Word>(this->getTime() >> 32);
    default:
        return 0;
    }
}

void Clint::store(Addr offset, std::size_t, Word value)
{
    switch (offset)
    {
    case CLINT_MTIMECMP:
        this->mtimecmp = (this->mtimecmp & 0xFFFFFFFF00000000ULL) | value;
        break;
    case CLINT_MTIMECMPH:
        this->mtimecmp = (this->mtimecmp & 0xFFFFFFFFULL) | (static_cast<uint64_t>(value) << 32);
        break;
    default:
        // mtime is read-only here
        return;
    }
    this->updateTimer();
}
