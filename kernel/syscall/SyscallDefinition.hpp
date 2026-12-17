#pragma once
#include "Common.hpp"

enum class SyscallID : int
{
    SYS_EXIT = 0,
    SYS_WRITE = 1,
    SYS_READ = 2,
    SYS_THREAD_CREATE = 3,
    SYS_THREAD_EXIT = 4,
    SYS_THREAD_JOIN = 5,
    SYS_MUTEX_CREATE = 6,
    SYS_MUTEX_LOCK = 7,
    SYS_MUTEX_UNLOCK = 8,
    SYS_OPEN = 9,
    SYS_CLOSE = 10,
    SYS_CREATE = 11,
    SYS_SBRK = 12,
    SYS_CREATE_PROCESS = 13,
    SYS_JOIN_PROCESS = 14,
    SYS_SEEK = 15,
    SYS_TELL = 16,
    SYS_TIME_MS = 17,
    SYS_FB_INFO = 18,
    SYS_FB_PRESENT = 19,
    SYS_KEY_POLL = 20,
    SYS_UNKNOWN = -1,
};

struct SyscallContext
{
    SyscallID id;
    Word arg0; // x10 (a0)
    Word arg1; // x11 (a1)
    Word arg2; // x12 (a2)
    Word arg3; // x13 (a3)
    Word arg4; // x14 (a4)
    Word arg5; // x15 (a5)
};

struct SyscallResult
{
    Word returnValue = 0;
    bool hasReturnValue = true;
    bool error = false;
    bool advancePC = true;
};