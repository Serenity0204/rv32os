# Processes, threads and scheduling

This part runs programs. It loads an ELF file into a process, gives the process up to five threads, shares the harts between all of them, and takes everything back when they end.

| Piece | Code |
|---|---|
| Process, its thread and fd tables | [Process.hpp](../kernel/process/Process.hpp), [Process.cpp](../kernel/process/Process.cpp) |
| Process slots, exit, kill and signals | [ProcessManager.cpp](../kernel/process/ProcessManager.cpp) |
| ELF loader and arguments | [Loader.cpp](../kernel/process/Loader.cpp) |
| Thread | [Thread.hpp](../kernel/thread/Thread.hpp), [TrapFrame.hpp](../kernel/thread/TrapFrame.hpp), [Context.hpp](../kernel/thread/Context.hpp) |
| Trap entry and context switch | [trap.S](../kernel/arch/trap.S), [switch.S](../kernel/arch/switch.S) |
| Scheduler and policies | [Scheduler.cpp](../kernel/scheduler/Scheduler.cpp), [SchedulingPolicy.cpp](../kernel/scheduler/SchedulingPolicy.cpp) |
| Sleeping | [WaitQueue.cpp](../kernel/sync/WaitQueue.cpp), [Alarm.cpp](../kernel/sync/Alarm.cpp) |
| System calls | [SyscallHandler.cpp](../kernel/syscall/SyscallHandler.cpp) |

## Process

A process is what its threads share.

