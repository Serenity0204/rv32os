#pragma once
#include "Context.hpp"
#include "SchedulingPolicy.hpp"
#include "Spinlock.hpp"
#include "ThreadQueue.hpp"

class Thread;

class Scheduler
{
public:
    Scheduler();
    ~Scheduler() = default;
    // ready queue, thread states, wait queue links, idle harts and current threads
    // held across switchContext: whoever a switch returns to releases it
    static Spinlock lock;
    // the loop of one hart, on its boot stack: switches into READY threads, idles when there is none
    [[noreturn]] void run();
    // queues the thread and wakes idle harts, the lock held
    void makeReady(Thread* thread);
    // the quantum ended: the policy says whether a READY thread takes over
    void preempt();
    // the current thread lets a READY thread run, if there is one
    void yield();
    // the current thread goes back to run(), the lock held before and after; returns when it is picked again, never once it is TERMINATED
    void switchOut();
    inline bool hasReady() const { return !this->ready.empty(); }

private:
    ThreadQueue ready;
    Context hartContexts[MAX_HARTS];
    SchedulingPolicy* policy;
    // mtime up to which the thread on the hart has been charged
    uint64_t chargedUntil[MAX_HARTS] = {};

    void switchInto(Thread* thread);
    // the time since the last charge of this hart goes to the thread, the lock held
    void charge(Thread* thread);
};
