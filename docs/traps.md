# Traps

A trap is the only way into the kernel once user code runs: a system call, a page fault, a timer or device interrupt, or a fault. This part saves the user registers, moves to the thread's own kernel stack, handles the cause, and returns to some thread. The kernel runs with interrupts off (`mstatus.MIE` = 0), so a trap is never interrupted by another. It gives up its hart only on purpose: by sleeping, yielding, being preempted at the end of a trap, or exiting.

## Where the code is

| File | Role |
|---|---|
| [kernel/arch/trap.S](../kernel/arch/trap.S) | `trapEntry`, `trapReturn` |
| [kernel/arch/switch.S](../kernel/arch/switch.S) | `switchContext` between kernel stacks |
| [kernel/arch/Trap.hpp](../kernel/arch/Trap.hpp) | C++ declarations for the assembly |
| [kernel/thread/TrapFrame.hpp](../kernel/thread/TrapFrame.hpp) | saved user registers |
| [kernel/thread/Thread.cpp](../kernel/thread/Thread.cpp) | kernel stack allocation and canary |
| [kernel/Kernel.cpp](../kernel/Kernel.cpp) | `handleTrap`, `enterUser`, `idle`, user memory access |

## The path of one trap

```mermaid
flowchart TD
    U["U-mode thread"] -- trap --> E["trapEntry: swap sp and mscratch"]
    E --> Z{"sp == 0?"}
    Z -- "yes: trap inside the kernel" --> P["kernelTrapHandler: panic"]
    Z -- no --> SV["save registers and pc in the TrapFrame,<br/>read instret, mscratch = 0,<br/>sp = thread's kernel stack"]
    SV --> H["handleTrap"]
    H --> C{"mcause"}
    C --> X["syscall, page fault,<br/>device interrupt, fatal"]
    X --> Q{"quantum over?"}
    Q -- yes --> PR["preempt: maybe switch to another thread"]
    Q -- no --> EU
    PR --> EU["enterUser: start a signal handler,<br/>end the thread if its process was killed,<br/>arm timer"]
    EU --> R["trapReturn: mscratch = frame,<br/>restore registers, mret"]
    R --> U
```

## TrapFrame and `mscratch`

The TrapFrame belongs to the thread. Its offsets are fixed in the assembly.

| Offset | Field |
|---|---|
| 0 - 127 | `regs[32]` (`x<n>` at `n * 4`) |
| 128 | `pc` |
| 132 | `kernelSp`: top of the thread's kernel stack |

`mscratch` tells where a trap came from:

| `mscratch` | Meaning |
|---|---|
| address of the current TrapFrame | user code is running |
| 0 | the kernel is running |

`trapEntry` starts with `csrrw sp, mscratch, sp`. From U-mode, `sp` now points at the frame. From the kernel, `sp` becomes 0; the code swaps back and panics with `mcause`, `mepc` and `mtval`. A trap inside the kernel is always a bug.

`trapReturn(frame)` writes the frame address to `mscratch`, loads `mepc` from the frame, restores all registers and runs `mret`.

## Kernel stacks

* Each thread has a 16 KB kernel stack from the kernel heap. A trap starts at its top.
* A thread that must wait keeps its kernel stack. `switchContext` saves `ra`, `sp` and `s0`-`s11` and moves the hart to its scheduler loop. Later the call simply returns where it was.
* Each hart also has a 64 KB boot stack, used by the scheduler loop.
* A canary word at the bottom of a thread stack is checked when the thread switches out; a damaged one panics.

## `handleTrap`

First the instructions the thread ran in U-mode are added to its process and to the statistics. Then `mcause` is dispatched.

| Cause | What happens | Resumes at |
|---|---|---|
| `ecall` from U (8) | id from `a7`, arguments from `a0`-`a5`, `SyscallHandler::dispatch`, result in `a0`, `pc += 4`; not after a successful `exec` or `sigreturn`, which have set the registers, nor when a signal interrupted the call | the next instruction, the entry of the new program, where the handler interrupted, or the same `ecall` after the handler |
| page fault (12, 13, 15) | see below | the same instruction |
| timer interrupt | nothing in the switch; handled by the quantum check after it | |
| external interrupt | the hart claims its sources from the PLIC and serves them | where it was |
| anything else | logged as an error, the process is killed (crash, exit code -1) | does not resume |

If the process was already killed, only external interrupts are handled; a syscall or fault is ignored.

**Quantum.** After the switch, if the cause was the timer or `mip.MTIP` became pending meanwhile (a long syscall), the timer is disarmed and `Scheduler::preempt` asks the policy whether a ready thread should take over. The next quantum of 5000 ticks of `mtime` is armed in `enterUser`, as late as possible.

