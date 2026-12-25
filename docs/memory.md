# Memory

This part gives every process its own address space on top of a small amount of RAM. It decides which physical frame holds which page, brings pages in when they are first used, moves them to disk when RAM is full, and supplies the kernel's own allocations.

| Piece | Code |
|---|---|
| Limits and addresses | [Common.hpp](../kernel/common/Common.hpp), [Platform.hpp](../platform/Platform.hpp), [kernel.ld](../kernel/arch/kernel.ld) |
| Page faults, copy-on-write, eviction, out of memory | [VirtualMemoryManager.cpp](../kernel/memory/VirtualMemoryManager.cpp) |
| Physical pages | [BuddyAllocator.cpp](../kernel/memory/BuddyAllocator.cpp) |
| User frames and their owners | [PhysicalMemoryManager.cpp](../kernel/memory/PhysicalMemoryManager.cpp) |
| Page table entries (software and hardware) | [PTE.hpp](../kernel/memory/PTE.hpp), [Sv32PageTable.cpp](../kernel/memory/Sv32PageTable.cpp) |
| Replacement policies | [PageReplacementPolicy.cpp](../kernel/memory/PageReplacementPolicy.cpp) |
| Swap | [SwapManager.cpp](../kernel/memory/SwapManager.cpp) |
| `sbrk`, `mmap` and `munmap` | [Process.cpp](../kernel/process/Process.cpp), [MappedArea.hpp](../kernel/memory/MappedArea.hpp) |
| Shared memory | [SharedMemory.cpp](../kernel/memory/SharedMemory.cpp) |
| Kernel heap | [KernelHeap.cpp](../kernel/arch/KernelHeap.cpp) |
| TLB and page walk (machine side) | [TLB.cpp](../rv32vm/TLB.cpp), [Machine.cpp](../rv32vm/Machine.cpp) |

## Physical memory

RAM starts at `0x8000_0000`. It is 32 MB by default and 8 to 64 MB with `-ram`. The kernel runs in M-mode, which is never translated, so it reads and writes physical addresses directly.

| Range | Content |
|---|---|
| from `0x8000_0000` | kernel image: `.text`, `.rodata`, `.init_array`, `.data`, `.bss` |
| from the next 4 KB boundary up to `0x803C_0000` | kernel zone: page tables and the kernel heap |
| `0x803C_0000` to `0x8040_0000` | boot stacks of the harts, 64 KB each. Hart 0 has the highest one, hart 3 the lowest |
| `0x8040_0000` to the end of RAM | frame pool for user pages: 7168 frames with 32 MB, 1024 with 8 MB, 15360 with 64 MB |
| last pages of RAM | device tree, written by the machine. The kernel reads it before it hands out any frame |

The kernel zone starts right after the image, so its size changes with the size of the build (about 3.6 MB at present). The linker script fails the build when less than 1 MB is left for it.

## User address space

Every process sees the same layout. Page 0 is never mapped, so a NULL access faults.

