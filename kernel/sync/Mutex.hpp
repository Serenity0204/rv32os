#pragma once
#include "Thread.hpp"
#include "WaitQueue.hpp"

class Mutex
{
public:
    Mutex();
    ~Mutex() = default;

    // sleeps until the thread owns the lock
    void acquire(Thread* thread);
    bool release(Thread* thread);
    bool isLocked() const;

private:
    Thread* owner;
    WaitQueue waiters;
    bool locked;
};