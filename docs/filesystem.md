# Files, pipes and the disk

This part is what a file descriptor leads to. It stores files on the disk, connects processes with pipes, gives access to the console, and moves 4 KB blocks to and from the disk while other threads keep running.

| Piece | Code |
|---|---|
| VFS layer | [VFSInterface.hpp](../kernel/filesystem/VFSInterface.hpp), [VFSInterface.cpp](../kernel/filesystem/VFSInterface.cpp) |
| File handle | [FileHandleInterface.hpp](../kernel/filesystem/FileHandleInterface.hpp) |
| On-disk file system | [StubFileSystem.cpp](../kernel/filesystem/StubFileSystem.cpp), [DiskLayout.hpp](../platform/DiskLayout.hpp) |
| Open disk file | [DiskFileHandle.cpp](../kernel/filesystem/DiskFileHandle.cpp) |
| Console | [ConsoleHandle.cpp](../kernel/filesystem/ConsoleHandle.cpp) |
| Pipes | [Pipe.cpp](../kernel/filesystem/Pipe.cpp) |
| Disk driver | [BlockDriver.cpp](../kernel/hal/BlockDriver.cpp) |
| Disk device (machine side) | [BlockDevice.cpp](../rv32vm/devices/BlockDevice.cpp) |
| Image tools | [DiskImage.cpp](../tools/DiskImage.cpp), [mkdisk.cpp](../tools/mkdisk.cpp) |

```mermaid
flowchart TD
    S["open, read, write, seek, close"] --> FD["fd table of the process"]
    FD --> C["ConsoleHandle"]
    FD --> P["PipeReadHandle, PipeWriteHandle"]
    FD --> D["DiskFileHandle"]
    C --> U["UART"]
    D --> B["BlockDriver: request queue"]
    V["VFS: open, create"] --> B
    V -. "open makes" .-> D
    SW["swap"] --> B
    B --> DEV["block device, DMA"]
```

## VFS and file handles

`VFSInterface` is the file system as the kernel sees it: `mount`, `open`, `createFile` and `removeFile`. One sleep lock serialises the last three. The implementation is chosen by `VFSImpl` in [SystemConfig.hpp](../kernel/common/SystemConfig.hpp). There is one, `StubFileSystem`.

