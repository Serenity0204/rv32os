# Step 12：檔案系統和 exec

[← step11-disk](../step11-disk/README.md) · [step13-shell →](../step13-shell/README.md)

## 1. 這一步要做什麼

在磁碟上做一個很小的檔案系統，加上 `open`、`read`、`write`、`close` 和 `exec`。user 程式不再包在 kernel 裡，改放在磁碟上。

## 2. 概念

### 磁碟配置

```text
  block 0        block 1        block 2            block 3 ...
  +------------+--------------+------------------+----------------+
  | superblock |    bitmap    |    directory     |   file data    |
  | magic,     | one bit per  | 64 entries of    |                |
  | nblocks    | block        | 64 bytes         |                |
  +------------+--------------+------------------+----------------+
```

directory 的每個 entry 就是一個檔案：

```text
  struct dirent (64 bytes)
  +----------------------+--------+-----------------------------+
  | name[28]             | size   | blocks[8]                   |
  +----------------------+--------+-----------------------------+
```

沒有子目錄，一個檔案最多 8 個 block（32 KB）。檔案的編號（**ino**）就是它在 directory 裡的位置。

### 從 fd 到磁碟

```mermaid
flowchart LR
    subgraph parent
        A["ofile[fd]"]
    end
    subgraph child
        B["ofile[fd]"]
    end
    A --> F["struct file<br/>type, ino, offset, ref = 2"]
    B --> F
    F --> E["directory entry<br/>size, blocks[]"]
    E --> D["data blocks"]
```

**file descriptor** 只是一個小整數，指到 kernel 裡的 `struct file`。`fork` 之後兩邊指向同一個，所以共用讀寫位置。console 也是一種 `struct file`，因此 `read`、`write` 不用分辨對象是什麼。慣例：fd 0 是輸入，1 是輸出，2 是錯誤訊息。

### 一把 lock

讀寫磁碟時 process 會睡著，這時別的 process 可能也進到檔案系統。如果兩個人同時找空的 block，會拿到同一個。解法是整個檔案系統一把 **sleep lock**：拿不到就睡，拿著它的人可以放心睡。這和「關中斷」不同：關中斷只保護到下一次 `sleep`。

### exec

`exec(path, argv)` 把目前 process 的程式換掉，pid 和開著的檔案不變。新程式的 `argv` 放在它的 stack 頂端：

```text
  USER_STACK_TOP  +-------------------+
                  | "echo\0"          |  <---+
                  | "hello\0"         |  <---|--+
                  +-------------------+      |  |
                  | argv[2] = 0       |      |  |
                  | argv[1]        o--|------|--+
                  | argv[0]        o--|------+
  new sp = argv   +-------------------+  (16-byte aligned)
```

## 3. 程式碼

### 格式

`fs.h` 定義磁碟格式，kernel 和在你電腦上執行的 `tools/mkfs.c` 共用。

**`fs.h`**

```c
struct dirent
{
    char name[NAME_LEN]; // empty: the entry is free
    uint32_t size;
    uint32_t blocks[FILE_BLOCKS]; // 0: no block
};
```

### lock

**`fs.c`**

```c
void fs_lock(void)
{
    while (locked)
    {
        sleep(&locked);
    }
    locked = 1;
}
```

規則很簡單：呼叫 `fs_*` 之前先拿 lock。

### 讀和寫

superblock、bitmap、directory 開機時讀進記憶體，之後改了就寫回。

**`fs.c`**

```c
        uint32_t b = d->blocks[i];
        if (b == 0)
        {
            b = alloc_block();
            if (b == 0)
            {
                break;
            }
            memset(data, 0, BLOCK_SIZE);
        }
        else if (disk_rw(b, data, 0) < 0)
        {
            break;
        }
```

只改 block 的一部分時，要先讀出來、改、再寫回。磁碟滿了就停，回傳寫成功的長度。

**`fs.c`**

```c
        // Data, then bitmap, then directory: an entry never names a block that
        // is still marked free.
        if (disk_rw(BITMAP_BLOCK, bitmap, 1) < 0 || disk_rw(DIR_BLOCK, dir, 1) < 0)
        {
            return -1;
        }
```

寫到一半關機，最壞情況是某些 block 被標成使用中卻沒人用。真的檔案系統用 journal 解決這類問題。

