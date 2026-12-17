#pragma once
#include <cstddef>
#include <cstdint>

// riscv32
using Byte = uint8_t;
using Half = uint16_t;
using Word = uint32_t;
using Addr = uint32_t;

// machine RAM on the bus at 0x8000_0000 (reset pc is the RAM base): 8 MB by default, up to 64 MB (-ram)
const size_t PHYSICAL_RAM_KB = 8192;
const Addr MEMORY_SIZE = PHYSICAL_RAM_KB * 1024;
const Addr MEMORY_MAX_SIZE = 64 * 1024 * 1024;
const Addr MEMORY_BASE = 0x80000000;

// harts a cluster can hold
const size_t MAX_HARTS = 4;

// SysCon on the bus: writing a word powers the machine off with that exit code
const Addr SYSCON_BASE = 0x00100000;
const Addr SYSCON_SIZE = 0x1000;

// ============================================================================
// MMIO DEVICES
// ============================================================================
// CLINT: mtime is the shared machine time (steps of the hart loop plus time skipped while every hart waits in wfi)
// mtimecmp is per hart at CLINT_MTIMECMP + 8 * hart, MTIP of a hart is pending while mtime >= its mtimecmp (64 bit, lo word first)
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

// for disk
const size_t BLOCK_SIZE = 4096;
const size_t NUM_DISK_BLOCKS = 4096;
const size_t NUM_SWAP_BLOCKS = 2048;

// max file name length
const size_t MAX_FILE_NAME_LENGTH = 128;

enum class AccessType
{
    Read,
    Write,
    Execute
};
