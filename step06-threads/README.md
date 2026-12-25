# Step 06：thread 和 context switch

[← step05-kalloc](../step05-kalloc/README.md) · [step07-paging →](../step07-paging/README.md)

## 1. 這一步要做什麼

建立兩個 **kernel thread**，它們各跑各的迴圈，從來不主動讓出 CPU。靠 timer interrupt，兩個會輪流前進。兩個都做完後關機。

## 2. 概念

### thread 是什麼

一個正在執行的程式，狀態其實就是：register 的值（包含 `pc`、`sp`）加上它的 stack。CPU 只有一個，但只要每個 thread 有自己的 stack，再把 register 存起來、換一套放進去，就能輪流執行。這叫 **context switch**。

每個 thread 用一個 `struct proc` 記錄（之後的步驟它會變成 process）。狀態：

```mermaid
stateDiagram-v2
    [*] --> RUNNABLE: proc_create
    RUNNABLE --> RUNNING: scheduler picks it
    RUNNING --> RUNNABLE: yield (timer)
    RUNNING --> ZOMBIE: proc_exit
    ZOMBIE --> [*]: scheduler frees the stack
```

### 不直接從 A 換到 B

我們採用 xv6 的做法：中間隔一個 **scheduler**。thread A 換到 scheduler，scheduler 挑下一個，再換到 B。scheduler 有自己的 stack（開機用的那個）。

```mermaid
sequenceDiagram
    participant A as thread A
    participant S as scheduler
    participant B as thread B
    A->>A: timer interrupt: trap_vector, trap_handler
    A->>S: yield: swtch
    S->>S: pick the next RUNNABLE
    S->>B: swtch
    B->>B: return from its own trap: mret
    B->>S: next timer interrupt: yield
    S->>A: swtch, A returns from yield
```

### swtch 只存一部分 register

`swtch` 對呼叫它的人來說是一個普通的 C 函式。RISC-V 的呼叫慣例規定：

- `ra`、`sp`、`s0` 到 `s11`（**callee-saved**）：函式回來時必須跟呼叫前一樣。
- `t0` 到 `t6`、`a0` 到 `a7`（caller-saved）：函式可以隨便用。呼叫的人如果還要，compiler 會自己先存到 stack。

所以 `swtch` 只要存 14 個：`ra`、`sp`、`s0` 到 `s11`。

那被 timer 打斷的 thread 呢？它沒有「呼叫」任何東西，`t0` 之類的也在用。沒關係：`trap.S` 已經把**全部** register 存進 trapframe 了。兩層各管各的（圖的上方是高位址，stack 往下長）：

```text
  stack of thread A (one page)        stack of thread B
  +--------------------------+        +--------------------------+
  | frames of work()         |        | frames of work()         |
  +--------------------------+        +--------------------------+
  | trapframe: all registers |        | trapframe: all registers |
  | + mepc, mstatus          |        | + mepc, mstatus          |
  +--------------------------+        +--------------------------+
  | trap_handler, yield      |        | trap_handler, yield      |
  +--------------------------+ <--+   +--------------------------+ <--+
                                  |                                   |
          A.context.sp -----------+           B.context.sp -----------+
          A.context.ra = in yield             B.context.ra = in yield
```

`swtch` 換掉 `sp`，之後的 `ret` 就回到另一個 stack 上的 `yield`，一路返回到 `trap.S`，還原那個 thread 的 trapframe，`mret` 回到它被打斷的地方。

### 為什麼每個 thread 要自己存 mstatus

`mepc` 和 `mstatus` 只有一份。A 被打斷、切到 B，B 返回時執行 `mret`，而 `mret` 會改 `mstatus`：例如把 `MPP`（「回到哪個模式」）設成 U-mode。如果 A 回去時沿用這個值，A 就會掉到 U-mode。所以 Step 03 把 `mepc`、`mstatus` 放進 trapframe，每次 `mret` 前寫回自己那一份。

## 3. 程式碼

### 資料結構

**`kernel.h`**

```c
struct proc
{
    enum procstate state;
    int pid;
    uint8_t *kstack;        // one page
    struct context context; // where swtch continues this thread
    void (*entry)(void);    // the function the thread runs
};
```

### swtch

**`switch.S`**

```asm
    .globl swtch
swtch:
    sw ra, 0(a0)
    sw sp, 4(a0)
    sw s0, 8(a0)
```

`a0` 是第一個參數（`from`），`a1` 是第二個（`to`）。存完 14 個之後，從 `to` 讀回同樣的 14 個：

**`switch.S`**

```asm
    lw s11, 52(a1)
    ret
```

`ret` 跳到 `ra`，而 `ra` 剛剛換成了對方的。

### 第一次執行

新的 thread 從沒呼叫過 `swtch`，所以要假造一個 context：

