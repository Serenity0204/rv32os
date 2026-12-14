#pragma once
#include "Common.hpp"

// user context of a thread, owned by the kernel: saved on trap entry, restored on trap return
// (kernel/arch/trap.S: mscratch points at the current one in U-mode, the offsets below are fixed there)
struct TrapFrame
{
    // x0 .. x31, x0 is never restored
    Word regs[32];
    // where the thread resumes (mepc)
    Addr pc;
};
