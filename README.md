# rv32os
> A small RV32 operating system kernel and the RISC-V machine it boots on, both in this repository. The kernel is freestanding C++ cross-compiled for RV32IMA; the machine is a host C++ emulator. Unmodified RV32 user ELFs run on top.

Features:
* RV32IMA + Zicsr machine with M/U modes, traps and interrupts
* Symmetric multiprocessing: up to 4 harts (`-cores N`), fine-grained kernel locking
* Sv32 virtual memory: hardware page walk, hardware A/D bits, 64-entry ASID TLB, `sfence.vma`
* Demand paging, copy-on-write, page replacement (Clock or FIFO) and swap; with swap full the process that uses the most memory is killed
* Buddy allocator for physical pages, slab allocator for kernel objects
* Preemptive scheduling on a timer interrupt: fair (CFS-like, with `nice`) or round-robin
* Processes (`fork`, `exec` or load from disk), threads, join/exit, futexes (mutex, condition variable, semaphore, rwlock and barrier in the user library)
* Private memory mappings (`mmap`, `munmap`) of zeroed memory or files, paged in on demand
* Signals: `signal` and `kill`, handlers in user mode, interrupted calls start again
* Pipes and `dup2` redirection, and shared memory between processes
* Hardware described by a flattened device tree, device interrupts through a PLIC
* On-disk filesystem behind a VFS layer, interrupt-driven disk: other threads run while one waits for it
* Interrupt-driven console: a reader sleeps, the others keep running
* Framebuffer (320x200) and keyboard devices; native SDL2 window and web canvas
* Runs Doom (doomgeneric, fetched) on top of the kernel

## Architecture
```mermaid
flowchart TB
    subgraph USER["User programs · U-mode · programs/*.elf"]
        APP["test programs + user/lib"]
    end

    subgraph KERNEL["Kernel · M-mode · build/kernel.elf"]
        TRAP["trap.S"] --> HT["Kernel::handleTrap"]
        HT --> SYS["SyscallHandler"]
        HT --> VMM["VMM / PMM / Swap<br/>Sv32 page tables"]
        HT --> SCHED["Scheduler<br/>ProcessManager"]
        SYS --> VFS["VFS / filesystem"]
        VFS --> HAL["HAL drivers"]
        VMM --> HAL
        SCHED --> HAL
    end

    subgraph MACHINE["Machine · host · ./rv32os"]
        CPU["Harts ×N<br/>RV32IMA + Zicsr"] --> MMU["Sv32 MMU + TLB"]
        MMU --> BUS["Bus"]
        CPU --> BUS
        BUS --> RAM["RAM 8..64 MB"]
        BUS --> DEV["CLINT · PLIC · UART · Block device<br/>Debug port · RTC · SysCon<br/>Framebuffer · Keyboard"]
    end

    APP -- "ecall / page fault / interrupt" --> TRAP
    TRAP -- "mret" --> APP
    HAL -- "MMIO + CSRs" --> BUS
    DEV -- "timer (CLINT) / device (PLIC) interrupt" --> CPU
```

The kernel and the machine meet only through hardware: the machine loads `kernel.elf` at `0x8000_0000` with `a1` pointing at a flattened device tree, the kernel drives devices through MMIO and CSRs, and user programs reach the kernel through traps.

## Documentation
What each part does, how it works and where its code is:

| Page | About |
|---|---|
| [System calls](docs/syscalls.md) | every system call: arguments, return value, errors |
| [User programs](docs/user-programs.md) | the user library, writing a program, what each test program tests |
| [Machine](docs/machine.md) | the emulator: CPU, MMU and TLB, harts, devices and their registers, options |
| [Boot](docs/boot.md) | from loading `kernel.elf` to the first user instruction |
| [Traps](docs/traps.md) | system calls, page faults and interrupts on their way through the kernel |
| [Memory](docs/memory.md) | memory maps, demand paging, page replacement, swap, copy-on-write, `mmap`, shared memory, buddy and slab allocators |
| [Processes and threads](docs/processes.md) | ELF loading, `fork` and `exec`, scheduling, signals, exit and join |
| [Synchronization](docs/synchronization.md) | kernel locks and their order, futexes, the user library on top of them |
| [Files, pipes and disk](docs/filesystem.md) | VFS, disk format, file descriptors, console, pipes, disk driver |
| [Web demo](docs/web.md) | how the machine runs in a browser |
| [Source layout](docs/source-layout.md) | every directory and the important files |

