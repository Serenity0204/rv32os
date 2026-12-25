# Source layout

Where everything in the repository is and what it does. There are three kinds of code: the **host** machine (C++ compiled for your computer), the **guest** kernel and user programs (cross-compiled for RV32), and the **web** front end (TypeScript). [platform/](../platform/) is shared by host and guest. See [machine.md](machine.md), [boot.md](boot.md), [traps.md](traps.md) and [web.md](web.md) for how the parts work.

```mermaid
flowchart LR
    platform --> rv32vm
    platform --> kernel
    platform --> tools
    rv32vm --> main["main.cpp"]
    tools --> main
    rv32vm --> webwasm["web/wasm"]
    user["user/lib + user/programs"] --> disk["disk.img"]
    tools --> disk
    kernel --> elf["kernel.elf"]
    main -. loads .-> elf
    main -. loads .-> disk
```

## Top level

| Path | What it is |
|---|---|
| [README.md](../README.md) | overview and usage |
| [CMakeLists.txt](../CMakeLists.txt) | builds the machine and `mkdisk`, and drives the guest builds and the disk image |
| [build.sh](../build.sh), [clean.sh](../clean.sh) | clean build (Release by default, keeps a fetched WAD); remove build output |
| [main.cpp](../main.cpp) | host front end of the machine |
| [Display.cpp](../Display.cpp), [Display.hpp](../Display.hpp) | SDL2 window for framebuffer and keyboard; empty stubs without SDL2 |
| [.gitignore](../.gitignore) | ignored build output and fetched sources |
| `.github/`, `docs/`, `kernel/`, `platform/`, `rv32vm/`, `scripts/`, `tests/`, `tools/`, `user/`, `web/` | described below |

Not in git but created by builds: `build/` (`kernel.elf`, `disk.img`), `programs/*.elf`, the `rv32os` binary and `third_party/` (Doom).

## platform/ (hardware contract)

| File | Content |
|---|---|
| [Platform.hpp](../platform/Platform.hpp) | memory map, device registers, key codes, sizes |
| [CSR.hpp](../platform/CSR.hpp) | privilege modes, CSR numbers, bits, trap causes, Sv32 PTE bits |
| [FDT.hpp](../platform/FDT.hpp) | device tree format |
| [DiskLayout.hpp](../platform/DiskLayout.hpp) | superblock, directory entry, disk regions |

## rv32vm/ (host machine)

| File | Content |
|---|---|
| [Cluster](../rv32vm/Cluster.cpp) ([hpp](../rv32vm/Cluster.hpp)) | harts on one bus, stepping and idling |
| [Machine](../rv32vm/Machine.cpp) ([hpp](../rv32vm/Machine.hpp)) | one hart: traps, CSRs, address translation |
| [Executor](../rv32vm/Executor.cpp) ([hpp](../rv32vm/Executor.hpp)) | instruction semantics |
| [Decoder](../rv32vm/Decoder.cpp) ([hpp](../rv32vm/Decoder.hpp)) | opcodes and immediates |
| [TLB](../rv32vm/TLB.cpp) ([hpp](../rv32vm/TLB.hpp)) | ASID-tagged translation cache |
| [Bus](../rv32vm/Bus.cpp) ([hpp](../rv32vm/Bus.hpp)) | physical address routing |
| [Memory](../rv32vm/Memory.cpp) ([hpp](../rv32vm/Memory.hpp)) | RAM |
| [RegFile](../rv32vm/RegFile.cpp) ([hpp](../rv32vm/RegFile.hpp)) | integer registers |
| [MachineLog.hpp](../rv32vm/MachineLog.hpp) | `HWLOG`: the log of what the hardware does, for `-hwlogs` |
| [Utils.hpp](../rv32vm/Utils.hpp) | bit helpers |

Each device in [rv32vm/devices/](../rv32vm/devices/) is a `.cpp` and `.hpp` pair: `SysCon`, `CLINT`, `PLIC`, `UART`, `BlockDevice`, `DebugPort`, `RTC`, `Framebuffer`, `Keyboard`.

## tools/

