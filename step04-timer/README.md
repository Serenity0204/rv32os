# Step 04：timer interrupt

[← step03-trap](../step03-trap/README.md) · [step05-kalloc →](../step05-kalloc/README.md)

## 1. 這一步要做什麼

讓 timer 每 10 毫秒打斷 kernel 一次（一次叫一個 **tick**，也就是 100 Hz）。`kmain` 每秒印一行，三秒後關機。

為什麼需要它？之後有多個程式時，一個程式如果一直跑不放手，kernel 要有辦法把 CPU 拿回來。timer interrupt 就是那個辦法。

## 2. 概念

### mtime 和 mtimecmp

QEMU virt 的 **CLINT** 提供兩個 64 位元的暫存器（同樣是 MMIO）：

```text
  0x0200bff8   mtime      counts up all the time, 10 MHz
  0x02004000   mtimecmp   compare value of hart 0

  timer interrupt is pending  <=>  mtime >= mtimecmp

  mtime ---------|----------|----------|-------->
                 ^          ^          ^
              mtimecmp   +100000    +100000     (100000 counts = 10 ms)
```

它不是「週期性」的 timer。每次中斷後，kernel 要自己把 `mtimecmp` 往後移，才會有下一次；移到未來也同時清掉了這次的中斷。

### interrupt 要過兩道開關

```text
  mie     bit 7  (MTIE)   enable the timer interrupt
  mstatus bit 3  (MIE)    enable interrupts at all (in M-mode)
  mstatus bit 7  (MPIE)   the value MIE had before the trap
```

兩個都打開，timer 中斷才會進來。trap 發生時，硬體把 `MIE` 存到 `MPIE`，再把 `MIE` 清成 0，所以 handler 執行時不會又被打斷。`mret` 把 `MPIE` 放回 `MIE`。

### 中斷和 exception 的差別

```mermaid
sequenceDiagram
    participant M as kmain (wfi loop)
    participant T as CLINT
    participant H as trap_handler
    loop every 10 ms
        T->>H: timer interrupt (mtime >= mtimecmp)
        H->>H: ticks++
        H->>T: move mtimecmp forward
        H->>M: mret
        M->>M: check ticks
    end
```

interrupt 發生在兩道指令之間。`mepc` 指向「還沒執行的下一道」，所以處理完直接回去就好，**不要**加 4。

### wfi

`wfi` 讓 hart 睡到有中斷為止，比一直空轉省電。它只是提示：醒來不代表你等的事發生了，所以要放在迴圈裡，每次重新檢查條件。

## 3. 程式碼

### 新的定義

**`riscv.h`**

```c
// mstatus bits
#define MSTATUS_MIE (1u << 3) // interrupts on (in M-mode)

// mie bits
#define MIE_MTIE (1u << 7) // machine timer interrupt enable

// mcause: the top bit says interrupt, the rest says which one
#define CAUSE_INTERRUPT (1u << 31)
#define IRQ_M_TIMER 7
```

### 讀寫 64 位元的暫存器

**`timer.c`**

```c
    // Try again if the low half overflowed between the two reads.
    do
    {
        high = CLINT_MTIME[1];
        low = CLINT_MTIME[0];
    } while (CLINT_MTIME[1] != high);
```

32 位元的 CPU 要讀兩次。如果兩次之間低半部剛好進位，會拼出一個差很多的值，所以再讀一次高半部確認沒變。

**`timer.c`**

```c
static void write_mtimecmp(uint64_t value)
{
    // Make the high half huge first, so no half-written value is in the past.
    CLINT_MTIMECMP[1] = 0xffffffff;
    CLINT_MTIMECMP[0] = (uint32_t)value;
    CLINT_MTIMECMP[1] = (uint32_t)(value >> 32);
}
```

寫入也分兩次。先把高半部寫成最大值，中間狀態就不會剛好「已經到期」而冒出多餘的中斷。

### 開 timer、處理 tick

**`timer.c`**

```c
void timer_init(void)
{
    next_tick = read_mtime() + TICK_INTERVAL;
    write_mtimecmp(next_tick);
    csr_set(mie, MIE_MTIE);
}

void timer_intr(void)
{
    ticks++;

    // Moving mtimecmp into the future also clears the pending interrupt.
    next_tick += TICK_INTERVAL;
    write_mtimecmp(next_tick);
}
```

下一次時間是用「上次預定的時間」加上間隔，不是用「現在」，這樣處理中斷花掉的時間不會累積成誤差。

`ticks` 宣告成 `volatile`：它會在 interrupt 裡被改掉，compiler 看不出來，沒有 `volatile` 的話可能只讀一次就不再讀。

### 分派

**`trap.c`**

```c
    if (cause == (CAUSE_INTERRUPT | IRQ_M_TIMER))
    {
        timer_intr();
        return;
    }
```

### 主程式

**`main.c`**

```c
    timer_init();
    csr_set(mstatus, MSTATUS_MIE); // interrupts on

    for (uint32_t second = 1; second <= 3; second++)
    {
        while (ticks < second * TICK_HZ)
        {
            asm volatile("wfi"); // sleep until an interrupt
        }
        kprintf("second %u: ticks = %u\n", second, ticks);
    }

    shutdown(0);
```

### panic 要先關中斷

**`printf.c`**

```c
    // Nothing else may run from here on.
    csr_clear(mstatus, MSTATUS_MIE);
```

有了中斷之後，`panic` 印到一半可能被打斷，之後的步驟還可能切換到別的程式。先關掉。

## 4. 跟上一步比

| 檔案 | 改了什麼 | 為什麼 |
|---|---|---|
| `timer.c`（新） | 設定 CLINT、計算 tick | |
| `trap.c` | 多一個 timer interrupt 的分支 | |
| `riscv.h` | `mstatus`、`mie`、`mcause` 的 bit | |
| `kernel.h` | `TICK_HZ`、`ticks`、timer 函式 | |
| `printf.c` | `panic_at` 先關中斷 | |
| `main.c` | 改成示範 tick | |

`trap.S` 完全不用改：interrupt 和 exception 用同一個入口。`ebreak` 的處理保留著，只是示範程式不再用它。

```bash
diff -r -x build -x README.md step03-trap step04-timer
```

## 5. 執行

```bash
cd step04-timer
make run
```

```text
mini-rv32os
second 1: ticks = 100
second 2: ticks = 200
second 3: ticks = 300
```

每一行大約隔一秒出現，最後 QEMU 自己結束。

## 6. 常見錯誤和練習

- **沒有任何 `second` 訊息，程式卡住**：檢查 `mie.MTIE` 和 `mstatus.MIE` 是不是兩個都開了。
- **忘了移動 `mtimecmp`**：中斷一直是 pending，`mret` 回去馬上又進來，`kmain` 幾乎沒有進度。
- **在 handler 裡對 interrupt 做 `mepc += 4`**：會跳過一道正常的指令。

練習：

1. 把 `TICK_HZ` 改成 1000。一秒的長度有變嗎？為什麼？
2. 在 `timer_intr` 裡每 50 個 tick 印一個 `.`，觀察它和 `kmain` 的輸出怎麼交錯。

## 7. 下一步

有了定期打斷的能力，就可以開始準備跑多個執行緒。第一件事是能分配記憶體給它們的 stack：[step05-kalloc](../step05-kalloc/README.md)
