# Step 13：shell

[← step12-fs](../step12-fs/README.md)

## 1. 這一步要做什麼

寫一個 **shell**：讀一行指令，執行對應的程式。加上 `ls`、`cat`、`echo`、`rm`、`free` 和輸出重導向 `>`。做完這步，你有一個可以互動使用的小系統。

## 2. 概念

shell 是一個普通的 user 程式，沒有任何特權。它只用了前面做好的 system call：

```mermaid
flowchart TD
    A["print $ and read a line"] --> B["split into words"]
    B --> C{"exit?"}
    C -- yes --> Z["shell exits"]
    C -- no --> D["fork"]
    D -- child --> E["redirect fd 1 if there is >"]
    E --> F["exec(words[0], words)"]
    D -- parent --> G["wait"]
    G --> A
```

### 為什麼 fork 和 exec 分開

因為中間有空檔。child 可以先調整自己的 fd，再 `exec`；新程式照常寫 fd 1，完全不知道自己寫到檔案裡。`ls > list` 不需要 `ls` 做任何事。

```text
  before                 close(1)               open("list", O_WRITE)
  0 -> console           0 -> console           0 -> console
  1 -> console           1 -> (free)            1 -> file "list"
  2 -> console           2 -> console           2 -> console
```

`open` 一定回傳最小的空 fd，所以新檔案正好落在 1。錯誤訊息走 fd 2，不會跑進檔案。

### 關機

`exit` 必須是 shell 內建的：`exit` 如果是另一個程式，結束的只是那個 child。shell 結束後，init 的 `wait` 拿到它，init 也結束，kernel 就關機。

```text
  init (pid 1)
   └── sh
        └── ls, cat, ...   (one at a time)
```

## 3. 程式碼

### init

**`user/init.c`**

```c
    int shell = fork();
    if (shell == 0)
    {
        char *argv[] = {"sh", 0};
        exec("sh", argv);
        dprintf(2, "init: cannot run sh\n");
        exit(1);
    }

    // Orphans become our children, so there may be others to wait for.
    int pid;
    while ((pid = wait(0)) > 0 && pid != shell)
    {
    }
    return 0;
```

### 切字

**`user/sh.c`**

```c
        if (*p == ' ')
        {
            *p++ = '\0';
            continue;
        }
```

在原地把空白換成 `'\0'`，`argv[]` 直接指進這一行，不用另外配置記憶體。`>` 自己算一個符號，所以 `echo a>f` 也可以。沒有引號、pipe 和變數。

### 執行

**`user/sh.c`**

```c
    if (outfile != 0)
    {
        close(1);
        // open takes the lowest free descriptor, which is now 1.
        if (open(outfile, O_WRITE) != 1)
        {
            dprintf(2, "sh: cannot write %s\n", outfile);
            exit(1);
        }
    }
    exec(argv[0], argv);
    dprintf(2, "sh: %s: unknown command\n", argv[0]);
    exit(1);
```

`exec` 成功就不會回來；回來了就代表找不到程式。

**`user/sh.c`**

```c
        int pid = fork();
        if (pid == 0)
        {
            run(argv, outfile);
        }
        if (pid < 0)
        {
            dprintf(2, "sh: cannot fork\n");
            continue;
        }
        wait(0);
```

### ls 和 rm 需要的 system call

`list(i, &info)` 回傳 directory 第 `i` 格的名字和大小。`unlink(name)` 刪除檔案：

**`syscall.c`**

```c
    fs_lock();
    int result = -1;
    int ino = fs_lookup(name);
    if (ino >= 0 && !file_in_use(ino))
    {
        result = fs_unlink(ino);
    }
    fs_unlock();
```

還被開著的檔案不給刪。否則它的 directory entry 可能被新檔案拿走，舊的 fd 就寫到別人身上。Unix 的做法是先移除名字，最後一個 `close` 才回收。

**`fs.c`**

```c
    if (fs_truncate(ino) < 0)
    {
        return -1;
    }
    dir[ino].name[0] = '\0';
    return disk_rw(DIR_BLOCK, dir, 1);
```

### cat

**`user/cat.c`**

```c
    while ((n = read(fd, buf, sizeof(buf))) > 0)
    {
        if (write(1, buf, n) != n)
        {
            dprintf(2, "cat: write failed\n");
            return -1;
        }
    }
```

`fd` 是檔案或鍵盤都一樣。沒有給檔名就讀 fd 0，所以 `cat > note` 可以打字存檔，按 Ctrl-D 結束。

## 4. 跟上一步比

