# Boot

This part takes the system from "a kernel ELF and a disk image on the host" to the first instruction of a user program, and later powers the machine off. The host side plays the role of firmware: it loads the kernel into RAM, leaves a small description of the run there, and starts every hart in M-mode. The kernel then builds itself up on hart 0, loads the programs from disk, releases the other harts, and each hart enters its scheduler loop.

## Where the code is

| File | Role |
|---|---|
| [main.cpp](../main.cpp) | `writeBootInfo`, `runKernel`: load `kernel.elf`, set registers |
| [platform/BootInfo.hpp](../platform/BootInfo.hpp) | the structure passed to the kernel |
| [kernel/arch/boot.S](../kernel/arch/boot.S) | `_start`: stacks, `.bss`, `mtvec`, static constructors, parking |
| [kernel/arch/kernel.ld](../kernel/arch/kernel.ld) | memory layout of the kernel |
| [kernel/KMain.cpp](../kernel/KMain.cpp) | `kmain`, `ksecondary`, drivers, program loading |
| [kernel/Kernel.cpp](../kernel/Kernel.cpp) | `initKernelSubsystem`, `enterUser`, `shutdown` |
| [kernel/scheduler/Scheduler.cpp](../kernel/scheduler/Scheduler.cpp) | the per-hart loop |
| [kernel/process/Loader.cpp](../kernel/process/Loader.cpp) | turns an ELF file into a process |

## Sequence

```mermaid
sequenceDiagram
    participant H as Host main.cpp
    participant S as boot.S (all harts)
    participant K as Kernel on hart 0
    participant X as Harts 1..3
    participant U as User thread

    H->>H: build the board, load disk.img, add programs
    H->>H: write BootInfo at the top of RAM, copy kernel.elf
    H->>S: pc = entry, a0 = hart id, a1 = BootInfo
    S->>X: harts 1..3: own stack, wfi until released
    S->>K: hart 0: stack, clear .bss, mtvec, static constructors
    K->>K: drivers, read BootInfo, subsystems, mount disk
    K->>K: load each program (create process, main thread READY)
    K->>X: smpRelease = 1, wake through mtimecmp
    X->>X: ksecondary, scheduler loop
    K->>K: scheduler loop, pick a thread
    K->>K: satp, switchContext to the thread's kernel stack
    K->>U: threadEntry, arm timer, trapReturn, mret
    U->>K: instruction page fault on the first fetch
    K->>U: page loaded and mapped, instruction runs
```

## BootInfo

The host writes this at the highest aligned address where it fits in RAM.

| Field | Meaning |
|---|---|
| `magic` | `0x544F4F42` ("BOOT") |
| `ramBase`, `ramSize` | where RAM is and how big |
| `flags` | bit 0: kernel logs on (`-logs`) |
| `numPrograms`, `numHarts` | how many programs and harts |
| `names[8][128]` | program paths on disk, with arguments, in launch order |

It lies inside the user frame pool, so the kernel copies it before it hands out any frame. If the magic is wrong, the kernel uses 8 MB, one hart and no programs. Out-of-range values are clamped.

## `_start` on hart 0

1. `sp` = `_kstack_top` (`0x80400000`).
2. Zero `.bss`.
3. `mtvec` = `trapEntry`, `mscratch` = 0 (0 marks "in the kernel", see [traps.md](traps.md)).
4. Call every static constructor listed in `.init_array`. The kernel has no C runtime, so nothing else would.
5. `kmain(hartid, bootInfo)`.

Harts 1 to 3 take `sp = _kstack_top - hart * 64K`, set `mtvec` and `mscratch`, enable only the timer bit in `mie` and sleep in `wfi` until the word `smpRelease` is non-zero. `mstatus.MIE` stays 0, so waking them takes no trap.

## Kernel memory layout

From [kernel.ld](../kernel/arch/kernel.ld):

| Region | Content |
|---|---|
| `0x80000000` | `.text` (`_start` first), `.rodata`, `.init_array`, `.data`, `.bss` |
| next, page aligned | page table pool: 168 pages for the hardware page tables |
| up to `0x803C0000` | kernel heap |
| `0x803C0000` - `0x80400000` | four 64 KB hart stacks |
| `0x80400000` - end of RAM | user frame pool (4 MB at the default 8 MB), BootInfo at the top at boot |

