#pragma once
#include "Common.hpp"

// lock order, a hart takes spinlocks upwards only: process table, futex, leaves, scheduler, output (log, UART), kernel heap, buddy allocator
// the SleepLocks (address space, then file handle / directory / block write) are taken with no spinlock held
constexpr Word LOCK_RANK_PROCESS = 1;
constexpr Word LOCK_RANK_FUTEX = 2;
constexpr Word LOCK_RANK_LEAF = 3;
constexpr Word LOCK_RANK_SCHEDULER = 4;
constexpr Word LOCK_RANK_OUTPUT = 5;
constexpr Word LOCK_RANK_HEAP = 6;
constexpr Word LOCK_RANK_BUDDY = 7;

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

// with LOCK_CHECK: panics if this hart holds a spinlock whose rank bit is not in allowed
#ifdef LOCK_CHECK
void checkSpinlocksHeld(Word allowed, const char* reason);
#else
inline void checkSpinlocksHeld(Word, const char*) {}
#endif
