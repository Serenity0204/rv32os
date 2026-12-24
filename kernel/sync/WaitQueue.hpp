#pragma once
#include "Common.hpp"
#include "ThreadQueue.hpp"

// threads that sleep inside the kernel until someone wakes them
class WaitQueue
{
public:
    // the current thread sleeps here, returns the value its waker passed
    Word sleep();
    void wakeOne(Word value);
    void wakeAll(Word value);
    inline Thread* front() const { return this->threads.front(); }
    inline bool empty() const { return this->threads.empty(); }

private:
    ThreadQueue threads;
};
