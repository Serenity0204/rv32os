# rv32os
> A small RV32 operating system kernel and the RISC-V machine it boots on, both in this repository. The kernel is freestanding C++ cross-compiled for RV32IMA; the machine is a host C++ emulator. Unmodified RV32 user ELFs run on top.

Features:
* RV32IMA + Zicsr machine with M/U modes, traps and interrupts
* Symmetric multiprocessing: up to 4 harts (`-cores N`), fine-grained kernel locking
* Sv32 virtual memory: hardware page walk, hardware A/D bits, 64-entry ASID TLB, `sfence.vma`
* Demand paging, page replacement (Clock or FIFO) and swap; with swap full the process that uses the most memory is killed
* Preemptive scheduling on a timer interrupt: fair (CFS-like, with `nice`) or round-robin
* Processes, threads, join/exit, futexes (mutex, condition variable, semaphore, rwlock and barrier in the user library)
* Pipes, and shared memory between processes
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
        BUS --> DEV["CLINT · UART · Block device<br/>Debug port · RTC · SysCon<br/>Framebuffer · Keyboard"]
    end

    APP -- "ecall / page fault / interrupt" --> TRAP
    TRAP -- "mret" --> APP
    HAL -- "MMIO + CSRs" --> BUS
    DEV -- "timer / UART / disk interrupt" --> CPU