### open

**`syscall.c`**

```c
    fs_lock();
    int ino = mode == O_WRITE ? fs_create(name) : fs_lookup(name);
    if (ino >= 0 && mode == O_WRITE && fs_truncate(ino) < 0)
    {
        ino = -1;
    }
    fs_unlock();
```

只有兩種模式：`O_READ`，和 `O_WRITE`（沒有就建立，有就清空）。檔名用 `copy_str_from_user` 複製，超過 27 個字元就失敗。

### 透過 file 讀

**`file.c`**

```c
    // Holding the lock also keeps f->off right when two processes share f.
    fs_lock();
    while (done < n)
    {
        uint32_t chunk = n - done < PAGE_SIZE ? n - done : PAGE_SIZE;
        int got = fs_read(f->ino, page, f->off, chunk);
```

### exec

**`proc.c`**

```c
    uint32_t entry;
    uint32_t sp = 0;
    if (elf_load(pagetable, ino, &entry) == 0 && add_stack(pagetable) == 0)
    {
        sp = push_args(pagetable, argc, argv);
    }
    if (sp == 0)
    {
        vm_free(pagetable);
        return -1;
    }
```

先建好全新的 page table，成功了才丟掉舊的。失敗的話舊程式還在，可以收到 -1。

**`proc.c`**

```c
    // No way back from here.
    uint32_t *old = current->pagetable;
    current->pagetable = pagetable;
    set_address_space(pagetable);
    vm_free(old);
```

參數字串先由 `sys_exec` 複製到 kernel 的一頁裡（最多 16 個），因為它們原本在舊的位址空間。`elf.c` 完全沒改：它呼叫的 `prog_read` 現在讀的是磁碟。

### 做出磁碟

**`Makefile`**

```make
$(BUILD)/disk.img: $(BUILD)/mkfs $(USER_ELFS) $(DISK_FILES)
	$(BUILD)/mkfs $@ $(DISK_BLOCKS) $(USER_ELFS) $(DISK_FILES)
```

`mkfs` 是一般的 C 程式，用你電腦的 `cc` 編譯。磁碟上放了 user 程式、`motd` 和一個 2000 行的 `numbers`。

## 4. 跟上一步比

| 檔案 | 改了什麼 | 為什麼 |
|---|---|---|
| `fs.c`、`fs.h`（新） | 檔案系統 | |
| `file.c`（新） | open file、reference count | |
| `tools/mkfs.c`（新） | 產生磁碟 | |
| `proc.c` | `ofile`、`proc_exec` | |
| `syscall.c`、`syscall.h` | `open`、`close`、`exec`；`read`、`write` 走 fd；拿掉 `readblock` | |
| `vm.c`、`string.c` | `copy_str_from_user`、字串函式 | |
| `main.c` | 掛載檔案系統，從磁碟載入 init | |
| `prog.c`、`progs.S` | 刪除 | 程式在磁碟上 |
| `user/`、`motd`、`Makefile` | 新的 init、`echo`、磁碟 | |

```bash
diff -r -x build -x README.md step11-disk step12-fs
```

## 5. 執行

```bash
cd step12-fs
make run
```

```text
mini-rv32os
Welcome to mini-rv32os! This text is a file on the disk.
init: cannot open nothing
init: numbers has 8893 bytes, 2000 lines
from the child
from the parent
hello from exec
init: exec nothing failed
init: exec motd failed
all processes done, free pages: 32756 (at start: 32756)
```

寫進磁碟的東西重開後還在。只有當程式或檔案改了，`make` 才會重做 `disk.img`。想手動清掉：

```bash
make resetdisk
```

## 6. 常見錯誤和練習

- **拿了 lock 忘了放**：下一個用檔案的 process 永遠睡著。
- **`close` 時不看 reference count**：另一個 process 的 fd 指到被回收的 entry。
- **`exec` 成功後還用舊 page table 裡的指標**。

練習：

1. 加一個 append 模式。
2. 一個檔案想超過 32 KB，`struct dirent` 要怎麼改？（提示：indirect block）

## 7. 下一步

所有零件都有了。最後寫一個 shell 把它們串起來：[step13-shell](../step13-shell/README.md)
