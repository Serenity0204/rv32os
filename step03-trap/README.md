# Step 03：trap

[← step02-printf](../step02-printf/README.md) · [step04-timer →](../step04-timer/README.md)

## 1. 這一步要做什麼

建立 trap 處理機制。這是整個 kernel 最重要的一塊：之後的 timer、system call、page fault、磁碟中斷，全部從這裡進來。

示範兩件事：執行 `ebreak`，handler 跳過它繼續跑；執行一道不合法指令，handler 印出原因後 panic。

## 2. 概念

### 什麼是 trap

CPU 正常是一道接一道執行。發生某些事時，它會停下目前的程式，跳到一個固定的地方，這叫 **trap**。分兩種：

- **exception**：目前這道指令造成的，例如不合法指令、`ebreak`、存取不存在的位址、`ecall`（system call）。
- **interrupt**：外面來的，跟目前指令無關，例如 timer 到了（下一步）。

### CSR：控制 CPU 的暫存器

除了 `x0` 到 `x31`，RISC-V 還有 **CSR**（control and status register），用專門的指令讀寫（`csrr` 讀、`csrw` 寫、`csrs` 設 bit、`csrc` 清 bit）。M-mode 的 trap 用到這幾個（開頭的 `m` 代表 machine）：

| CSR | 內容 |
|---|---|
| `mtvec` | trap 發生時要跳去的位址（我們設定） |
| `mepc` | 被打斷的指令位址（硬體填） |
| `mcause` | 為什麼 trap（硬體填） |
| `mtval` | 額外資訊，例如出錯的位址或指令（硬體填） |
| `mstatus` | CPU 狀態：interrupt 開關、trap 前的權限模式 |

`mcause` 的最高位元分辨兩種 trap：

```text
   31   30                                   0
  +---+---------------------------------------+
  | I |              cause code               |
  +---+---------------------------------------+
   I = 0: exception   (2 = illegal instruction, 3 = breakpoint)
   I = 1: interrupt   (7 = machine timer)
```

### 硬體做什麼，軟體做什麼

trap 發生時，硬體只做很少的事：把 pc 存到 `mepc`、填 `mcause` 和 `mtval`、關掉 interrupt，然後跳到 `mtvec`。**register 完全沒有被保存**。handler 是 C 函式，會用掉 register，所以組合語言要先全部存起來，回去前再放回去。最後用 `mret` 回到 `mepc`。

```mermaid
sequenceDiagram
    participant K as kmain
    participant H as hardware
    participant S as trap_vector (trap.S)
    participant C as trap_handler (trap.c)
    K->>H: ebreak
    H->>S: set mepc, mcause, jump to mtvec
    S->>S: save registers on the stack
    S->>C: call with a pointer to the frame
    C->>C: read mcause, add 4 to mepc
    C->>S: return
    S->>S: restore registers
    S->>H: mret
    H->>K: continue at mepc
```

### trapframe

存下來的這份資料叫 **trapframe**，放在目前的 stack 上。組合語言依固定順序寫入，C 用同樣順序的 `struct` 讀：

```text
  offset   field
          +------------+  <- sp before the trap
    132   | pad[3]     |     (keeps sp aligned to 16)
    128   | mstatus    |
    124   | mepc       |
    120   | t6         |
          | ...        |
      4   | sp         |
      0   | ra         |  <- sp after "addi sp, sp, -144"
          +------------+     this address is the argument "tf"
```

## 3. 程式碼

### 存取 CSR

**`riscv.h`**

```c
#define csr_write(csr, value) asm volatile("csrw " #csr ", %0" : : "r"(value))
#define csr_set(csr, bits) asm volatile("csrs " #csr ", %0" : : "r"(bits))
#define csr_clear(csr, bits) asm volatile("csrc " #csr ", %0" : : "r"(bits))
```

`asm volatile(...)` 是在 C 裡寫組合語言（inline assembly）。CSR 的名字是指令的一部分，不能當函式參數傳，所以用巨集把名字接進字串。`csr_read` 也是同樣的做法。

### trapframe

**`kernel.h`**

```c
struct trapframe
{
    uint32_t ra, sp, gp, tp;
    uint32_t t0, t1, t2;
    uint32_t s0, s1;
    uint32_t a0, a1, a2, a3, a4, a5, a6, a7;
    uint32_t s2, s3, s4, s5, s6, s7, s8, s9, s10, s11;
    uint32_t t3, t4, t5, t6;
    uint32_t mepc;    // where to continue
    uint32_t mstatus; // interrupt enable and previous privilege mode
    uint32_t pad[3];  // sp must stay a multiple of 16
};
_Static_assert(sizeof(struct trapframe) == 144, "trap.S assumes this size");
```

欄位順序就是 register 編號 `x1` 到 `x31`（`x0` 永遠是 0，不用存）。`_Static_assert` 在編譯時檢查大小，改了 struct 忘了改組合語言就會編不過。

### 進入點

**`trap.S`**