| File | Content |
|---|---|
| [DiskImage.cpp](../tools/DiskImage.cpp), [DiskImage.hpp](../tools/DiskImage.hpp) | create and edit disk images on the host |
| [DeviceTree.cpp](../tools/DeviceTree.cpp), [DeviceTree.hpp](../tools/DeviceTree.hpp) | build the machine's device tree |
| [mkdisk.cpp](../tools/mkdisk.cpp) | command that packs files into an image |

## kernel/

Freestanding C++17, no standard library. A `.hpp` without a `.cpp` below is header only.

| File | Content |
|---|---|
| [KMain.cpp](../kernel/KMain.cpp) | boot path |
| [Kernel.cpp](../kernel/Kernel.cpp), [Kernel.hpp](../kernel/Kernel.hpp) | trap dispatch, idle, shutdown, user memory access, the global subsystem objects |
| [KernelPanic.hpp](../kernel/KernelPanic.hpp) | `PANIC` |

### kernel/arch/

| File | Content |
|---|---|
| [boot.S](../kernel/arch/boot.S) | `_start` |
| [trap.S](../kernel/arch/trap.S) | trap entry and return |
| [switch.S](../kernel/arch/switch.S) | kernel context switch |
| [Trap.hpp](../kernel/arch/Trap.hpp) | declarations shared with the assembly |
| [kernel.ld](../kernel/arch/kernel.ld) | kernel memory layout |
| [KernelHeap](../kernel/arch/KernelHeap.cpp) ([hpp](../kernel/arch/KernelHeap.hpp)) | slab allocator behind `new` and `delete` |

### kernel/common/

