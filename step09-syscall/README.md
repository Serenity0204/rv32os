# Step 09：system call 和 ELF

[← step08-user](../step08-user/README.md) · [step10-fork →](../step10-fork/README.md)

## 1. 這一步要做什麼

user 程式改用 C 寫，各自編成獨立的 **ELF** 檔，由 kernel 載入。它們透過 **system call** 請 kernel 做事：`write`、`exit`、`getpid`、`sleep`。

三個程式：`hello`、`sleeper`，以及故意亂來的 `badptr`（請 kernel 幫忙印 kernel 的記憶體）。

## 2. 概念

### system call

user 程式碰不到 UART，只能請 kernel 代勞。方法是把「要做什麼」放進 register，然後 `ecall`：

```text
  register   before ecall        after
  a7         call number
  a0         first argument      return value
  a1         second argument
  a2         third argument
```

這些 register 會被存進 trapframe，kernel 從 trapframe 讀參數，把回傳值寫回 `tf->a0`。

```mermaid
sequenceDiagram
    participant U as user: printf
    participant L as user: ulib.c
    participant T as kernel: trap_handler
    participant S as kernel: syscall.c
    U->>L: write(1, buf, n)
    L->>T: ecall (a7=SYS_write)
    T->>S: syscall(tf)
    S->>S: copy_from_user, uart_putc
    S->>T: tf->a0 = n
    T->>L: mret
    L->>U: return n
```

### 不能相信 user 的指標

`write(1, buf, n)` 裡的 `buf` 只是 user 給的一個數字。kernel 在 M-mode，什麼位址都讀得到；如果直接拿來用，user 程式傳 `0x80000000` 就能讓 kernel 幫它印出 kernel 的內容。所以要用 process 的 page table 逐頁查：有映射、有 U、有 R（要寫入的話是 W）才可以。

### sleep 和 wakeup

`sleep(10)` 的 process 不該一直佔著 CPU。把它標成 `SLEEPING`，scheduler 就會跳過它；事件發生時再改回 `RUNNABLE`。用一個位址（`chan`）代表「在等什麼」。

如果所有 process 都在睡，scheduler 就用 `wfi` 等中斷。

### ELF 檔

linker 輸出的 ELF 檔，開頭是一個 header，指向幾個 **program header**，每個描述一段要載入記憶體的內容：

```text
  file                                   user memory
  +--------------------+
  | ELF header         |  entry, phoff
  +--------------------+
  | program headers    |  offset, vaddr, filesz, memsz, flags
  +--------------------+
  | code, rodata       | ----filesz----> +------------------+ vaddr
  +--------------------+                 | copied           |
                                         | zeros (.bss)     |
                                         +------------------+ vaddr + memsz
```

`memsz` 比 `filesz` 大的部分就是 `.bss`，要是 0。

### 程式放在哪

還沒有磁碟，所以把 ELF 檔的內容直接包進 kernel image。kernel 其他部分只透過 `prog_read(ino, buf, off, n)` 讀「第 ino 個檔案」。之後有了檔案系統，換掉這個函式背後的東西就好，ELF 載入器不用改。

## 3. 程式碼

### user 端

system call 的編號放在 `syscall.h`，kernel 和 user 共用。

**`user/ulib.c`**

```c
    register uint32_t a0 asm("a0") = arg0;
    register uint32_t a1 asm("a1") = arg1;
    register uint32_t a2 asm("a2") = arg2;
    register uint32_t a7 asm("a7") = number;

    asm volatile("ecall" : "+r"(a0) : "r"(a1), "r"(a2), "r"(a7) : "memory");
    return a0;
```

`register ... asm("a0")` 指定變數要放在哪個 register。`"memory"` 告訴 compiler：kernel 可能讀寫記憶體，不要把資料留在 register 裡沒寫出去。

**`user/start.S`**

```asm
_start:
    call main
    call exit # main's return value is already in a0
```

