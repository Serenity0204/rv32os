#pragma once
#include "Common.hpp"

// user context of a thread, owned by the kernel: saved on trap entry, restored on trap return
// (host stage: kernel/arch/HostTrapGlue.cpp copies it to and from the simulated hart)
struct TrapFrame
{
    // x0 .. x31, x0 is never restored
    Word regs[32];
    // where the thread resumes (mepc)
    Addr pc;
};
