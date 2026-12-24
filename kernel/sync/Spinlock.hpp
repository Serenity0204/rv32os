#pragma once
#include "Common.hpp"

// ticket lock: harts get it in the order they asked, zero initialised static needs no constructor call
class Spinlock
{
public:
    constexpr Spinlock() : next(0), serving(0) {}

    void acquire();
    void release();

private:
    // the ticket the next hart takes, and the one that holds the lock now
    Word next;
    Word serving;
};
