# Step 01：開機，印出第一行字

[下一步：step02-printf →](../step02-printf/README.md)

## 1. 這一步要做什麼

做出最小的 kernel：QEMU 開機後跳到我們的程式，我們準備好 C 語言需要的環境，然後在 console 印出兩行字：

```text
mini-rv32os
Hello from the kernel!
```

需要的工具：`qemu-system-riscv32`、`riscv64-unknown-elf-gcc`（名字是 riscv64，也能編 32 位元）和 `make`。

## 2. 概念

### 沒有 OS 幫你

平常寫的 C 程式跑在 OS 上面：OS 把程式載入記憶體、準備 stack，`printf` 最後也是請 OS 幫忙。現在我們寫的就是 OS 本身，下面只有硬體。這叫 bare metal，所以：

- 沒有 libc。編譯器只提供 `stdint.h` 這類只有型別和巨集的 header（`-ffreestanding`、`-nostdlib`）。
- stack、全域變數的初值，都要自己準備。
- 要印字，就自己直接操作硬體。

### 我們的機器：QEMU virt

QEMU 的 `virt` 是一台虛擬的 RISC-V 電腦。CPU 看到的是一個位址空間，RAM 和各種裝置各佔一段：

```text
  address
  0x00001000  +---------------------------+  boot ROM (a few instructions)
  0x00100000  +---------------------------+  test device (power off, step 02)
  0x02000000  +---------------------------+  CLINT  (timer,          step 04)
  0x0c000000  +---------------------------+  PLIC   (device irq,     step 11)
  0x10000000  +---------------------------+  UART   (console,        step 01)
  0x10001000  +---------------------------+  virtio (disk,           step 11)
  0x80000000  +---------------------------+  RAM, 128 MB (-m 128M)
              |  our kernel               |
              |  ...                      |
  0x88000000  +---------------------------+  end of RAM
```

中間的空白處沒有東西，圖也沒有照比例畫。

### 開機流程

RISC-V 把一個 CPU 核心叫做 **hart**。開機時 hart 處於權限最高的 **M-mode**（machine mode），什麼都能做。之後 user 程式會跑在權限低的 **U-mode**。

```mermaid
flowchart LR
    A["power on<br/>pc = 0x1000<br/>M-mode"] --> B["boot ROM"]
    B --> C["_start (boot.S)<br/>at 0x80000000"]
    C --> D["set sp"]
    D --> E["clear .bss"]
    E --> F["kmain (main.c)"]
```

我們用 `-bios none` 啟動，所以沒有任何韌體：QEMU 的 boot ROM 只有幾道指令，做完就跳到 `0x80000000`。真的系統（例如 Linux）通常先跑韌體（OpenSBI），kernel 跑在中間層的 S-mode；我們為了簡單，整個 kernel 都跑在 M-mode。

boot ROM 跳過來時，還在 register `a1` 放了 device tree（描述這台機器有哪些硬體的資料）的位址。我們的 kernel 不讀它，直接把裝置位址寫死在程式裡。

### Linker script：程式要放在哪裡

compiler 把每個 `.c`、`.S` 編成 object file，裡面分成幾種 section：`.text`（指令）、`.rodata`（唯讀資料，例如字串）、`.data`（有初值的全域變數）、`.bss`（沒有初值的全域變數）。**linker** 依照 linker script 決定每一段的位址，輸出一個 ELF 檔。我們要的配置是：

```text
  0x80000000  +------------------+  <- _start
              | .text            |  code
              | .rodata          |  constants, strings
  (align 4K)  +------------------+
              | .data            |  initialized variables
              +------------------+  <- bss_start
              | .bss             |  zeroed by boot.S
              +------------------+  <- bss_end
              | boot stack 16 KB |  grows downward
              +------------------+  <- stack_top
  (align 4K)  +------------------+  <- kernel_end
              | free memory      |
```

### UART 和 MMIO

**UART** 是序列埠，QEMU 的 `-nographic` 把它接到你的終端機。硬體的控制暫存器被放在某些記憶體位址上，讀寫那些位址就是在跟硬體講話，這叫 **MMIO**（memory-mapped I/O）。QEMU virt 的 UART（型號 16550）在 `0x10000000`：

```text
  0x10000000 + 0   THR  write a byte here -> it is sent out
  0x10000000 + 5   LSR  bit 5 (THRE) = 1  -> THR is free
```

## 3. 程式碼

全部只有五個原始檔和一個 `Makefile`。

### 第一道指令

**`boot.S`**

```asm
    .section .text.boot
    .globl _start
_start:
    # C code needs a stack.
    la sp, stack_top
```

CPU 剛開機時，register 裡的值不能拿來用。C 函式一進去就可能把東西存到 stack，所以第一件事是讓 `sp`（stack pointer）指到一塊可用的記憶體。`la` 是「load address」。stack 往低位址長，所以指到最上面。

`.section .text.boot` 把這段放到一個獨立的 section，linker script 會保證它排在最前面。

**`boot.S`**

```asm
    # C code expects uninitialized globals to be zero.
    la t0, bss_start
    la t1, bss_end
1:
    bgeu t0, t1, 2f
    sw zero, 0(t0)
    addi t0, t0, 4
    j 1b
2:
    call kmain
```

C 語言保證沒給初值的全域變數是 0。平常是 OS 的 loader 清的，現在要自己清：從 `bss_start` 到 `bss_end`，一次寫 4 bytes 的 0。`1:`、`2:` 是臨時 label，`1b` 表示往回（backward）找 `1`，`2f` 表示往後（forward）找 `2`。

