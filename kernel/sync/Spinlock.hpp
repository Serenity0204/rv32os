#pragma once
#include "Common.hpp"

// test-and-set lock, zero initialised static needs no constructor call
class Spinlock
{
public:
    constexpr Spinlock() : locked(0) {}

    void acquire();
    void release();

private:
    Word locked;
};