| File | Content |
|---|---|
| [Common.hpp](../kernel/common/Common.hpp) | limits and address space layout |
| [SystemConfig.hpp](../kernel/common/SystemConfig.hpp) | which filesystem, replacement and scheduling policy |
| [KernelAlias.hpp](../kernel/common/KernelAlias.hpp) | short names such as `K_VMM` |
| [Logger.hpp](../kernel/common/Logger.hpp) | `LOG` to the debug port: the kernel log, one source tag per part of the kernel ([table](machine.md#kernel-log)) |
| [Stats.hpp](../kernel/common/Stats.hpp) | per-hart counters and the summary |

### kernel/hal/ (drivers)

| File | Content |
|---|---|
| [HAL.hpp](../kernel/hal/HAL.hpp), [Device.hpp](../kernel/hal/Device.hpp), [DeviceMap.hpp](../kernel/hal/DeviceMap.hpp) | driver registry, base class |
| [DeviceTree](../kernel/hal/DeviceTree.cpp) ([hpp](../kernel/hal/DeviceTree.hpp)) | reads the device tree at boot |
| [MMIO.hpp](../kernel/hal/MMIO.hpp), [CSRAccess.hpp](../kernel/hal/CSRAccess.hpp), [PhysMem.hpp](../kernel/hal/PhysMem.hpp) | register access, CSR and `sfence.vma`, physical memory copies |
| [BlockDriver](../kernel/hal/BlockDriver.cpp) ([hpp](../kernel/hal/BlockDriver.hpp)) | request queue; polls at boot, sleeps afterwards |
| [UARTDriver](../kernel/hal/UARTDriver.cpp) ([hpp](../kernel/hal/UARTDriver.hpp)) | console bytes and receive interrupt |
| [CLINTDriver](../kernel/hal/CLINTDriver.cpp) ([hpp](../kernel/hal/CLINTDriver.hpp)) | time, timer, waking harts |
| [PLICDriver](../kernel/hal/PLICDriver.cpp) ([hpp](../kernel/hal/PLICDriver.hpp)) | device interrupts: routing to harts, claim and complete |
| [RTCDriver](../kernel/hal/RTCDriver.cpp) ([hpp](../kernel/hal/RTCDriver.hpp)) | milliseconds and alarm |
| [SysConDriver](../kernel/hal/SysConDriver.cpp) ([hpp](../kernel/hal/SysConDriver.hpp)) | power off |
| [DebugPortDriver](../kernel/hal/DebugPortDriver.cpp) ([hpp](../kernel/hal/DebugPortDriver.hpp)) | log, statistics and panic channels |
| [FramebufferDriver](../kernel/hal/FramebufferDriver.cpp) ([hpp](../kernel/hal/FramebufferDriver.hpp)) | copy and present |
| [KeyboardDriver](../kernel/hal/KeyboardDriver.cpp) ([hpp](../kernel/hal/KeyboardDriver.hpp)) | key events |

### kernel/klib/ (the kernel's small standard library)

| File | Content |
|---|---|
| [Vector.hpp](../kernel/klib/Vector.hpp), [Queue.hpp](../kernel/klib/Queue.hpp), [HashMap.hpp](../kernel/klib/HashMap.hpp), [Hash.hpp](../kernel/klib/Hash.hpp) | containers and hashing |
| [String](../kernel/klib/String.cpp) ([hpp](../kernel/klib/String.hpp)) | string class |
| [Format](../kernel/klib/Format.cpp) ([hpp](../kernel/klib/Format.hpp)) | number formatting, `kprintf` |
| [Mem](../kernel/klib/Mem.cpp) ([hpp](../kernel/klib/Mem.hpp)) | memory copy and set |
| [Utility.hpp](../kernel/klib/Utility.hpp) | `min`, `max` and other helpers |

### kernel/process/, thread/, scheduler/

| File | Content |
|---|---|
| [Process](../kernel/process/Process.cpp) ([hpp](../kernel/process/Process.hpp)) | address space, threads, file descriptors, heap break, mappings |
| [ProcessManager](../kernel/process/ProcessManager.cpp) ([hpp](../kernel/process/ProcessManager.hpp)) | process slots, ending processes and threads |
| [Loader](../kernel/process/Loader.cpp) ([hpp](../kernel/process/Loader.hpp)), [ELFDefs.hpp](../kernel/process/ELFDefs.hpp) | ELF loading and program arguments |
| [Thread](../kernel/thread/Thread.cpp) ([hpp](../kernel/thread/Thread.hpp)) | thread control block and kernel stack |
| [ThreadQueue](../kernel/thread/ThreadQueue.cpp) ([hpp](../kernel/thread/ThreadQueue.hpp)) | FIFO linked through the threads |
| [TrapFrame.hpp](../kernel/thread/TrapFrame.hpp), [Context.hpp](../kernel/thread/Context.hpp) | saved user registers, saved kernel registers |
| [Scheduler](../kernel/scheduler/Scheduler.cpp) ([hpp](../kernel/scheduler/Scheduler.hpp)) | per-hart loop, preemption, yield |
| [SchedulingPolicy](../kernel/scheduler/SchedulingPolicy.cpp) ([hpp](../kernel/scheduler/SchedulingPolicy.hpp)) | fair and round-robin policies |

### kernel/memory/

| File | Content |
|---|---|
| [VirtualMemoryManager](../kernel/memory/VirtualMemoryManager.cpp) ([hpp](../kernel/memory/VirtualMemoryManager.hpp)) | page faults, eviction, out of memory |
| [BuddyAllocator](../kernel/memory/BuddyAllocator.cpp) ([hpp](../kernel/memory/BuddyAllocator.hpp)) | physical pages in power-of-two blocks, a kernel and a user zone |
| [PhysicalMemoryManager](../kernel/memory/PhysicalMemoryManager.cpp) ([hpp](../kernel/memory/PhysicalMemoryManager.hpp)) | user frames and their owners |
| [PTE.hpp](../kernel/memory/PTE.hpp), [Segment.hpp](../kernel/memory/Segment.hpp) | software page table entry, ELF segment |
| [Sv32PageTable](../kernel/memory/Sv32PageTable.cpp) ([hpp](../kernel/memory/Sv32PageTable.hpp)) | hardware page tables |
| [PageReplacementPolicy](../kernel/memory/PageReplacementPolicy.cpp) ([hpp](../kernel/memory/PageReplacementPolicy.hpp)) | Clock and FIFO |
| [SwapManager](../kernel/memory/SwapManager.cpp) ([hpp](../kernel/memory/SwapManager.hpp)) | swap slots on disk |
| [SharedMemory](../kernel/memory/SharedMemory.cpp) ([hpp](../kernel/memory/SharedMemory.hpp)) | named shared objects |
| [MappedArea.hpp](../kernel/memory/MappedArea.hpp) | one `mmap` area of a process |

### kernel/sync/, syscall/, filesystem/

| File | Content |
|---|---|
| [Spinlock](../kernel/sync/Spinlock.cpp) ([hpp](../kernel/sync/Spinlock.hpp)) | ticket locks, lock order, `LOCK_CHECK` |
| [SleepLock](../kernel/sync/SleepLock.cpp) ([hpp](../kernel/sync/SleepLock.hpp)) | lock held across disk I/O |
| [WaitQueue](../kernel/sync/WaitQueue.cpp) ([hpp](../kernel/sync/WaitQueue.hpp)) | sleeping and waking |
| [Futex](../kernel/sync/Futex.cpp) ([hpp](../kernel/sync/Futex.hpp)) | wait on a user word |
| [Alarm](../kernel/sync/Alarm.cpp) ([hpp](../kernel/sync/Alarm.hpp)) | `sleep_ms` |
| [SyscallDefinition.hpp](../kernel/syscall/SyscallDefinition.hpp) | syscall numbers |
| [SyscallHandler](../kernel/syscall/SyscallHandler.cpp) ([hpp](../kernel/syscall/SyscallHandler.hpp)) | one handler per syscall |
| [VFSInterface](../kernel/filesystem/VFSInterface.cpp) ([hpp](../kernel/filesystem/VFSInterface.hpp)) | filesystem interface |
| [StubFileSystem](../kernel/filesystem/StubFileSystem.cpp) ([hpp](../kernel/filesystem/StubFileSystem.hpp)) | the flat on-disk filesystem |
| [FileHandleInterface.hpp](../kernel/filesystem/FileHandleInterface.hpp) | reference-counted open file |
| [ConsoleHandle](../kernel/filesystem/ConsoleHandle.cpp) ([hpp](../kernel/filesystem/ConsoleHandle.hpp)), [DiskFileHandle](../kernel/filesystem/DiskFileHandle.cpp) ([hpp](../kernel/filesystem/DiskFileHandle.hpp)), [Pipe](../kernel/filesystem/Pipe.cpp) ([hpp](../kernel/filesystem/Pipe.hpp)) | console, file and pipe ends |

## user/

### user/lib/ (the C library linked into every program)

| File | Content |
|---|---|
| [start.S](../user/lib/start.S) | program entry: call `main`, then `exit`; the return stub of signal handlers |
| [syscall.c](../user/lib/syscall.c), [syscall.h](../user/lib/syscall.h), [sysdef.h](../user/lib/sysdef.h) | syscall wrappers and the `ecall` macros |
| [sync.c](../user/lib/sync.c), [sync.h](../user/lib/sync.h) | mutex, condition variable, semaphore, rwlock, barrier on futexes |
| [stdio.c](../user/lib/stdio.c), [file.c](../user/lib/file.c), [stdio.h](../user/lib/stdio.h) | console helpers, `FILE*`, printf and scanf |
| [stdlib.c](../user/lib/stdlib.c), [stdlib.h](../user/lib/stdlib.h) | `malloc` family, `abs`, `atoi`, `atof`, `abort` |
| [string.c](../user/lib/string.c), [string.h](../user/lib/string.h), [strings.h](../user/lib/strings.h) | memory and string functions |
| [ctype.c](../user/lib/ctype.c), [ctype.h](../user/lib/ctype.h), [math.c](../user/lib/math.c), [math.h](../user/lib/math.h) | character classes, small software math |
| [assert.h](../user/lib/assert.h), [errno.h](../user/lib/errno.h), [fcntl.h](../user/lib/fcntl.h), [inttypes.h](../user/lib/inttypes.h), [limits.h](../user/lib/limits.h), [stdbool.h](../user/lib/stdbool.h), [stddef.h](../user/lib/stddef.h), [stdint.h](../user/lib/stdint.h), [unistd.h](../user/lib/unistd.h), [sys/stat.h](../user/lib/sys/stat.h), [sys/types.h](../user/lib/sys/types.h) | headers the programs and Doom expect |

### user/programs/

Each file becomes `programs/<name>.elf`. They are both demos and regression tests; [user-programs.md](user-programs.md#test-programs) lists what each one tests.

### user/doom/

[doomgeneric_rv32os.c](../user/doom/doomgeneric_rv32os.c) is the platform layer that runs doomgeneric on this OS. The Doom sources are fetched, not committed.

## scripts/

| Script | Content |
|---|---|
| [compile.sh](../scripts/compile.sh) | one user program plus `user/lib` into `programs/<name>.elf` |
| [linker.ld](../scripts/linker.ld) | user program layout: starts at `0x1000`, code and data segments |
| [compile_kernel.sh](../scripts/compile_kernel.sh) | builds `kernel.elf`; `--check` only compiles; any warning fails |
| [compile_doom.sh](../scripts/compile_doom.sh) | builds `programs/doom.elf` |
| [fetch_doom.sh](../scripts/fetch_doom.sh) | fetches doomgeneric at a pinned commit and the shareware WAD |
| [run_tests.sh](../scripts/run_tests.sh) | regression tests on the test programs |
| [run_isa_tests.sh](../scripts/run_isa_tests.sh) | bare-metal tests of the machine |
| [bench.sh](../scripts/bench.sh) | throughput table; save and compare test outputs |

## tests/isa/

Assembly tests for the machine, run with `-raw`. [common.h](../tests/isa/common.h) is the harness and [link.ld](../tests/isa/link.ld) the layout. The tests: [access_fault](../tests/isa/access_fault.S), [atomic](../tests/isa/atomic.S), [csr](../tests/isa/csr.S), [illegal](../tests/isa/illegal.S), [misaligned](../tests/isa/misaligned.S), [privilege](../tests/isa/privilege.S), [smp](../tests/isa/smp.S) (core count in [smp.cores](../tests/isa/smp.cores)), [sv32](../tests/isa/sv32.S), [timer](../tests/isa/timer.S), [uart](../tests/isa/uart.S) (input in [uart.in](../tests/isa/uart.in)).

## web/

See [web.md](web.md).

| Path | Content |
|---|---|
| [index.html](../web/index.html), [src/style.css](../web/src/style.css) | page and styles |
| [package.json](../web/package.json), [package-lock.json](../web/package-lock.json) | npm scripts and dependencies |
| [vite.config.ts](../web/vite.config.ts), [tsconfig.json](../web/tsconfig.json), [.gitignore](../web/.gitignore) | build, test and type settings; ignored output |
| [src/main.ts](../web/src/main.ts), [src/env.d.ts](../web/src/env.d.ts) | page entry; module types |
| [src/sim/](../web/src/sim/) | `driver`, `runner`, `protocol`, `sim.worker`, `client`, `programs`, `bytes` |
| [src/ui/](../web/src/ui/) | `controls`, `picker`, `terminal`, `lineDiscipline`, `display`, `keymap`, `keyLatch`, `touchPad`, `hero`, `status`, `hartStrip`, `results`, `tabs` |
| [src/views/](../web/src/views/) | result tabs: `cpuShare`, `machineStats`, `harts`, `kernelLog`, `cliReport`, listed in `registry` |
| [src/lib/](../web/src/lib/) | `dom`, `format`, `parseStats`, `pie`, `harts` helpers |
| [scripts/](../web/scripts/) | `gen-assets.mjs` (OS files for the site), `extract-tests.mjs` (test cases from `run_tests.sh`) |
| [tests/](../web/tests/) | Vitest specs: `web`, `parity`, `worker` run the machine; `bytes`, `harts`, `keyLatch`, `keymap`, `lineDiscipline`, `parseStats`, `pie`, `views` test UI helpers; shared setup in `helpers.ts` |
| [wasm/](../web/wasm/) | `WebMachine.cpp`, `HostIO.cpp`/`.hpp`, `build.sh`, `EMSDK_VERSION` |

## .github/workflows/

| File | Content |
|---|---|
| [ci.yml](../.github/workflows/ci.yml) | build, regression tests on 1 and 4 harts, shuffled race tests, ISA tests |
| [pages.yml](../.github/workflows/pages.yml) | web build and tests, deploy to GitHub Pages |

## docs/

One page per part: [machine](machine.md), [boot](boot.md), [traps](traps.md), [processes](processes.md), [memory](memory.md), [synchronization](synchronization.md), [filesystem](filesystem.md), [syscalls](syscalls.md), [user-programs](user-programs.md), [web](web.md), and this page.
