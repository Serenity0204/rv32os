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
    // 6 to 8 are unused (were the kernel mutex)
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
    SYS_KILL = 21,
    SYS_FUTEX_WAIT = 22,
    SYS_FUTEX_WAKE = 23,
    SYS_SLEEP = 24,
    SYS_YIELD = 25,
    SYS_PIPE = 26,
    SYS_CREATE_PROCESS_IO = 27,
    SYS_SHM_MAP = 28,
    SYS_SHM_UNMAP = 29,
    SYS_NICE = 30,
    SYS_FORK = 31,
    SYS_GETPID = 32,
    SYS_EXEC = 33,
    SYS_DUP2 = 34,
    SYS_SIGNAL = 35,
    SYS_SIGRETURN = 36,
    SYS_MMAP = 37,
    SYS_MUNMAP = 38,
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
    // set when the handler has set up where the thread goes on: a0 and pc are not touched
    bool keepFrame = false;
};