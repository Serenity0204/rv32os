# User programs

User programs are C programs that run in user mode on top of the kernel. There is no host libc: everything they call is in [user/lib/](../user/lib), a small C library over the [system calls](syscalls.md). This page covers the library, the build, running a program, Doom, and the test programs.

## The library

| Files | Contents |
|---|---|
| [start.S](../user/lib/start.S) | `_start`: points `tp` at the main thread's data, calls `main`, then `exit` with its result; the stub a signal handler returns to |
| [syscall.h](../user/lib/syscall.h), [syscall.c](../user/lib/syscall.c), [sysdef.h](../user/lib/sysdef.h) | one wrapper per system call, `mutex_t` prototypes, key codes, the `ecall` macros |
| [sync.h](../user/lib/sync.h), [sync.c](../user/lib/sync.c) | mutex, condition variable, semaphore, rwlock, barrier |
| [stdio.h](../user/lib/stdio.h), [stdio.c](../user/lib/stdio.c), [file.c](../user/lib/file.c) | console helpers, `FILE` functions, `printf` and `scanf` |
| [stdlib.h](../user/lib/stdlib.h), [stdlib.c](../user/lib/stdlib.c) | `malloc` and conversions |
| [string.c](../user/lib/string.c), [ctype.c](../user/lib/ctype.c), [math.c](../user/lib/math.c) | strings, characters, math |
| other headers | `assert.h`, `errno.h`, `fcntl.h`, `unistd.h`, `sys/stat.h`, `sys/types.h`, `limits.h`, `stddef.h`, `stdint.h`, `stdbool.h`, `inttypes.h`, `strings.h` |

### Threads and synchronisation
`thread_create`, `thread_exit` and `thread_join` are in `syscall.h`. `sync.h` has:

| Type | Functions |
|---|---|
| `mtx_t` | `mtx_lock`, `mtx_trylock`, `mtx_unlock` |
| `cond_t` | `cond_wait`, `cond_signal`, `cond_broadcast` |
| `sem_t` | `sem_init`, `sem_wait`, `sem_trywait`, `sem_post` |
| `rwlock_t` | `rwlock_read_lock`, `rwlock_write_lock`, `rwlock_unlock` |
| `barrier_t` | `barrier_init`, `barrier_wait` |
| `mutex_t` (`syscall.h`) | `mutex_create`, `mutex_lock`, `mutex_unlock` |

Their behaviour is described in [synchronization.md](synchronization.md).

### fork
`fork` and `getpid` are in `syscall.h`. The child has the calling thread only, and the library does nothing to its state: a `malloc` lock or a mutex that another thread held stays locked, as in POSIX. Call `fork` when no other thread is in the middle of such a call, or use only what needs no lock until the child exits.

