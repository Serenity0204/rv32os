#include "Cluster.hpp"
#include "CLINT.hpp"
#include "PLIC.hpp"
#include "RTC.hpp"
#include "UART.hpp"
#include <algorithm>

Cluster::Cluster(std::size_t numHarts)
{
    numHarts = std::min(std::max<std::size_t>(numHarts, 1), MAX_HARTS);
    for (std::size_t i = 0; i < numHarts; ++i) this->harts.push_back(std::make_unique<Machine>(i, *this));
}

void Cluster::step()
{
    if (this->harts.size() == 1)
    {
        Machine& hart = *this->harts[0];
        if (!hart.isWaiting() || hart.pendingInterrupts() != 0)
        {
            hart.wake();
            hart.step();
        }
        if (this->clint != nullptr) this->clint->advance(1);
        if (hart.isWaiting()) this->idle();
        return;
    }

    if (this->shuffleState != 0)
    {
        this->shuffledStep();
        return;
    }

    bool allWaiting = true;
    for (std::unique_ptr<Machine>& hart : this->harts)
    {
        if (hart->isWaiting())
        {
            if (hart->pendingInterrupts() == 0) continue;
            hart->wake();
        }
        hart->step();
        if (!hart->isWaiting()) allWaiting = false;
    }

    if (this->clint != nullptr) this->clint->advance(1);
    if (allWaiting) this->idle();
}

uint32_t Cluster::nextRandom()
{
    this->shuffleState ^= this->shuffleState << 13;
    this->shuffleState ^= this->shuffleState >> 17;
    this->shuffleState ^= this->shuffleState << 5;
    return this->shuffleState;
}

__attribute__((noinline)) void Cluster::shuffledStep()
{
    std::array<std::size_t, MAX_HARTS> order{};
    for (std::size_t i = 0; i < this->harts.size(); ++i)
    {
        std::size_t other = this->nextRandom() % (i + 1);
        order[i] = order[other];
        order[other] = i;
    }

    bool allWaiting = true;
    for (std::size_t i = 0; i < this->harts.size(); ++i)
    {
        std::size_t id = order[i];
        Machine& hart = *this->harts[id];
        if (hart.isWaiting() && hart.pendingInterrupts() == 0) continue;

        if (this->stalls[id] == 0 && this->nextRandom() % 64 == 0)
        {
            // mostly a few rounds, sometimes long enough for a whole trap handler, rarely far longer
            uint32_t kind = this->nextRandom() % 512;
            if (kind == 0) this->stalls[id] = 2000 + this->nextRandom() % 8000;
            else if (kind < 52) this->stalls[id] = 16 + this->nextRandom() % 500;
            else this->stalls[id] = 1 + this->nextRandom() % 8;
        }
        if (this->stalls[id] > 0)
        {
            this->stalls[id]--;
            // it still has work: the cluster must not idle
            if (!hart.isWaiting()) allWaiting = false;
            continue;
        }

        hart.wake();
        hart.step();
        if (!hart.isWaiting()) allWaiting = false;
    }

    if (this->clint != nullptr) this->clint->advance(1);
    if (allWaiting) this->idle();
}

void Cluster::idle()
{
    bool pending = false;
    bool inputWake = false;
    bool alarmWake = false;
    // a running disk transfer is a deadline like an armed timer
    uint64_t deadline = (this->clint != nullptr) ? this->clint->getAlarm() : UINT64_MAX;
    bool timeWake = deadline != UINT64_MAX;
    for (std::size_t i = 0; i < this->harts.size(); ++i)
    {
        Machine& hart = *this->harts[i];
        if (hart.pendingInterrupts() != 0) pending = true;
        if (this->clint != nullptr && (hart.getInterruptEnable() & MIP_MTIP) && this->clint->isArmed(i))
        {
            timeWake = true;
            deadline = std::min(deadline, this->clint->getDeadline(i));
        }
        // a device wakes only a hart the PLIC would deliver it to
        if (this->plic == nullptr || !(hart.getInterruptEnable() & MIP_MEIP)) continue;
        if (this->uart != nullptr && this->uart->canInterrupt() && this->plic->canDeliver(IRQ_UART, i)) inputWake = true;
        if (this->rtc != nullptr && this->rtc->canInterrupt() && this->plic->canDeliver(IRQ_RTC, i)) alarmWake = true;
    }
    if (pending) return;

    if (alarmWake) this->rtc->poll();
    if (inputWake) this->uart->readHostInput(0);
    if (inputWake || alarmWake)
    {
        for (std::unique_ptr<Machine>& hart : this->harts)
        {
            if (hart->pendingInterrupts() != 0) return;
        }
    }
    // the idle harts jump ahead to the earliest mtimecmp or disk completion, never blocking on the host before it
    if (timeWake) this->clint->advanceTo(deadline);
    else if (alarmWake) this->sleepUntilAlarm(inputWake);
    // only the UART can wake a hart: block on host stdin (MEIP pending on return)
    else if (inputWake) this->uart->readHostInput(-1);
    // nothing enabled can ever fire: wfi is a nop
    else
    {
        for (std::unique_ptr<Machine>& hart : this->harts) hart->wake();
    }
}

void Cluster::sleepUntilAlarm(bool inputWake)
{
    int ms = this->rtc->remainingMs();
    if (this->sleepHook) ms = std::min(ms, this->sleepLimit);
    if (inputWake) this->uart->readHostInput(ms);
    else
    {
        // readHostInput does the same before it waits
        if (this->uart != nullptr) this->uart->flush();
        this->rtc->wait(ms);
    }
    this->rtc->poll();
    if (this->sleepHook) this->sleepHook();
}

void Cluster::dropReservations(Addr word)
{
    bool live = false;
    for (std::unique_ptr<Machine>& hart : this->harts)
    {
        hart->clearReservation(word);
        live |= hart->hasReservation();
    }
    this->reservationsLive = live;
}

void Cluster::flushTLBs(bool hasAddr, Addr vaddr, bool hasASID, Word asid)
{
    for (std::unique_ptr<Machine>& hart : this->harts) hart->flushTLB(hasAddr, vaddr, hasASID, asid);
}

uint64_t Cluster::getInstret() const
{
    uint64_t total = 0;
    for (const std::unique_ptr<Machine>& hart : this->harts) total += hart->getInstret();
    return total;
}

uint64_t Cluster::getMachineInstret() const
{
    uint64_t total = 0;
    for (const std::unique_ptr<Machine>& hart : this->harts) total += hart->getMachineInstret();
    return total;
}

uint64_t Cluster::getPageWalks() const
{
    uint64_t total = 0;
    for (const std::unique_ptr<Machine>& hart : this->harts) total += hart->getPageWalks();
    return total;
}