`user/user.ld` 把 `_start` 放在 `0x00010000`。user 的 `printf`（`user/printf.c`）先把整行組好再呼叫一次 `write`，兩個 process 的輸出不會在一行中間混在一起。

### 包進 kernel

**`Makefile`**

```make
$(BUILD)/user/%.elf: $(BUILD)/user/%.c.o $(USER_LIB) user/user.ld
	$(CC) $(CFLAGS) -nostdlib -static -T user/user.ld -o $@ $(filter %.o,$^)
	$(CROSS)strip $@
```

user 程式用跟 kernel 相同的參數編譯，只換 linker script。`strip` 拿掉除錯資訊讓檔案變小。

**`progs.S`**

```asm
    .macro program name
    .balign 4
    .globl prog_\name\()_start, prog_\name\()_end
prog_\name\()_start:
    .incbin "\name\().elf"
prog_\name\()_end:
    .endm
```

`.incbin` 把一個檔案原封不動放進來。`prog.c` 用這些符號做一張表：

**`prog.c`**

```c
    uint32_t size = progs[ino].end - progs[ino].start;
    if (off >= size)
    {
        return 0;
    }
    if (n > size - off)
    {
        n = size - off;
    }
    memcpy(buf, progs[ino].start + off, n);
    return n;
```

### ELF 載入器

檔案內容也是不可信任的：壞檔案只能讓載入失敗，不能讓 kernel panic。

**`elf.c`**

```c
    if (eh.ident[0] != 0x7f || eh.ident[1] != 'E' || eh.ident[2] != 'L' || eh.ident[3] != 'F' ||
        eh.ident[4] != 1 /* 32-bit */ || eh.ident[5] != 1 /* little endian */ ||
        eh.type != ET_EXEC || eh.machine != EM_RISCV ||
        eh.phentsize != sizeof(struct program_header) || eh.phnum > MAX_PROGRAM_HEADERS)
    {
        return -1;
    }
```

**`elf.c`**

```c
    // Written so that no addition can overflow.
    if (ph->vaddr % PAGE_SIZE != 0 || ph->vaddr < USER_BASE || ph->vaddr > USER_LIMIT ||
        ph->memsz > USER_LIMIT - ph->vaddr || ph->filesz > ph->memsz)
    {
        return -1;
    }
```

寫成 `ph->vaddr + ph->memsz > USER_LIMIT` 的話，很大的 `memsz` 會讓加法繞回小數字，通過檢查。

**`elf.c`**

```c
        uint32_t va = ph->vaddr + off;
        if (vm_translate(pagetable, va, 0) != 0)
        {
            return -1; // two segments overlap
        }
```

沒有這個檢查，重疊的 segment 會讓 `vm_map` 的 `assert` 失敗。之後逐頁 `kalloc`、映射，再把檔案內容讀進去。空的 segment（`memsz` 是 0，linker 有時會產生）直接跳過。

### 檢查 user 指標

**`vm.c`**

```c
int copy_from_user(uint32_t *pagetable, void *dst, uint32_t src, uint32_t n)
{
    char *d = dst;
    while (n > 0)
    {
        uint32_t pa = vm_translate(pagetable, src, PTE_U | PTE_R);
        if (pa == 0)
        {
            return -1;
        }
        uint32_t chunk = PAGE_SIZE - src % PAGE_SIZE; // up to the end of the page
```

連續的 virtual page 在 RAM 裡不一定連續，所以一頁一頁查。`copy_to_user` 是反方向，要求 `PTE_W`；下一步的 `wait` 會用到。

### system call

**`syscall.c`**

```c
    char buf[64];
    for (uint32_t done = 0; done < n;)
    {
        uint32_t chunk = n - done < sizeof(buf) ? n - done : sizeof(buf);
        if (copy_from_user(current->pagetable, buf, addr + done, chunk) < 0)
        {
            return -1;
        }
```

**`syscall.c`**

```c
    case SYS_exit:
        kprintf("pid %d exited with status %d\n", current->pid, tf->a0);
        proc_exit();
```

