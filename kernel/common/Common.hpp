#pragma once
#include "Platform.hpp"

// Max process
const int MAX_PROCESS = 8;
const int MAX_THREADS = 5;
// what join_process sees for a killed process
const int KILLED_EXIT_CODE = 137;
// kernel stack of a thread, from the kernel heap
const size_t THREAD_KERNEL_STACK_SIZE = 16 * 1024;

// 4kb
const Addr KERNEL_PAGE_SIZE = 4096;

// Safety gap between stacks (4096)
const Addr GUARD_PAGE_SIZE = KERNEL_PAGE_SIZE;

// user frame pool managed by the PMM: from FRAME_POOL_BASE to the top of RAM, 4 MB at the default 8 MB
const size_t FRAME_POOL_KB = 4096;
const Addr FRAME_POOL_SIZE = FRAME_POOL_KB * 1024;
const Addr FRAME_POOL_BASE = MEMORY_BASE + MEMORY_SIZE - FRAME_POOL_SIZE;

// Currently 64 MB Virtual Space
const size_t VIRTUAL_RAM_MB = 64;
const Addr VIRTUAL_MEMORY_SIZE = VIRTUAL_RAM_MB * 1024 * 1024;

// hardware page table pages: a root per process plus one second level table per 4MB of user space (must match kernel.ld)
const size_t PAGE_TABLE_POOL_PAGES = MAX_PROCESS * (1 + VIRTUAL_MEMORY_SIZE / (4 * 1024 * 1024));

// ============================================================================
// STACK LAYOUT
// ============================================================================
// Stack 32 mb, grows top to down
const Addr STACK_TOP = VIRTUAL_MEMORY_SIZE;
const Addr STACK_REGION_BOTTOM = VIRTUAL_MEMORY_SIZE / 2;

// Main Thread gets fixed 25%, what child gets depending on the num of threads
const Addr MAIN_STACK_SIZE = VIRTUAL_MEMORY_SIZE / 4;
const Addr THREAD_STACK_SIZE = ((VIRTUAL_MEMORY_SIZE / 4) / (MAX_THREADS - 1)) - GUARD_PAGE_SIZE;

// ============================================================================
// HEAP LAYOUT
// ============================================================================
// First 16mb is elf, heap start at 16mb, grows upward till 32mb
const Addr HEAP_START = VIRTUAL_MEMORY_SIZE / 4;
const Addr HEAP_MAX_LIMIT = STACK_REGION_BOTTOM;

// scheduling: nice values, a lower one gets a bigger share
const int NICE_MIN = -20;
const int NICE_MAX = 19;

// instructions per quantum (CLINT timer interrupt)
const int SCHED_QUANTUM_INSTRUCTIONS = 5000;

// a longer sleep_ms is cut to this: wake times must stay comparable on the 32 bit clock
const Word MAX_SLEEP_MS = 1u << 30;

// pipes: buffer size of each, and how many there can be
const size_t PIPE_SIZE = 4096;
const size_t MAX_PIPES = 32;

// fd table size
const size_t FD_TABLE_SIZE = 1024;

// FD
enum FileDescriptor : int
{
    STDIN = 0,
    STDOUT = 1,
    STDERR = 2
};
