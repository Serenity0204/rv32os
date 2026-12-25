#pragma once
#include "Thread.hpp"
#include "ThreadQueue.hpp"
#include <cstdint>

// which READY thread runs next
class SchedulingPolicy
{
public:
    virtual ~SchedulingPolicy() = default;
    // takes the thread out of the queue, nullptr when it is empty
    virtual Thread* pickNext(ThreadQueue& ready) = 0;
    // the thread is about to be queued, its state is still the old one: NEW, BLOCKED or RUNNING
    virtual void onReady(Thread*) {}
    // the running thread ran for that many ticks of mtime
    virtual void charge(Thread*, uint64_t, const ThreadQueue&) {}
    // at the end of a quantum: whether a READY thread takes over
    virtual bool shouldPreempt(const Thread*, const ThreadQueue&) { return true; }
    // the running thread is about to hand over to a thread of the queue, which is not empty
    virtual void onYield(Thread*, const ThreadQueue&) {}
};

class RoundRobinPolicy : public SchedulingPolicy
{
public:
    Thread* pickNext(ThreadQueue& ready) override { return ready.pop(); }
};

// CFS-like: the thread with the smallest vruntime, which grows slower the lower its nice value is
class FairPolicy : public SchedulingPolicy
{
public:
    Thread* pickNext(ThreadQueue& ready) override;
    void onReady(Thread* thread) override;
    void charge(Thread* thread, uint64_t ticks, const ThreadQueue& ready) override;
    bool shouldPreempt(const Thread* running, const ThreadQueue& ready) override;
    void onYield(Thread* running, const ThreadQueue& ready) override;

private:
    // never goes back: where new and woken threads start
    uint64_t minVruntime = 0;

    // nullptr when the queue is empty, the longest queued among equals
    static Thread* smallest(const ThreadQueue& ready);
};
