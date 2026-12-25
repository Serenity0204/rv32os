# Step 11：device interrupt、磁碟和鍵盤

[← step10-fork](../step10-fork/README.md) · [step12-fs →](../step12-fs/README.md)

## 1. 這一步要做什麼

加兩個裝置：讓 UART 能**輸入**，讓 kernel 能讀寫**磁碟**。兩個都用 interrupt 通知 kernel，等待的 process 去睡覺，不佔 CPU。

## 2. 概念

### PLIC

timer 有自己的中斷線。其他裝置的中斷先送到 **PLIC**（platform-level interrupt controller），由它轉給 hart，在 CPU 看來只是一種「external interrupt」。

```mermaid
flowchart LR
    U["UART (irq 10)"] --> P[PLIC]
    D["virtio disk (irq 1-8)"] --> P
    P -- "external interrupt" --> H[hart]
    T["CLINT timer"] -- "timer interrupt" --> H
```

handler 的步驟：向 PLIC **claim**（拿到是哪個 irq）、處理裝置、**complete**（告訴 PLIC 做完了，可以再送）。

### console：誰先到不一定

按鍵可能在任何時候來，不一定有人正在 `read`。所以中斷 handler 把字元放進一個緩衝區，`read` 從裡面拿。緩衝區只在按下 Enter 後才把「一行」交出去，這之前可以用 Backspace 修改。

```text
  buf (256 bytes, used as a ring)
  +-------------+----------------+------------------+
  | read lines  | finished lines | line being typed |
  +-------------+----------------+------------------+
                ^                ^                  ^
             read_pos         line_pos           edit_pos
```

緩衝區滿了，多的字元直接丟掉。最後一格只留給行尾（Enter 或 Ctrl-D），否則「全滿但沒有一行」就永遠讀不出來。

### virtio 磁碟

QEMU 的磁碟是 **virtio** 裝置。kernel 和裝置透過記憶體裡的三個結構溝通，合起來叫 virtqueue：

```text
  descriptor table            avail ring (driver -> device)
  +---+------+-----+------+   +-----+--------------------+
  | 0 | addr | len | next |<--| idx | ring[]: 0, 0, ...  |
  | 1 | addr | len | next |   +-----+--------------------+
  | 2 | addr | len |      |
  |...|      |     |      |   used ring (device -> driver)
  +---+------+-----+------+   +-----+--------------------+
                              | idx | ring[]: id, len    |
                              +-----+--------------------+
```

一個磁碟要求用三個 descriptor 串起來：

| descriptor | 內容 | 裝置 |
|---|---|---|
| 0 header | 讀或寫、第幾個 sector | 讀它 |
| 1 data | 4 KB 的 buffer | 讀磁碟時寫它，寫磁碟時讀它 |
| 2 status | 1 byte 結果，0 = 成功 | 寫它 |

流程：填好 descriptor，把第一個的編號放進 avail ring，`avail.idx` 加 1，寫 `QUEUE_NOTIFY`。裝置做完後把編號放進 used ring、`used.idx` 加 1，然後發中斷。

裝置是「另一個人」在讀我們的記憶體，所以順序很重要：**fence** 指令保證前面的寫入先被看到，才輪到後面的。

## 3. 程式碼

### PLIC

**`plic.c`**

```c
void plic_enable(int irq)
{
    PLIC_PRIORITY(irq) = 1; // 0 would mean never
    PLIC_ENABLE |= 1u << irq;
}
```

**`plic.c`**

```c
    // Claim: which device is it? 0 means none.
    int irq = PLIC_CLAIM;
    if (irq == 0)
    {
        return;
    }
```

處理完寫回 `PLIC_CLAIM` 就是 complete。`plic_init` 另外打開 `mie.MEIE`。`trap.c` 多一個分支呼叫 `plic_intr`。

### UART 輸入

**`uart.c`**

```c
void uart_intr(void)
{
    while (UART_REG(UART_LSR) & UART_LSR_DR)
    {
        console_input(UART_REG(UART_RBR));
    }
}
```

**`console.c`**

```c
    buf[edit_pos++ % CONSOLE_BUF] = c;
    if (c != CTRL_D)
    {
        uart_putc(c); // echo
    }
    if (ends_line)
    {
        line_pos = edit_pos;
        wakeup(&line_pos);
    }
```

終端機不會自己顯示你打的字，是 kernel **echo** 回去的。`console_read` 沒有完整的行就睡：

**`console.c`**

```c
    while (read_pos == line_pos)
    {
        sleep(&line_pos);
    }
```

