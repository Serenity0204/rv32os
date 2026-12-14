#pragma once
#include <cstddef>
#include <cstdint>

// riscv32
using Byte = uint8_t;
using Half = uint16_t;
using Word = uint32_t;
using Addr = uint32_t;

// Max process
const int MAX_PROCESS = 8;
const int MAX_THREADS = 5;

// 4kb
const Addr KERNEL_PAGE_SIZE = 4096;

// Safety gap between stacks (4096)
const Addr GUARD_PAGE_SIZE = KERNEL_PAGE_SIZE;

// machine RAM on the bus: 8 MB at 0x8000_0000 (reset pc is the RAM base)
const std::size_t PHYSICAL_RAM_KB = 8192;
const Addr MEMORY_SIZE = PHYSICAL_RAM_KB * 1024;
const Addr MEMORY_BASE = 0x80000000;

// user frame pool managed by the PMM: 4 MB at the top of RAM
// (raised from 64KB: Doom-size working sets thrashed swap)
const std::size_t FRAME_POOL_KB = 4096;
const Addr FRAME_POOL_SIZE = FRAME_POOL_KB * 1024;
const Addr FRAME_POOL_BASE = MEMORY_BASE + MEMORY_SIZE - FRAME_POOL_SIZE;

// SysCon on the bus: writing a word powers the machine off with that exit code
const Addr SYSCON_BASE = 0x00100000;
const Addr SYSCON_SIZE = 0x1000;

// Currently 64 MB Virtual Space
const std::size_t VIRTUAL_RAM_MB = 64;
const Addr VIRTUAL_MEMORY_SIZE = VIRTUAL_RAM_MB * 1024 * 1024;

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

// for preemptive scheduling: instructions per quantum (ticks in main loop)
const int SCHED_QUANTUM_INSTRUCTIONS = 100;

// for disk
const std::size_t BLOCK_SIZE = 4096;
const std::size_t NUM_DISK_BLOCKS = 4096;
const std::size_t NUM_SWAP_BLOCKS = 2048;

// fd table size
const std::size_t FD_TABLE_SIZE = 1024;

// max file name length
const std::size_t MAX_FILE_NAME_LENGTH = 128;

// kind of memory access, decides the page fault cause and the permission checked
enum class AccessType
{
    Read,
    Write,
    Execute
};

// FD
enum FileDescriptor : int
{
    STDIN = 0,
    STDOUT = 1,
    STDERR = 2
};