### Signals
`signal` and `kill` are in `syscall.h` ([system calls](syscalls.md#signals)).

```c
static volatile int stop = 0;

static void onTerm(int signum)
{
    stop = 1;
}

// in main
signal(SIGTERM, onTerm);
while (!stop) work(); // another process: kill(pid, SIGTERM)
```

A handler may use `write` and `printf`, but no lock that the code it interrupts may hold, so no `malloc`.

### exec and pipelines
`exec` and `dup2` are in `syscall.h`. With `fork` they connect programs, here two filters as in `a | b`:

```c
int fds[2];
pipe(fds);
int a = fork();
if (a == 0)
{
    dup2(fds[1], 1); // stdout goes into the pipe
    close(fds[0]);
    close(fds[1]);
    exec("programs/a.elf");
    exit(1); // only reached when exec failed
}
int b = fork();
if (b == 0)
{
    dup2(fds[0], 0); // stdin comes from the pipe
    close(fds[0]);
    close(fds[1]);
    exec("programs/b.elf");
    exit(1);
}
close(fds[0]);
close(fds[1]); // or b never sees the end of its input
join_process(a, 0);
join_process(b, 0);
```

### mmap
`mmap` and `munmap` are in `syscall.h` ([system calls](syscalls.md#37-mmap)). A file can be read through memory, without `read` and a buffer:

```c
int fd = open("data.txt");
int size = seek(fd, 0, SEEK_END);
char* text = mmap(0, size, PROT_READ, MAP_PRIVATE, fd, 0);
close(fd); // the mapping stays
if (text != MAP_FAILED)
{
    write(1, text, size);
    munmap(text, size);
}
```

### stdio
| Group | Functions |
|---|---|
| console | `putchar`, `putstr`, `putint`, `getchar`, `getline(buf, max)` (not the POSIX one) |
| files | `fopen`, `fclose`, `fread`, `fwrite`, `fseek`, `ftell`, `feof`, `fgetc`, `ungetc`, `fgets`, `fputc`, `fputs`, `fflush`, `fileno` |
| output | `printf`, `fprintf`, `vfprintf`, `sprintf`, `snprintf`, `vsnprintf`, `puts` |
| input | `sscanf`, `fscanf`, `scanf` (`scanf` is defined in `file.c` but not declared in `stdio.h`) |
| stubs | `remove`, `rename`, `mkdir`, `stat` return -1; `isatty` returns 0 |

* `fopen` opens for reading only (`"r"`, `"rb"`). Write and update modes return `NULL`. To write a file use `create`, `open` and `write`.
* Nothing is buffered; `fflush` does nothing.
* `printf` knows `%s %c %d %i %u %x %p %%`, width, zero padding and precision. There is no `%f` and no length modifier such as `%l`, and `-` is accepted but does not left-align.
* `printf` and `fprintf` cut their output at 1023 characters.
* `vsnprintf` and `snprintf` return the number of characters written, not the number that would have been needed.
* `scanf` functions know `%d %i %u %x %o %s %c %[...]` and a width. `fscanf` and `scanf` read one line of at most 255 characters.

### stdlib
`malloc`, `calloc`, `realloc`, `free`, `abs`, `atoi`, `atof`, `abort` (exits with 1), `getenv` (always `NULL`), `system` (always -1), `strlen`.

`malloc` is a first-fit free list with 8-byte alignment. It grows the heap with `sbrk` in steps of at least 8 KB and never gives memory back to the kernel. It is safe to call from several threads. `realloc` to a smaller size keeps the block.

### string, ctype, math
| Header | Functions |
|---|---|
| `string.h` | `memcpy`, `memmove`, `memset`, `memcmp`, `strlen`, `strcpy`, `strncpy`, `strcat`, `strcmp`, `strncmp`, `strchr`, `strrchr`, `strstr`, `strdup` |
| `strings.h` | `strcasecmp`, `strncasecmp` |
| `ctype.h` | `toupper`, `tolower`, `isdigit`, `isspace`, `isalpha`, `isupper`, `islower`, `isalnum` |
| `math.h` | `sin`, `cos`, `tan`, `atan`, `sqrt`, `fabs` |

Floating point is done in software by libgcc.

`unistd.h`, `fcntl.h` and `errno.h` exist so that ported code compiles. `fcntl.h` only defines the `O_*` flags (`open` takes a name and nothing else). `errno` is a variable that the library does not set.

## How a program is compiled

[scripts/compile.sh](../scripts/compile.sh) builds one `.c` file into `programs/<name>.elf`. Run it from the repository root.

```mermaid
flowchart LR
    LIB["user/lib/*.c, start.S"] --> LO["lib objects"]
    SRC["name.c"] --> O["name.o"]
    LO --> LD["ld with scripts/linker.ld"]
    O --> LD
    GCC["libgcc (rv32im)"] --> LD
    LD --> ELF["programs/name.elf"]
    ELF --> DISK["mkdisk: build/disk.img"]
```

* Compiler flags: `-march=rv32ima -mabi=ilp32 -nostdlib -nostdinc -fno-builtin -mno-relax`, no optimisation flag.
* Every program is linked with all the library objects. A library object is rebuilt when its source or any library header is newer.
* A program is a single source file (it may include headers from `user/lib` and `user/programs`).
* The symbols are stripped to save disk space.

[scripts/linker.ld](../scripts/linker.ld) links at `0x1000`, so page 0 stays unmapped and `NULL` faults. Code and read-only data form one read and execute segment, data and bss a second, read and write segment on its own page. Both must end below 16 MB, where the heap starts.

## Adding and running a program

1. Write `user/programs/<name>.c`.
2. `bash build.sh` (it picks up every `user/programs/*.c` and packs the ELF into the disk image).
3. `./rv32os programs/<name>.elf`

```c
// Prints a greeting.
#include "stdio.h"

int main(int argc, char** argv)
{
    printf("hello %s\n", argc > 1 ? argv[1] : "world");
    return 0;
}
```

The web demo uses the first comment line as the program's description, and a line `// ram: N` in the first five lines as the RAM it needs ([gen-assets.mjs](../web/scripts/gen-assets.mjs)).

### Arguments and several programs
Quote a program together with its arguments:

```bash
./rv32os "programs/name.elf alpha beta"
./rv32os programs/test3.elf "programs/test21.elf x y"   # two processes at once
```

* The string is split on spaces. There is no quoting inside it.
* `argv[0]` is the program path. The strings and the `argv` array are placed on the main thread's stack ([Loader.cpp](../kernel/process/Loader.cpp)).
* At most 8 programs, and each entry is at most 127 characters.
* When the path names a file on the host, the emulator copies that file over the one in the disk image before booting ([main.cpp](../main.cpp)).

### Limits of a process
| Item | Limit |
|---|---|
| processes | 8 |
| threads per process | 5 |
| main stack / other stacks | 16 MB / 4 MB minus one page, allocated as touched |
| heap | 16 MB |
| fds | 1024 |

## Doom

[user/doom/doomgeneric_rv32os.c](../user/doom/doomgeneric_rv32os.c) is the platform layer of [doomgeneric](https://github.com/ozkl/doomgeneric): the few functions Doom needs from a system.

| doomgeneric hook | Uses |
|---|---|
| `DG_DrawFrame` | turns the 8-bit picture into XRGB8888 through the palette, then `fb_present` |
| `DG_SleepMs`, `DG_GetTicksMs` | `sleep_ms`, `time_ms` |
| `DG_GetKey` | `key_poll`, mapping the key codes to Doom's |

```bash
bash scripts/fetch_doom.sh        # pinned sources into third_party/, doom1.wad into build/
bash build.sh                     # builds programs/doom.elf and puts the WAD on the disk
./rv32os programs/doom.elf        # needs 32 MB of RAM, the default
```

* [fetch_doom.sh](../scripts/fetch_doom.sh) downloads a fixed commit and checks the hash of the shareware WAD. `DOOM_WAD=/path` uses a local file.
* [compile_doom.sh](../scripts/compile_doom.sh) compiles with `-O2` and its own copies of the library objects. Sound is left out.
* The platform layer adds `-iwad doom1.wad` when no `-iwad` is given. `-exitafter N` quits after N frames.
* Saving does not work, because `fopen` cannot write.

## Test programs

[run_tests.sh](../scripts/run_tests.sh) runs them and checks the output. Some end in a crash or a deadlock on purpose.

| Program | What it tests |
|---|---|
| [test1](../user/programs/test1.c) | recursive factorial; the result (120) is the exit code |
| [test2](../user/programs/test2.c) | pointers, structs and function pointers: depth-first search on a graph in a static pool |
| [test3](../user/programs/test3.c) | console output (a coloured line and ASCII art), exit code 67 |
| [test4](../user/programs/test4.c) | reading lines from the console: a shell that echoes until `exit` or end of input |
| [test5](../user/programs/test5.c) | a write to an unmapped address ends the process |
| [test6](../user/programs/test6.c) | two worker threads running beside the main thread |
| [test7](../user/programs/test7.c) | `exit` while another thread is still running |
| [test8](../user/programs/test8.c) | `thread_join` returns the thread's exit status |
| [test9](../user/programs/test9.c) | a crash in one thread ends the whole process |
| [test10](../user/programs/test10.c) | three threads count under a `mutex_t` |
| [test11](../user/programs/test11.c) | `create`, `open`, `write`, `close`, reopen, `read` |
| [test12](../user/programs/test12.c) | demand paging over 2 MB of bss, with a read-back check |
| [test13](../user/programs/test13.c) | `malloc` of small and 200 KB blocks, contents verified |
| [test14](../user/programs/test14.c) | a small child program (exit code 99) used by others |
| [test15](../user/programs/test15.c) | `create_process` and `join_process` |
| [test16](../user/programs/test16.c) | 6 MB of bss, more than the frame pool with 8 MB of RAM: swap out and in |
| [test17](../user/programs/test17.c) | 12 spawns in a row: process slots and frames are reused, a second join still works |
| [test18](../user/programs/test18.c) | thread slot and kernel stack reuse, `realloc`, `free` reuse and merging, `calloc` overflow |
| [test19](../user/programs/test19.c) | a mutex held by an exiting thread is released |
| [test20](../user/programs/test20.c) | four compute threads sharing totals under a mutex (used for multi-core) |
| [test21](../user/programs/test21.c) | `argc` and `argv` |
| [test22](../user/programs/test22.c) | framebuffer drawing and keyboard events |
| [test23](../user/programs/test23.c) | returning from a thread function, then a read through `NULL` |
| [test24](../user/programs/test24.c) | a new process gets a fresh console even if the slot's last user closed or replaced fd 1 |
| [test25](../user/programs/test25.c) | `sbrk` shrinking frees memory, and reading above the break crashes |
| [test26](../user/programs/test26.c) | a deadlock: the kernel lists the blocked threads and powers off with code 1 |
| [test27](../user/programs/test27.c) | `SIGKILL` in every kind of wait, exit code 137, slot and page table reuse |
| [test28](../user/programs/test28.c) | `futex_wait` and `futex_wake`, `mtx_t` ownership and `trylock`, many mutexes |
| [test29](../user/programs/test29.c) | condition variable, semaphore, rwlock, barrier |
| [test30](../user/programs/test30.c) | `malloc`, `realloc`, `calloc` and `free` from four threads |
| [test31](../user/programs/test31.c) | threads and processes reading and writing one file, `close` during `read` |
| [test32](../user/programs/test32.c) | other threads run while one waits for the disk; file I/O during swapping |
| [test33](../user/programs/test33.c) | out of memory and swap: only the biggest process is killed |
| [test34](../user/programs/test34.c) | `sleep_ms` timing and order, kill during sleep, `yield` |
| [test35](../user/programs/test35.c) | pipes: a pipeline through a child, closed ends, whole writes, the limit of 32 |
| [test36](../user/programs/test36.c) | shared memory between processes, limits, cleanup |
| [test37](../user/programs/test37.c) | fair scheduling and `nice` |
| [test38](../user/programs/test38.c) | `fork` and `getpid`: private memory, shared files, pipes and shared memory, threads, `kill`, no free slot |
| [test39](../user/programs/test39.c) | copy-on-write under memory pressure, with pages in swap at the `fork`; with `oom`, out of memory among processes that share pages |
| [test40](../user/programs/test40.c) | `exec` and `dup2`: what is kept and what is gone, refusals, many `exec`s in a row, `kill` during `exec`, redirected stdin and stdout |
| [test41](../user/programs/test41.c) | signals: handlers and registers, default actions, blocked calls that start again, handlers and `fork`/`exec`, many signals under locks; with `console`, an interrupted console read |
| [test42](../user/programs/test42.c) | `mmap` and `munmap`: anonymous and file mappings, refusals, partial unmapping, permissions, code in mappings, `fork`, `exec`, swapping, the area limit |

The runner also has `test39_oom` (test39 with `oom`), `test4_eof` (test4 with no input), `smp` (test20 and test10 on four harts), `stdin_idle` (others finish while test4 waits for input), `test41_console` (test41 with `console`), `hwlogs` (test3 with `-hwlogs`, alone and with `-logs`) and, when `programs/doom.elf` exists, `doom` (50 timedemo frames). It runs with `-ram 8` (`doom` with 32), so that the memory tests swap and run out.
