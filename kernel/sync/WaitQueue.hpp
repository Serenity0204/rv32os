#pragma once
#include "Common.hpp"
#include "Spinlock.hpp"
#include "ThreadQueue.hpp"

// threads that sleep inside the kernel until someone wakes them; the queue links are under the scheduler lock
// a sleeper holds the lock of its condition and a waker changes the condition under it: no wake-up is lost
class WaitQueue
{
public:
    // the current thread sleeps here, value gets what its waker passed; lock is released while it sleeps
    // false when its process is killed or a signal is to be delivered (then it may not sleep at all): the caller
    // returns early. after a signal the syscall runs again, so the caller leaves nothing behind that would break it
    bool sleep(Spinlock& lock, Word* value = nullptr);
    // a kill does not cut this one short
    void sleepUninterruptible(Spinlock& lock);
    // the same for a condition under the scheduler lock: called with it held, returns without it
    // before: a sleeper to queue in front of, for a queue that keeps an order
    bool sleepScheduled(Word* value = nullptr, Thread* before = nullptr);
    // thread must sleep here, the caller holds the scheduler lock
    void wake(Thread* thread, Word value);
    // these two take the scheduler lock
    void wakeOne(Word value);
    void wakeAll(Word value);
    // under the scheduler lock
    inline Thread* front() const { return this->threads.front(); }
    inline bool empty() const { return this->threads.empty(); }

private:
    ThreadQueue threads;
};