**`boot.S`**

```asm
    # kmain has nothing to return to: sleep forever.
3:
    wfi
    j 3b
```

`kmain` 如果 return，不能讓 CPU 繼續往下亂跑。`wfi`（wait for interrupt）讓 hart 休息。

### 放到對的位址

**`kernel.ld`**

```ld
    /* QEMU virt: RAM starts here, and so does execution. */
    . = 0x80000000;

    .text :
    {
        KEEP(*(.text.boot))
        *(.text .text.*)
    } :text
```

`.` 是「目前的位址」。先放 `.text.boot`，所以 `_start` 剛好在 `0x80000000`。

**`kernel.ld`**

```ld
    /* 16 KB boot stack. It grows down from stack_top. */
    .stack (NOLOAD) :
    {
        . = ALIGN(16);
        . += 0x4000;
        stack_top = .;
    } :data

    /* First free address after the kernel. */
    . = ALIGN(4096);
    kernel_end = .;
```

stack 就是在 linker script 裡空出 16 KB。`bss_start`、`stack_top`、`kernel_end` 這些符號可以直接在組合語言和 C 裡使用。`kernel_end` 之後的 RAM 沒有人用，Step 05 會拿來做記憶體分配。

### 印字

**`uart.c`**

```c
// The 16550 UART of the QEMU virt machine. Its registers are one byte each.
#define UART_BASE 0x10000000
#define UART_REG(offset) (*(volatile uint8_t *)(UART_BASE + (offset)))
```

把位址轉型成指標，就能像變數一樣讀寫硬體暫存器。`volatile` 很重要：它告訴 compiler 每次讀寫都要真的做，不能省略或合併。

**`uart.c`**

```c
void uart_putc(char c)
{
    while ((UART_REG(UART_LSR) & UART_LSR_THRE) == 0)
    {
    }
    UART_REG(UART_THR) = c;
}
```

先等 UART 有空（THRE 變成 1），再把一個字元寫進 THR。這種「一直問硬體好了沒」的做法叫 **polling**。

**`main.c`**

```c
void kmain(void)
{
    uart_puts("mini-rv32os\n");
    uart_puts("Hello from the kernel!\n");
}
```

所有跨檔案共用的宣告都放在 `kernel.h`。

### Makefile 的重點

**`Makefile`**

```make
CFLAGS := -march=$(MARCH) -mabi=ilp32 -mcmodel=medany -std=gnu11 -ffreestanding -fno-pic \
          -fno-stack-protector -fno-tree-loop-distribute-patterns -Og -g -Wall -Wextra
LDFLAGS := -nostdlib -static -T kernel.ld
```

| 參數 | 意思 |
|---|---|
| `-march=rv32ima...` | 32 位元 RISC-V，有乘除法（M）和 atomic（A） |
| `-mabi=ilp32` | `int`、`long`、指標都是 32 位元 |
| `-mcmodel=medany` | 程式可以放在 `0x80000000` 這種高位址 |
| `-ffreestanding`、`-nostdlib` | 沒有 OS，也不連結 libc |
| `-fno-tree-loop-distribute-patterns` | 不要把迴圈偷換成 `memset` 之類的函式呼叫 |
| `-Og -g` | 適合除錯的最佳化，加上除錯資訊 |

`MARCH` 那一行是在試你的工具鏈認得哪一種寫法。

**`Makefile`**

```make
QEMU := qemu-system-riscv32
QEMUFLAGS := -machine virt -bios none -m 128M -nographic -kernel $(BUILD)/kernel.elf
```

## 4. 跟上一步比

這是第一步，沒有上一步。檔案清單：

| 檔案 | 內容 |
|---|---|
| `boot.S` | 第一道指令：設 stack、清 `.bss`、呼叫 `kmain` |
| `kernel.ld` | 記憶體配置 |
| `main.c` | `kmain` |
| `uart.c` | 印字元和字串 |
| `kernel.h` | 共用宣告 |
| `Makefile` | 編譯和執行 |

## 5. 執行

```bash
cd step01-boot
make run
```

```text
mini-rv32os
Hello from the kernel!
```

kernel 印完就停在 `wfi`，QEMU 不會自己結束。先按 `Ctrl-A`，放開後按 `x` 離開。

想用 gdb 一步一步看，開兩個終端機：

```bash
make gdb
```

```bash
gdb-multiarch build/kernel.elf -ex 'target remote :1234'
```

`make gdb` 讓 QEMU 停在第一道指令之前等 gdb 連上。連上後輸入 `break kmain`、`continue`。沒有 `gdb-multiarch` 的話，工具鏈附的 `riscv64-unknown-elf-gdb` 也可以。

## 6. 常見錯誤和練習

- **完全沒有輸出**：多半是 `_start` 不在 `0x80000000`，或忘了設 `sp`。用 `riscv64-unknown-elf-nm -n build/kernel.elf` 看 `_start` 的位址。
- **忘了清 `.bss` 好像也沒事**：QEMU 的 RAM 一開始剛好是 0。真的硬體不保證。
- **stack 爆掉不會有錯誤訊息**：16 KB 用完會直接蓋到 `.bss`。kernel 裡不要放很大的區域變數。

練習：

1. 讓 `uart_puts` 遇到 `'\n'` 時先送一個 `'\r'`，想想看有些序列終端機為什麼需要它。
2. 寫一個函式用十六進位印出 `kernel_end` 的位址（下一步我們會做完整版）。

## 7. 下一步

只能印固定字串很難除錯。下一步做 `kprintf` 和 `panic`：[step02-printf](../step02-printf/README.md)
