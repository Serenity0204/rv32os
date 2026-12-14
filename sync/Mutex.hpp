#pragma once
#include "Queue.hpp"
#include "Thread.hpp"

class Mutex
{
public:
    Mutex();
    ~Mutex() = default;

    bool acquire(Thread* thread);
    bool release(Thread* thread);
    bool isLocked() const;

private:
    Thread* owner;
    klib::Queue<Thread*> waitQueue;
    bool locked;
};