```

The kernel and the machine meet only through hardware: the machine loads `kernel.elf` at `0x8000_0000` with `a1 = &BootInfo`, the kernel drives devices through MMIO and CSRs, and user programs reach the kernel through traps.

### Physical memory map
| Address | Device |
|---|---|
| `0x0010_0000` | SysCon: write = power off with that exit code |
| `0x0200_0000` | CLINT: per-hart `mtimecmp` at +0x4000 + 8·hart, shared `mtime` +0xBFF8 (machine time, not retired instructions) |
| `0x1000_0000` | UART (16550 subset, shares hart 0's `mip.MEIP` with the block device and the RTC, no PLIC) |
| `0x1000_1000` | Block device (4 KB block per command, DMA after 2000 ticks of `mtime`, completion interrupt) |
| `0x1000_2000` | Debug port (log / stats / panic channels) |
| `0x1000_3000` | RTC (ms) and one alarm (interrupt on hart 0; with every hart idle the host sleeps until it) |
| `0x1000_4000` | Framebuffer: 320x200 XRGB8888 |
| `0x1000_5000` | Keyboard: FIFO of key press/release events |
| `0x8000_0000` | RAM (8 MB by default, `-ram MB` 8..64): kernel image, page-table pool, heap, per-hart 64 KB stacks (4 reserved) · user frame pool from `0x8040_0000` · BootInfo at the top |

CSRs: the usual M-mode set plus `satp` (0x180). Non-standard on purpose: there is no S-mode, yet `satp`, the Sv32 walk and `sfence.vma` follow the privileged spec and translate U-mode accesses; M-mode is always physical. `sfence.vma` also flushes every hart's TLB.

## Source layout
```
rv32os/
├── main.cpp            machine front end: CLI, disk image, BootInfo, run loop      (host)
├── rv32vm/             CPU (Machine, Cluster, Decoder, Executor), Bus, RAM, TLB    (host)
│   └── devices/        CLINT, UART, BlockDevice, DebugPort, RTC, SysCon            (host)
├── tools/              mkdisk + DiskImage: pack programs/*.elf into disk.img       (host)
├── platform/           hardware contract: memory map, MMIO registers, CSR numbers, BootInfo, disk layout (both)
├── kernel/             guest kernel                                                (kernel)
│   ├── KMain.cpp       boot path: init → load programs → start                     (kernel)
│   ├── Kernel.cpp      Kernel::handleTrap, guest memory access, panic              (kernel)
│   ├── arch/           boot.S, trap.S, kernel.ld, KernelHeap                       (kernel)
│   ├── common/         kernel policy constants, Logger, Stats                      (kernel)
│   ├── hal/            MMIO / CSRAccess / PhysMem + device drivers                 (kernel)
│   ├── klib/           Vector, HashMap, String, Queue, format, mem*                (kernel)
│   ├── process/        Process, ProcessManager, ELF Loader                         (kernel)
│   ├── thread/         Thread, TrapFrame                                           (kernel)
│   ├── scheduler/      Scheduler and its policies (fair, round-robin)              (kernel)
│   ├── memory/         VMM, PMM, Swap, page replacement, Sv32PageTable              (kernel)
│   ├── sync/           Futex, WaitQueue, locks, Alarm                              (kernel)
│   ├── syscall/        syscall IDs and handlers                                    (kernel)
│   └── filesystem/     VFS, on-disk filesystem, console / disk file / pipe handles (kernel)
├── user/
│   ├── lib/            start.S, syscall wrappers, minimal libc                     (user)
│   └── programs/       test programs → programs/*.elf                              (user)
├── tests/isa/          bare-metal assembly tests for the machine (-raw)            (tests)
└── scripts/            cross-compile, kernel check, test runners, user linker.ld   (build)
```

## How it runs
### Boot
```mermaid
sequenceDiagram
    participant H as Host main.cpp
    participant B as boot.S
    participant K as Kernel
    participant U as User program
    H->>H: load kernel.elf + disk.img, write BootInfo
    H->>B: pc = 0x8000_0000, a1 = BootInfo
    B->>K: stack, clear .bss, mtvec = trapEntry, kmain
    K->>K: drivers, mount filesystem, load ELF headers
    K->>U: arm timer, write satp, mret
```

### Every trap
```mermaid
sequenceDiagram
    participant U as User thread
    participant M as Machine
    participant T as trap.S
    participant K as Kernel handleTrap
    U->>M: ecall / page fault / timer / UART
    M->>T: mepc, mcause, mtval, jump to mtvec
    T->>T: save registers in the thread's TrapFrame, switch to its kernel stack
    T->>K: handleTrap
    K->>K: handle the cause, may sleep or yield to the scheduler and continue later
    K-->>T: the thread's TrapFrame
    T->>U: restore registers, mret
```

| Trap | Kernel | Resumes |
|---|---|---|
| `ecall` | `SyscallHandler`, result in `a0` | next instruction |
| page fault 12/13/15 | VMM: lazy ELF load, stack/heap growth or swap-in, then installs the Sv32 leaf; otherwise kills the process | same instruction |
| timer (5000 ticks of `mtime`) | `Scheduler::preempt`: the READY thread with the smallest vruntime takes over if it is smaller than the running one's | next or same thread |
| UART interrupt | wakes threads waiting for input | readers continue their `read` |
| RTC alarm interrupt | wakes the threads whose `sleep_ms` is over | after the syscall |
| disk interrupt | wakes the thread whose transfer finished, starts the next queued one | same place in the kernel later |
| `read`, `join`, `join_process`, `futex_wait` that must wait | the thread sleeps in a `WaitQueue`; hart idles in `wfi` if nothing can run | same place in the kernel later |
| exit_group, crash, `kill` | the process is marked killed, its sleeping threads wake up, each thread ends on its way back to U-mode | — |
| last thread exits | stats to the debug port, SysCon power off | — |

The policies are chosen in `kernel/common/SystemConfig.hpp`: `FairPolicy` or `RoundRobinPolicy` for scheduling, `ClockPolicy` or `FIFOPolicy` for page replacement.

### Multi-core
* Boot: hart 0 boots the kernel; the others park in `boot.S` until released through their `mtimecmp`, then run user threads from their own scheduler loops on their 64 KB stacks.
* Kernel threads: every thread has a 16 KB kernel stack from the kernel heap (canary at the bottom), and `switchContext` moves a hart between it and the scheduler loop.
* No big lock. Spinlocks (ticket locks, `MIE` = 0) are taken in the order process table, futex, leaves (one per shared structure), scheduler, log/UART, kernel heap; `LOCK_CHECK=1 bash build.sh` panics on a violation.
* What may wait for the disk has a `SleepLock`, taken with no spinlock held: each process's address space, then each file handle, the file system directory.
* A sleeper holds the lock of its condition until the scheduler lock has it on its wait queue, so no wake-up is lost.
* Idle: a hart with no work disarms its timer and sleeps in `wfi`; a thread becoming READY kicks idle harts by setting their `mtimecmp` to 0.
* A thread only ends itself: one on another hart notices that its process was killed at its next trap (the timer at the latest), and the last one closes the fds and frees the memory and the pid.
* `sfence.vma` is broadcast to every hart's TLB; the UART, disk and RTC interrupts go to hart 0 only.
* Stepping is deterministic: harts retire one instruction each, round-robin, on a shared bus.

### A U-mode memory access
```mermaid
flowchart LR
    VA["virtual address"] --> TLB{"TLB hit?"}
    TLB -- yes --> PA["physical address"]
    TLB -- no --> WALK["walk satp root → leaf<br/>set A / D"]
    WALK -- ok --> FILL["fill TLB"] --> PA
    WALK -- fault --> PF["page fault → kernel"]
    PF --> VMM["VMM brings page in<br/>writes leaf + sfence.vma"]
    VMM --> RETRY["retry instruction"]
```

The kernel keeps its own `PageTable` (HashMap) for swap slots, permissions and lazy loading; resident pages are mirrored into the per-process Sv32 table. ASID = pid. Eviction unmaps the page, fences it and reads the hardware D bit to decide whether to swap.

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

./rv32os programs/<a.elf> [programs/<b.elf> ...] [-logs] [-persist] [-cores N] [-ram MB] [-shuffle SEED] [-nogui] [-fbdump PATH] [-keys STR]
./rv32os -raw test.elf        # bare-metal ELF in M-mode, no kernel
```
* `-logs`: print the kernel log · `-persist`: write the disk back to `build/disk.img`
* `-cores N`: number of harts, 1..4 (default 1)
* `-ram MB`: guest RAM, 8..64 (default 8)
* `-shuffle SEED`: with several harts, stall and reorder them pseudo-randomly to find races (0, the default, is off; a seed repeats its run)
* `-nogui`: no SDL2 window · `-fbdump PATH`: write the last presented frame as a P6 PPM · `-keys STR`: type STR into the keyboard FIFO at start
* A program can take arguments: quote it with its arguments, e.g. `./rv32os "programs/doom.elf -timedemo demo1"` (argc/argv on its main stack).
* Stdin is the console; end of input makes `read` return 0.
* New program: add `user/programs/<name>.c` (only `user/lib/` available) and rebuild. Use Release unless debugging the machine.

### Syscalls 18-30
| ID | Call | Does |
|---|---|---|
| 18 | `SYS_FB_INFO` | writes `{width, height}` of the framebuffer |
| 19 | `SYS_FB_PRESENT` | copies the pixel buffer to the framebuffer and shows the frame |
| 20 | `SYS_KEY_POLL` | next key event from the keyboard FIFO |
| 21 | `SYS_KILL` | ends the process with that pid, `join_process` then reports 137; -1 for a bad or finished pid |
| 22 | `SYS_FUTEX_WAIT` | sleeps while the word at the address is the expected one: 0 when woken, -1 when it differs or the address is not aligned |
| 23 | `SYS_FUTEX_WAKE` | wakes at most that many threads sleeping on the address (of the process, or of any process in `shm_map` memory), returns how many |
| 24 | `SYS_SLEEP` | the thread sleeps for at least that many ms of real time, 0 is `SYS_YIELD`; a kill cuts it short |
| 25 | `SYS_YIELD` | lets the next ready thread run |
| 26 | `SYS_PIPE` | a 4 KB pipe, stores the read and the write fd; `read` sleeps while it is empty (0 once no write end is open), `write` sleeps until all fits (-1 once no read end is open), up to 4 KB are never interleaved; -1 past 32 pipes |
| 27 | `SYS_CREATE_PROCESS_IO` | `SYS_CREATE_PROCESS` with fds of the caller as the child's fd 0 and 1, -1 keeps the console |
| 28 | `SYS_SHM_MAP` | maps the named object (up to 1 MB, zeroed when new) at an address that is the same in every process, 0 when its size in pages differs or a limit is hit (16 objects, a quarter of the frame pool). Never swapped, not inherited, gone with its last user |
| 29 | `SYS_SHM_UNMAP` | takes the object out of the process, 0 or -1 |
| 30 | `SYS_NICE` | adds to the nice value of the process (-20..19, a lower one gets more CPU) and returns it; `create_process` children start at 0 |

IDs 6 to 8 are unused.

Wrappers: `fb_info`, `fb_present`, `key_poll`, `kill`, `futex_wait`, `futex_wake`, `sleep_ms`, `yield`, `pipe`, `create_process_io`, `shm_map`, `shm_unmap`, `nice` in `user/lib/syscall.h`.

### Synchronisation library
`user/lib/sync.h`, all on futexes: a thread enters the kernel only to sleep or to wake another one.
Across processes they work in `shm_map` memory (a futex there is one for all of them); the lock to use is a `sem_t` with 1, as the owner of a `mtx_t` is only unique inside a process.

| Type | Calls |
|---|---|
| `mtx_t` | `mtx_lock`, `mtx_trylock`, `mtx_unlock` (-1 when not the owner) |
| `cond_t` | `cond_wait`, `cond_signal`, `cond_broadcast` |
| `sem_t` | `sem_init`, `sem_wait`, `sem_trywait`, `sem_post` |
| `rwlock_t` | `rwlock_read_lock`, `rwlock_write_lock`, `rwlock_unlock` (waiting writers keep new readers out) |
| `barrier_t` | `barrier_init`, `barrier_wait` (1 in one thread per round) |

`mutex_create`, `mutex_lock` and `mutex_unlock` (`syscall.h`) work on an `mtx_t` from `malloc`, at most 65536 of them. A thread that ends releases the mutexes it holds. `malloc` and `free` are safe to call from several threads.

### Doom
Doom runs through [doomgeneric](https://github.com/ozkl/doomgeneric) (`user/doom/doomgeneric_rv32os.c`). The sources (pinned commit, into `third_party/`) and the shareware `doom1.wad` (into `build/`) are fetched, not committed.
```bash
sudo apt install libsdl2-dev     # optional: without SDL2 the build is headless (use -fbdump)
bash scripts/fetch_doom.sh       # doomgeneric + doom1.wad (DOOM_WAD=/path uses a local WAD)
bash build.sh                    # builds programs/doom.elf and packs it and the WAD into the disk
./rv32os programs/doom.elf -ram 32
```
* Needs `-ram 32`. Headless: add `-nogui -fbdump out.ppm`; `-exitafter N` (a Doom argument) quits after N frames: `./rv32os "programs/doom.elf -timedemo demo1 -exitafter 50" -ram 32 -nogui -fbdump out.ppm`.
* Controls: arrows move, Ctrl fires, Space uses/opens, Shift runs, Alt strafes, Enter and Esc for the menu, F1..F12 as in Doom.
* `scripts/run_tests.sh` runs this timedemo as a smoke test when `programs/doom.elf` exists.

## Web demo
Live at https://serenity0204.github.io/rv32os/: the same simulator compiled to WebAssembly runs the kernel and the programs in the browser.
```bash
bash build.sh                                    # kernel, programs, disk
bash web/wasm/build.sh                           # web/src/generated/rv32os.{mjs,wasm}, needs Emscripten (web/wasm/EMSDK_VERSION)
cd web && npm ci && npm run assets && npm run dev
```
* The page has a Display card (canvas) for the framebuffer; click it to send keys to the guest. Doom is in the program list when `bash scripts/fetch_doom.sh` ran before `bash build.sh` and `npm run assets` (the Pages build does this), with 32 MB RAM.
* It starts with 1 core; pick 2 to 4 under Cores to see the harts at work.
* Touch devices get on-screen controls under the Display (beside it on a phone in landscape).
* A new `user/programs/*.c` appears in the page after `bash build.sh` and `npm run assets`. Put a `// description` comment on its first line to label it.

## Testing
```bash
CORES=N bash scripts/run_tests.sh       # same with N harts (smp always uses 4)
bash scripts/run_tests.sh [names]        # every test program + test4_eof, doom, smp, stdin_idle
CORES=4 RUN_ARGS="-shuffle 1" bash scripts/run_tests.sh   # other interleavings of the harts, slower
bash scripts/run_isa_tests.sh [names]    # bare-metal ISA tests in tests/isa (optional <name>.cores)
bash scripts/compile_kernel.sh --check   # kernel compiles freestanding, no warnings
```

## Licences
doomgeneric is GPLv2 and Doom's id Software code is GPL; both are fetched by `scripts/fetch_doom.sh` into `third_party/` (git-ignored), not vendored. The shareware `doom1.wad` is downloaded into `build/` and is not committed or covered by this repository's licence.

## Example Output
`./rv32os programs/test3.elf -logs`
```
Logs:=======================================
[LOADER   ] Segment: 0x1000 Size: 32424 Flags: 5
[LOADER   ] Segment: 0x9000 Size: 4124 Flags: 6
[MMU      ] Stack Page Allocated: 0x3ffffed
[LOADER   ] Created Process 0: programs/test3.elf
[KERNEL   ] rv32os Booting...
[KERNEL   ] Simulation started...
[SCHEDULER] Switching to Thread 0 (PID 0)
[SCHEDULER] Switching to Thread 0 (PID 0)
[MMU      ] Segment Page Loaded: 0x1000
[SCHEDULER] Switching to Thread 0 (PID 0)
[MMU      ] Segment Page Loaded: 0x6000
[SCHEDULER] Switching to Thread 0 (PID 0)
[MMU      ] Segment Page Loaded: 0x8000
[SYSCALL  ] Write called by PID 0
[SYSCALL  ] Write called by PID 0
[SYSCALL  ] Write called by PID 0
[SYSCALL  ] Write called by PID 0
[KERNEL   ] Process 0 (Group Exit) terminated with code 67
[SCHEDULER] All threads terminated.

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
Total Instructions       :     432364
Kernel Instructions      :     416778
 Kernel Share: 96.40% (Kernel/Total)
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
- [X] Filesystem
- [X] Configurable Scheduling/Swap Policies
- [X] Add SDL2 (framebuffer and keyboard, Doom)
- [ ] Add Host networking