| Range | Size | Content |
|---|---|---|
| `0x0000_0000` to `0x0000_1000` | 4 KB | unmapped |
| `0x0000_1000` to `0x0100_0000` | 16 MB - 4 KB | ELF segments ([linker.ld](../scripts/linker.ld) puts them here) |
| `0x0100_0000` to `0x0200_0000` | 16 MB | heap, grows upward with `sbrk` |
| `0x0200_0000` to `0x023F_F000` | 4 MB - 4 KB | stack of thread 4 |
| `0x023F_F000` to `0x0240_0000` | 4 KB | guard |
| `0x0240_0000` to `0x027F_F000` | 4 MB - 4 KB | stack of thread 3 |
| `0x027F_F000` to `0x0280_0000` | 4 KB | guard |
| `0x0280_0000` to `0x02BF_F000` | 4 MB - 4 KB | stack of thread 2 |
| `0x02BF_F000` to `0x02C0_0000` | 4 KB | guard |
| `0x02C0_0000` to `0x02FF_F000` | 4 MB - 4 KB | stack of thread 1 |
| `0x02FF_F000` to `0x0300_0000` | 4 KB | guard |
| `0x0300_0000` to `0x0400_0000` | 16 MB | stack of thread 0 (main) |
| `0x0400_0000` to `0x0500_0000` | 16 x 1 MB | shared memory, one fixed 1 MB window per object |
| `0x0500_0000` to `0x0700_0000` | 32 MB | [mappings](#mmap-and-munmap) made by `mmap` |

Stacks grow downward. A stack page is only given to the range of a thread that exists. An access to a guard page, or to the range of a thread that was never created, kills the process. There is no guard between the stack of thread 4 and the top of the heap range: if the heap has grown all the way to `0x0200_0000`, an overflow of that stack runs into heap pages.

## Two page tables

Each process has two tables for the same pages.

| Table | What it is | Who reads it |
|---|---|---|
| `PageTable` | a hash map from page number to `PTE` | only the kernel |
| `Sv32PageTable` | the two-level tree of the RISC-V Sv32 format | the machine's MMU, through `satp` |

The software `PTE` holds what the hardware format has no room for: the permissions of a page that is not resident, a `swapped` flag, and the swap slot (stored in `ppn` while the page is out). The hardware table holds only resident pages.

A hardware leaf is written with `V`, `U` and `A` set, and `D` clear. It has `W` only if the page is writable and its frame has no more than one owner (see [copy-on-write](#copy-on-write)). The machine sets `D` on the first store and sets `A` again after the kernel has cleared it. Whenever the kernel replaces or removes a leaf, it first keeps the old `D` bit in `PTE.dirty`, so no write is forgotten.

System calls do not go through the MMU. The kernel looks up the software table, faults the page in if needed, checks the permission and copies through the physical address, holding the process's address space lock meanwhile.

### ASIDs and TLB flushes

The ASID in `satp` is the pid. Each hart has a TLB with 64 entries, tagged with the ASID, so a switch between processes needs no flush.

| Event | Flush |
|---|---|
| a page is mapped or unmapped | `sfence.vma` for that address and ASID |
| Clock clears an `A` bit | the same, so that the next access walks the table and sets the bit again |
| a process's memory is wiped | `sfence.vma` for its whole ASID, because the pid will be reused |

On this machine `sfence.vma` flushes the TLBs of all harts ([Executor.cpp](../rv32vm/Executor.cpp)). That is not standard RISC-V, and it is why the kernel needs no shootdown interrupts.

## Page faults

Loading a program maps nothing. Every page arrives on its first use.

```mermaid
flowchart TD
    F["page fault at address A"] --> R{"A in shared memory, or at or above 0x0700_0000?"}
    R -- "yes, and not mapped" --> K["kill the process"]
    R -- no --> V{"page resident?"}
    V -- "yes, access not allowed" --> K
    V -- no --> S{"marked swapped?"}
    S -- yes --> SI["take a frame, read the slot, give the slot back"]
    S -- no --> MR{"A at or above 0x0500_0000?"}
    MR -- yes --> MA{"A in a mapping with some access?"}
    MA -- yes --> ML["take a zeroed frame, for a file mapping read the file"]
    MA -- no --> K
    MR -- no --> ST{"A in the stack of an existing thread?"}
    ST -- yes --> Z["take a zeroed frame"]
    ST -- no --> E{"A in an ELF segment?"}
    E -- yes --> L["take a zeroed frame, read the file bytes of every segment on this page"]
    E -- no --> H{"A in the heap, below the break?"}
    H -- yes --> Z
    H -- no --> K
    SI --> M["write the Sv32 leaf, sfence.vma"]
    Z --> M
    L --> M
    ML --> M
    M --> C{"access allowed by the permissions?"}
    C -- yes --> RT["retry the instruction"]
    C -- no --> K
```

* Segments need not be page aligned. A page shared by two segments gets the bytes of both and the union of their permissions.
* The part of a segment past its file size (`.bss`) stays zero.
* A page of the stack or heap is readable and writable, not executable. A page of a mapping has the permissions of its area.
* A fault on a resident page whose access is allowed only rewrites the leaf and retries: another thread brought the page in first, or a `fork` took the leaf away.
* A write to a writable page with a shared frame first gets the process its own copy.
* A fault that finds no frame may have to give up the address space lock. It then starts again from the lookup ([waiting for memory](#waiting-for-memory)).

## Buddy allocator

All physical pages outside the image and the boot stacks come from one buddy allocator. A block is 2^order pages, from order 0 (4 KB) to order 10 (4 MB), and is aligned to its own size. There are two zones, each with a free list per order:

| Zone | Memory | Used for |
|---|---|---|
| kernel | the kernel zone above | kernel allocations only |
| user | the frame pool | user frames, and kernel allocations that find the kernel zone full |

So user programs can never take memory from the kernel, and the kernel can use frames that no program holds. A kernel allocation does not evict pages: it fails when neither zone has a block large enough.

* **Split.** A request takes the smallest free block that is large enough. While it is too large it is halved: the lower half goes on the list one order down and the request goes on with the upper half. With 8 MB of RAM the user zone starts as one 4 MB block, so the first frame leaves free blocks of 2 MB, 1 MB and so on down to 4 KB.
* **Merge.** The buddy of a block is the other half of the block one order up: its offset from the RAM base differs in one bit, the block size. A freed block is merged with its buddy while the buddy is free, has the same order and lies in the same zone.

The links of a free list are kept inside the free pages. Apart from that there is one byte per page of the largest possible RAM (16 KB of `.bss`), which holds the order of a free block on its first page. Freeing a block that is outside the zones, misaligned or already free is a kernel panic. One spinlock protects both zones.

The kernel zone is set up at the first allocation, because static constructors may allocate. The user zone is added when the frame manager starts, after the device tree has been read: the tree lies in the frame pool.

## Frame allocation

The frame manager takes single pages from the user zone and keeps a table that records, for each frame, the processes that map it (one bit each) and the page number. `fork` gives a frame or a swap slot several users, all at the same page number. Every new frame is zeroed, so no data leaks between processes. When the user zone is empty the caller evicts a page and tries again, or [waits](#waiting-for-memory). A frame that the kernel borrowed has no owner in the table.

## Copy-on-write

`fork` copies no page. The child's software table gets the parent's entries, and each frame or swap slot behind them gets one more user. `PTE.canWrite` keeps what the program may do; whether the hardware may write follows from the number of owners.

| Page in the parent | What `fork` does |
|---|---|
| resident, writable | unmaps it in the parent (its `D` bit is kept), adds the child as owner |
| resident, read-only | adds the child as owner |
| swapped out | adds a user to the slot |
| shared memory | copies the entry; the object learns that the child maps it |

The child's hardware table starts empty, so both sides fault their pages in again as they use them. A write, by the program or by the kernel for a system call, to a writable page whose frame has several owners takes a new frame, copies the page, maps the copy and only then gives up the old frame. The last owner left just maps the frame writable again. The number of pages of the process does not change.

Getting the new frame can evict the very page that was to be copied. The new frame is then given back and the fault starts again: the page comes back from swap as a private one.

A shared frame is evicted like any other, under the address space locks of all its owners, into one slot with a user per owner. Each owner reads the slot into a frame of its own, so pages that were shared can take more memory after a trip through swap.

## Waiting for memory

A thread that needs a frame holds the address space lock of the process it allocates for. When there is no free frame and nothing can be evicted, it must not wait with that lock: two processes that share frames would each need the other's lock, and sleep for ever. So it

1. gives up the address space lock,
2. takes a lock that only one thread at a time has, to make room (the others sleep on it, holding no address space),
3. takes its address space lock again and tries to evict; while that fails it unlocks, waits until some address space is released, and locks again,
4. stops when a page was evicted, a frame is free or the process is dying.

The address space may have changed meanwhile, so `takeFrame` then returns no frame and the caller looks everything up again. A dying process gets no frame and does not wait.

## Eviction

```mermaid
flowchart LR
    A["no free frame"] --> B["policy picks a victim and locks the address spaces of its owners"]
    B --> C["unmap in every owner, collect the D bits"]
    C --> D{"for every owner: read-only, or writable but never written and never swapped?"}
    D -- yes --> E["drop it"]
    D -- no --> F["write it once to a swap slot, one user per owner"]
    E --> G["frame is free"]
    F --> G
```

A dropped page is rebuilt by the next fault: from the ELF file or a mapped file, or as zeros. A dropped page of a mapping also loses its page table entry: the area holds all that is needed, and the tables of large mappings would otherwise outgrow kernel memory. A page that has been in swap once is always written out again, because it gave its slot back when it came back.

The policy only takes a victim when it can lock the address space of every owner without waiting. An owner is added only under the address space lock of a process that owns the frame already (or to a new frame), and removed only under its own, so the holder of all these locks sees a stable set. When nothing can be taken, the thread [waits for memory](#waiting-for-memory).

### Policies

The policy is chosen at compile time in [SystemConfig.hpp](../kernel/common/SystemConfig.hpp). The default is Clock.

| Policy | How it picks |
|---|---|
| `ClockPolicy` | A hand goes round the frames. In the first round a page with the `A` bit set in any owner is passed over and the bit is cleared in all of them. In the second round the bit is ignored |
| `FIFOPolicy` | A queue in order of allocation. A frame that cannot be taken now goes to the back. Entries of freed frames are recognised by a generation number and discarded |

Shared memory frames, and frames that the kernel borrowed, are unknown to both policies and are never evicted.

## Swap

Swap is the last 2048 blocks of the disk (8 MB), one page per slot. A count per slot records its users: a slot is free again when the last one has read it back or given it up. The search for a free slot starts after the last one taken, and freeing a lower slot moves the start back to it.

### When swap is full

With swap full nothing is evicted, not even a clean page: dropping only clean pages could drop, again and again, the page the faulting instruction needs next. Instead the kernel kills the process with the most pages, counting resident pages and swap slots (shared memory is not counted). A page that `fork` left shared counts for each of its owners, so killing one of them may free less than its count says. It prints

```
[KERNEL] Out of memory: killed PID 1 (programs/x.elf), 9000 KB.
```

and `join_process` reports 137. While a killed process is still releasing its memory, no second one is chosen. The faulting process [waits](#waiting-for-memory), unless it is the one being killed; here it lets others have the turn while it sleeps, because the killed process may have a thread that waits for it. If there is no process left to kill, the kernel panics.

## `sbrk`

`sbrk(n)` moves the program break and returns the old one. The break starts at `0x0100_0000` and must stay between there and `0x0200_0000`, otherwise the call returns -1. Growing only moves the break: frames arrive by page faults. Shrinking frees the frames and swap slots of every whole page above the new break. A partly used page stays.

## `mmap` and `munmap`

`mmap` reserves whole pages in the 32 MB mapping region, either zeroed memory or a disk file from a page aligned offset. Only private mappings exist. The arguments and errors are in [syscalls.md](syscalls.md#37-mmap).

Each process keeps a list of areas: start, end, permissions, the file (or none) and the file position of the start. `mmap` takes the lowest free range that fits and adds one area. No page is made then: the [fault path](#page-faults) does it on first touch.

* A file page is read at `area offset + (page address - area start)`. What lies past the end of the file is zero.
* Writes stay in the process. A written page goes to swap when it is evicted and never reaches the file. A page that was not written is dropped and read again, so it may show what was written to the file since.
* `PROT_WRITE` implies readable, as the hardware needs. A page of `PROT_NONE` is never made, so any access ends the process.
* The area holds its own reference to the file, so the fd may be closed right after `mmap`.
* `munmap` removes the pages of a range as `sbrk` does when it shrinks. It may cut an area at either end, or split it in two, which moves the file position of the part above.
* `fork` copies the list, and the pages are [copy-on-write](#copy-on-write) like the rest. `exec` and the end of the process drop it.

There are at most 64 areas per process. Neighbouring areas are not merged.

## Shared memory

`shm_map(name, size)` maps a named object. `shm_unmap(addr)` takes it out again.

* Object number *s* is always at `0x0400_0000 + s x 1 MB`, so a pointer into it means the same in every process.
* All its frames are allocated and mapped at once, readable and writable, zeroed when the object is new. They are never swapped.
* While the creator is still allocating, others that ask for the same name wait.
* A program started by `create_process` does not inherit it, a child of `fork` does. It is destroyed when the last process that maps it unmaps it, exits or calls `exec`.
* Mapping an object twice in one process gives the same address. One `shm_unmap` removes it.

`shm_map` returns 0 when:

| Condition | Limit |
|---|---|
| size | 0, or more than 1 MB |
| existing object | its size in pages differs |
| number of objects | 16 |
| total pages of all objects | a quarter of the frame pool: 1792 pages (7 MB) with 32 MB of RAM |
| memory | no frame could be had |

## Kernel heap

The heap backs `new` and `delete` in the kernel, and with them the kernel's containers. It also holds the 16 KB kernel stack of every thread and the buffer of every pipe.

It is a slab allocator on top of the buddy allocator. A request of up to 2048 bytes is rounded up to one of eight size classes. A slab is one buddy block cut into objects of one class:

| Class (bytes) | Slab | Objects per slab |
|---|---|---|
| 16 | 4 KB | 255 |
| 32 | 4 KB | 127 |
| 64 | 4 KB | 63 |
| 128 | 4 KB | 31 |
| 256 | 4 KB | 15 |
| 512 | 4 KB | 7 |
| 1024 | 8 KB | 7 |
| 2048 | 16 KB | 7 |

The first object's place holds the header of the slab. A free object holds the link to the next free one, so an object in use has no header of its own.

```
slab (class 512, one page)
+--------+----------+----------+----------+-----+----------+
| header | object 1 | object 2 | object 3 | ... | object 7 |
+--------+----------+----------+----------+-----+----------+
  header: prev, next       links in the class's list of slabs with a free object
          freeObjects ---> a free object ---> the next free one ---> ...
          used             number of objects in use
```

* **Allocate.** The object comes from the first slab in the class's list. With an empty list a new slab is taken from the buddy allocator. A slab that becomes full leaves the list.
* **Free.** The object goes back to its slab. A full slab returns to the list, and a slab with no object in use goes back to the buddy allocator at once.
* **Larger requests** get the smallest buddy block that holds them: a 16 KB kernel stack is a block of four pages, a 4 KB pipe buffer one page. One allocation is limited to 4 MB.

`free` is only given a pointer. One byte per page of the largest possible RAM (16 KB of `.bss`) says what the page is: part of a slab of some class, the first page of a large block, or neither. Freeing into a page that is not in use, or an address that is not the start of an object or block, is a kernel panic. A double free is only caught in some cases. Every payload is aligned to 16 bytes. One spinlock protects the heap.

Hardware page tables are not on the heap: each table is one page straight from the buddy allocator. All processes together need at most 8 x (1 + 28) = 232 of them, a root per process slot and a second-level table for each 4 MB of user space. No memory for one is a kernel panic.

Running out inside `new` is a kernel panic. Thread creation and pipe creation allocate directly and fail with an error instead.

## Limits

* 64 MB of private address space per process, 16 MB of it heap.
* 32 MB of mappings and 64 areas per process.
* `mmap` has no `MAP_SHARED`, no `MAP_FIXED` and no write back to the file, and there is no `mprotect`. The address argument is ignored.
* No sharing of code pages between processes running the same program, or of pages of the same mapped file, except after `fork`.
* Stack pages are not freed when a thread ends. A new thread in the same slot finds the old contents.
