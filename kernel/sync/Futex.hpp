#pragma once
#include "Common.hpp"
#include "WaitQueue.hpp"

class Process;

// what a user word is known by: a wake only takes threads that sleep on an equal key
struct FutexKey
{
    int space;
    Addr addr;
};

// threads sleeping on user words, hashed into a few wait queues
class Futex
{
public:
    Futex() = delete;

    // a waiter holds it from reading the word until it sleeps, a waker takes it to look
    static Spinlock lock;

    static FutexKey key(const Process* process, Addr addr);
    // the current thread sleeps on the key, called with the lock held; false when a kill or a signal cuts it short
    static bool wait(const FutexKey& key);
    // returns how many threads it woke, oldest first, at most count
    static int wake(const FutexKey& key, int count);

private:
    static const size_t BUCKETS = 16;
    static WaitQueue queues[BUCKETS];

    static WaitQueue& queueOf(const FutexKey& key);
};
