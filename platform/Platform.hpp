#pragma once
#include <cstddef>
#include <cstdint>

// riscv32
using Byte = uint8_t;
using Half = uint16_t;
using Word = uint32_t;
using Addr = uint32_t;

// machine RAM on the bus at 0x8000_0000 (reset pc is the RAM base): 32 MB by default, 8 MB (the kernel layout needs it) to 64 MB (-ram)
const size_t PHYSICAL_RAM_KB = 8192;
const Addr MEMORY_SIZE = PHYSICAL_RAM_KB * 1024;
const Addr MEMORY_DEFAULT_SIZE = 32 * 1024 * 1024;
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

// PLIC (RISC-V specification): context h is M-mode of hart h. A source interrupts when its priority is above the
// context's threshold; reading CLAIM takes a source, writing its id back completes it
const Addr PLIC_BASE = 0x0C000000;
const Addr PLIC_SIZE = 0x400000;
const Addr PLIC_PRIORITY = 0x0; // + 4 * source
const Addr PLIC_PENDING = 0x1000;
const Addr PLIC_ENABLE = 0x2000; // + PLIC_ENABLE_STRIDE * context
const Addr PLIC_ENABLE_STRIDE = 0x80;
const Addr PLIC_CONTEXT = 0x200000; // the threshold, + PLIC_CONTEXT_STRIDE * context
const Addr PLIC_CONTEXT_STRIDE = 0x1000;
const Addr PLIC_CLAIM = 0x4; // claim and complete, from the threshold
const Word PLIC_NUM_SOURCES = 31; // ids 1..31, one word of bits
const Word PLIC_MAX_PRIORITY = 7;
const Word IRQ_DISK = 1;
const Word IRQ_UART = 10;
const Word IRQ_RTC = 11;

// UART (16550 subset): THR on write / RBR on read at 0, IER at 1, LSR at 5
const Addr UART_BASE = 0x10000000;
const Addr UART_SIZE = 0x100;
const Addr UART_THR = 0x0;
const Addr UART_RBR = 0x0;
const Addr UART_IER = 0x1;
const Addr UART_LSR = 0x5;
const Word UART_IER_ERBFI = 1u << 0; // RX data (or end of input) raises the interrupt line
const Word UART_LSR_DR = 1u << 0;
const Word UART_LSR_EOF = 1u << 7; // custom: host stdin ended and the RX FIFO is empty (16550 bit 7 = RX FIFO error, never reported here)
const Word UART_LSR_THRE = 1u << 5;
const Word UART_LSR_TEMT = 1u << 6;

// block device: one 4KB block per command, DMA to or from physical RAM
// writing CMD starts a transfer and returns: STATUS reads BUSY for BLOCKDEV_LATENCY ticks of mtime, then the DMA
// happens and STATUS reads OK or ERROR (bad parameters too); a CMD while BUSY is ignored
// completion sets ISR.DONE, writing 1 clears it (so does the next CMD); with IER.DONE the interrupt line is high until then
const Addr BLOCKDEV_BASE = 0x10001000;
const Addr BLOCKDEV_SIZE = 0x1000;
const Addr BLOCKDEV_BLOCK = 0x00;
const Addr BLOCKDEV_PADDR = 0x04;
const Addr BLOCKDEV_CMD = 0x08;
const Addr BLOCKDEV_STATUS = 0x0C;
const Addr BLOCKDEV_NUM_BLOCKS = 0x10;
const Addr BLOCKDEV_IER = 0x14;
const Addr BLOCKDEV_ISR = 0x18;
const Word BLOCKDEV_INT_DONE = 1u << 0;
const Word BLOCKDEV_LATENCY = 2000; // at least 1
const Word BLOCKDEV_CMD_READ = 1;
const Word BLOCKDEV_CMD_WRITE = 2;
const Word BLOCKDEV_STATUS_OK = 0;
const Word BLOCKDEV_STATUS_ERROR = 1;
const Word BLOCKDEV_STATUS_BUSY = 2;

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
// writing ALARM (an absolute TIME_MS value, at most 2^31 ms ahead) arms it once: when it is due, ISR.ALARM is set and,
// with IER.ALARM, the interrupt line is high until 1 is written to it
const Addr RTC_BASE = 0x10003000;
const Addr RTC_SIZE = 0x1000;
const Addr RTC_TIME_MS = 0x0;
const Addr RTC_ALARM = 0x4;
const Addr RTC_IER = 0x8;
const Addr RTC_ISR = 0xC;
const Word RTC_INT_ALARM = 1u << 0;

// framebuffer: 320x200 XRGB8888 (little-endian 0x00RRGGBB words) in device VRAM, filled by DMA from guest RAM
// a COPY moves LEN bytes (at most 4096, inside one RAM page) from SRC_PADDR to VRAM at OFFSET, PRESENT ends a frame
const Addr FB_BASE = 0x10004000;
const Addr FB_SIZE = 0x1000;
const Addr FB_WIDTH = 0x00;
const Addr FB_HEIGHT = 0x04;
const Addr FB_FORMAT = 0x08;
const Addr FB_SRC_PADDR = 0x0C;
const Addr FB_OFFSET = 0x10;
const Addr FB_LEN = 0x14;
const Addr FB_CMD = 0x18;
const Addr FB_STATUS = 0x1C;
const Addr FB_FRAMES = 0x20;
const Word FB_CMD_COPY = 1;
const Word FB_CMD_PRESENT = 2;
const Word FB_STATUS_OK = 0;
const Word FB_STATUS_ERROR = 1;
const Word FB_FORMAT_XRGB8888 = 0;
const Word FB_SCREEN_WIDTH = 320;
const Word FB_SCREEN_HEIGHT = 200;

// keyboard: FIFO of 64 events, reading DATA pops one (0xFFFFFFFF when empty): bit 8 = pressed, low 8 bits = key code
const Addr KBD_BASE = 0x10005000;
const Addr KBD_SIZE = 0x1000;
const Addr KBD_STATUS = 0x0;
const Addr KBD_DATA = 0x4;
const Word KBD_EMPTY = 0xFFFFFFFF;
const Word KBD_PRESSED = 1u << 8;
const size_t KBD_FIFO_SIZE = 64;

// key codes: printable ASCII as is, the rest below
const Word KEY_BACKSPACE = 8;
const Word KEY_TAB = 9;
const Word KEY_ENTER = 13;
const Word KEY_ESCAPE = 27;
const Word KEY_UP = 0x80;
const Word KEY_DOWN = 0x81;
const Word KEY_LEFT = 0x82;
const Word KEY_RIGHT = 0x83;
const Word KEY_CTRL = 0x84;
const Word KEY_SHIFT = 0x85;
const Word KEY_ALT = 0x86;
const Word KEY_F1 = 0x90; // F1..F12 are consecutive

// for disk
const size_t BLOCK_SIZE = 4096;
const size_t NUM_DISK_BLOCKS = 4096;
const size_t NUM_SWAP_BLOCKS = 2048;

// max file name length
const size_t MAX_FILE_NAME_LENGTH = 128;

// programs the machine can ask the kernel to launch at boot
const size_t MAX_BOOT_PROGRAMS = 8;

enum class AccessType
{
    Read,
    Write,
    Execute
};
