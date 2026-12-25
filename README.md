# mini-rv32os：一步一步做出一個小 kernel

從第一道指令開始，用 13 個步驟做出一個跑在 QEMU 上的 RISC-V（RV32）kernel。最後它有 virtual memory、process、system call、磁碟上的檔案系統和一個 shell。

適合懂 C 和基本計算機組織、但沒寫過 OS、也沒讀過 RISC-V privileged spec 的人。用語第一次出現時會解釋。

這是教學用的精簡版。完整版是 [rv32os](https://github.com/Serenity0204/rv32os)（C++，含自己寫的 emulator、多核心、demand paging 等），兩者的差別見 [Step 13 的對照表](step13-shell/README.md#7-接下來)。

## 做完之後的樣子

```text
mini-rv32os
$ ls
init 6032
sh 6688
ls 5992
cat 6252
echo 6044
free 5956
rm 6060
motd 57
numbers 8893
$ cat motd
Welcome to mini-rv32os! This text is a file on the disk.
$ echo hello > greeting
$ cat greeting motd
hello
Welcome to mini-rv32os! This text is a file on the disk.
$ free
free pages: 32738
$ exit
all processes done, free pages: 32756 (at start: 32756)
```

## 安裝

Ubuntu / Debian：

```bash
sudo apt install qemu-system-misc gcc-riscv64-unknown-elf make gcc libc6-dev gdb-multiarch
```

| 套件 | 提供 |
|---|---|
| `qemu-system-misc` | `qemu-system-riscv32` |
| `gcc-riscv64-unknown-elf` | cross compiler，會一起裝 `binutils-riscv64-unknown-elf`（`ld`、`nm`、`addr2line`） |
| `make`、`gcc`、`libc6-dev` | 建置；Step 12 起要用你電腦的 compiler 編 `mkfs` |
| `gdb-multiarch` | 除錯用，可以不裝 |

名字是 riscv64 的工具鏈也能編 32 位元。部分較新的發行版把 `qemu-system-riscv32` 放在 `qemu-system-riscv` 套件。測試過的版本：Ubuntu 24.04、QEMU 8.2.2、GCC 13.2.0，以及 SiFive 的 GCC 10.1.0。

macOS（**沒有測試過**）：`brew install qemu riscv64-elf-gcc riscv64-elf-gdb`，之後所有 `make` 指令加上 `CROSS=riscv64-elf-`。

## 怎麼跑

```bash
git clone -b mini-rv32os https://github.com/Serenity0204/rv32os mini-rv32os
cd mini-rv32os/step13-shell
make run
```

每個步驟的資料夾都是一個完整的 kernel，進去 `make run` 就能跑。離開 QEMU：先按 `Ctrl-A`，放開後按 `x`。

## 目錄

| 步驟 | 新增的東西 | 你會看到 |
|---|---|---|
| [01 開機](step01-boot/README.md) | `boot.S`、linker script、UART | 兩行 hello |
| [02 kprintf](step02-printf/README.md) | `kprintf`、`panic`、關機 | 各種格式的輸出 |
| [03 trap](step03-trap/README.md) | 保存 register、處理 exception | 跳過 `ebreak`，接著 panic |
| [04 timer](step04-timer/README.md) | timer interrupt | 每秒一行 |
| [05 記憶體](step05-kalloc/README.md) | page allocator | 分配和歸還 page |
| [06 thread](step06-threads/README.md) | context switch、scheduler | 兩個 thread 交錯執行 |
| [07 page table](step07-paging/README.md) | Sv32 page table | 位址轉換的結果 |
| [08 user mode](step08-user/README.md) | U-mode、PMP、kernel stack | 出錯的程式被殺掉，別的繼續 |
| [09 system call](step09-syscall/README.md) | `ecall`、ELF 載入、`sleep` | C 寫的 user 程式 |
| [10 fork](step10-fork/README.md) | `fork`、`wait`、init | parent 和 child |
| [11 裝置](step11-disk/README.md) | PLIC、virtio 磁碟、鍵盤輸入 | 讀磁碟、回應你打的字 |
| [12 檔案系統](step12-fs/README.md) | 檔案、file descriptor、`exec`、`mkfs` | 程式和資料都在磁碟上 |
| [13 shell](step13-shell/README.md) | shell 和幾個指令 | 可以互動的系統 |

## 完成的 kernel 長什麼樣

一個 trap 從進來到處理，經過的檔案：

```mermaid
flowchart TD
    U["user programs (user/)"] -- "ecall, fault, interrupt" --> T["trap.S: save registers"]
    T --> C["trap.c: why?"]
    C -- "system call" --> S["syscall.c"]
    C -- "timer" --> TM["timer.c"]
    C -- "device" --> P["plic.c"]
    C -- "fault" --> PR["proc.c, switch.S:<br/>processes, scheduler"]
    TM --> PR
    S --> PR
    S --> F["file.c"]
    PR --> E["elf.c: exec"]
    E --> FS["fs.c"]
    F --> FS
    F -- "read" --> CO["console.c"]
    F -- "write" --> UA["uart.c"]
    P --> UA
    UA -- "input" --> CO
    P --> V["virtio.c: disk"]
    FS --> V
    PR --> VM["vm.c, kalloc.c:<br/>memory"]
    S --> VM
```

處理完後回到 `trap.S`，還原 register，`mret` 回 user。開機則是 `boot.S` → `main.c`。

QEMU virt 上的 physical memory（`kernel.elf` 的位址依 compiler 版本略有不同）：

```text
  0x00100000  +-------------------------------+  test device (power off)
  0x02000000  +-------------------------------+  CLINT (timer)
  0x0c000000  +-------------------------------+  PLIC
  0x10000000  +-------------------------------+  UART
  0x10001000  +-------------------------------+  8 virtio slots (disk)
  0x80000000  +-------------------------------+  RAM starts, _start
              | .text, .rodata                |
              | .data, .bss                   |
              | boot stack (16 KB)            |  used by the scheduler
  0x80009000  +-------------------------------+  kernel_end
              | pages handed out by kalloc:   |
              | page tables, user memory,     |
              | kernel stacks, buffers        |
  0x88000000  +-------------------------------+  end of RAM (128 MB)
```

user 程式看到的是另一套（virtual）位址：程式從 `0x00010000` 開始，stack 在 `0x00400000` 下面。

## 怎麼讀

1. 照順序。每一步都建立在上一步的程式上。
2. 讀文章，跑一次，再打開原始碼。
3. 看這一步到底改了什麼：

```bash
diff -r -x build -x README.md step05-kalloc step06-threads
```

4. 做每篇最後的練習。改壞了看看會發生什麼事，是最快的學法。

## 用 gdb 除錯

在一個終端機：

```bash
cd step13-shell
make gdb
```

QEMU 會停在第一道指令之前。另一個終端機：

```bash
cd step13-shell
gdb-multiarch build/kernel.elf
```

下面是一段實際的操作：停在第一個 trap。

```text
(gdb) target remote :1234
(gdb) break trap_handler
Breakpoint 1 at 0x80002b70: file trap.c, line 12.
(gdb) continue
Breakpoint 1, trap_handler (tf=0x87ffcf70) at trap.c:12
12	{
(gdb) print $mcause
$1 = 8
(gdb) print current->pid
$2 = 1
(gdb) print/x *tf
$3 = {ra = 0x10414, sp = 0x3fffd0, gp = 0x0, tp = 0x0, t0 = 0x0, t1 = 0x0, t2 = 0x0, s0 = 0x0, s1 = 0x0, a0 = 0x0, a1 = 0x0, a2 = 0x0, a3 = 0x0, a4 = 0x0, a5 = 0x0, a6 = 0x0, a7 = 0x5, s2 = 0x0, s3 = 0x0, s4 = 0x0, s5 = 0x0, s6 = 0x0, s7 = 0x0, s8 = 0x0, s9 = 0x0, s10 = 0x0, s11 = 0x0, t3 = 0x0, t4 = 0x0, t5 = 0x0, t6 = 0x0, mepc = 0x10358, mstatus = 0x80, pad = {0x0, 0x0, 0x0}}
(gdb) backtrace
#0  trap_handler (tf=0x87ffcf70) at trap.c:12
#1  0x80000154 in trap_vector () at trap.S:57
Backtrace stopped: frame did not save the PC
(gdb) print/x vm_translate(current->pagetable, tf->mepc, 0)
$4 = 0x87ffa358
(gdb) x/2i $
   0x87ffa358:	ecall
   0x87ffa35c:	ret
```

讀法：`mcause` 8 是 user mode 的 `ecall`，process 是 pid 1（init），`a7 = 5` 是 `SYS_fork`。

`mepc` 是 user 的 virtual address。這時 CPU 在 M-mode，gdb 讀記憶體用的是 physical address，直接 `x/2i tf->mepc` 會得到 `Cannot access memory`，所以先呼叫 `vm_translate` 換算。位址和行號會依版本而不同。

其他好用的指令：`break syscall`、`stepi`、`info registers`、`x/4i $pc`。kernel 當掉時，`panic` 印出的 `pc` 可以用 `riscv64-unknown-elf-addr2line -e build/kernel.elf <pc>` 查行號。

## 自動測試

`test.sh` 把每一步重新編譯、在 QEMU 裡執行、比對輸出。有編譯警告也算失敗。

```bash
./test.sh
./test.sh step13-shell
CROSS=/path/to/bin/riscv64-unknown-elf- ./test.sh
```

它建置在各步驟的 `build/test/`，不會動到你的 `build/` 和磁碟內容。
