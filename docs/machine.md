# The machine (emulator)

The machine is a host C++ program, `./rv32os`, that emulates a small RV32 computer: up to four harts, RAM, a bus and a set of memory-mapped devices. It loads the guest kernel, gives it a disk image, and steps the harts until the guest powers off. It knows nothing about processes or files. The kernel and the machine meet only through instructions, CSRs, MMIO registers and interrupts. The constants both sides use are in [platform/](../platform/).

## Where the code is

| File | Role |
|---|---|
| [main.cpp](../main.cpp) | command line, board wiring, ELF loading, run loop, output at exit |
| [rv32vm/Cluster.cpp](../rv32vm/Cluster.cpp) | the harts on one bus: stepping order, idle handling, reservations, TLB flush broadcast |
| [rv32vm/Machine.cpp](../rv32vm/Machine.cpp) | one hart: fetch, decode, traps, interrupts, CSRs, Sv32 walk, loads and stores |
| [rv32vm/Executor.cpp](../rv32vm/Executor.cpp) | what each instruction does |
| [rv32vm/Decoder.cpp](../rv32vm/Decoder.cpp) | instruction fields and immediates |
| [rv32vm/TLB.cpp](../rv32vm/TLB.cpp) | the translation cache |
| [rv32vm/Bus.cpp](../rv32vm/Bus.cpp), [Memory.cpp](../rv32vm/Memory.cpp), [RegFile.cpp](../rv32vm/RegFile.cpp) | physical address routing, RAM, the 32 registers |
| [rv32vm/devices/](../rv32vm/devices/) | the devices |
| [rv32vm/MachineLog.hpp](../rv32vm/MachineLog.hpp) | the [machine log](#machine-log) |
| [platform/Platform.hpp](../platform/Platform.hpp), [CSR.hpp](../platform/CSR.hpp) | memory map, device registers, CSR numbers and bits |
| [Display.cpp](../Display.cpp) | the optional SDL2 window |
| [tools/](../tools/) | disk image tools |

## Instructions

| Set | Instructions |
|---|---|
| RV32I | `lui auipc jal jalr beq bne blt bge bltu bgeu lb lh lw lbu lhu sb sh sw addi slti sltiu xori ori andi slli srli srai add sub sll slt sltu xor srl sra or and fence ecall ebreak` |
| M | `mul mulh mulhsu mulhu div divu rem remu` |
| A (`.w`) | `lr sc amoswap amoadd amoxor amoand amoor amomin amomax amominu amomaxu` |
| Zicsr, Zifencei | `csrrw csrrs csrrc csrrwi csrrsi csrrci fence.i` |
| Privileged | `mret wfi sfence.vma` |

* There are no compressed (C) or floating point (F, D) instructions. A jump or branch target that is not 4-byte aligned raises "instruction address misaligned".
* `fence` and `fence.i` do nothing. Harts execute one at a time, so memory is always sequentially consistent. `aq` and `rl` bits are ignored.
* Division by zero and `INT_MIN / -1` give the results the M extension defines, without a trap.
* A misaligned load or store works. One that crosses a page is translated and done byte by byte. A misaligned atomic traps.
* Anything else is an illegal instruction trap, with the instruction word in `mtval`.
* Decoded handlers are cached by instruction word (4096 entries). Self-modifying code needs no flush.

## Privilege modes and traps

Only M-mode and U-mode exist. A hart resets into M-mode with all CSRs zero. `mret`, `wfi` and `sfence.vma` are illegal in U-mode.

Entering a trap:

1. `mepc` = pc of the instruction (it did not retire), `mcause`, `mtval` are set.
2. `mstatus.MPIE` = `MIE`, `MIE` = 0, `MPP` = the old mode.
3. The hart moves to M-mode, drops its LR reservation and jumps to `mtvec` (direct mode only).

`mret` does the reverse. There is no trap delegation.

Interrupts are taken between instructions. In U-mode they are always enabled. In M-mode they need `mstatus.MIE`. An external interrupt has priority over a timer interrupt. There are only these two; there is no software interrupt.

| `mcause` | Meaning | `mtval` |
|---|---|---|
| 0 | instruction address misaligned | target |
| 1 / 5 / 7 | fetch / load / store access fault | virtual address |
| 2 | illegal instruction | the instruction |
| 3 | `ebreak` | pc |
| 4 / 6 | load / store address misaligned (atomics) | address |
| 8 / 11 | `ecall` from U / M | 0 |
| 12 / 13 / 15 | fetch / load / store page fault | virtual address |
| `0x80000007` | machine timer interrupt | 0 |
| `0x8000000B` | machine external interrupt | 0 |

## CSRs

| CSR | Number | Notes |
|---|---|---|
| `satp` | `0x180` | mode (Bare or Sv32), 9-bit ASID, 22-bit PPN. M-mode only |
| `mstatus` | `0x300` | only `MIE`, `MPIE`, `MPP`. `MPP` holds M or U |
| `misa` | `0x301` | RV32 with A, I, M. Writes ignored |
| `mie` | `0x304` | only `MTIE` (bit 7) and `MEIE` (bit 11) |
| `mtvec` | `0x305` | low two bits forced to 0 |
| `mscratch`, `mepc`, `mcause`, `mtval` | `0x340`-`0x343` | `mepc` low two bits forced to 0 |
| `mip` | `0x344` | driven by devices; writes ignored |
| `mcycle(h)`, `minstret(h)` | `0xB00`, `0xB02`, `0xB80`, `0xB82` | per hart |
| `cycle(h)`, `instret(h)` | `0xC00`, `0xC02`, `0xC80`, `0xC82` | read-only, also readable in U-mode |
| `mhartid` | `0xF14` | read-only |

Any other number, a write to a read-only CSR, or a CSR above the current privilege is an illegal instruction. There is no `time` CSR; time is read from the CLINT.

## Address translation

The machine has no S-mode, yet `satp`, the Sv32 walk and `sfence.vma` follow the privileged specification and apply to U-mode. This is non-standard on purpose. M-mode accesses are always physical (there is no `MPRV`).

```mermaid
flowchart TD
    VA["U-mode virtual address, satp = Sv32"] --> PC{"page cache hit?"}
    PC -- yes --> PA["physical address"]
    PC -- no --> TLB{"TLB hit for this ASID,<br/>access allowed?"}
    TLB -- yes --> PA
    TLB -- no --> L1["read root PTE at satp.PPN + VPN1"]
    L1 --> LEAF{"leaf?"}
    LEAF -- "no" --> L0["read PTE at second level + VPN0"]
    LEAF -- "yes (4 MB megapage)" --> CHK
    L0 --> CHK{"V, U and R/W/X ok?"}
    CHK -- no --> PF["page fault"]
    CHK -- yes --> AD["set A, and D on a store,<br/>write the PTE back"]
    AD --> FILL["insert into TLB"] --> PA
```

* A PTE with `W` but not `R`, a pointer at the last level, or a misaligned megapage is a page fault.
* The walker reads page tables from RAM only. A table outside RAM, or a physical address above 4 GB, is an access fault.
* There is no `MXR` or `SUM`, since there is no S-mode. U-mode always needs the `U` bit.

**TLB** ([TLB.hpp](../rv32vm/TLB.hpp)). Each hart has 64 fully associative entries tagged with the ASID. Global (`G`) entries match every ASID. A free entry is used first, then entries are replaced in turn. A store through an entry whose PTE had `D` clear drops the entry and walks again, so that `D` gets set. Writing `satp` does not flush the TLB. In front of the TLB each hart keeps a small cache of recent answers per access type, emptied whenever the TLB or `satp` changes.

**`sfence.vma`** can be limited to one address (`rs1` is not `x0`) and one ASID (`rs2` is not `x0`). It flushes the TLB of **every** hart. This is non-standard: a kernel on this machine needs no shootdown interrupt.

## The hart loop

[Cluster](../rv32vm/Cluster.cpp) steps the harts in one host thread. One round is: each hart that is not waiting in `wfi` executes one step, then `mtime` advances by 1. A given program therefore runs the same way every time, apart from what depends on host input and host time.

```mermaid
flowchart TD
    R["round"] --> S["each awake hart, or one with a<br/>pending enabled interrupt: one step"]
    S --> T["mtime += 1"]
    T --> Q{"all harts in wfi?"}
    Q -- no --> R
    Q -- yes --> I{"what can wake one?"}
    I -- "something already pending" --> R
    I -- "armed mtimecmp or<br/>running disk transfer" --> J["jump mtime to the earliest deadline"] --> R
    I -- "RTC alarm" --> H["host sleeps until it, or until input"] --> R
    I -- "only UART input" --> B["host blocks on stdin"] --> R
    I -- "nothing" --> N["wfi acts as a no-op"] --> R
```

* The UART and the RTC count as something that can wake a hart only if the PLIC would deliver their source to a hart with `mie.MEIE` set: enabled, priority above the threshold and not in service.
* `wfi` parks the hart unless an enabled interrupt is already pending. It wakes on `mip & mie`, whatever `mstatus.MIE` is.
* Idle time is skipped. A waiting guest costs no host time while a timer or disk deadline exists. With an SDL window, one host sleep is at most 10 ms so the window stays responsive.
* Every 65536 rounds the run loop also polls host stdin, the RTC alarm and the window.
* `-shuffle SEED` changes the order of the harts in each round and stalls some for a while, to expose races. The same seed gives the same choices.

**LR/SC.** `lr.w` records the physical word address for its hart. `sc.w` succeeds (writes 0 to `rd`) only if that reservation is still there. A store, AMO or successful SC to the word by any hart drops it, and so do a trap and `mret`.

## Physical memory map

| Base | Size | What |
|---|---|---|
| `0x0010_0000` | `0x1000` | SysCon |
| `0x0200_0000` | `0x10000` | CLINT |
| `0x0C00_0000` | `0x400000` | PLIC |
| `0x1000_0000` | `0x100` | UART |
| `0x1000_1000` | `0x1000` | block device |
| `0x1000_2000` | `0x1000` | debug port |
| `0x1000_3000` | `0x1000` | RTC |
| `0x1000_4000` | `0x1000` | framebuffer registers |
| `0x1000_5000` | `0x1000` | keyboard |
| `0x8000_0000` | 8 to 64 MB | RAM |

An access that no region contains completely is an access fault.

## Interrupts

Each hart has its own timer interrupt `MTIP`, from the CLINT. The UART, block device and RTC lines go to the PLIC, which drives `mip.MEIP` of each hart.

```mermaid
flowchart LR
    U["UART, source 10"] --> P["PLIC"]
    D["block device, source 1"] --> P
    R["RTC, source 11"] --> P
    P --> M["mip.MEIP of each hart"]
    C["CLINT"] --> T["mip.MTIP of each hart"]
```

## Devices

Offsets are from the device base. Registers are 32 bits wide unless noted. Most devices ignore the access size.

### SysCon ([SysCon.cpp](../rv32vm/devices/SysCon.cpp))

| Offset | Access | Meaning |
|---|---|---|
| `0x0` | write | power off; the value is the exit code of `./rv32os` |

### CLINT ([CLINT.cpp](../rv32vm/devices/CLINT.cpp))

| Offset | Access | Meaning |
|---|---|---|
| `0x4000 + 8*hart` | read/write | `mtimecmp` of the hart, low word; high word at +4 |
| `0xBFF8`, `0xBFFC` | read | `mtime`, low and high word |

`mtime` counts rounds of the hart loop plus skipped idle time. It is not wall clock time and not an instruction count. `MTIP` is pending while `mtime >= mtimecmp`. `mtimecmp` resets to the maximum value (never). There are no `msip` registers; the kernel wakes another hart by writing 0 to its `mtimecmp`.

### PLIC ([PLIC.cpp](../rv32vm/devices/PLIC.cpp))

The RISC-V platform-level interrupt controller, with sources 1 to 31 and one context per hart (context `n` is M-mode of hart `n`). Accesses are 32-bit words.

| Offset | Access | Meaning |
|---|---|---|
| `0x0 + 4*source` | read/write | priority of the source, 0 to 7; 0 never interrupts |
| `0x1000` | read | pending bits, bit `n` is source `n` |
| `0x2000 + 0x80*context` | read/write | enable bits of the context |
| `0x200000 + 0x1000*context` | read/write | threshold of the context, 0 to 7 |
| `0x200004 + 0x1000*context` | read | claim: take a source, 0 if there is none |
| `0x200004 + 0x1000*context` | write | complete the source with this id |

Everything is 0 at reset.

* A source becomes **pending** when its line is high and it is not in service. It stays pending when the line drops, until claimed.
* A hart's `MEIP` is set while some pending source that its context enables has a priority above the threshold.
* **Claim** takes the enabled pending source with the highest priority above 0, the lowest id on a tie, whatever the threshold is. The source is now in service and cannot pend.
* **Complete** ends service. If the line is still high the source pends again. It is ignored when the context does not enable the source.

A device's "line" below is its input to the PLIC.

### UART ([UART.cpp](../rv32vm/devices/UART.cpp))

A subset of the 16550, connected to host stdin and stdout.

| Offset | Access | Meaning |
|---|---|---|
| `0x0` | write (THR) | send a byte |
| `0x0` | read (RBR) | take a received byte, 0 if none |
| `0x1` (IER) | read/write | bit 0: receive interrupt enable |
| `0x5` (LSR) | read | bit 0 data ready, bit 5 and 6 transmitter empty (always set), bit 7 end of input |

Bit 7 of LSR is custom: host stdin ended and nothing is left. Output is buffered until a newline, 4096 bytes, or a wait for input. Input is read without blocking into a 256-byte FIFO.

**Interrupt:** with IER bit 0 set, the line is high while a byte is buffered or after the input ended.

### Block device ([BlockDevice.cpp](../rv32vm/devices/BlockDevice.cpp))

A disk held in host memory. One command moves one 4 KB block by DMA.

| Offset | Access | Meaning |
|---|---|---|
| `0x00` BLOCK | read/write | block number |
| `0x04` PADDR | read/write | physical RAM address, word aligned |
| `0x08` CMD | write | 1 read (disk to RAM), 2 write (RAM to disk) |
| `0x0C` STATUS | read | 0 OK, 1 error, 2 busy |
| `0x10` NUM_BLOCKS | read | size of the disk in blocks |
| `0x14` IER | read/write | bit 0: interrupt on completion |
| `0x18` ISR | read, write 1 to clear | bit 0: done |

A write to CMD latches BLOCK and PADDR and returns at once. The data moves 2000 ticks of `mtime` later; only then STATUS leaves "busy". A CMD while busy is ignored. A bad block number, address or command ends with "error".

**Interrupt:** with IER bit 0 set, completion raises the line until ISR is cleared or the next command starts.

### Debug port ([DebugPort.cpp](../rv32vm/devices/DebugPort.cpp))

A side channel for kernel diagnostics, kept apart from the console.

| Offset | Access | Meaning |
|---|---|---|
| `0x0` | read/write | channel: 0 log, 1 process statistics, 2 summary, 3 panic |
| `0x4` | write | append one byte to the channel |

The machine collects the bytes and prints them at exit: the log (only with `-logs`) and the summary to stdout, followed by the machine's own counters; the panic text to stderr. Process statistics go to `process_stats.txt` in the current directory, when there is a summary. No interrupt.

### RTC ([RTC.cpp](../rv32vm/devices/RTC.cpp))

Real time from the host's monotonic clock, with one alarm.

| Offset | Access | Meaning |
|---|---|---|
| `0x0` TIME_MS | read | milliseconds, low 32 bits |
| `0x4` ALARM | read/write | a `TIME_MS` value; writing arms the alarm once |
| `0x8` IER | read/write | bit 0: alarm interrupt enable |
| `0xC` ISR | read, write 1 to clear | bit 0: alarm expired |

The alarm may be at most 2^31 ms ahead. The host clock is slow to read, so a due alarm is noticed at the next poll of the run loop or while the machine is idle. **Interrupt:** line high while IER and ISR bit 0 are both set.

### Framebuffer ([Framebuffer.cpp](../rv32vm/devices/Framebuffer.cpp))

320x200 pixels of XRGB8888 (`0x00RRGGBB` words) in device memory. The guest does not map it; it asks the device to copy from RAM.

| Offset | Access | Meaning |
|---|---|---|
| `0x00` WIDTH, `0x04` HEIGHT | read | 320, 200 |
| `0x08` FORMAT | read | 0 (XRGB8888) |
| `0x0C` SRC_PADDR | read/write | source in RAM |
| `0x10` OFFSET | read/write | byte offset in video memory |
| `0x14` LEN | read/write | bytes, 1 to 4096, not crossing a RAM page |
| `0x18` CMD | write | 1 copy, 2 present |
| `0x1C` STATUS | read | 0 OK, 1 error |
| `0x20` FRAMES | read | frames presented |

Commands finish immediately. `present` ends a frame and updates the window. No interrupt. With SDL2 the window opens at the first present, is scaled 3x, renders at most once per 16 ms and forwards keys to the keyboard device. Closing it powers the machine off with code 0. Without SDL2 the build is headless. If `RV32OS_SCREENSHOT` is set to a path, the window contents are saved there as a BMP at exit.

### Keyboard ([Keyboard.cpp](../rv32vm/devices/Keyboard.cpp))

| Offset | Access | Meaning |
|---|---|---|
| `0x0` STATUS | read | number of queued events |
| `0x4` DATA | read | take one event, `0xFFFFFFFF` when empty |

An event is the key code in the low 8 bits, with bit 8 set for a press. Printable keys use ASCII; Backspace 8, Tab 9, Enter 13, Escape 27, arrows `0x80`-`0x83` (up, down, left, right), Ctrl `0x84`, Shift `0x85`, Alt `0x86`, F1 to F12 from `0x90`. The FIFO holds 64 events; when full the oldest is dropped. No interrupt: the guest polls.

## Disk image and tools

The layout is in [DiskLayout.hpp](../platform/DiskLayout.hpp). The image is 4096 blocks of 4 KB (16 MB).

| Blocks | Content |
|---|---|
| 0 | superblock (magic `RVFS`) |
| 1-4 | directory: 116 entries of name (up to 127 characters), start block, size |
| 5-2047 | file data, each file in one contiguous run of blocks |
| 2048-4095 | swap |

[tools/DiskImage.cpp](../tools/DiskImage.cpp) reads and writes this format on the host. [tools/mkdisk.cpp](../tools/mkdisk.cpp) builds an image: `mkdisk <out.img> <file | name=file>...`. The build uses it to make `build/disk.img` from the programs (and `doom1.wad` if present).

At start the machine loads `build/disk.img` into memory, or starts with an empty formatted disk. Each program named on the command line that exists on the host is copied over its old copy on that disk. Guest writes stay in memory unless `-persist` is given.

## Command line

```
./rv32os <program.elf> [...] [options]
./rv32os -raw <bare-metal.elf> [-cores N] [-ram MB] [-shuffle SEED] [-hwlogs]
```

| Option | Meaning |
|---|---|
| `"a.elf x y"` | an argument whose first word ends in `.elf` is a program with its arguments |
| `-logs` | enable and print the [kernel log](#kernel-log) |
| `-hwlogs` | print the [machine log](#machine-log) at exit |
| `-persist` | write the disk back to `build/disk.img` at exit |
| `-cores N` | harts, 1 to 4 (default 1) |
| `-ram MB` | RAM, 8 to 64 (default 32) |
| `-shuffle SEED` | pseudo-random hart order and stalls; 0 (default) is off |
| `-nogui` | no SDL2 window |
| `-fbdump PATH` | at exit write the framebuffer as a P6 PPM, if a frame was presented |
| `-keys STR` | queue a press and a release for each character at start |
| `-dumpdtb PATH` | write the device tree to PATH and exit without booting |

The kernel starts at most 8 programs, and each entry (path plus arguments) is at most 127 bytes. Unknown options are ignored. The paths of the kernel and the disk image are fixed at build time (`build/kernel.elf`, `build/disk.img`). The machine boots the kernel as firmware would: M-mode at the ELF entry, `a0` = hart id, `a1` = address of the device tree (see [boot.md](boot.md)).

## Kernel log

With `-logs` the kernel writes its log to the debug port, and the emulator prints it at exit under `Kernel Logs:`. The tag of a line says which part of the kernel speaks ([Logger.hpp](../kernel/common/Logger.hpp)):

| Source | Lines |
|---|---|
| `KERNEL` | boot and device tree, a hart enters the scheduler, idle, shutdown, unexpected trap |
| `PMM` | frames at boot, no free frame, out of memory |
| `VMM` | page faults and page loads, segmentation and protection faults, copy-on-write, `sbrk`, `mmap`, `munmap` |
| `SWAP` | swap slots, eviction, swap-in |
| `SHM` | shared memory map and unmap |
| `FS` | filesystem mounted, files opened and created |
| `PROCESS` | fork, exec, threads, joins, processes ending |
| `SIGNAL` | `kill`, default actions, handlers |
| `IRQ` | interrupt routing |
| `SCHEDULER` | switches, blocked and woken threads, nothing left to run |
| `LOADER` | ELF checks, segments, processes created from a file |
| `SYSCALL` | `read` and `write` calls, unknown syscall ids |

## Machine log

With `-hwlogs` the emulator records what the hardware does and prints it at exit under `Machine Logs:`. It is separate from the kernel log: the host collects it ([MachineLog.hpp](../rv32vm/MachineLog.hpp)), nothing goes through the guest or the debug port, and the guest sees the same machine and runs the same instructions. With `-logs` too, the [kernel log](#kernel-log) comes first and the two are not interleaved.

| Source | Lines |
|---|---|
| `MACHINE` | harts and RAM, the loaded image with its entry and the device tree address |
| `CPU` | every trap (cause, hart, mode it came from, `pc`, `tval`), changes of `satp`, `sfence.vma` |
| `MMU` | every page table walk after a TLB miss: the translation with its permissions and page size, or the fault. TLB hits are not logged |
| `CLINT` | a timer interrupt becoming pending |
| `PLIC` | a source becoming pending, claim and complete |
| `DISK` | a command and its completion |
| `RTC` | alarm set and fired (ms) |
| `UART` | input received from the host and its end; bytes sent are not logged |
| `FB` | a presented frame |
| `KBD` | a key event |
| `SYSCON` | power off with the exit code |

The log is held in host memory until exit, so it grows with the length of the run (megabytes for a swapping program or a few dozen Doom frames) and is lost if the emulator is killed.

## Raw mode and ISA tests

`-raw` must be the first argument. It runs an ELF without the kernel: segments are loaded at their physical addresses, every hart starts in M-mode at the entry, and the exit code is what the program writes to SysCon. No device tree is written. If nothing powers off within 50 million rounds, the run fails with code 1.

[scripts/run_isa_tests.sh](../scripts/run_isa_tests.sh) assembles each file in [tests/isa/](../tests/isa/) and runs it this way, with `-ram 8`. Exit code 0 passes; another code names the failed check.

| Test | Checks |
|---|---|
| [access_fault.S](../tests/isa/access_fault.S) | access faults on unmapped addresses |
| [atomic.S](../tests/isa/atomic.S) | AMOs, LR/SC, misaligned atomics |
| [csr.S](../tests/isa/csr.S) | CSR instructions and fields, counters, `ecall`, `ebreak` |
| [illegal.S](../tests/isa/illegal.S) | illegal instruction traps |
| [misaligned.S](../tests/isa/misaligned.S) | misaligned data access and jumps |
| [plic.S](../tests/isa/plic.S) | priorities, threshold, enables, claim and complete |
| [privilege.S](../tests/isa/privilege.S) | M/U switching and `mstatus` |
| [smp.S](../tests/isa/smp.S) | two harts, shared atomics, per-hart timer |
| [sv32.S](../tests/isa/sv32.S) | walk, permissions, A/D, TLB, ASIDs, `sfence.vma` |
| [timer.S](../tests/isa/timer.S) | CLINT and `wfi` |
| [uart.S](../tests/isa/uart.S) | receive interrupt through the PLIC and end of input |

## Limits

* No software interrupts, no S-mode, no delegation, no PMP, no C/F/D.
* The PLIC has 31 sources and M-mode contexts only.
* All harts run on one host thread, so more harts do not run faster.
* Memory ordering is stronger than real RISC-V hardware: a guest with a missing fence still works here.
* Device DMA does not drop LR reservations.
* A misaligned store that spans two words drops the reservation on the first word only.
* The host must be little-endian.