| Shared by the threads | Note |
|---|---|
| address space | software and Sv32 page tables, ELF segments, program break, [`mmap` areas](memory.md#mmap-and-munmap), see [memory.md](memory.md) |
| fd table | 1024 entries, 0 to 2 start as the console |
| executable | kept open, because pages are loaded from it on demand |
| nice value | the scheduling weight of each of its threads |
| signal settings | default, ignore or a handler for each [signal](#signals) |
| state for ending | killed flag, exit code, reason (exit, crash or kill) |

### Slots and pids

There are 8 process slots, made at boot. The pid is the slot number. A new process takes the lowest free slot, so pids are reused. The exit code of a finished process is kept until its slot is taken again.

## Loading a program

Programs come from the command line (at most 8, started in order), from `create_process` and `create_process_io`, or from [`exec`](#exec).

1. The command line is split at spaces into the path and the arguments. There is no quoting.
2. The file is opened and checked: ELF, 32 bit, little endian, RISC-V.
3. The `PT_LOAD` segments are read. A segment in page 0 is refused, and the entry point must lie in an executable segment. No page is read yet.
4. A free process slot is claimed, gets the segments, and the main thread is made.
5. The arguments are written to the main stack.
6. The thread becomes READY.

### Arguments

The strings go to the top of the main stack, followed below by the NULL-terminated array of pointers. `sp` is aligned to 16 bytes, `a0` is `argc` and `a1` is `argv`. [start.S](../user/lib/start.S) calls `main` with them and passes its return value to `exit`.

A boot command line holds at most 127 characters, one given to `create_process` or `exec` at most 128.

A failed load returns -1. If a program named on the command line fails to load, the machine halts with exit code 1.

## `fork`

`fork` makes a second process that continues where the caller is. It is allowed for the main thread only ([ProcessManager.cpp](../kernel/process/ProcessManager.cpp)).

1. A free slot other than 0 is claimed, the same way the loader does it.
2. The child takes another reference to the executable and to every open file.
3. With the parent's and then the child's address space lock held, the page table, segments, mapped areas (each with its reference to a file), program break and page count are copied. Frames and swap slots get a second user ([copy-on-write](memory.md#copy-on-write)), and shared memory objects learn about the child. Before this, the kernel checks that it has the memory for the child's page table: running out in the middle would be a panic.
4. The child's main thread gets the registers of the caller, `a0` = 0 and the `pc` after the `ecall`, and a kernel stack of its own. It gets the [signal](#signals) settings and, when the caller is in a handler, is in it too. No signal is pending.
5. The thread becomes READY.

A child that is killed before it first runs ends like any other thread. A parent killed during the call does not affect the child. If a step fails, the child gives back what it took and `fork` returns -1.

## `exec`

`exec` runs another program in the calling process ([Loader.cpp](../kernel/process/Loader.cpp)). It is allowed for the main thread only, once all other threads have ended; only that thread could make a new one.

1. Steps 1 to 3 of [loading](#loading-a-program). They change nothing, so a failure returns -1 to the old program.
2. No way back from here. The memory is freed as at the end of a process, shared memory and mappings included, and the executable, segments, program break and name are replaced. Finished threads give up their slots.
3. The registers are zeroed, `pc` is the entry point and `sp` the top of the main stack. The arguments are written as for a new program. If there is no memory for them, the process ends.

The pid, the fds, the nice value and the statistics stay, and so does whoever waits in `join_process`. Signals with a handler go back to the default, ignored ones stay ignored, pending ones stay pending. The page tables are emptied and the TLB entries of the pid flushed, so the same `satp` leads to the new program. A kill during the call takes effect on the way out, as usual.

With `fork` and [`dup2`](syscalls.md#34-dup2), `exec` starts a program with any fds: see [process I/O](filesystem.md#process-io).

## Threads

A process has at most 5 threads, the main thread included. The thread id is its slot in the process, 0 to 4.

| Thread | Stack size | Stack top |
|---|---|---|
| 0 (main) | 16 MB | `0x0400_0000` |
| 1 | 4 MB - 4 KB | `0x02FF_F000` |
| 2 | 4 MB - 4 KB | `0x02BF_F000` |
| 3 | 4 MB - 4 KB | `0x027F_F000` |
| 4 | 4 MB - 4 KB | `0x023F_F000` |

`thread_create` starts the thread in a wrapper in [syscall.c](../user/lib/syscall.c), so returning from the thread function ends only that thread.

A new thread takes the slot of a joined, finished thread if there is one, otherwise a never used slot, otherwise the slot of a finished thread nobody joined (its exit code is then lost).

Each thread also has a 16 KB kernel stack from the kernel heap, with a canary at its low end. The scheduler checks the canary every time the thread leaves the hart and panics if it was overwritten.

## States

```mermaid
stateDiagram-v2
    [*] --> NEW
    NEW --> READY : created
    READY --> RUNNING : picked by a hart
    RUNNING --> READY : quantum over or yield
    RUNNING --> BLOCKED : has to wait
    BLOCKED --> READY : woken
    RUNNING --> TERMINATED : thread ends
    TERMINATED --> [*]
```

A thread blocks in `read` (console or pipe), `write` (full pipe), `thread_join`, `join_process`, `futex_wait`, `sleep_ms`, on a disk transfer, and on a kernel sleep lock. A kill wakes a sleeping thread at once, except from a disk transfer or a sleep lock; a [signal](#signals) with a handler wakes it from the same sleeps.

## Traps and the context switch

Two different sets of registers are saved.

| Saved | When | Where |
|---|---|---|
| all user registers and `pc` (`TrapFrame`) | every trap from U-mode, by `trap.S` | the thread's TCB |
| `ra`, `sp`, `s0` to `s11` (`Context`) | when a thread stops inside the kernel, by `switchContext` in `switch.S` | the thread's TCB |

`trap.S` continues on the thread's own kernel stack. A thread that has to wait in the middle of a system call or page fault therefore just calls `switchContext`, and later returns from that call where it left off. The kernel runs with interrupts off and is never preempted: a timer that expires during kernel work takes effect on the way out.

## Scheduler loop

Each hart runs its own loop on its boot stack. All harts share one ready queue.

```mermaid
flowchart TD
    P["policy picks a READY thread"] --> Q{"found one?"}
    Q -- yes --> S["set satp, switchContext to the thread"]
    S --> B["thread blocks, yields, is preempted or ends"]
    B --> P
    Q -- no --> D{"can anything still wake a thread?"}
    D -- yes --> I["idle in wfi"]
    I --> P
    D -- no --> A{"any thread left?"}
    A -- no --> OFF["power off, exit code 0"]
    A -- yes --> DL["report deadlock, power off, exit code 1"]
```

An idle hart disarms its timer and sleeps in `wfi`. A thread that becomes READY wakes the idle harts through their timer compare registers. The UART, disk and alarm interrupts each go to one hart (see [traps.md](traps.md#handletrap)); they end its `wfi` too.

## Scheduling policies

The quantum is 5000 ticks of `mtime`. A new one starts after the timer has expired or the hart was idle. A thread that takes over because the one before it blocked gets what is left of the quantum.

The policy is chosen at compile time by `SchedulingPolicyImpl` in [SystemConfig.hpp](../kernel/common/SystemConfig.hpp). The default is `FairPolicy`.

| Policy | Next thread | At the end of a quantum |
|---|---|---|
| `RoundRobinPolicy` | the longest waiting one | always switches |
| `FairPolicy` | the smallest `vruntime`, the longest waiting among equals | switches only if a waiting thread has a smaller `vruntime` than the running one |

`nice` has no effect under round-robin.

### FairPolicy

* `vruntime` grows by `time x 1024 / weight`, where time is in `mtime` ticks while the thread was on a hart.
* The weight comes from the nice value, using the Linux table: -20 is 88761, 0 is 1024, 19 is 15. Each step is a factor of about 1.25.
* A new thread starts at the minimum `vruntime` of the system, which never goes back.
* A woken thread is moved up to at least that minimum minus 5000, so it runs soon but is not repaid for the whole time it slept.
* `yield` puts the running thread behind the next one.

`nice(inc)` adds to the nice value of the process, clamps it to -20..19 and returns it. A new process starts at 0. The weight applies to each thread, so a process with more runnable threads gets more CPU.

## Sleeping for a time

`sleep_ms(ms)` blocks for at least `ms` milliseconds of real time. `sleep_ms(0)` is `yield`. Sleeps longer than 2^30 ms are cut to that.

Sleepers wait in a queue sorted by wake time. The RTC has one alarm, set to the first of them. Its interrupt wakes all that are due and sets the alarm for the next.

## Ending

Every way a process ends uses the same path.

| Cause | Exit code |
|---|---|
| `exit(code)`, or return from `main` | `code` |
| the last thread calls `thread_exit(code)` | `code` |
| crash (bad access, illegal instruction or other fatal trap) | -1 |
| [signal](#signals) with the default action | 128 + the signal number, 137 for `SIGKILL` |
| out of memory | 137 |

```mermaid
flowchart LR
    C["exit, crash, kill, out of memory"] --> M["mark the process killed, keep the first code"]
    M --> W["wake its sleeping threads"]
    W --> T["each thread ends itself before it would return to U-mode"]
    T --> L["the last one closes fds, frees memory, records statistics, wakes joiners, frees the slot"]
```

A thread only ever ends itself. One that runs on another hart notices at its next trap, at the latest at the timer interrupt.

`thread_exit` first releases the mutexes the thread holds (in the user library).

## Signals

A process sends a signal with `kill(pid, signum)`; `signal(signum, handler)` says what it does: the default (end the process), ignore, or run a handler ([syscalls.md](syscalls.md#signals)). The settings are the process's. A pending signal is one thread's.

* **Default and ignore** are acted on at once, in `kill`: the process [ends](#ending), or nothing happens.
* **With a handler** the signal becomes pending for the first live thread (lowest tid), normally the main thread. Pending signals are a set: one that is sent twice before it is delivered runs the handler once. A thread that ends passes its pending signals to the next one.
* A thread that sleeps in an interruptible call and is not in a handler is woken.

The handler starts where every thread returns to user mode, `enterUser`, so it runs on the thread itself and on its stack:

```mermaid
sequenceDiagram
    participant S as sender
    participant K as kernel
    participant T as target thread
    S->>K: kill(pid, signum)
    K->>K: post the signal, wake the thread if it sleeps
    T->>K: any trap, or the interrupted call returns
    K->>K: enterUser: take the lowest pending signal, save the TrapFrame
    K->>T: mret to the handler: a0 = signum, ra = stub, sp aligned to 16
    T->>T: handler(signum) returns into the stub
    T->>K: sigreturn
    K->>K: restore the TrapFrame, deliver the next pending signal if any
    K->>T: mret to where the thread was
```

The setting is looked up again at delivery, so a signal that was changed to ignored meanwhile is dropped, and one changed to the default ends the process. All registers are restored by `sigreturn`; `gp` and `tp` are not changed for the handler. A stack that cannot take the handler faults and the process ends as on any bad access. A trap drops the LR reservation, so an `sc` of the interrupted code fails after a handler.

A handler does not nest: signals wait until it returns, and its sleeping calls are not interrupted. A handler may leave with `thread_exit`, `exit` or `exec`. An interrupted system call is [started again](syscalls.md#signals-and-sleeping-calls).

A handler runs on top of whatever the thread was doing. If it takes a lock that the interrupted code holds, `malloc`'s included, it deadlocks.

### Limits
* No `SIGSEGV`, `SIGCHLD` or `SIGPIPE`, no masks, no Ctrl-C: the kernel sends no signals itself, and a crash ends the process directly.
* A signal cannot be aimed at a thread.
* A thread that is signalled again and again, faster than the handler runs, makes no progress outside it.
* A handler that runs in a new thread before the library has set its `tp` (possible only when all lower threads have ended) must not use a `mtx_t`.

## Join

| Call | Returns |
|---|---|
| `thread_join(tid)` | the thread's exit code, after waiting if needed. -1 for an unknown tid, for itself, or for a thread already joined |
| `join_process(pid, &status)` | 1, and writes the exit code to `status` if it is not NULL. -1 for itself or for a pid that is neither running nor finished |

Any process may join any other, and several may wait for the same one. A thread can be joined only once, and only one thread may wait for it: one that a signal takes out of the wait no longer counts.

A program's exit code is not passed on to the host: the machine powers off with 0 after the last thread, whatever the programs returned.

## Deadlock detection

The machine reports a deadlock when no thread is READY or running, none waits for console input, a timer or the disk, and threads are still left. It prints `[KERNEL] Deadlock: every thread is blocked, powering off.` with one line per blocked thread, then powers off with exit code 1.

This only finds a deadlock of the whole system. Two threads that wait for each other while another thread keeps running or sleeping are not reported.

## Statistics

At power off the kernel sends a summary to the debug port ([Stats.hpp](../kernel/common/Stats.hpp)).

| Line | Meaning |
|---|---|
| User Instructions | instructions retired in U-mode |
| Total Syscalls, Total Page Faults | counts |
| Total Page Swap Ins, Outs | pages read from and written to swap |
| Context Switches | times a hart switched into a thread |
| Disk Reads, Writes (4KB) | block transfers |
| Physical Frames Used | frames handed out over the whole run, not the number in use at once |
| Paging Rate | page faults per user instruction |

The machine adds total instructions, kernel instructions and their share, page table walks, and instructions per hart when there are several ([main.cpp](../main.cpp)).

Each finished process also gets a line `pid name percent` (its share of all user instructions) in `process_stats.txt`, for the first 64 processes.

## Limits

| Limit | Value |
|---|---|
| processes | 8 |
| threads per process | 5 |
| programs on the command line | 8 |

Signals are [limited](#limits), and after `fork` there is no parent and child relationship: either side may end first and any process may join any other.
