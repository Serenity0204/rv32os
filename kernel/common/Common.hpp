#pragma once
#include "Platform.hpp"

// Max process
const int MAX_PROCESS = 8;
const int MAX_THREADS = 5;
// what join_process sees for a killed process
const int KILLED_EXIT_CODE = 137;
// signals are 1..31; a handler address of 0 or 1 is not one
const int NUM_SIGNALS = 32;
const int SIGNAL_KILL = 9;
const Addr SIGNAL_DEFAULT = 0;
const Addr SIGNAL_IGNORE = 1;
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

// the user address space: 64 MB for the ELF, heap and stacks, a fixed range of each shared memory object, then mmap
const size_t PRIVATE_RAM_MB = 64;
const Addr PRIVATE_MEMORY_SIZE = PRIVATE_RAM_MB * 1024 * 1024;
const Addr SHM_BASE = PRIVATE_MEMORY_SIZE;
const size_t SHM_MAX_OBJECTS = 16;
const Addr SHM_OBJECT_SIZE = 1024 * 1024;
const Addr MMAP_BASE = SHM_BASE + SHM_MAX_OBJECTS * SHM_OBJECT_SIZE;
const Addr MMAP_SIZE = 32 * 1024 * 1024;
const size_t MMAP_MAX_AREAS = 64; // per process
const Addr VIRTUAL_MEMORY_SIZE = MMAP_BASE + MMAP_SIZE;

// mmap arguments, as in user/lib/syscall.h
const Word PROT_NONE = 0;
const Word PROT_READ = 1;
const Word PROT_WRITE = 2;
const Word PROT_EXEC = 4;
const Word MAP_SHARED = 1;
const Word MAP_PRIVATE = 2;
const Word MAP_FIXED = 0x10;
const Word MAP_ANONYMOUS = 0x20;
const Addr MAP_FAILED = static_cast<Addr>(-1);

// ============================================================================
// STACK LAYOUT
// ============================================================================
// Stack 32 mb, grows top to down
const Addr STACK_TOP = PRIVATE_MEMORY_SIZE;
const Addr STACK_REGION_BOTTOM = PRIVATE_MEMORY_SIZE / 2;

// Main Thread gets fixed 25%, what child gets depending on the num of threads
const Addr MAIN_STACK_SIZE = PRIVATE_MEMORY_SIZE / 4;
const Addr THREAD_STACK_SIZE = ((PRIVATE_MEMORY_SIZE / 4) / (MAX_THREADS - 1)) - GUARD_PAGE_SIZE;

// ============================================================================
// HEAP LAYOUT
// ============================================================================
// First 16mb is elf, heap start at 16mb, grows upward till 32mb
const Addr HEAP_START = PRIVATE_MEMORY_SIZE / 4;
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
