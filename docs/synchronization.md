# Synchronisation

Several threads, on up to 4 harts, share data: kernel structures on one side, program memory on the other. This page explains how each side is protected. In the kernel there are spinlocks, sleep locks and wait queues. In user programs there are locks built on atomic instructions and the futex system calls.

```mermaid
flowchart TB
    subgraph USER["user programs: sync.c"]
        L["mutex, cond, semaphore, rwlock, barrier"] --> A["atomic instructions"]
    end
    L -- "only to sleep or wake" --> F
    subgraph KERNEL["kernel"]
        F["Futex"] --> WQ["WaitQueue"]
        SL["SleepLock"] --> WQ
        WQ --> SP["Spinlock"]
    end
```

## Kernel

Code: [kernel/sync/](../kernel/sync).

### Interrupts are off in the kernel
The kernel runs with `mstatus.MIE = 0`. Interrupts are taken only while a user program runs; a trap inside the kernel is a panic. So a kernel thread is never preempted and no interrupt handler can deadlock on a lock its own hart holds. A thread leaves a hart only when it sleeps, yields, is preempted on the way back to user mode, or ends. A hart with nothing to do waits in `wfi` with `MIE` still 0, then checks `mip` and calls the handler itself ([Kernel.cpp](../kernel/Kernel.cpp)). Any hart can run a device handler.

This protects one hart only. With several harts, shared data needs locks.

### Spinlock
[Spinlock](../kernel/sync/Spinlock.hpp) is a ticket lock: each hart takes a ticket and waits for its number, so harts get the lock in the order they asked. `SpinGuard` releases it at the end of a scope.

Every spinlock has a rank. A hart may only take a lock of a higher rank than the ones it holds, so it never holds two of the same rank. This rules out a cycle of harts waiting for each other.

| Rank | Lock | Protects |
|---|---|---|
| 1 | process table (`ProcessManager::lock`) | process slots, exit codes, thread lists, fd tables, signal settings, join conditions |
| 2 | futex (`Futex::lock`) | futex wait queues |
| 3 | leaves, one per structure | console readers, each pipe, the pipe count, shared memory table, physical frames, swap map, replacement queue (FIFO), disk request queue, framebuffer, address space release counter, inside of each sleep lock |
| 4 | scheduler (`Scheduler::lock`) | ready queue, thread states, all wait queue links, pending signals |
| 5 | output | UART, debug port (log) |
| 6 | kernel heap | the kernel's `malloc` |
| 7 | buddy allocator | the free lists of physical pages |

The scheduler lock is held across the context switch: the side that switches in releases it (`threadEntry` for a new thread).

### SleepLock
A spinlock must not be held while waiting for the disk. [SleepLock](../kernel/sync/SleepLock.hpp) puts waiting threads to sleep, and `release` hands the lock to the oldest waiter. A kill does not wake a waiter. It must be taken with no spinlock held.

| Lock | Protects |
|---|---|
| make room (one) | which thread waits for memory |
| address space, one per process | page table, hardware page table, segments, mmap areas, program break |
| one per open file | the position, and the transfer that moves it |
| directory ([VFSInterface.hpp](../kernel/filesystem/VFSInterface.hpp)) | file table and block allocation |
| block write (one, shared) | read, change, write back of a disk block |

Order: the make room lock first (never taken while an address space is held), then the address space, then a file handle, the directory or the block write lock. A file handle's lock is taken before the block write lock. Only `fork` holds two address space locks and waits for both: the parent's, then the child's, whose slot nobody else is using.

### WaitQueue
[WaitQueue](../kernel/sync/WaitQueue.hpp) is where a thread sleeps inside the kernel until woken. It is used by `thread_join`, `join_process`, futexes, pipes, the console, the disk, `sleep_ms`, shared memory and sleep locks.

No wake-up is lost because of this handover:

```mermaid
sequenceDiagram
    participant S as sleeper
    participant W as waker
    S->>S: take the condition's lock, find the condition false
    S->>S: take the scheduler lock
    S->>S: release the condition's lock
    W->>W: take the condition's lock, change the condition
    W->>W: wants the scheduler lock, waits
    S->>S: join the queue, switch out (releases the scheduler lock)
    W->>S: wake: the thread is READY
```

