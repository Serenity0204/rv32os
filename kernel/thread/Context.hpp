#pragma once
#include "Common.hpp"

// what switchContext keeps of a kernel thread of control; offsets are fixed in switch.S
struct Context
{
    Word ra;
    Word sp;
    Word s[12];
};