**`proc.c`**

```c
        // Make it look as if the thread had called swtch from proc_start.
        memset(&p->context, 0, sizeof(p->context));
        p->context.ra = (uint32_t)proc_start;
        p->context.sp = (uint32_t)p->kstack + PAGE_SIZE;
```

第一次切過來時，`swtch` 的 `ret` 就會「回到」`proc_start` 的開頭：

**`proc.c`**

```c
static void proc_start(void)
{
    csr_set(mstatus, MSTATUS_MIE); // let the timer preempt this thread
    current->entry();
    proc_exit();
}
```

scheduler 執行時中斷是關的，新 thread 不是從 `mret` 進來的，所以要自己打開。thread 的函式 return 後自動 `proc_exit`。

### scheduler

**`proc.c`**

```c
            p->state = RUNNING;
            current = p;
            swtch(&scheduler_context, &p->context);
            current = 0;

            // Its stack can only be freed now that we no longer run on it.
            if (p->state == ZOMBIE)
            {
                proc_free(p);
            }
```

`swtch` 這一行看起來是呼叫一下就回來，其實中間跑了一整個時間片的 thread。挑選方法是最簡單的 **round robin**：照順序輪。

thread 結束時不能自己 `kfree` 自己的 stack（它正站在上面），所以先標成 `ZOMBIE`，換回 scheduler 後再清。

### yield 和 exit

**`proc.c`**

```c
// Give up the CPU. Called with interrupts off.
void yield(void)
{
    current->state = RUNNABLE;
    swtch(&current->context, &scheduler_context);
}
```

**`trap.c`**

```c
        timer_intr();
        if (current != 0)
        {
            yield(); // the time slice is over
        }
        return;
```

這三行就是 **preemption**（搶佔）。trap 裡中斷是關的，所以 `yield` 不會被打斷。`proc_exit` 是從 thread 直接呼叫的，中斷開著，要先自己關掉。

我們只有一個 hart，「關中斷」就保證沒有別人插進來，因此不需要 lock。如果有多個 hart，它們會同時讀寫 `procs` 和 free list，關自己的中斷擋不住別人，就必須用 lock（rv32os 有做）。

### 示範程式

**`main.c`**

```c
// kprintf is not atomic: without this, a thread could be preempted in the
// middle of a line and the other one would print into it.
static void print_step(char name, int step)
{
    csr_clear(mstatus, MSTATUS_MIE);
    kprintf("thread %c: step %d at tick %u\n", name, step, ticks);
    csr_set(mstatus, MSTATUS_MIE);
}
```

**`main.c`**

```c
        while (ticks < first_tick + (step - 1) * 20)
        {
            // busy
        }
        print_step(name, step);
```

A 在第 10、30、50 tick 印，B 在第 20、40、60。兩個迴圈都在忙等，沒有任何 `yield`。

`kalloc`、`proc_create` 這些也不能被打斷：這裡的 thread 不呼叫它們，所以沒事。之後的步驟裡，kernel 的程式碼都在中斷關閉下執行。

## 4. 跟上一步比

| 檔案 | 改了什麼 | 為什麼 |
|---|---|---|
| `switch.S`（新） | `swtch` | 換 register 和 stack，C 做不到 |
| `proc.c`（新） | proc table、scheduler、`yield` | |
| `trap.c` | timer 時呼叫 `yield` | 搶佔 |
| `kernel.h` | `struct context`、`struct proc` | |
| `main.c` | 兩個 thread | |

```bash
diff -r -x build -x README.md step05-kalloc step06-threads
```

## 5. 執行

```bash
cd step06-threads
make run
```

```text
mini-rv32os
thread A: step 1 at tick 10
thread B: step 1 at tick 21
thread A: step 2 at tick 30
thread B: step 2 at tick 41
thread A: step 3 at tick 50
thread B: step 3 at tick 60
all threads done, free pages: 32762 (at start: 32762)
```

B 有時晚一個 tick 才印：時間到的那一刻，CPU 可能正好在另一個 thread 手上。

## 6. 常見錯誤和練習

- **`proc_start` 忘了開中斷**：第一個 thread 的 `ticks` 永遠不動，整個卡住。
- **thread 用的 stack 超過 4 KB**：蓋到別的 page，沒有任何警告。
- **context 存少了一個 register**：症狀看 compiler 心情，很難查。

練習：

1. 加第三個 thread。
2. 拿掉 `print_step` 裡的兩行中斷開關，把 `kprintf` 放進不停印字的迴圈，看看輸出怎麼混在一起。

## 7. 下一步

現在所有 thread 都在 M-mode，誰都能改任何記憶體。要跑不受信任的程式，先給它一個自己的位址空間：[step07-paging](../step07-paging/README.md)
