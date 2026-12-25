#pragma once
#include "Common.hpp"

// lock order, a hart takes locks upwards only: 0 big kernel, 1 process table, 2 address space,
// 3 file handle / directory / block write, 4 scheduler, 5 leaves, 6 log, 7 kernel heap (2 and 3 are SleepLocks)
constexpr Word LOCK_RANK_KERNEL = 0;
constexpr Word LOCK_RANK_LEAF = 5;
constexpr Word LOCK_RANK_LOG = 6;
constexpr Word LOCK_RANK_HEAP = 7;

// ticket lock: harts get it in the order they asked, zero initialised static needs no constructor call
class Spinlock
{
public:
    constexpr explicit Spinlock(Word rank) : next(0), serving(0), rank(rank) {}

    void acquire();
    void release();

private:
    // the ticket the next hart takes, and the one that holds the lock now
    Word next;
    Word serving;
    Word rank;
};

// holds the lock for the rest of the scope
class SpinGuard
{
public:
    explicit SpinGuard(Spinlock& lock) : lock(lock) { this->lock.acquire(); }
    ~SpinGuard() { this->lock.release(); }
    SpinGuard(const SpinGuard&) = delete;
    SpinGuard& operator=(const SpinGuard&) = delete;

private:
    Spinlock& lock;
};

// with LOCK_CHECK: panics if this hart holds a spinlock other than the big kernel lock
#ifdef LOCK_CHECK
void checkNoSpinlockHeld(const char* reason);
#else
inline void checkNoSpinlockHeld(const char*) {}
#endif
