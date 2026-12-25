#include "SchedulingPolicy.hpp"
#include "Common.hpp"
#include "Process.hpp"
#include "Utility.hpp"

// the weights of Linux for nice -20..19, each step about 1.25
static const uint32_t NICE_WEIGHTS[NICE_MAX - NICE_MIN + 1] = {
    88761, 71755, 56483, 46273, 36291, 29154, 23254, 18705, 14949, 11916,
    9548, 7620, 6100, 4904, 3906, 3121, 2501, 1991, 1586, 1277,
    1024, 820, 655, 526, 423, 335, 272, 215, 172, 137,
    110, 87, 70, 56, 45, 36, 29, 23, 18, 15};

static const uint64_t NICE_0_WEIGHT = 1024;

// how far behind the others a woken thread may start, so that it runs soon
static const uint64_t WAKE_BONUS = SCHED_QUANTUM_INSTRUCTIONS;

Thread* FairPolicy::smallest(const ThreadQueue& ready)
{
    Thread* best = ready.front();
    for (Thread* thread = best; thread != nullptr; thread = thread->getQueueNext())
        if (thread->getVruntime() < best->getVruntime()) best = thread;
    return best;
}

Thread* FairPolicy::pickNext(ThreadQueue& ready)
{
    Thread* next = FairPolicy::smallest(ready);
    if (next != nullptr) ready.remove(next);
    return next;
}

void FairPolicy::onReady(Thread* thread)
{
    if (thread->getState() == ThreadState::NEW) thread->setVruntime(this->minVruntime);
    else if (thread->getState() == ThreadState::BLOCKED)
    {
        uint64_t floor = this->minVruntime > WAKE_BONUS ? this->minVruntime - WAKE_BONUS : 0;
        // the time it slept is not owed to it
        thread->setVruntime(klib::max(thread->getVruntime(), floor));
    }
}

void FairPolicy::charge(Thread* thread, uint64_t ticks, const ThreadQueue& ready)
{
    uint64_t weight = NICE_WEIGHTS[thread->getProcess()->getNice() - NICE_MIN];
    thread->setVruntime(thread->getVruntime() + ticks * NICE_0_WEIGHT / weight);

    uint64_t lowest = thread->getVruntime();
    Thread* waiting = FairPolicy::smallest(ready);
    if (waiting != nullptr) lowest = klib::min(lowest, waiting->getVruntime());
    this->minVruntime = klib::max(this->minVruntime, lowest);
}

bool FairPolicy::shouldPreempt(const Thread* running, const ThreadQueue& ready)
{
    return FairPolicy::smallest(ready)->getVruntime() < running->getVruntime();
}

void FairPolicy::onYield(Thread* running, const ThreadQueue& ready)
{
    // behind the next one, or it would be picked again at once
    running->setVruntime(klib::max(running->getVruntime(), FairPolicy::smallest(ready)->getVruntime() + 1));
}
