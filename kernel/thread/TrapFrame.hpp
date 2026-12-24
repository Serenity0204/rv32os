#pragma once
#include "Common.hpp"

// user context of a thread: saved on trap entry, restored on trap return; offsets are fixed in trap.S
struct TrapFrame
{
    Word regs[32];
    Addr pc;
    // top of the thread's kernel stack, where trapEntry continues
    Addr kernelSp;
};