| 檔案 | 改了什麼 | 為什麼 |
|---|---|---|
| `user/sh.c`、`ls.c`、`cat.c`、`rm.c`、`free.c`（新） | 指令 | |
| `user/init.c` | 改成啟動 shell | |
| `syscall.c`、`syscall.h` | `unlink`、`list`、`freepages` | |
| `fs.c`、`file.c` | `fs_unlink`、`fs_stat`、`file_in_use` | |
| `user/printf.c`、`ulib.c` | `dprintf`、`strcmp` | |
| `Makefile` | 新程式 | |

```bash
diff -r -x build -x README.md step12-fs step13-shell
```

## 5. 執行

```bash
cd step13-shell
make run
```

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
$ cat greeting
hello
$ foo
sh: foo: unknown command
$ rm greeting
$ cat greeting
cat: cannot open greeting
$ free
free pages: 32738
$ exit
all processes done, free pages: 32756 (at start: 32756)
```

程式的大小依 compiler 版本而不同。重開機後你建立的檔案還在；`make resetdisk` 或 `make clean` 會清掉。

限制：

- 沒有 Ctrl-C，跑起來的程式只能等它結束。整個系統卡住時按 `Ctrl-A x` 離開 QEMU。
- 輸入緩衝區 256 bytes。程式還在跑時貼上很多行，超過的字元會被丟掉。
- 一行指令最多 126 個字元。

整個教學的自動測試在專案根目錄：

```bash
./test.sh
```

## 6. 常見錯誤和練習

- **child `exec` 失敗後忘了 `exit`**：變成兩個 shell 搶著讀鍵盤。
- **parent 沒有 `wait`**：提示符號和程式輸出混在一起，zombie 越積越多。
- **`cat a > a`**：shell 先清空 `a`，`cat` 讀到空檔案。真的 shell 也一樣。

練習：

1. 支援 `<`。
2. 支援 `&`（不等 child）。init 和 shell 的 `wait` 要注意什麼？
3. 做 pipe：`cat numbers | cat`。需要一種新的 `struct file`。

## 7. 接下來

你已經從第一道指令做到一個有 shell 的系統。以下是 mini-rv32os 省略或簡化的部分，完整版 [rv32os](https://github.com/Serenity0204/rv32os) 都有，可以接著讀：

| 主題 | mini-rv32os | rv32os | 從這裡讀起 |
|---|---|---|---|
| 實體記憶體 | free list，一次一頁 | buddy + slab | [BuddyAllocator.cpp](https://github.com/Serenity0204/rv32os/blob/master/kernel/memory/BuddyAllocator.cpp) |
| fork | 複製每一頁 | copy-on-write | [VirtualMemoryManager.cpp](https://github.com/Serenity0204/rv32os/blob/master/kernel/memory/VirtualMemoryManager.cpp) |
| 載入程式 | 一次全部載入 | demand paging | [Loader.cpp](https://github.com/Serenity0204/rv32os/blob/master/kernel/process/Loader.cpp) |
| 記憶體不夠 | 回傳失敗 | page replacement、swap | [SwapManager.cpp](https://github.com/Serenity0204/rv32os/blob/master/kernel/memory/SwapManager.cpp) |
| mmap | 沒有 | 有 | [memory.md](https://github.com/Serenity0204/rv32os/blob/master/docs/memory.md) |
| thread | 一個 process 一條 | thread、futex | [Thread.cpp](https://github.com/Serenity0204/rv32os/blob/master/kernel/thread/Thread.cpp) |
| 排程 | round robin | CFS-like、nice | [SchedulingPolicy.cpp](https://github.com/Serenity0204/rv32os/blob/master/kernel/scheduler/SchedulingPolicy.cpp) |
| signal | 沒有 | `signal`、`kill` | [ProcessManager.cpp](https://github.com/Serenity0204/rv32os/blob/master/kernel/process/ProcessManager.cpp) |
| pipe | 沒有 | pipe、`dup2` | [Pipe.cpp](https://github.com/Serenity0204/rv32os/blob/master/kernel/filesystem/Pipe.cpp) |
| 多核心 | 一個 hart，關中斷 | SMP、spinlock | [Spinlock.cpp](https://github.com/Serenity0204/rv32os/blob/master/kernel/sync/Spinlock.cpp) |
| 硬體位址 | 寫死 | device tree | [DeviceTree.cpp](https://github.com/Serenity0204/rv32os/blob/master/kernel/hal/DeviceTree.cpp) |
| 檔案系統 | 單層、32 KB 上限 | VFS | [VFSInterface.cpp](https://github.com/Serenity0204/rv32os/blob/master/kernel/filesystem/VFSInterface.cpp) |
| 機器 | QEMU | 自己寫的 emulator | [machine.md](https://github.com/Serenity0204/rv32os/blob/master/docs/machine.md) |