`sleep` returns false when the process was killed or a [signal](processes.md#signals) is to be handled, and the caller returns early. `sleepUninterruptible` ignores a kill; the disk driver uses it because the device still writes into the buffer. Killing a process takes its interruptible sleepers out of their queues under the scheduler lock, in the same step that marks it killed.

A signal works the same way: it is made pending and the sleeper taken out under the scheduler lock, and `sleep` looks for pending signals under that lock before it joins the queue, so none is missed. The system call then runs again after the handler, which is why a caller must leave nothing behind when `sleep` returns false. For `thread_join`, "being joined" is therefore read from the join queue, and the thread is marked joined only when its exit code is handed over.

### Eviction only tries the lock
A hart that needs a frame may hold its own process's address space lock, and a victim's owner may be doing the same. So [VirtualMemoryManager.cpp](../kernel/memory/VirtualMemoryManager.cpp) takes the lock of every owner of the frame with `tryLockSpace`, and when one fails it releases those it took and skips the frame. After locking it checks that the frame still has the same owners and page. When no frame can be taken, the thread sleeps until some address space lock is released (a counter, read before the search, catches releases that happen during it). When swap is full it also kills the process that uses the most pages.

It must not sleep holding its own address space lock, because a frame may be shared by processes that all wait. It gives the lock up, takes the make room lock and locks its space again to search. Before it sleeps it unlocks without counting a release, so that it is not woken by itself. With swap full it gives up the make room lock too while it sleeps: the killed process may have a thread in that queue, which has to get through before the process can end. The steps are in [memory.md](memory.md#waiting-for-memory).

### Lock checking
```bash
LOCK_CHECK=1 bash build.sh
```
The kernel then panics when a spinlock is taken out of rank order, when a sleep lock is acquired with a spinlock held, or when a thread switches out holding any spinlock but the scheduler's. It checks the paths that actually run, so run the tests with it.

## Futexes

A futex lets a lock stay in user memory: the kernel is asked only to sleep on a word or to wake its sleepers. The calls are in [syscalls.md](syscalls.md#futex), the code in [Futex.cpp](../kernel/sync/Futex.cpp).

* **Wait** takes the futex lock, reads the word, and sleeps only if it still has the expected value. A waker changes the word first and then calls wake, which needs the same lock. So a change cannot slip in between the read and the sleep.
* **Keys.** A sleeper is identified by (pid, virtual address) for ordinary memory. The virtual address stays the same when the page is swapped. For an address in the shared memory range the key is the address alone, so all processes use one futex.
* **Queues.** Keys are hashed into 16 wait queues. Wake scans the queue, takes only equal keys, oldest first.
* There is no timeout.

## The user library

Code: [sync.h](../user/lib/sync.h), [sync.c](../user/lib/sync.c). All-zero memory is a free mutex, rwlock or condition variable, and a semaphore with value 0. A barrier needs `barrier_init`. None of them needs to be destroyed.

### Mutex
The lock word has three values: 0 free, 1 locked, 2 locked with possible waiters.

```mermaid
flowchart LR
    S["lock"] --> C{"0 to 1<br/>compare and swap?"}
    C -- yes --> OK["held, no system call"]
    C -- no --> X["swap in 2"]
    X -- "old was 0" --> OK
    X -- "otherwise" --> W["futex_wait(word, 2)"] --> X
```

Unlock swaps in 0, and calls `futex_wake` for one thread only if the old value was 2.

| Call | Behaviour |
|---|---|
| `mtx_lock` | waits, returns 0 |
| `mtx_trylock` | 0, or -1 when it is held |
| `mtx_unlock` | 0, or -1 when the caller is not the owner |

* Not recursive: locking twice blocks for ever.
* The owner is the thread's data pointer (`tp`). Each thread keeps a list of the mutexes it holds, and `thread_exit` (or returning from the thread function) releases them. This covers `mtx_t` only, not semaphores or rwlocks.
* `mutex_create`, `mutex_lock`, `mutex_unlock` work on an `mtx_t` allocated with `calloc`; the handle is its address. `mutex_create` returns -1 without memory or after 65536 calls (there is no destroy). `mutex_lock` and `mutex_unlock` end the process on a handle of 0 or less, and `mutex_unlock` also when the caller is not the owner.

### Condition variable
`cond_wait` reads a sequence number, counts itself as a waiter, unlocks the mutex, and calls `futex_wait` on the sequence number. `cond_signal` and `cond_broadcast` increase the number and wake one or all; with no waiters they do nothing. A signal between the unlock and the sleep changes the number, so the sleep does not happen. Wake-ups may be spurious: wait in a `while` loop. A signal handler during `futex_wait` is harmless to these locks, which all loop. `cond_wait` returns -1 when the caller does not hold the mutex.

### Semaphore
A value and a waiter count. `sem_wait` decreases a positive value with compare and swap, or sleeps while it is 0. `sem_post` increases it and wakes one if anyone waits. `sem_trywait` returns -1 instead of waiting. Any thread may post.

### Read-write lock
A mutex, two condition variables and counters. Many readers or one writer. A waiting writer keeps new readers out, so writers do not starve; a constant stream of writers can starve readers. `rwlock_unlock` releases whichever side is held, does not check who holds it, and returns -1 when nobody does.

### Barrier
`barrier_init(&b, n)`; `barrier_wait` returns when `n` threads have arrived: 1 in one of them, 0 in the others. A round number lets the barrier be used again.

### malloc
`malloc` and `free` use the same three-state word lock (`word_lock`) around the heap.

### Across processes
Everything here works in [shared memory](syscalls.md#shared-memory), but the owner of a `mtx_t` is only unique inside one process, so the header asks for a `sem_t` with value 1 as the lock between processes (this also applies to rwlocks and barriers, which contain a mutex). Nothing is released when a process dies holding one: the others stay blocked.

## Deadlock report
When every live thread is blocked and nothing can wake one (no console reader, sleeper, disk transfer or running hart), the kernel prints the blocked threads and powers off with code 1 ([Scheduler.cpp](../kernel/scheduler/Scheduler.cpp)). A deadlock between some threads while others still run is not detected.

## Finding races with `-shuffle`
Without it the emulator steps the harts in a fixed order, one instruction each, so the same races happen or never happen every run.

```bash
./rv32os programs/test20.elf -cores 4 -shuffle 7
CORES=4 RUN_ARGS="-shuffle 1" bash scripts/run_tests.sh
```

`-shuffle SEED` picks a random order in every round and now and then stalls a hart, mostly briefly and rarely for thousands of rounds ([Cluster.cpp](../rv32vm/Cluster.cpp)). It does nothing with one hart, and 0 turns it off. Try several seeds. The schedule comes from the seed, but the clock and console input come from the host, so a run that depends on them may not repeat exactly.

## Limits
* `-shuffle` and `LOCK_CHECK` find problems only in code paths that run.
* The kernel has no priority inheritance, and user mutexes have none either.