**Page fault.** `handlePageFault` locks the address space and looks up the kernel's page table. A page that is not resident is brought in by the VMM (swap in, mapped area, stack growth, ELF segment or heap). A write to a page whose frame is shared gets a copy first ([copy-on-write](memory.md#copy-on-write)). The page is then mapped, also when it was resident already (another thread was first, or a `fork`). A bad address or a forbidden access kills the process.

**External interrupt.** The PLIC gives each device source to one hart, chosen at boot: disk to hart 0, UART to hart 1, RTC to hart 2, modulo the number of harts. The hart claims a source, calls its handler, completes it, and repeats until the claim returns 0. The handler comes first because it lowers the device's line; a source completed while its line is high pends again.

| Source | Handler |
|---|---|
| UART | the receive interrupt is masked and all console readers wake. A reader that finds nothing enables it again and sleeps |
| block device | the waiting thread wakes and the next queued transfer starts |
| RTC | the sleepers that are due wake and the alarm is set for the next one |

The handlers take their own locks, so they do not care which hart runs them. Disk reads at boot are polled; the interrupt they leave pending is taken later and finds nothing to do.

## Where a killed thread ends

A process is killed by `exit`, a crash, lack of memory or a signal with the default action (`kill`). Killing marks it and wakes its sleeping threads, except those waiting for a disk transfer or an internal lock. No thread is ever stopped from outside.

Each thread ends itself in `enterUser`, the single way back to U-mode: if its process is killed, it calls `exitThread`, which never returns. A thread running on another hart notices at its next trap, at the latest the next timer interrupt. The last thread closes the files, frees the memory and releases the process slot.

## Signal handlers

`enterUser` is also where a pending [signal](processes.md#signals) is delivered, for any kind of trap. The kernel keeps a copy of the TrapFrame in the thread and changes the frame so that `mret` enters the handler; `sigreturn` puts the copy back. The machine drops the LR reservation on a trap and on `mret` ([machine.md](machine.md)), so an `lr`/`sc` pair around a handler fails.

## Idle harts

When the scheduler loop finds nothing ready it calls `Kernel::idle`:

1. marks the hart idle and disarms its timer,
2. releases the scheduler lock and loops on `wfi` until `mip` shows an external or timer interrupt,
3. handles an external interrupt by direct call, not as a trap,
4. takes the lock back.

A trap is not wanted here: `mscratch` is 0, so it would panic. `mstatus.MIE` stays 0 and `wfi` wakes anyway. A thread becoming ready kicks idle harts by writing 0 to their `mtimecmp`.

## Instruction accounting

`trapReturn` stores, per hart, the `instret` value at which U-mode starts. `trapEntry` reads `instret` and subtracts its own instructions before the read. The difference is exactly what the thread ran in U-mode. The constants `ENTRY_INSTRUCTIONS` (37) and `EXIT_INSTRUCTIONS` (40) in [trap.S](../kernel/arch/trap.S) count the instructions on each side and must change with the code.

## Copying user memory safely

The kernel runs untranslated, so it cannot use a user pointer. It also must not trap on a bad one. It translates in software:

```mermaid
flowchart TD
    C["copyGuest(thread, address, n)"] --> L["next chunk, up to the page end:<br/>lock address space"]
    L --> R["resolvePage: find the PTE"]
    R --> V{"resident?"}
    V -- no --> F["VMM handlePageFault"]
    V -- yes --> A{"permission ok?"}
    F -- ok --> A
    F -- fail --> K["return false"]
    A -- no --> K
    A -- yes --> M["copy by physical address,<br/>unlock, continue"]
```

* `resolvePage` uses the same PTEs and fault handler as a real page fault, and copies a shared page before a write. If memory was short, the address space lock was given up for a while, and it starts again from the lookup. On a write it marks the PTE dirty, because the hardware `D` bit is not set by this path.
* The lock is held from lookup to copy, so the page cannot be evicted in between.
* The helpers built on it (`copyFromGuest`, `copyToGuest`, `loadGuestByte`, `storeGuestByte`, `storeGuestWord`, `readGuestString`) kill the current process when an address is invalid; the syscall returns -1 and the thread ends on the way out.
* `readGuestString` also returns false, without killing, when there is no terminator within the given length.
* `storeThreadWord` and `storeThreadBytes` write into a thread that is not running (program arguments) and kill nobody.

## Limits

* The kernel cannot be preempted by an interrupt. A long syscall delays timer and device interrupts until it returns or sleeps.
* A device source always goes to the same hart. While that hart is in the kernel, its interrupt waits.
* A kernel stack overflow is detected only when the thread switches out.
* A trap in the kernel is not recoverable.
