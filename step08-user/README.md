# Step 08：user mode

[← step07-paging](../step07-paging/README.md) · [step09-syscall →](../step09-syscall/README.md)

## 1. 這一步要做什麼

讓兩個很小的程式在 **U-mode** 裡跑，各用自己的 page table：

- 第一個呼叫 `ecall` 三次，kernel 每次印一行。
- 第二個偷讀 kernel 的記憶體（`0x80000000`），被 kernel 殺掉。第一個不受影響，繼續跑。

## 2. 概念

### 兩種模式

| | M-mode（kernel） | U-mode（user） |
|---|---|---|
| CSR、關中斷 | 可以 | 不行 |
| 記憶體位址 | physical，不經轉換 | virtual，查 page table |
| 能碰到的記憶體 | 全部 | PTE 有 U 的頁 |

從 U-mode 進 M-mode 只有一條路：trap。反方向靠 `mret`，它跳到 `mepc`，模式由 `mstatus.MPP` 決定（0 = U-mode）。

所以「第一次進入 user 程式」的做法是：在 kernel stack 上**假造一個 trapframe**，然後照平常的方式「從 trap 返回」。

### 要打開的兩樣東西

**PMP**（physical memory protection）是另一層保護，管的是 physical address。預設 U-mode 什麼都不能碰，要先開一條「整個位址空間都可以」的規則，實際的保護交給 page table。

**satp** 這個 CSR 告訴硬體 page table 在哪：

```text
   31   30       22 21                     0
  +----+-----------+------------------------+
  |MODE|   ASID    | root table page number |
  +----+-----------+------------------------+
   MODE = 1: Sv32 on
```

硬體會把查過的結果快取起來（TLB），換表之後要用 `sfence.vma` 清掉。

### kernel stack 和 mscratch

trap 進來時，register 全部還是 user 的值，包括 `sp`。kernel 不能把 trapframe 存到 user 的 `sp` 指的地方：那個值可能是亂填的。所以每個 process 有一個自己的 kernel stack。

問題是：要切換 `sp`，得先有個地方放新的值，但沒有任何 register 能用。`mscratch` 就是為此準備的 CSR，`csrrw sp, mscratch, sp` 一道指令交換兩者。我們的約定：

```text
                        in user mode          in the kernel
  sp                    user stack            kernel stack
  mscratch              kernel stack top      0
```

交換之後看 `sp` 是不是 0，就知道 trap 從哪裡來。

```text
  kernel stack of one process (one page)
  +------------------------------+  <- mscratch while in user mode
  | trapframe (144 bytes)        |  user registers, mepc, mstatus
  +------------------------------+
  | trap_handler, yield, ...     |  grows down
  |                              |
  +------------------------------+  <- kstack
```

### 全部流程

```mermaid
sequenceDiagram
    participant S as scheduler
    participant K as kernel (trap.S, trap.c)
    participant U as user program
    S->>K: set satp, swtch to proc_start
    K->>U: trap_return: restore trapframe, mret
    U->>K: ecall (or a fault, or the timer)
    K->>K: swap sp and mscratch, save registers
    alt ecall
        K->>U: mepc += 4, mret
    else fault
        K->>S: proc_exit, free its memory
    else timer
        K->>S: yield
    end
```

## 3. 程式碼

### PMP

**`vm.c`**

```c
void vm_init(void)
{
    csr_write(pmpaddr0, 0xffffffff);
    csr_write(pmpcfg0, PMP_NAPOT | PMP_R | PMP_W | PMP_X);
}
```

### user 程式

現在還沒有檔案系統，也沒有 ELF 載入器。兩個程式直接寫在組合語言裡，對 kernel 來說只是一段資料：

**`user.S`**

```asm
    .globl user_ecall_start, user_ecall_end
user_ecall_start:
    li s0, 3
1:
    mv a0, s0
    ecall
    li t0, 30000000 # busy long enough to be preempted
2:
    addi t0, t0, -1
    bnez t0, 2b
    addi s0, s0, -1
    bnez s0, 1b
    unimp # no exit system call yet: die on purpose
user_ecall_end:
```

計數器放在 `s0`：如果 trap 前後 register 沒存好，馬上看得出來。`unimp` 是一道保證不合法的指令。

**`user.S`**

```asm
user_peek_start:
    lui t0, 0x80000 # t0 = 0x80000000
    lw t1, 0(t0)
    unimp # not reached
user_peek_end:
```

### 建立 process

thread 的 `entry` 函式換成了 page table 和 trapframe：

**`kernel.h`**

```c
    struct context context; // where swtch continues it in the kernel
    uint32_t *pagetable;    // its user memory
    struct trapframe *tf;   // its user registers, at the top of kstack
```

**`proc.c`**

```c
    void *page = kalloc();
    if (page == 0)
    {
        return -1;
    }
    memcpy(page, data, n);
    if (vm_map(pagetable, va, (uint32_t)page, perm | PTE_U) < 0)
    {
        kfree(page);
        return -1;
    }
    return 0;
```

`add_page` 分配一頁、複製內容、映射。`load` 用它放程式碼（`R X`）和兩頁 stack（`R W`）。接著假造 trapframe：

**`proc.c`**