A file handle is anything with `read`, `write` and optionally `seekTo`, `tell` and `readAt`. Handles are reference counted: one reference per fd that points to it, one for each system call that is using it, and one for each [mapping](memory.md#mmap-and-munmap) of the file. The last release closes and deletes the handle.

So one thread may close an fd while another is inside `read` on it. The fd is gone at once, but the handle lives until the `read` returns. The close does not interrupt that `read`.

### The fd table

Each process has 1024 entries, shared by its threads. 0, 1 and 2 start as the console. A new fd takes the lowest free entry. Every `open` makes its own handle with its own position, so two opens of one file do not share a position.

A program started by `create_process` does not inherit the caller's table. See [process I/O](#process-io). A child of [`fork`](syscalls.md#31-fork) gets a copy of the table with the same handles, so positions are shared, and [`exec`](syscalls.md#33-exec) keeps the table.

[`dup2`](syscalls.md#34-dup2) puts the handle of one fd on another, closing what was there. Lookup and replacement happen under one lock, so other threads see the old or the new handle.

## Console

| fd | Behaviour |
|---|---|
| 0 | `read` sleeps until input arrives and returns what is there, at most up to a newline. 0 at the end of the host's input |
| 1, 2 | `write` sends to the UART. A piece of up to 4 KB comes out whole, not mixed with other writers |

Reading fd 1 or 2, writing fd 0, and `seek` or `tell` on the console return -1.

## On-disk format

The disk has 4096 blocks of 4 KB (16 MB).

| Blocks | Content |
|---|---|
| 0 | superblock: magic `RVFS`, block count, start and length of each area |
| 1 to 4 | directory |
| 5 to 2047 | file data |
| 2048 to 4095 | swap, see [memory.md](memory.md) |

A directory entry is the name (128 bytes with the terminating zero), the first block, the size in bytes and a used flag. That is 140 bytes, 29 entries per block, so at most 116 files.

A file is one contiguous run of blocks (an extent). There are no directories: a name such as `programs/test1.elf` is just a name with a slash in it.

### Mount and allocation

At boot the kernel checks the superblock, reads the whole directory into memory and marks the blocks of every file as used. Entries that point outside the data area are ignored. If the superblock is bad the kernel panics.

`create(name, size)` takes a free directory entry and the first run of free blocks that is long enough, fills the blocks with zeros and writes the directory entry to disk. It fails when the name exists, is empty or has 128 characters or more, when the directory is full, or when no run is long enough, even if enough single blocks are free. The library wrapper also refuses a size of 0 or less.

## Reading and writing

A file's size is fixed when it is created.

* `read` stops at the end of the file and returns 0 there.
* `write` is cut off at the end of the file and returns 0 there. It never makes a file longer.
* There is no block cache. Each block is read from the disk when it is needed.
* A write reads the block, changes the bytes and writes it back. One global lock does this for one writer at a time, so two writes into the same block cannot lose each other's bytes.
* Each handle has a lock over its position, so threads sharing an fd do not read the same bytes twice.
* `readAt` reads at a given offset and neither uses nor moves the position. It takes no lock, because the start and size of a file never change. The kernel loads programs with it.

`seek(fd, offset, whence)` takes 0 (from the start), 1 (from the position) or 2 (from the end). The result is clamped to the file, and returned. `tell(fd)` returns the position.

## Pipes

`pipe(fds)` makes a ring buffer of 4 KB with a read end (`fds[0]`) and a write end (`fds[1]`).

| Situation | Result |
|---|---|
| `read`, data there | returns what is there, up to the count |
| `read`, empty, a write end open | sleeps |
| `read`, empty, no write end open | 0 (end of file) |
| `write`, not enough room | sleeps until the whole piece fits |
| `write`, no read end open | -1 (broken pipe). No signal is sent (there is no `SIGPIPE`) |

A write of up to 4 KB is never interleaved with another. A longer one is sent in pieces of 4 KB, and if the reader goes away in the middle it returns the number of bytes already sent.

At most 32 pipes exist at once. `pipe` returns -1 beyond that, when the kernel heap is full, or when no fd is free. A pipe is freed when both ends are closed.

An end counts as open while any process has an fd for it. A process that wants to see end of file must close its own write end.

## Process I/O

`create_process_io(commandLine, in, out)` starts a program whose fd 0 and 1 are the caller's handles `in` and `out`. -1 leaves the console there. An invalid fd makes the call return -1. Nothing else is inherited, and fd 2 is always the console.

The handles are shared, not copied, so a disk file passed this way has one position for both processes.

```mermaid
sequenceDiagram
    participant P as Parent
    participant C as Child
    P->>P: pipe(fds)
    P->>C: create_process_io("programs/x.elf", -1, fds[1])
    P->>P: close(fds[1])
    C->>P: write(1) goes into the pipe
    C->>C: exit closes its fds
    P->>P: read(fds[0]) returns the data, then 0
```

The other way is `fork`, `dup2` and `exec`. The child arranges its own fds, which all stay open in the new program, so it closes the ones it does not need first.

```mermaid
sequenceDiagram
    participant P as Parent
    participant C as Child
    P->>P: pipe(fds)
    P->>C: fork()
    C->>C: dup2(fds[1], 1), close(fds[0]), close(fds[1])
    C->>C: exec("programs/x.elf")
    P->>P: close(fds[1])
    C->>P: write(1) goes into the pipe
    C->>C: exit closes its fds
    P->>P: read(fds[0]) returns the data, then 0
```

## Disk driver

The device moves one block per command between the disk and physical RAM (DMA). A command finishes 2000 ticks of `mtime` after it is written and raises an interrupt, which the PLIC delivers to hart 0.

```mermaid
sequenceDiagram
    participant T as Thread
    participant D as BlockDriver
    participant H as Block device
    T->>D: read or write a block
    D->>D: queue the request
    D->>H: start it, if it is first in the queue
    D-->>T: the thread sleeps, others run
    H->>D: completion interrupt
    D->>H: start the next request
    D-->>T: wake the thread
```

* Requests are served in the order they arrive. Each one lives on the kernel stack of the waiting thread.
* A kill does not wake a thread that waits for the disk, because the device still owns its buffer.
* At boot there is no thread to put to sleep, so the driver polls the status register.
* A device error is a kernel panic.

The same queue serves files and swap.

## Disk image and `-persist`

The build packs every `programs/*.elf` into `build/disk.img` with `mkdisk`, plus `doom.elf` and `doom1.wad` when they exist ([CMakeLists.txt](../CMakeLists.txt)).

At start the machine loads that image into host memory. Each program named on the command line is replaced in it by the host file, so a rebuilt program is picked up. Without an image the disk starts empty.

The guest only changes the copy in memory. With `-persist` the machine writes it back to `build/disk.img` at exit, so files created by programs are there on the next run. Without it they are lost.

## Limits

* At most 116 files, in one flat directory.
* Files cannot grow, and there is no system call to delete or list them (`removeFile` exists in the VFS but nothing calls it).
* No permissions and no timestamps.
* No journal: the data and the directory are written directly.
