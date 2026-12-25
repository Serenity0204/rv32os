#pragma once
#include "Common.hpp"
#include "ThreadQueue.hpp"

// threads that sleep inside the kernel until someone wakes them
class WaitQueue
{
public:
    // the current thread sleeps here, value gets what its waker passed
    // false when its process is killed (then it does not sleep at all): the caller returns early
    // before: a sleeper to queue in front of, for a queue that keeps an order
    bool sleep(Word* value = nullptr, Thread* before = nullptr);
    // a kill does not cut this one short
    void sleepUninterruptible();
    // thread must sleep here
    void wake(Thread* thread, Word value);
    void wakeOne(Word value);
    void wakeAll(Word value);
    inline Thread* front() const { return this->threads.front(); }
    inline bool empty() const { return this->threads.empty(); }

private:
    ThreadQueue threads;
};