```c
        // The registers user mode starts with, as if saved by a trap.
        p->tf = (struct trapframe *)(p->kstack + PAGE_SIZE) - 1;
        p->tf->mepc = USER_BASE;
        p->tf->sp = USER_STACK_TOP;
        // MPP = 0: mret goes to U-mode.
        p->tf->mstatus = (csr_read(mstatus) & ~MSTATUS_MPP) | MSTATUS_MPIE;

        // Make it look as if it had called swtch from proc_start.
        memset(&p->context, 0, sizeof(p->context));
        p->context.ra = (uint32_t)proc_start;
        p->context.sp = (uint32_t)p->tf; // below the trapframe
```

**`proc.c`**

```c
static void proc_start(void)
{
    trap_return(current->tf);
}
```

`MPIE` 設 1，`mret` 後 `MIE` 是 1。（其實在 U-mode 時，M-mode 的中斷一定是開的。）

### 切換位址空間

**`proc.c`**

```c
            csr_write(satp, SATP_SV32 | ((uint32_t)p->pagetable >> 12));
            asm volatile("sfence.vma"); // forget cached translations
            swtch(&scheduler_context, &p->context);
```

kernel 自己在 M-mode，換 `satp` 對它沒有影響，所以 page table 裡不需要放 kernel。（Linux 的 kernel 在 S-mode，位址也要轉換，每張表都得包含 kernel。）

### trap 入口

**`trap.S`**

```asm
trap_vector:
    csrrw sp, mscratch, sp # swap the two
    bnez sp, 1f            # from user mode: sp is the kernel stack now
    csrr sp, mscratch      # from the kernel: take the old sp back
1:
    addi sp, sp, -144
```

兩種情況走完這段後都一樣：`sp` 是 kernel stack，`mscratch` 是被打斷時的 `sp`。

**`trap.S`**

```asm
    csrr t0, mscratch
    sw t0, 4(sp)
    csrw mscratch, zero # we are in the kernel
```

返回的部分現在有名字 `trap_return`，`proc_start` 也能跳進來。回 U-mode 之前要重新放好 `mscratch`：

**`trap.S`**

```asm
    # Going to user mode (MPP = 0)? Then the next trap needs the kernel stack.
    li t1, 0x1800 # MPP
    and t0, t0, t1
    bnez t0, 2f
    addi t0, sp, 144
    csrw mscratch, t0
2:
```

kernel 沒有用到 `gp` 和 `tp`，所以不必替自己重新載入它們，只要原樣存回給 user。

### 分辨來源

**`trap.c`**

```c
    // The kernel itself must not cause exceptions: that is a kernel bug.
    if (!from_user)
    {
        panic("trap in the kernel: cause=%u pc=%p mtval=%p", cause, (void *)tf->mepc,
              (void *)csr_read(mtval));
    }

    if (cause == CAUSE_USER_ECALL)
    {
        kprintf("pid %d: ecall from user mode, a0=%u\n", current->pid, tf->a0);
        tf->mepc += 4;
        return;
    }

    kprintf("pid %d: killed: cause=%u pc=%p mtval=%p\n", current->pid, cause,
            (void *)tf->mepc, (void *)csr_read(mtval));
    proc_exit();
```

user 程式出錯不是 kernel 的錯：殺掉它，其他照常。`proc_exit` 切回 scheduler 就不再回來，scheduler 用 `proc_free` 釋放它的 page table、記憶體和 kernel stack。

## 4. 跟上一步比

| 檔案 | 改了什麼 | 為什麼 |
|---|---|---|
| `user.S`（新） | 兩個 user 程式 | |
| `trap.S` | `mscratch`、`trap_return` | user 的 `sp` 不能信任 |
| `trap.c` | 分 user / kernel，處理 `ecall`，殺掉出錯的 | |
| `proc.c` | 建 page table 和 trapframe，切 `satp` | thread 變成 process |
| `vm.c` | `vm_init` | PMP |
| `riscv.h`、`kernel.h` | 新的 bit 和欄位 | |
| `main.c` | 建兩個 process | |

`ebreak` 的示範分支拿掉了。

```bash
diff -r -x build -x README.md step07-paging step08-user
```

## 5. 執行

```bash
cd step08-user
make run
```

```text
mini-rv32os
pid 1: ecall from user mode, a0=3
pid 2: killed: cause=13 pc=0x00010004 mtval=0x80000000
pid 1: ecall from user mode, a0=2
pid 1: ecall from user mode, a0=1
pid 1: killed: cause=2 pc=0x00010024 mtval=0xc0001073
all processes done, free pages: 32761 (at start: 32761)
```

`cause=13` 是 load page fault：`0x80000000` 不在 pid 2 的表裡。兩個 process 用掉的記憶體都回來了。輸出的穿插順序跟電腦速度有關。

## 6. 常見錯誤和練習

- **忘了 `vm_init`**：`mret` 當場失敗，印出 `trap in the kernel: cause=1`（instruction access fault）。
- **PTE 忘了設 U**：user 的第一道指令就 page fault。
- **回 user 前忘了設 `mscratch`**：下一次 trap 被當成來自 kernel，trapframe 存到 user 的 `sp`。

練習：

1. 讓第二個程式改成寫自己的程式碼（`sw zero, 0(t0)`，`t0` 是 `0x10000`），看 `cause` 變成多少。
2. 讓第一個程式在 `ecall` 前把 `sp` 設成 0，kernel 會不會壞？為什麼？

## 7. 下一步

`ecall` 現在只會印字。下一步把它變成真正的 system call，並用 C 寫 user 程式：[step09-syscall](../step09-syscall/README.md)
