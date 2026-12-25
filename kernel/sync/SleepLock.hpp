#pragma once
#include "Spinlock.hpp"
#include "WaitQueue.hpp"

class Thread;

// a lock that is kept across disk I/O: waiters sleep, a kill does not wake them
// at boot there is no current thread, and then it is never contended
class SleepLock
{
public:
    void acquire();
    bool tryAcquire();
    void release();
    bool heldByCurrent() const;

private:
    // guards the fields below
    Spinlock inner{LOCK_RANK_LEAF};
    bool held = false;
    Thread* owner = nullptr;
    WaitQueue waiters;

    bool takeIfFree();
};

// holds the lock for the rest of the scope
class SleepGuard
{
public:
    explicit SleepGuard(SleepLock& lock) : lock(lock) { this->lock.acquire(); }
    ~SleepGuard() { this->lock.release(); }
    SleepGuard(const SleepGuard&) = delete;
    SleepGuard& operator=(const SleepGuard&) = delete;

private:
    SleepLock& lock;
};
