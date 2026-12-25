# System calls

A system call is how a user program asks the kernel for something it cannot do itself: end, create threads and processes, sleep, do I/O, get memory. This page describes all 36 of them. The numbers are in [SyscallDefinition.hpp](../kernel/syscall/SyscallDefinition.hpp), the handlers in [SyscallHandler.cpp](../kernel/syscall/SyscallHandler.cpp), and the C wrappers in [syscall.h](../user/lib/syscall.h) and [syscall.c](../user/lib/syscall.c). The library built on top of them is in [user-programs.md](user-programs.md).

## Calling convention

| Register | Meaning |
|---|---|
| `a7` | syscall number |
| `a0`..`a5` | arguments (only `mmap` uses all six) |
| `a0` | result |

The program runs `ecall`. The macros in [sysdef.h](../user/lib/sysdef.h) load the registers for `syscall(id, ...)` with up to six arguments.

```mermaid
flowchart LR
    W["C wrapper"] -- "ecall" --> T["trap.S"]
    T --> H["Kernel::handleTrap"]
    H --> S["Kernel::handleSyscall<br/>reads a7, a0..a5"]
    S --> D["SyscallHandler::dispatch"]
    D -- "a0 = result, pc += 4" --> W
```

* A number that is not in the table returns -1.
* A successful `exec` does not return: the registers are those of the new program, so the kernel writes no result and does not step over the `ecall`. `sigreturn` puts back saved registers the same way, and a call that a signal [interrupts](#signals-and-sleeping-calls) leaves them alone.
* **Pointers.** The kernel does not use a user pointer directly. It looks up each page it touches in the process's page table, brings the page in if needed, and checks the permission. A bad pointer (unmapped, or a write to a read-only page) ends the whole process with exit code -1, as a segmentation fault does.
* A pointer that is not touched is not checked. For example `read(fd, bad, 0)` returns 0.
* **Strings** (file names, command lines, object names) are read up to 128 characters before the terminating NUL. A longer one makes the call fail without ending the process.
* **Sleeping.** A call "can sleep" when the thread may give up its hart inside the kernel. Every call that takes a pointer can sleep, because the page may have to come from disk. A `kill` or `exit` wakes a thread that sleeps in `thread_join`, `join_process`, `futex_wait`, `sleep_ms`, `read`, a pipe `write` or a waiting `shm_map`; the thread then ends without returning to the program. A disk transfer is never cut short. A signal with a handler [interrupts the same calls](#signals-and-sleeping-calls).
* The kernel itself is not preempted. A timer tick that arrives during a call takes effect on the way back to user mode.

## Overview

| # | Name | C function | What it does |
|---|---|---|---|
| 0 | `SYS_EXIT` | `exit` | ends the process |
| 1 | `SYS_WRITE` | `write` | writes to a file descriptor |
| 2 | `SYS_READ` | `read` | reads from a file descriptor |
| 3 | `SYS_THREAD_CREATE` | `thread_create` | starts a thread |
| 4 | `SYS_THREAD_EXIT` | `thread_exit` | ends the calling thread |
| 5 | `SYS_THREAD_JOIN` | `thread_join` | waits for a thread |
| 9 | `SYS_OPEN` | `open` | opens a file |
| 10 | `SYS_CLOSE` | `close` | closes a file descriptor |
| 11 | `SYS_CREATE` | `create` | creates a file of a fixed size |
| 12 | `SYS_SBRK` | `sbrk` | moves the end of the heap |
| 13 | `SYS_CREATE_PROCESS` | `create_process` | starts a program |
| 14 | `SYS_JOIN_PROCESS` | `join_process` | waits for a process |
| 15 | `SYS_SEEK` | `seek` | moves a file position |
| 16 | `SYS_TELL` | `tell` | reads a file position |
| 17 | `SYS_TIME_MS` | `time_ms` | milliseconds clock |
| 18 | `SYS_FB_INFO` | `fb_info` | framebuffer size |
| 19 | `SYS_FB_PRESENT` | `fb_present` | shows a frame |
| 20 | `SYS_KEY_POLL` | `key_poll` | next keyboard event |
| 21 | `SYS_KILL` | `kill` | sends a signal to a process |
| 22 | `SYS_FUTEX_WAIT` | `futex_wait` | sleeps on a word |
| 23 | `SYS_FUTEX_WAKE` | `futex_wake` | wakes sleepers of a word |
| 24 | `SYS_SLEEP` | `sleep_ms` | sleeps for a time |
| 25 | `SYS_YIELD` | `yield` | gives up the hart |
| 26 | `SYS_PIPE` | `pipe` | creates a pipe |
| 27 | `SYS_CREATE_PROCESS_IO` | `create_process_io` | starts a program with given stdin and stdout |
| 28 | `SYS_SHM_MAP` | `shm_map` | maps a named shared memory object |
| 29 | `SYS_SHM_UNMAP` | `shm_unmap` | unmaps it |
| 30 | `SYS_NICE` | `nice` | changes the scheduling weight |
| 31 | `SYS_FORK` | `fork` | copies the calling process |
| 32 | `SYS_GETPID` | `getpid` | the caller's pid |
| 33 | `SYS_EXEC` | `exec` | replaces the program of the calling process |
| 34 | `SYS_DUP2` | `dup2` | puts an open file on a chosen fd |
| 35 | `SYS_SIGNAL` | `signal` | sets what a signal does |
| 36 | `SYS_SIGRETURN` | none | returns from a signal handler |
| 37 | `SYS_MMAP` | `mmap` | maps zeroed memory or a file, privately |
| 38 | `SYS_MUNMAP` | `munmap` | removes mappings |

Numbers 6, 7 and 8 are unused. They were the kernel mutex. Mutexes now live in the user library on top of futexes (see [synchronization.md](synchronization.md)); `mutex_create`, `mutex_lock` and `mutex_unlock` are ordinary functions, not system calls.

## Process

The kernel has 8 process slots; the pid is the slot number (0..7) and is reused. Code: [ProcessManager.cpp](../kernel/process/ProcessManager.cpp), [Loader.cpp](../kernel/process/Loader.cpp).

### 0 `exit`
`void exit(int code)`

Ends every thread of the calling process. It does not return and cannot fail. A thread running on another hart ends at its next trap. If two threads or a `kill` end the process at once, the first code wins. Returning from `main` calls `exit`. Sleeps: the cleanup (closing files, freeing memory) can.

### 13 `create_process`
`int create_process(const char* commandLine)`

Loads a RV32 ELF from the disk and starts it. The string is `"path arg1 arg2"`, split on spaces (no quoting); the whole string is limited to 128 characters. The child gets `argc`/`argv`, the console on fds 0, 1 and 2, and nothing else from the parent. Returns the new pid.

Returns -1 when:
* the string is too long or holds no word
* the file does not exist, is not a 32-bit little-endian RISC-V ELF, or has a segment in page 0
* all 8 process slots are in use
* the main thread cannot be created (entry point outside an executable segment, or no kernel heap) or its arguments cannot be stored

Sleeps: yes (disk).

### 14 `join_process`
`int join_process(int pid, int* status)`

Waits until the process `pid` has ended. Writes its exit code to `status` unless `status` is 0. Returns 1.

Any process may join any other, parent or not. The exit code stays available, to as many joins as ask, until the pid slot is used again.

| Exit code | Cause |
|---|---|
| value passed to `exit` | normal end |
| the last thread's status | the last thread called `thread_exit` |
| -1 | crash (segmentation fault, illegal instruction and so on) |
| 128 + signal number | the default action of a [signal](#signals); 137 for `SIGKILL` |
| 137 | also: killed because the machine ran out of memory |

Returns -1 when `pid` is the caller, or is not a running process and has no stored exit code. A bad `status` pointer ends the caller. Sleeps: yes.

### 21 `kill`
`int kill(int pid, int signum)`

Sends the [signal](#signals) `signum` (1..31) to the process `pid`. Returns 0. There is no permission check, and a process may signal itself. What happens depends on what the target set for the signal:

| Setting | Effect |
|---|---|
| `SIG_IGN` | nothing |
| `SIG_DFL` (the start, and always for `SIGKILL`) | the process ends with exit code 128 + `signum` |
| a handler | the signal becomes pending for one thread, see [processes.md](processes.md#signals) |

`kill` returns before the target has reacted; use `join_process` to wait for an end. A process that is already ending keeps its first exit code, and `kill` returns 0. When a thread sends a signal that it will handle itself (the main thread to its own process, outside a handler), the handler has run when `kill` returns.

Returns -1 when `pid` is out of range or the slot is free, or `signum` is not 1..31. Sleeps: no.

### 31 `fork`
`int fork(void)`

Makes a copy of the calling process. Returns 0 in the child and the child's pid in the parent. The child has one thread, which continues after the call with the registers of the caller. Its memory is a copy of the parent's, made page by page as either side writes (see [memory.md](memory.md#copy-on-write)). It also gets the program break, the nice value, the name, the signal settings (inside a handler, the child is inside it too; nothing is pending) and the fds: the handles are shared, so a file has one position for both, and each side closes its own fds. [Shared memory](#shared-memory) that the parent maps stays shared, and [`mmap`](#37-mmap) mappings are copied like the rest of memory. Not copied: the other threads, join state and statistics. The child is never pid 0.

In the child only the calling thread exists. A lock that another thread held at the call, the one inside `malloc` included, stays locked there, and counters of waiters and readers keep counting the missing threads.

Returns -1 when:
* the caller is not the main thread (tid 0); other threads may exist
* all of the process slots 1 to 7 are in use
* there is no kernel memory for the child's page table or its thread's stack

Sleeps: yes (address space lock).

### 32 `getpid`
`int getpid(void)`

Returns the pid of the caller's process. Cannot fail. Sleeps: no.

### 33 `exec`
`int exec(const char* commandLine)`

Replaces the program of the calling process. The command line has the form and the limits of `create_process`. On success it does not return: the new program starts with `argc`/`argv`, all other registers 0, and an empty stack and heap.

| Kept | Gone |
|---|---|
| pid, and who waits in `join_process` | all memory: code, data, heap, stacks, [mappings](#37-mmap) |
| fds and their positions | [shared memory](#shared-memory) mappings (an object goes with its last user) |
| nice value, statistics | finished threads: join state and exit codes |
| signals set to `SIG_IGN`, pending signals | signal handlers: back to `SIG_DFL` |

The name of the process becomes the new path. The library does not release locks: a mutex in shared memory that the caller holds stays locked.

Returns -1, and the old program goes on, when:
* the caller is not the main thread (tid 0), or another thread of the process has not ended
* the string is too long or holds no word
* the file does not exist, is not a 32-bit little-endian RISC-V ELF, has a segment in page 0, or its entry point is outside an executable segment

A bad `commandLine` pointer ends the process. So does running out of memory for the arguments, which happens after the old program is gone: the exit code is then that of a crash or of lack of memory. Sleeps: yes (disk).

## Signals

The numbers are 1..31; [syscall.h](../user/lib/syscall.h) names `SIGINT` 2, `SIGKILL` 9, `SIGUSR1` 10, `SIGUSR2` 12 and `SIGTERM` 15. Only `kill` sends one. How they are delivered: [processes.md](processes.md#signals).

### 35 `signal`
`sighandler_t signal(int signum, sighandler_t handler)`

`sighandler_t` is `void (*)(int)`. Sets what `signum` does to the whole process: `SIG_DFL` (0), `SIG_IGN` (1) or a function, which gets the signal number. Returns the previous setting. The system call takes a third argument, the address a handler returns to; the wrapper passes a stub in [start.S](../user/lib/start.S) that calls `sigreturn`.

Returns `SIG_ERR` (-1) and changes nothing when `signum` is not 1..31 or is `SIGKILL`, or when the handler or the stub is not in an executable segment or `PROT_EXEC` mapping. Sleeps: yes (address space lock).

### 36 `sigreturn`
No C function: the stub runs it when a handler returns. It restores all registers and `pc` as they were before the handler, so it does not return to its caller. Outside a handler it returns -1. Sleeps: no.

### Signals and sleeping calls
A signal with a handler wakes the thread that is to run it. The call is left without a result, the handler runs, and then the same `ecall` runs again with the same arguments:

| Call | With a signal |
|---|---|
| `read` (console, pipe), pipe `write` with nothing written yet | starts again |
| `thread_join`, `join_process`, `futex_wait`, a waiting `shm_map` | starts again; `futex_wait` compares the word again, so it may now return -1 |
| pipe `write` that has written a part | returns the short count |
| `sleep_ms` | ends early |
| disk transfers, internal locks | not interrupted: the handler runs when the call returns |

Calls do not fail with an "interrupted" error. While a handler runs, no signal interrupts its calls.

A `join_process` that starts again looks up the pid again. If the target ended and its slot was taken while the handler ran, it finds no such process or a new one. A `thread_join` whose thread slot was reused meanwhile joins the new thread.

## Threads

A process has at most 5 threads. The thread id is the slot number (0 is the main thread) and is reused. Code: [Process.cpp](../kernel/process/Process.cpp).

### 3 `thread_create`
`int thread_create(void (*func)(void*), void* arg)`

Starts a thread that runs `func(arg)`. Returning from `func` ends the thread with status 0. The system call itself takes `(entry, a0, a1)`; the wrapper passes a small start function as `entry`, with `func` and `arg`. Returns the thread id.

Returns -1 when the entry address is not in an executable segment, there is no free slot, or there is no kernel memory for the thread's stack. The slot of a finished thread is reused after it was joined; unjoined slots are reused only when all 5 are taken. Sleeps: no.

### 4 `thread_exit`
`void thread_exit(int status)`

Ends the calling thread. Does not return. The wrapper first releases the mutexes the thread holds. When the last thread of a process exits, the process ends with that status. Sleeps: the last thread's cleanup can.

### 5 `thread_join`
`int thread_join(int tid)`

Waits for the thread `tid` of the same process and returns its exit status.

Returns -1 when there is no such thread, `tid` is the caller, or another thread has joined it or is waiting for it. A thread that exits with status -1 looks the same as a failure. Sleeps: yes, if the target is still running.

## Futex

A futex is a sleep that depends on the value of a 32-bit word. The word is changed by the program with atomic instructions; the kernel is entered only to sleep or to wake. Code: [Futex.cpp](../kernel/sync/Futex.cpp). How locks use it: [synchronization.md](synchronization.md).

### 22 `futex_wait`
`int futex_wait(int* addr, int expected)`

If `*addr == expected`, sleeps until a `futex_wake` on the same word. The check and the sleep are one step with respect to wakers. Returns 0 when woken.

Returns -1 when `addr` is not 4-byte aligned or the value differs, also when the call [starts again](#signals-and-sleeping-calls) after a signal. An unmapped address ends the process. There is no timeout. Sleeps: yes.

### 23 `futex_wake`
`int futex_wake(int* addr, int count)`

Wakes at most `count` threads sleeping on the word, oldest first. Returns how many it woke (0 if none, or if `count` is 0 or less).

Returns -1 when `addr` is not aligned. The address is only used as a key and is not read, so it is not checked. Sleeps: no.

A word in ordinary memory is private to the process. A word in `shm_map` memory is one futex for all processes.

## Files

The filesystem is flat (no directories). A file has the size it was created with and never grows. There is no system call to delete or rename a file. Changes to the disk are lost at power off unless the emulator runs with `-persist`. Code: [filesystem/](../kernel/filesystem).

Each process has 1024 file descriptors. 0, 1 and 2 start as the console. Each `open` has its own position. Threads share the descriptors of their process. A child of `fork` shares the open files, positions included, and `exec` keeps them.

### 11 `create`
`int create(const char* name, int sizeBytes)`

Creates a file of `sizeBytes` bytes, filled with zeros. It does not open it. Returns 0.

Returns -1 when the name is empty or longer than 127 characters, the file exists, the directory is full, or there is no contiguous run of free blocks of that size. The wrapper also rejects `sizeBytes <= 0`. Sleeps: yes (disk).

### 9 `open`
`int open(const char* name)`

Opens an existing file for reading and writing, position 0. Returns the lowest free fd.

Returns -1 when the name is too long, there is no such file, or all fds are in use. Sleeps: yes.

### 10 `close`
`int close(int fd)`

Returns 0, or -1 when `fd` is not open. Another thread that is in the middle of a `read` or `write` on the fd finishes it first. Closing the last end of a pipe wakes the other side. A closed console fd cannot be reopened, only copied from another fd with `dup2`. Sleeps: no.

### 34 `dup2`
`int dup2(int oldFd, int newFd)`

Makes `newFd` refer to what `oldFd` refers to: the same open file, with one position for both. What was open on `newFd` is closed first, in one step for the other threads. Each fd is closed on its own. Returns `newFd`; `dup2(fd, fd)` does nothing and returns `fd`.

Returns -1, and changes nothing, when `oldFd` is not open or `newFd` is not in 0..1023. Sleeps: no.

### 2 `read`
`int read(int fd, void* buf, int count)`

Returns the number of bytes read. What it does depends on the fd:

| fd | Behaviour |
|---|---|
| file | reads up to `count` bytes from the position; 0 at end of file |
| console | sleeps until there is input, returns at most one line (and at most 4096 bytes); 0 at end of input |
| pipe read end | sleeps while the pipe is empty, returns what is there (up to `count`); 0 when it is empty and no write end is open |

Returns -1 when `fd` is not open or cannot be read (console fd 1 or 2, pipe write end), or `count` is negative (checked by the wrapper). A bad buffer ends the process. Sleeps: yes.

### 1 `write`
`int write(int fd, void* buf, int count)`

Returns the number of bytes written. The kernel moves the data in pieces of 4096 bytes.

| fd | Behaviour |
|---|---|
| file | writes from the position, cut at the end of the file (0 when already there) |
| console | writes to the UART; one piece comes out whole, not mixed with other writers |
| pipe write end | sleeps until the whole piece fits; a write of up to 4096 bytes is never mixed with another, a longer one may be |

Returns -1 when `fd` is not open or cannot be written (console fd 0, pipe read end), a pipe has no read end, or `count` is negative (wrapper). If a later piece fails, the call returns the bytes written before it. A bad buffer ends the process. Sleeps: yes (disk, pipe).

### 15 `seek`
`int seek(int fd, int offset, int whence)`

`whence` is `SEEK_SET` (0), `SEEK_CUR` (1) or `SEEK_END` (2). The result is clamped to `[0, size]`. Returns the new position.

Returns -1 when `fd` is not open, is not a file (console, pipe), or `whence` is another value. Sleeps: yes, while another thread uses the same open file.

### 16 `tell`
`int tell(int fd)`

Returns the position. Returns -1 when `fd` is not open or is not a file. Sleeps: as `seek`.

## Pipe

A pipe is a 4096-byte ring buffer in the kernel with a read end and a write end. The system has at most 32. It is destroyed when both ends are closed. Code: [Pipe.cpp](../kernel/filesystem/Pipe.cpp).

### 26 `pipe`
`int pipe(int fds[2])`

Stores the read end in `fds[0]` and the write end in `fds[1]`. Returns 0.

Returns -1 when there are already 32 pipes, there is no kernel memory, or two fds are not free. A bad `fds` pointer ends the process. Sleeps: only to bring in the page of `fds`.

### 27 `create_process_io`
`int create_process_io(const char* commandLine, int in, int out)`

As `create_process`, but the child's fd 0 is the caller's fd `in` and its fd 1 is the caller's fd `out`. -1 leaves the console. Both may be pipes or files; an open file is shared, position included. Only these two are passed on, so close your copy of an end you do not use, or the reader never sees end of input. Returns the pid.

Returns -1 when `in` or `out` is neither -1 nor open, and in every case `create_process` does. Sleeps: yes.

## Shared memory

A named block of memory that several processes map. It has the same address in each of them, so pointers into it are valid across processes. Code: [SharedMemory.cpp](../kernel/memory/SharedMemory.cpp).

| Limit | Value |
|---|---|
| objects | 16 |
| size of one | 1 MB |
| all together | a quarter of the user frame pool |
| address of slot `s` | `0x04000000 + s * 1 MB` |

The pages are never swapped out. A new program does not inherit a mapping, and `exec` drops those of the caller; a child of `fork` gets them. The object is destroyed when its last process unmaps it or ends. There are no permissions: any process that knows the name can map it.

### 28 `shm_map`
`void* shm_map(const char* name, unsigned int size)`

Maps the object `name`, creating it zeroed if it does not exist. Returns its address. Mapping it twice in one process returns the same address, and one `shm_unmap` removes it.

Returns 0 (`NULL`) when `size` is 0 or over 1 MB, the object exists with a different size in pages, one of the limits above is hit, there is no memory, or the name is too long. Sleeps: yes (while memory is freed, or while another process is still creating the object).

### 29 `shm_unmap`
`int shm_unmap(void* addr)`

Removes the object at `addr` from the process. Returns 0. A later access ends the process.

Returns -1 when `addr` is not the start of an object that the process maps. Sleeps: yes (address space lock).

## Memory

### 12 `sbrk`
`void* sbrk(int increment)`

Moves the program break (the end of the heap) by `increment` bytes, which may be negative, and returns the old break. `sbrk(0)` reads it. The heap starts at 16 MB and can reach 32 MB. A new page gets a frame at its first access, so `sbrk` can succeed and the memory still run out later; then the process using the most pages is killed. Shrinking frees the whole pages above the new break.

Returns `(void*)-1` when the new break would leave the range. Sleeps: yes (address space lock).

`malloc` and `free` are library functions on top of `sbrk`, not system calls.

### 37 `mmap`
`void* mmap(void* addr, unsigned int length, int prot, int flags, int fd, int offset)`

Maps `length` bytes, rounded up to whole pages, at an address the kernel picks in the 32 MB [mapping region](memory.md#mmap-and-munmap) and returns it. `addr` is a hint and is ignored. The mapping is private: writes stay in the process.

| Argument | Values |
|---|---|
| `prot` | `PROT_NONE` (0), or any of `PROT_READ` 1, `PROT_WRITE` 2 (implies read), `PROT_EXEC` 4 |
| `flags` | `MAP_PRIVATE` (2), with `MAP_ANONYMOUS` (0x20) for zeroed memory without a file |
| `fd`, `offset` | the open disk file and the page aligned position in it; ignored for anonymous memory |

The fd may be closed after the call, the mapping keeps the file. A file mapping shows zeros past the end of the file. An access that `prot` does not allow ends the process. A new page gets a frame at its first access, so memory can run out later, as with `sbrk`.

Returns `MAP_FAILED` (-1) when:
* `length` is 0 or over 32 MB
* `flags` lacks `MAP_PRIVATE`, or holds `MAP_SHARED` (1), `MAP_FIXED` (0x10) or an unknown bit, or `prot` holds an unknown bit
* for a file mapping, `fd` is not an open disk file, or `offset` is negative or not a multiple of 4096
* no free range is large enough, or the process has 64 areas

Sleeps: yes (address space lock).

### 38 `munmap`
`int munmap(void* addr, unsigned int length)`

Removes what is mapped from `addr` for `length` bytes, rounded up to whole pages. Parts of the range without a mapping are fine. Returns 0. A later access ends the process.

Returns -1 and changes nothing when `addr` is not page aligned, `length` is 0, the range leaves the mapping region, or cutting a hole into an area would make more than 64. Sleeps: yes (address space lock).

## Time and scheduling

The policies are in [kernel/scheduler/](../kernel/scheduler). The build uses the fair policy: the thread that has had the least weighted time runs next.

### 17 `time_ms`
`unsigned int time_ms(void)`

The low 32 bits of a millisecond clock (host real time). It wraps about every 49 days; subtract two readings as `unsigned`. Cannot fail. Sleeps: no.

### 24 `sleep_ms`
`void sleep_ms(unsigned int ms)`

Sleeps for at least `ms` milliseconds. `sleep_ms(0)` is `yield()`. Values above 2^30 are cut to 2^30. A kill ends the sleep, and so does a signal with a handler: the sleep does not start again. No failure. Sleeps: yes. Code: [Alarm.cpp](../kernel/sync/Alarm.cpp).

### 25 `yield`
`void yield(void)`

Lets another ready thread run. Does nothing when none is ready. No failure.

### 30 `nice`
`int nice(int inc)`

Adds `inc` to the nice value of the process (all its threads), clamps it to -20..19 and returns the new value. A lower value gets more CPU. A new process starts at 0. It cannot fail, so a result of -1 is a normal value. There is no permission check. Sleeps: no.

## Framebuffer and keyboard

The screen is 320x200, one 32-bit word per pixel (`0x00RRGGBB`). Code: [FramebufferDriver.cpp](../kernel/hal/FramebufferDriver.cpp), [KeyboardDriver.cpp](../kernel/hal/KeyboardDriver.cpp).

### 18 `fb_info`
`int fb_info(int* wh)`

Writes the width to `wh[0]` and the height to `wh[1]`. Returns 0. A bad pointer ends the process.

### 19 `fb_present`
`int fb_present(const void* buf, int len)`

Copies `len` bytes of pixels to the start of the framebuffer and shows the frame. A shorter `len` updates only the first part of the screen. Returns 0.

Returns -1 when `len` is larger than 320 * 200 * 4, or negative (wrapper). A bad buffer ends the process. Sleeps: yes (pages of the buffer may be on disk).

### 20 `key_poll`
`int key_poll(void)`

Returns the next event from the keyboard queue, or -1 when it is empty. Never waits. Bit 8 is set for a press and clear for a release; the low byte is the key code (printable ASCII, or a `KEY_*` value from `syscall.h`). The device queues 64 events. There is one queue for the whole system: whoever polls takes the event.

## Adding a system call

| File | Change |
|---|---|
| [SyscallDefinition.hpp](../kernel/syscall/SyscallDefinition.hpp) | add `SYS_NAME = n` to `SyscallID` |
| [SyscallHandler.hpp](../kernel/syscall/SyscallHandler.hpp) | declare `handleName` |
| [SyscallHandler.cpp](../kernel/syscall/SyscallHandler.cpp) | add the `case` in `dispatch` and write the handler; read user memory only through the `Kernel::` helpers (`readGuestString`, `copyFromGuest`, `copyToGuest`, `storeGuestWord`) |
| [syscall.h](../user/lib/syscall.h) | `#define SYS_NAME n` and the prototype |
| [syscall.c](../user/lib/syscall.c) | the wrapper, using `syscall(SYS_NAME, ...)` |

The number is written twice, in the kernel enum and in `syscall.h`; they must match. Add a test program and its expected output to [run_tests.sh](../scripts/run_tests.sh), then run `bash build.sh`.