它最多複製 `n` bytes，沒拿完的留給下一次 `read`。Ctrl-D 讓 `read` 回傳 0，代表輸入結束。

### 找到磁碟

**`virtio.c`**

```c
        base = VIRTIO_BASE(slot);
        if (MAGIC != 0x74726976 || VERSION != 2 || DEVICE_ID != 2)
        {
            continue;
        }
```

掃 8 個位置。之後照 virtio 規格的順序初始化：reset、`ACKNOWLEDGE`、`DRIVER`、協商功能（我們什麼都不要，只表明是 virtio 1）、`FEATURES_OK`、告訴裝置三個結構的位址、`DRIVER_OK`。

### 送出要求

**`virtio.c`**

```c
    avail.ring[avail.idx % QUEUE_SIZE] = 0; // the chain starts at desc[0]
    fence();                                // the entry before the index
    avail.idx++;
    fence(); // the index before the notification
    QUEUE_NOTIFY = 0;
```

**`virtio.c`**

```c
    if (current != 0)
    {
        // Interrupts are off, so the interrupt cannot slip in between the
        // test and sleep(). Others run while we wait.
        while (used.idx == used_seen)
        {
            sleep(&used_seen);
        }
    }
    else
    {
        // At boot there is no process to put to sleep: poll.
        while (used.idx == used_seen)
        {
        }
        INTERRUPT_ACK = INTERRUPT_STATUS;
    }
```

這裡又是 Step 10 的 lost wakeup 問題，解法一樣：中斷關著，完成中斷只會在大家睡著或回到 user mode 後才進來。

我們一次只送一個要求（`busy`），其他想用磁碟的 process 在外面睡：

**`virtio.c`**

```c
    while (busy)
    {
        sleep(&busy);
    }
    busy = 1;
```

磁碟回報錯誤時 `disk_rw` 回傳 -1，不 panic。

### 暫時的 system call

還沒有檔案系統，先用 `readblock(block, buf, n)` 讓 user 程式碰到磁碟，下一步拿掉。

**`syscall.c`**

```c
    char *page = kalloc(); // too big for the kernel stack
    if (page == 0)
    {
        return -1;
    }
```

kernel stack 只有一頁，4 KB 的 buffer 不能放在上面。system call 中途睡著時，整個呼叫鏈都留在那一頁上。

## 4. 跟上一步比

| 檔案 | 改了什麼 | 為什麼 |
|---|---|---|
| `plic.c`（新） | device interrupt | |
| `console.c`（新） | 行緩衝、`console_read` | 鍵盤輸入 |
| `virtio.c`（新） | 磁碟驅動程式 | |
| `uart.c` | 開接收中斷 | |
| `trap.c`、`riscv.h` | external interrupt | |
| `syscall.c`、`syscall.h` | `read`、`readblock` | |
| `main.c` | 初始化裝置，開機時讀 block 0 | |
| `Makefile` | 建 `disk.img`，QEMU 掛上磁碟 | |
| `user/` | init 改成測磁碟和輸入 | |

```bash
diff -r -x build -x README.md step10-fork step11-disk
```

## 5. 執行

`Makefile` 給 QEMU 多了磁碟的參數：

**`Makefile`**

```make
             -global virtio-mmio.force-legacy=false \
             -drive file=$(BUILD)/disk.img,if=none,format=raw,id=hd0 -device virtio-blk-device,drive=hd0
```

```bash
cd step11-disk
make run
```

打 `hello` 按 Enter，再打一行長的，最後按 Ctrl-D：

```text
mini-rv32os
block 0: this is block 0
init: reading block 100000 returned -1
init: 3 children read their own block
init: type lines, Ctrl-D ends
hello
init: read 6 bytes: hello
a line longer than fifteen bytes
init: read 15 bytes: a line longer t
init: read 15 bytes: han fifteen byt
init: read 3 bytes: es
init: end of input
all processes done, free pages: 32759 (at start: 32759)
```

## 6. 常見錯誤和練習

- **忘了 `force-legacy=false`**：`VERSION` 是 1，印出 `no disk`。
- **忘了 complete**：同一個裝置的中斷只來一次。
- **忘了 ack 裝置**：中斷一直 pending。
- **data descriptor 沒設 `DESC_WRITE`**：讀磁碟時裝置不能寫你的 buffer。

練習：

1. 讓 Ctrl-U 清掉整行。
2. 用 `disk_rw` 寫一個 block，重開 QEMU 後讀回來。

## 7. 下一步

用 block 編號找資料太不方便了。下一步做檔案系統：[step12-fs](../step12-fs/README.md)
