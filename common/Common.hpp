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
const size_t PHYSICAL_RAM_KB = 8192;
const Addr MEMORY_SIZE = PHYSICAL_RAM_KB * 1024;
const Addr MEMORY_BASE = 0x80000000;

// the kernel (image, heap, stack: kernel/arch/kernel.ld) lives in RAM below the frame pool
// user frame pool managed by the PMM: 4 MB at the top of RAM
// (raised from 64KB: Doom-size working sets thrashed swap)
const size_t FRAME_POOL_KB = 4096;
const Addr FRAME_POOL_SIZE = FRAME_POOL_KB * 1024;
const Addr FRAME_POOL_BASE = MEMORY_BASE + MEMORY_SIZE - FRAME_POOL_SIZE;

// SysCon on the bus: writing a word powers the machine off with that exit code
const Addr SYSCON_BASE = 0x00100000;
const Addr SYSCON_SIZE = 0x1000;

// ============================================================================
// MMIO DEVICES (register offsets are shared by the simulator devices and the kernel drivers)
// ============================================================================
// CLINT: mtime = retired instructions, MTIP is pending while mtime >= mtimecmp (64 bit, lo word first)
const Addr CLINT_BASE = 0x02000000;
const Addr CLINT_SIZE = 0x10000;
const Addr CLINT_MTIMECMP = 0x4000;
const Addr CLINT_MTIMECMPH = 0x4004;
const Addr CLINT_MTIME = 0xBFF8;
const Addr CLINT_MTIMEH = 0xBFFC;

// UART (16550 subset): THR on write / RBR on read at 0, IER at 1, LSR at 5. no PLIC: the UART drives mip.MEIP directly
const Addr UART_BASE = 0x10000000;
const Addr UART_SIZE = 0x100;
const Addr UART_THR = 0x0;
const Addr UART_RBR = 0x0;
const Addr UART_IER = 0x1;
const Addr UART_LSR = 0x5;
const Word UART_IER_ERBFI = 1u << 0; // RX data (or end of input) raises MEIP
const Word UART_LSR_DR = 1u << 0;
const Word UART_LSR_EOF = 1u << 7; // custom: host stdin ended and the RX FIFO is empty (16550 bit 7 = RX FIFO error, never reported here)
const Word UART_LSR_THRE = 1u << 5;
const Word UART_LSR_TEMT = 1u << 6;

// block device: one 4KB block per command, DMA to or from physical RAM, completes synchronously
const Addr BLOCKDEV_BASE = 0x10001000;
const Addr BLOCKDEV_SIZE = 0x1000;
const Addr BLOCKDEV_BLOCK = 0x00;
const Addr BLOCKDEV_PADDR = 0x04;
const Addr BLOCKDEV_CMD = 0x08;
const Addr BLOCKDEV_STATUS = 0x0C;
const Addr BLOCKDEV_NUM_BLOCKS = 0x10;
const Word BLOCKDEV_CMD_READ = 1;
const Word BLOCKDEV_CMD_WRITE = 2;
const Word BLOCKDEV_STATUS_OK = 0;
const Word BLOCKDEV_STATUS_ERROR = 1;

// debug port: select a channel, then write bytes to it; the simulator prints them at exit
const Addr DEBUGPORT_BASE = 0x10002000;
const Addr DEBUGPORT_SIZE = 0x1000;
const Addr DEBUGPORT_CHANNEL = 0x0;
const Addr DEBUGPORT_DATA = 0x4;
const Word DEBUG_CHANNEL_LOG = 0;
const Word DEBUG_CHANNEL_PROCESS_STATS = 1;
const Word DEBUG_CHANNEL_SUMMARY = 2;
const Word DEBUG_CHANNEL_PANIC = 3;
const Word DEBUG_NUM_CHANNELS = 4;

// RTC: host monotonic milliseconds, low 32 bits
const Addr RTC_BASE = 0x10003000;
const Addr RTC_SIZE = 0x1000;
const Addr RTC_TIME_MS = 0x0;

// Currently 64 MB Virtual Space
const size_t VIRTUAL_RAM_MB = 64;
const Addr VIRTUAL_MEMORY_SIZE = VIRTUAL_RAM_MB * 1024 * 1024;

// hardware page table pages: a root per process plus one second level table per 4MB of user space
// (4MB = SV32_MEGAPAGE_SIZE in Csr.hpp), the maximum, so the pool never runs out (kernel.ld reserves it)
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

// for preemptive scheduling: instructions per quantum (CLINT timer interrupt). mtime counts every retired
// instruction, the kernel's included; a timer trap costs ~300 kernel instructions. 5000 was measured to give
// ~6% scheduling overhead while the interleaving tests still switch often
const int SCHED_QUANTUM_INSTRUCTIONS = 5000;

// for disk
const size_t BLOCK_SIZE = 4096;
const size_t NUM_DISK_BLOCKS = 4096;
const size_t NUM_SWAP_BLOCKS = 2048;

// fd table size
const size_t FD_TABLE_SIZE = 1024;

// max file name length
const size_t MAX_FILE_NAME_LENGTH = 128;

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