**`trap.c`**

```c
        tf->mepc += 4; // continue after the ecall
        syscall(tf);
        return;
```

### sleep、wakeup 和 idle

**`proc.c`**

```c
void sleep(void *chan)
{
    current->chan = chan;
    current->state = SLEEPING;
    swtch(&current->context, &scheduler_context);
}
```

system call 做到一半也能睡：`swtch` 把 kernel 裡的執行位置存在這個 process 的 kernel stack 上，醒來後從同一行繼續。

**`syscall.c`**

```c
    uint32_t start = ticks;
    while (ticks - start < n)
    {
        sleep((void *)&ticks); // the timer wakes us at every tick
    }
```

`timer_intr` 每個 tick 呼叫 `wakeup((void *)&ticks)`。醒來要重新檢查條件，所以用 `while`。

**`proc.c`**

```c
        if (!ran)
        {
            // Everyone is asleep. Wait for an interrupt, then let it in: it is
            // taken between these two instructions, and may wake somebody.
            asm volatile("wfi");
            csr_set(mstatus, MSTATUS_MIE);
            csr_clear(mstatus, MSTATUS_MIE);
        }
```

中斷關著時 `wfi` 一樣會在中斷 pending 後醒來，再打開中斷讓 handler 執行。反過來（先開中斷再 `wfi`）的話，中斷可能剛好在兩者之間來過，`wfi` 就白等。

這次的 trap 來自 kernel：`mscratch` 是 0，`trap.S` 沿用目前的 stack；`from_user` 是 false，所以只處理 timer，不 `yield`。這是整個 kernel 唯一開中斷的地方。

## 4. 跟上一步比

| 檔案 | 改了什麼 | 為什麼 |
|---|---|---|
| `user/`（新） | 程式庫和三個程式 | 用 C 寫 user 程式 |
| `syscall.c`、`syscall.h`（新） | system call | |
| `elf.c`（新） | ELF 載入器 | |
| `prog.c`、`progs.S`（新） | 內建的程式表 | 取代 `user.S` |
| `vm.c` | `copy_from_user`、`copy_to_user` | 檢查指標 |
| `proc.c` | 用 `elf_load`；`sleep`、`wakeup`、idle | |
| `trap.c`、`timer.c` | 呼叫 `syscall`、`wakeup` | |
| `main.c` | 載入表裡所有程式 | |
| `Makefile` | 編譯 `user/` | |

```bash
diff -r -x build -x README.md step08-user step09-syscall
```

## 5. 執行

```bash
cd step09-syscall
make run
```

```text
mini-rv32os
pid 1: hello
pid 2: sleeper
pid 3: badptr
hello: my pid is 1
badptr: write of a kernel address returned -1
badptr: writing to my own code
pid 3: killed: cause=15 pc=0x00010040 mtval=0x00010000
hello: awake again
pid 1 exited with status 0
sleeper: 1
sleeper: 2
sleeper: 3
pid 2 exited with status 7
all processes done, free pages: 32757 (at start: 32757)
```

`badptr` 傳 kernel 位址只得到 `-1`。接著寫自己的程式碼，那一頁沒有 W，`cause=15`（store page fault）。

## 6. 常見錯誤和練習

- **忘了 `mepc += 4`**：同一個 system call 一直重複。
- **直接解參考 user 指標**：在我們的 kernel 裡它是 physical address，讀到的是完全不相干的東西。
- **用 `if` 而不是 `while` 檢查睡眠條件**：第一個 tick 就醒了。
- **新的 user 程式沒加進三個地方**：`Makefile` 的 `USER_PROGS`、`progs.S`、`prog.c`。

練習：

1. 加一個 `uptime` system call，回傳 `ticks`。
2. 寫一個自己的 user 程式，用一個很大的全域陣列，確認它開始時全是 0。

## 7. 下一步

process 目前只能由 kernel 建立。下一步讓 process 自己產生 process：[step10-fork](../step10-fork/README.md)