```asm
    .text
    .balign 4
    .globl trap_vector
trap_vector:
    addi sp, sp, -144
    sw ra, 0(sp)
    sw gp, 8(sp)
    sw tp, 12(sp)
```

`mtvec` 最低兩個位元另有用途，所以進入點要對齊 4 bytes（`.balign 4`）。先挪出 144 bytes，再一個一個存（`sw` = store word）。所有 register 都是照樣處理，只有 `sp` 例外：它已經被減過了。

**`trap.S`**

```asm
    # sp, mepc and mstatus go through t0, which is already saved.
    addi t0, sp, 144
    sw t0, 4(sp)
    csrr t0, mepc
    sw t0, 124(sp)
    csrr t0, mstatus
    sw t0, 128(sp)

    mv a0, sp
    call trap_handler
```

`t0` 的原值已經存好了，才可以拿來當暫存。C 的第一個參數放在 `a0`，所以 `mv a0, sp` 就把 trapframe 的指標傳給 `trap_handler`。

為什麼 `mepc` 和 `mstatus` 也要存？之後的步驟裡，handler 可能中途切換到別的程式，別的程式又發生 trap 蓋掉這兩個 CSR。每個 trap 帶著自己的一份才安全。

回去的時候先把 `mepc`、`mstatus` 寫回 CSR，再用 `lw` 把 register 一個個讀回來，最後：

**`trap.S`**

```asm
    lw sp, 4(sp) # last: this gives up the frame
    mret
```

### 處理 trap

**`trap.c`**

```c
void trap_init(void)
{
    csr_write(mtvec, (uint32_t)trap_vector);
}
```

**`trap.c`**

```c
    if (cause == CAUSE_BREAKPOINT)
    {
        kprintf("breakpoint at %p, skipping it\n", (void *)tf->mepc);
        // mepc points at the ebreak itself. Without this we would loop forever.
        tf->mepc += 4;
        return;
    }

    panic("unexpected trap: cause=%u pc=%p mtval=%p", cause, (void *)tf->mepc,
          (void *)csr_read(mtval));
```

exception 的 `mepc` 指向出事的那道指令。直接返回就會再執行一次，再 trap 一次。`ebreak` 長度是 4 bytes，所以加 4 跳過它。我們沒有開 16 位元的壓縮指令（`-march` 裡沒有 `c`），所以指令一律 4 bytes。

修改的是 trapframe 裡的值，`trap.S` 回去前會把它寫進 `mepc`。handler 就是靠改 trapframe 來影響被打斷的程式。

### 示範

**`main.c`**

```c
    trap_init();
    kprintf("mini-rv32os\n");

    kprintf("before ebreak\n");
    asm volatile("ebreak");
    kprintf("after ebreak\n");

    // All ones is not a valid instruction.
    asm volatile(".word 0xffffffff");
    kprintf("not reached\n");
```

## 4. 跟上一步比

| 檔案 | 改了什麼 | 為什麼 |
|---|---|---|
| `trap.S`（新） | 保存、還原 register | C 函式做不到這件事 |
| `trap.c`（新） | `trap_init`、`trap_handler` | 依 `mcause` 決定怎麼處理 |
| `riscv.h`（新） | CSR 巨集和 cause 編號 | |
| `kernel.h` | `struct trapframe` | |
| `main.c` | 改成示範 trap | |

```bash
diff -r -x build -x README.md step02-printf step03-trap
```

## 5. 執行

```bash
cd step03-trap
make run
```

```text
mini-rv32os
before ebreak
breakpoint at 0x80000184, skipping it
after ebreak
PANIC at trap.c:23: unexpected trap: cause=2 pc=0x80000194 mtval=0xffffffff
```

`make` 最後會回報 `Error 1`，這是正常的：`panic` 讓 QEMU 以 status 1 結束。位址可能因 compiler 版本而不同。想知道某個位址是哪一行程式：

```bash
riscv64-unknown-elf-addr2line -e build/kernel.elf 0x80000194
```

`cause=2` 是 illegal instruction，`mtval` 是那道指令的內容。

## 6. 常見錯誤和練習

- **忘了呼叫 `trap_init`**：`mtvec` 是 0，trap 後跳到沒有東西的位址，又 trap，看起來就是當住。
- **忘了 `mepc += 4`**：同一行 `breakpoint` 訊息一直重複。
- **`trap.S` 的 offset 打錯**：某個 register 回去後變成別的值，症狀可能很久以後才出現。
- **kernel 的 stack 壞掉時**：handler 也用同一個 stack，存不進去就會不斷 trap。Step 08 加入 user 程式時會換用另一個 stack。

練習：

1. 把 `.word 0xffffffff` 換成 `*(volatile int *)0 = 1;`，查一查印出的 `cause` 和 `mtval` 是什麼意思。
2. 在 `trap_handler` 裡印出 `tf->a0` 和 `tf->sp`。

## 7. 下一步

目前的 trap 都是程式自己造成的。下一步讓硬體定時打斷它：[step04-timer](../step04-timer/README.md)
