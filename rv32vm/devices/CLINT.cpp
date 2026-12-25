#include "CLINT.hpp"
#include "Machine.hpp"
#include "MachineLog.hpp"

CLINT::CLINT()
{
    for (uint64_t& cmp : this->mtimecmp) cmp = UINT64_MAX;
}

void CLINT::updateTimers()
{
    this->nextDeadline = UINT64_MAX;
    for (std::size_t i = 0; i < MAX_HARTS; ++i)
    {
        bool pending = this->mtime >= this->mtimecmp[i];
        if (pending != this->timerPending[i])
        {
            this->timerPending[i] = pending;
            if (pending) HWLOG("CLINT", "hart %zu: timer interrupt pending at mtime %llu", i, static_cast<unsigned long long>(this->mtime));
            if (this->harts[i] != nullptr) this->harts[i]->setInterruptPending(MIP_MTIP, pending);
        }
        if (!pending && this->mtimecmp[i] < this->nextDeadline) this->nextDeadline = this->mtimecmp[i];
    }
    if (this->mtime >= this->alarm)
    {
        this->alarm = UINT64_MAX;
        if (this->alarmHandler) this->alarmHandler();
    }
    if (this->alarm < this->nextDeadline) this->nextDeadline = this->alarm;
}

void CLINT::setAlarm(uint64_t time)
{
    this->alarm = time;
    this->updateTimers();
}

Word CLINT::load(Addr offset, std::size_t)
{
    if (offset >= CLINT_MTIMECMP && offset < CLINT_MTIMECMP + 8 * MAX_HARTS)
    {
        uint64_t cmp = this->mtimecmp[(offset - CLINT_MTIMECMP) / 8];
        return ((offset & 4) != 0) ? static_cast<Word>(cmp >> 32) : static_cast<Word>(cmp);
    }
    switch (offset)
    {
    case CLINT_MTIME:
        return static_cast<Word>(this->mtime);
    case CLINT_MTIMEH:
        return static_cast<Word>(this->mtime >> 32);
    default:
        return 0;
    }
}

void CLINT::store(Addr offset, std::size_t, Word value)
{
    if (offset < CLINT_MTIMECMP || offset >= CLINT_MTIMECMP + 8 * MAX_HARTS) return;
    uint64_t& cmp = this->mtimecmp[(offset - CLINT_MTIMECMP) / 8];
    if ((offset & 4) != 0)
        cmp = (cmp & 0xFFFFFFFFULL) | (static_cast<uint64_t>(value) << 32);
    else
        cmp = (cmp & 0xFFFFFFFF00000000ULL) | value;
    this->updateTimers();
}
