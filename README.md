# rv32umos
> **RISCV-32 User Mode Operating System (rv32umos)** is an educational operating system simulator for studying operating system concepts and implementation. It is inspired by [Nachos](https://en.wikipedia.org/wiki/Not_Another_Completely_Heuristic_Operating_System).

## Overview
**rv32umos** is an educational operating system that bridges the gap between operating systems theory and hardware. A small RISC-V machine is simulated by a host C++ program (`./rv32umos`); the operating system itself is a bare-metal guest kernel written in freestanding C++ that boots on that machine and runs unmodified RV32 user ELF programs.

Features:
* A 32-bit RISC-V machine (RV32IM + Zicsr) with M and U privilege modes, traps and interrupts
* A software-managed TLB: the kernel walks its own page tables and refills the TLB
* Demand paging, page replacement and swap
* A preemptive round-robin scheduler driven by a timer interrupt
* Threads, processes, mutexes, join and exit syscalls
* A block device with an on-disk filesystem and a VFS layer
* An interrupt-driven console: threads waiting for input sleep while the others keep running
* A custom system call ABI for user-program interaction

## Toolchain Requirements
* Host: CMake (3.10 or newer) and a C++17 g++
* Cross: `riscv64-unknown-elf-gcc`, `-g++`, `-ld` and `-nm`, GCC 10 with the `rv32im/ilp32` multilib. The toolchain is tested with SiFive GCC 10.1.0-2020.08.2:
  ```bash
  curl -fsSLO https://static.dev.sifive.com/dev-tools/freedom-tools/v2020.08/riscv64-unknown-elf-gcc-10.1.0-2020.08.2-x86_64-linux-ubuntu14.tar.gz
  tar -xzf riscv64-unknown-elf-gcc-10.1.0-2020.08.2-x86_64-linux-ubuntu14.tar.gz
  export PATH="$PWD/riscv64-unknown-elf-gcc-10.1.0-2020.08.2-x86_64-linux-ubuntu14/bin:$PATH"
  ```
* GCC 12 or newer would need `_zicsr` in `-march` and is not supported. The Ubuntu package `gcc-riscv64-unknown-elf` has no g++, so it cannot build the kernel.
* `RISCV_PREFIX` overrides the tool prefix (default `riscv64-unknown-elf-`), e.g. `RISCV_PREFIX=riscv64-linux-gnu- bash build.sh`.

## Build and Run
```bash
bash build.sh [Release|Debug]   # default Release
bash clean.sh
```
The build produces `./rv32umos` (the machine), `build/kernel.elf` (the guest kernel), `build/disk.img` (the disk with every `programs/*.elf`) and `programs/*.elf` (compiled from `user/programs/*.c`). Release is much faster than Debug, use Debug only to debug the simulator itself.

**Adding programs**: put `user/programs/<name>.c` in the tree (only `user/lib/` is available to it) and rebuild.

```bash
./rv32umos programs/<a.elf> [programs/<b.elf> ...] [-logs] [-persist]
./rv32umos -raw test.elf
```
* `-logs`: print the kernel log and statistics channel
* `-persist`: write the disk image back to `build/disk.img` at exit
* `-raw`: run a bare-metal ELF in M-mode with no kernel; the exit code comes from SysCon, at most 50M instructions

Stdin is the console. A program that reads it sleeps until input arrives while the other programs keep running. End of input (Ctrl-D, end of a pipe, closed stdin) makes `read` return 0.

## Architecture
```
 host: ./rv32umos (rv32vm/ + main.cpp + tools/DiskImage)
 +-------------------------------------------------------------+
 | Machine: RV32IM + Zicsr, M/U mode, mret/wfi, traps/irq      |
 |   64-entry ASID TLB (U-mode only, M-mode = physical)        |
 | Bus: RAM 0x8000_0000 (8MB) | CLINT 0x0200_0000              |
 |      UART 0x1000_0000 | BlockDev 0x1000_1000 (DMA, 4K)      |
 |      DebugPort 0x1000_2000 | RTC 0x1000_3000                |
 |      SysCon 0x0010_0000 (poweroff + exit code)              |
 +-------------------------------------------------------------+
        ^ loads build/kernel.elf, pc = entry, a1 = &BootInfo
 guest kernel (root dirs, freestanding RV32, M-mode)
 +-------------------------------------------------------------+
 | kernel/arch: boot.S, trap.S, kernel.ld                      |
 | hal/: CSR / MMIO / drivers (UART, CLINT, block, ...)        |
 | Kernel::handleTrap -> syscall / page fault / timer / UART   |
 | ProcessManager, Scheduler, VMM/PMM/Swap, VFS (on disk)      |
 | klib: Vector, HashMap, String, Queue, kprintf, mem*         |
 +-------------------------------------------------------------+
        ^ ecall / page fault / interrupts (U-mode user ELFs)
```

### Memory map
| Address | Size | Device |
|---|---|---|
| `0x0010_0000` | 4 KB | SysCon: writing a word powers off with that exit code |
| `0x0200_0000` | 64 KB | CLINT: `mtimecmp` +0x4000, `mtime` +0xBFF8 (`mtime` = retired instructions) |
| `0x1000_0000` | 256 B | UART: RBR/THR +0, IER +1 (bit 0 = RX interrupt), LSR +5 (DR bit 0, THRE bit 5, TEMT bit 6, EOF bit 7 custom). It drives `mip.MEIP` directly, there is no PLIC |
| `0x1000_1000` | 4 KB | Block device (one 4 KB block per command, DMA) |
| `0x1000_2000` | 4 KB | Debug port (log and statistics channels) |
| `0x1000_3000` | | RTC |
| `0x8000_0000` | 8 MB | RAM: kernel image, heap and a 64 KB stack below `0x8040_0000`; the 4 MB user frame pool at `0x8040_0000`; BootInfo at the top |

CSRs: the usual M-mode ones plus the custom `mtlbvpn` (0x7C0), `mtlbdata` (0x7C1), `mtlbcmd` (0x7C2, 1 = write entry, 2 = flush page, 3 = flush ASID, 4 = flush all) and `masid` (0x7C3).

### Trap flow
A trap from U-mode enters `trap.S` (`mscratch` = the current thread's trap frame), which calls `Kernel::handleTrap` (syscall, page fault, timer or external interrupt). The scheduler may swap the frame pointer and write `masid`, then `mret` returns to U-mode. There is one kernel stack and the kernel runs with `mstatus.MIE = 0`. When every thread waits for console input the kernel idles in `wfi` until the UART interrupt. Any trap taken in M-mode is a kernel panic.

### TLB and paging
A TLB miss is a page fault (cause 12/13/15). The kernel walks the process `PageTable`, brings the page in through the VMM (lazy ELF load, stack/heap growth, swap in) and refills the TLB through `mtlbvpn/mtlbdata/mtlbcmd`. W is only granted to dirty pages, so the first write is a dirty fault. The ASID is the pid; entries are flushed on eviction and exit.

### Filesystem
`mkdisk` packs `programs/*.elf` into `build/disk.img` (layout in `filesystem/DiskLayout.hpp`, 4 KB blocks, swap at the tail). The kernel mounts it through the block device. The ELFs named on the command line are added to the image again at start.

## Testing
```bash
bash scripts/run_tests.sh [names]        # 19 programs + test4_eof + stdin_idle
bash scripts/run_isa_tests.sh [names]    # bare-metal ISA tests in tests/isa
bash scripts/compile_kernel.sh --check   # kernel compiles freestanding, no warnings
```

## Example Output (Log)
```
Logs:=======================================
[LOADER   ] Segment: 0x0 Size: 27304 Flags: 5
[LOADER   ] Segment: 0x7000 Size: 4112 Flags: 6
[LOADER   ] Created Process 0: programs/test3.elf
[KERNEL   ] rv32umos Booting...
[KERNEL   ] Simulation started...
[SCHEDULER] Switching to Thread 0 (PID 0)
[MMU      ] Segment Page Loaded: 0x0
[MMU      ] Segment Page Loaded: 0x4000
[MMU      ] Stack Page Allocated: 0x3fffffc
[MMU      ] Segment Page Loaded: 0x6000
[SYSCALL  ] Write called by PID 0
[SYSCALL  ] Write called by PID 0
[SYSCALL  ] Write called by PID 0
[SYSCALL  ] Write called by PID 0
[KERNEL   ] Process 0 (Group Exit) terminated with code 67
[SCHEDULER] All threads terminated.

============================================
            MACHINE STATISTICS              
============================================
User Instructions        :      15584
Total Syscalls           :          5
Total Page Faults        :          4
TLB Misses               :          0
Dirty Faults             :          0
Total Page Swap Ins      :          0
Total Page Swap Outs     :          0
Context Switches         :          1
Disk Reads (4KB)         :         11
Disk Writes (4KB)        :          0
Physical Frames Used     :          4
--------------------------------------------
 Paging Rate: 0.0257% (Faults/Instr)
============================================
Total Instructions       :     351549
Kernel Instructions      :     335965
 Kernel Share: 95.57% (Kernel/Total)
============================================
```

## Todo
- [X] Multi-Threading
- [X] Synchronization
- [ ] IPC
- [X] Swap and Page Eviction
- [X] Virtual Disk
- [X] More Syscalls
- [X] Filesystem
- [X] Configurable Scheduling/Swap Policies
- [ ] Add SDL2
- [ ] Add Host networking