The linker script fails the build if less than 1 MB is left for the heap.

## `kmain`

`kmain` runs three steps: `init`, `loadBootPrograms`, `start`.

**Drivers** (`initMachine`). Creates the HAL and registers a driver for the block device, SysCon, UART, CLINT, RTC, debug port, framebuffer and keyboard. The block driver reads the disk size and enables the completion interrupt. The logger and statistics are attached to the debug port.

**Subsystems** (`Kernel::initKernelSubsystem`), in order:

| Object | Purpose |
|---|---|
| `PhysicalMemoryManager` | free list of user frames |
| `ProcessManager` | 8 process slots |
| `Scheduler` | ready queue, fair policy |
| `SyscallHandler`, `VirtualMemoryManager` | syscalls, paging |
| Clock page replacement | chooses eviction victims |
| `StubFileSystem` | mounted now; panics if the disk has no filesystem |
| `SwapManager` | the last 2048 blocks of the disk |

The policies are chosen in [SystemConfig.hpp](../kernel/common/SystemConfig.hpp). After this the kernel notes the number of harts and sends `kprintf` to the UART.

**Boot programs.** For each name in BootInfo, the loader:

1. splits it at spaces into `argv` (there is no quoting),
2. opens `argv[0]` on the disk and checks the ELF header (RV32, little-endian, no segment in page 0),
3. claims a process slot and records the loadable segments. No program bytes are read yet,
4. creates the main thread at the entry point,
5. pushes the argument strings and the `argv` array on its stack (this allocates the first stack pages),
6. puts the thread on the ready queue.

If one program fails to load, the kernel prints a message and powers off with code 1. Interrupts are not enabled yet and there is no thread to put to sleep, so disk reads at this stage poll the device.

**`start`.** If no thread is ready it shuts down at once. Otherwise it sets `mstatus.MPP` to U, enables the timer and external interrupts in `mie`, sets `smpRelease`, wakes the other harts by writing 0 to their `mtimecmp`, and calls `Scheduler::run`. The secondary harts run `ksecondary`: the same `MPP` setting, `mie` with the timer only (device interrupts go to hart 0), then the same loop.

## The scheduler loop and the first user instruction

Each hart runs `Scheduler::run` on its boot stack for the rest of the run.

```mermaid
flowchart TD
    P{"a READY thread?"} -- yes --> S["switchInto: set satp,<br/>switchContext to its kernel stack"]
    S --> B["thread sleeps, yields or ends"] --> P
    P -- no --> W{"can anything still<br/>wake a thread?"}
    W -- yes --> I["idle: wfi"] --> P
    W -- no --> L{"any live thread?"}
    L -- no --> OK["shutdown(0)"]
    L -- yes --> DL["report deadlock, shutdown(1)"]
```

A new thread's saved context points at `threadEntry`. It releases the scheduler lock, calls `enterUser` (which arms the 5000-tick quantum timer) and `trapReturn`, which ends in `mret` to the ELF entry. Nothing of the program is mapped, so the first fetch faults. The kernel reads that page from the file, maps it and returns to the same instruction. That is the first user instruction; it is in [start.S](../user/lib/start.S), which sets `tp`, calls `main` and then `exit`.

## Powering off

Every power off is a write to SysCon. The value becomes the exit code of `./rv32os`.

| Case | Exit code | What is printed |
|---|---|---|
| all threads ended | 0 | kernel statistics, then machine counters |
| deadlock: every live thread blocked and nothing can wake one | 1 | the blocked threads on the console, then statistics |
| kernel panic | 1 | the panic message on stderr |
| a boot program cannot be loaded | 1 | `Create Process with filename: ... failed.` |
| window closed (host side) | 0 | what was collected so far |

The exit codes of user programs do not become the exit code of the machine; they appear in the log.

Before it declares a deadlock, a hart checks that no thread waits for console input, no thread sleeps on the clock, the disk is idle and no other hart is running a thread. A panic writes its message straight to the debug port without using the heap; meanwhile other harts cannot write to that port.

## Limits

* At most 8 boot programs, 8 processes and 4 harts.
* The kernel and disk paths are fixed when the machine is built.
* The kernel never unmounts anything; disk changes are kept only with `-persist`.