## Toolchain
* Host: CMake ≥ 3.10, C++17 g++
* Cross: `riscv64-unknown-elf-{gcc,g++,ld,nm}`, GCC 10 with the `rv32im/ilp32` multilib (kernel and programs are built as `rv32ima`; libgcc comes from the rv32im multilib) (tested: SiFive GCC 10.1.0-2020.08.2). GCC ≥ 12 needs `_zicsr` and is not supported; Ubuntu's `gcc-riscv64-unknown-elf` has no g++.
  ```bash
  curl -fsSLO https://static.dev.sifive.com/dev-tools/freedom-tools/v2020.08/riscv64-unknown-elf-gcc-10.1.0-2020.08.2-x86_64-linux-ubuntu14.tar.gz
  tar -xzf riscv64-unknown-elf-gcc-10.1.0-2020.08.2-x86_64-linux-ubuntu14.tar.gz
  export PATH="$PWD/riscv64-unknown-elf-gcc-10.1.0-2020.08.2-x86_64-linux-ubuntu14/bin:$PATH"
  ```
* `RISCV_PREFIX` overrides the tool prefix (default `riscv64-unknown-elf-`).

## Build and Run
```bash
bash build.sh [Release|Debug]   # ./rv32os, build/kernel.elf, build/disk.img, programs/*.elf
bash clean.sh

./rv32os programs/<a.elf> [programs/<b.elf> ...] [-logs] [-hwlogs] [-persist] [-cores N] [-ram MB] [-shuffle SEED] [-nogui] [-fbdump PATH] [-keys STR] [-dumpdtb PATH]
./rv32os -raw test.elf        # bare-metal ELF in M-mode, no kernel (also takes -hwlogs)
```
* `-logs`: print the kernel log · `-hwlogs`: print the [machine log](docs/machine.md#machine-log), what the emulated hardware did, as a section of its own
* `-persist`: write the disk back to `build/disk.img`
* `-cores N`: number of harts, 1..4 (default 1)
* `-ram MB`: guest RAM, 8..64 (default 32)
* `-shuffle SEED`: with several harts, stall and reorder them pseudo-randomly to find races (0, the default, is off; a seed repeats its run)
* `-nogui`: no SDL2 window · `-fbdump PATH`: write the last presented frame as a P6 PPM · `-keys STR`: type STR into the keyboard FIFO at start
* `-dumpdtb PATH`: write the device tree of the machine the other options describe to PATH and exit (`dtc -I dtb -O dts PATH` prints it)
* A program can take arguments: quote it with its arguments, e.g. `./rv32os "programs/doom.elf -timedemo demo1"` (argc/argv on its main stack).
* Stdin is the console; end of input makes `read` return 0.
* New program: add `user/programs/<name>.c` (only `user/lib/` available) and rebuild, see [User programs](docs/user-programs.md). Use Release unless debugging the machine.

### Doom
Doom runs through [doomgeneric](https://github.com/ozkl/doomgeneric) (`user/doom/doomgeneric_rv32os.c`). The sources (pinned commit, into `third_party/`) and the shareware `doom1.wad` (into `build/`) are fetched, not committed.
```bash
sudo apt install libsdl2-dev     # optional: without SDL2 the build is headless (use -fbdump)
bash scripts/fetch_doom.sh       # doomgeneric + doom1.wad (DOOM_WAD=/path uses a local WAD)
bash build.sh                    # builds programs/doom.elf and packs it and the WAD into the disk
./rv32os programs/doom.elf
```
* Needs 32 MB of RAM (the default). Headless: add `-nogui -fbdump out.ppm`; `-exitafter N` (a Doom argument) quits after N frames: `./rv32os "programs/doom.elf -timedemo demo1 -exitafter 50" -nogui -fbdump out.ppm`.
* Controls: arrows move, Ctrl fires, Space uses/opens, Shift runs, Alt strafes, Enter and Esc for the menu, F1..F12 as in Doom.
* `scripts/run_tests.sh` runs this timedemo as a smoke test when `programs/doom.elf` exists.

## Web demo
Live at https://serenity0204.github.io/rv32os/: the same simulator compiled to WebAssembly runs the kernel and the programs in the browser.
```bash
bash build.sh                                    # kernel, programs, disk
bash web/wasm/build.sh                           # web/src/generated/rv32os.{mjs,wasm}, needs Emscripten (web/wasm/EMSDK_VERSION)
cd web && npm ci && npm run assets && npm run dev
```
* The page has a Display card (canvas) for the framebuffer; click it to send keys to the guest. Doom is in the program list when `bash scripts/fetch_doom.sh` ran before `bash build.sh` and `npm run assets` (the Pages build does this).
* It starts with 1 core; pick 2 to 4 under Cores to see the harts at work.
* Touch devices get on-screen controls under the Display (beside it on a phone in landscape).
* A new `user/programs/*.c` appears in the page after `bash build.sh` and `npm run assets`. Put a `// description` comment on its first line to label it.

## Testing
```bash
CORES=N bash scripts/run_tests.sh       # same with N harts (smp always uses 4)
bash scripts/run_tests.sh [names]        # every test program + test39_oom, test4_eof, doom, smp, stdin_idle, test41_console, hwlogs
CORES=4 RUN_ARGS="-shuffle 1" bash scripts/run_tests.sh   # other interleavings of the harts, slower
bash scripts/run_isa_tests.sh [names]    # bare-metal ISA tests in tests/isa (optional <name>.cores)
bash scripts/compile_kernel.sh --check   # kernel compiles freestanding, no warnings
```
The test scripts run with `-ram 8`, so that the memory tests swap and run out; `RUN_ARGS="-ram N"` overrides it in `run_tests.sh`.

## Licences
doomgeneric is GPLv2 and Doom's id Software code is GPL; both are fetched by `scripts/fetch_doom.sh` into `third_party/` (git-ignored), not vendored. The shareware `doom1.wad` is downloaded into `build/` and is not committed or covered by this repository's licence.

## Example Output
`./rv32os programs/test3.elf -logs`
```
Logs:=======================================
[KERNEL   ] rv32os Booting...
[KERNEL   ] Device tree: 32 MB of RAM, 1 hart(s)
[KERNEL   ] Memory: 7168 frames in the user pool, 884 pages free in the kernel zone
[KERNEL   ] Filesystem mounted
[KERNEL   ] Swap: 2048 slots
[LOADER   ] Segment: 0x1000 Size: 32864 Flags: 5
[LOADER   ] Segment: 0xa000 Size: 4124 Flags: 6
[VMM      ] Stack Page Allocated: 0x3ffffed (PID 0)
[LOADER   ] Created Process 0: programs/test3.elf
[KERNEL   ] Interrupt 1 (disk) routed to hart 0
[KERNEL   ] Interrupt 10 (UART) routed to hart 0
[KERNEL   ] Interrupt 11 (RTC) routed to hart 0
[KERNEL   ] Hart 0 enters the scheduler
[SCHEDULER] Switching to Thread 0 (PID 0)
[SCHEDULER] Switching to Thread 0 (PID 0)
[VMM      ] Segment Page Loaded: 0x1000 (PID 0)
[SCHEDULER] Switching to Thread 0 (PID 0)
[VMM      ] Segment Page Loaded: 0x6000 (PID 0)
[SCHEDULER] Switching to Thread 0 (PID 0)
[VMM      ] Segment Page Loaded: 0x8000 (PID 0)
[SYSCALL  ] Write called by PID 0
[SYSCALL  ] Write called by PID 0
[SYSCALL  ] Write called by PID 0
[SYSCALL  ] Write called by PID 0
[KERNEL   ] Process 0 (Group Exit) terminated with code 67
[SCHEDULER] All threads terminated.
[KERNEL   ] Shutting down with exit code 0

============================================
            MACHINE STATISTICS              
============================================
User Instructions        :      15586
Total Syscalls           :          5
Total Page Faults        :          4
Total Page Swap Ins      :          0
Total Page Swap Outs     :          0
Context Switches         :          4
Disk Reads (4KB)         :         11
Disk Writes (4KB)        :          0
Physical Frames Used     :          4
--------------------------------------------
 Paging Rate: 0.0257% (Faults/Instr)
============================================
Total Instructions       :     720896
Kernel Instructions      :     705310
 Kernel Share: 97.84% (Kernel/Total)
Page Table Walks         :          7
============================================
```

## Todo
- [X] Multi-Threading
- [X] Synchronization
- [X] Multi-core (SMP)
- [X] IPC (pipes, shared memory)
- [X] Swap and Page Eviction
- [X] Virtual Disk
- [X] More Syscalls
- [X] fork, exec, signals, mmap
- [X] Device tree and PLIC
- [X] Buddy and slab allocators
- [X] Filesystem
- [X] Configurable Scheduling/Swap Policies
- [X] Add SDL2 (framebuffer and keyboard, Doom)
- [ ] Add Host networking
