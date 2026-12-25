# Step 10：fork、wait 和 init

[← step09-syscall](../step09-syscall/README.md) · [step11-disk →](../step11-disk/README.md)

## 1. 這一步要做什麼

讓 process 自己產生 process。kernel 只建立第一個，叫 **init**（pid 1）；其他全部從它 `fork` 出來。加上 `wait`，parent 可以等 child 結束並拿到結果。

## 2. 概念

### fork 和 wait

`fork()` 把目前的 process 複製一份。一次呼叫，兩邊返回：parent 拿到 child 的 pid，child 拿到 0。兩邊的記憶體內容一樣，但各自獨立。

```mermaid
sequenceDiagram
    participant P as parent
    participant K as kernel
    participant C as child
    P->>K: fork()
    K->>C: copy memory and trapframe
    K->>P: return child pid
    K->>C: return 0
    P->>K: wait(&status)
    Note over P: SLEEPING
    C->>K: exit(7)
    Note over C: ZOMBIE
    K->>P: status = 7, return child pid
```

### zombie 和 orphan

child 結束時，parent 可能還沒呼叫 `wait`。exit status 要留著，所以 process 先變成 **ZOMBIE**：不會再執行，但位置還在，`wait` 取走結果後才真正釋放。

如果 parent 先結束，child 就成了 **orphan**。沒有人會 `wait` 它，所以 kernel 把它過繼給 init；init 一直呼叫 `wait`，幫大家收拾。

### lost wakeup

`wait` 的邏輯是「沒有 child 結束就去睡」。危險在檢查和睡覺之間：

```text
  parent                          child
  ------                          -----
  look: no zombie child
                                  exit: becomes ZOMBIE
                                  wakeup(parent)   <- nobody sleeps yet
  sleep                           -> sleeps forever
```

這叫 **lost wakeup**。我們的 kernel 不會發生：system call 全程中斷是關的，只有一個 hart，所以 parent 從檢查到 `sleep` 之間，沒有任何別的程式能執行。多個 hart 的話，關中斷擋不住另一個 hart，就需要 lock，而且 `sleep` 要能「放開 lock 和睡著」一次完成。

## 3. 程式碼

### 複製記憶體

**`vm.c`**

```c
            void *page = kalloc();
            if (page == 0)
            {
                return -1;
            }
            memcpy(page, (const void *)PTE_TO_PA(table[j]), PAGE_SIZE);

            uint32_t va = i << 22 | j << 12; // the same address in both
            uint32_t perm = table[j] & (PTE_R | PTE_W | PTE_X | PTE_U);
```

`vm_copy` 走訪整張表，每一頁都分配新的、複製內容、映射在同一個 virtual address、給同樣的權限。這很直接但很浪費；rv32os 用 **copy-on-write**：先共用，有人寫入時才複製。

### 配置一個 process

`proc_create` 和 `fork` 共同的部分抽成 `proc_alloc`（找空位、kernel stack、空的 page table、context）。

**`proc.c`**

```c
int proc_fork(void)
{
    struct proc *child = proc_alloc();
    if (child == 0)
    {
        return -1;
    }
    if (vm_copy(current->pagetable, child->pagetable) < 0)
    {
        proc_free(child);
        return -1;
    }
```

記憶體不夠或 process 表滿了就回傳 -1。`proc_free` 會把複製到一半的頁全部還掉。

### 一次呼叫、兩次返回

**`proc.c`**

```c
    // The child returns from the same system call, with the same registers,
    // except that it gets 0.
    *child->tf = *current->tf;
    child->tf->a0 = 0;
```

child 的 trapframe 是 parent 的複本，`mepc` 已經指到 `ecall` 之後。它第一次被排到時執行 `trap_return`，看起來就像剛從 `fork` 返回，只是 `a0` 是 0。parent 的 `a0` 則由 `syscall` 填入 child 的 pid。

### wait

**`proc.c`**

```c
            // First the step that can fail: the child stays for another try.
            if (status_addr != 0 && copy_to_user(current->pagetable, status_addr, &p->status,
                                                 sizeof(p->status)) < 0)
            {
                return -1;
            }
            int pid = p->pid;
            proc_free(p);
            return pid;
```

先寫 status 再釋放。順序反過來的話，user 傳一個壞指標，這個 child 的結果就永遠不見了。

**`proc.c`**

```c
        if (!children)
        {
            return -1;
        }
        // No child can exit between the loop above and this line: interrupts
        // are off, so nothing else runs until we are asleep.
        sleep(current);
```

parent 睡在自己的 `struct proc` 位址上。

### exit

**`proc.c`**

```c
    for (struct proc *p = procs; p < procs + NPROC; p++)
    {
        if (p->state != UNUSED && p->parent == current)
        {
            p->parent = initproc;
            wakeup(initproc);
        }
    }

    current->status = status;
    current->state = ZOMBIE;
    wakeup(current->parent);
```

先把自己的 child 交給 init（它們可能早已是 zombie，所以叫醒 init），再叫醒自己的 parent。

### scheduler 何時結束

zombie 現在由 `wait` 釋放，只有 init 沒有人等：

**`proc.c`**

```c
            // Nobody waits for init: when it exits, the system is done.
            if (p == initproc && p->state == ZOMBIE)
            {
                proc_free(p);
                return;
            }
```

### init

**`user/init.c`**

```c
    if (fork() == 0)
    {
        x = 2;
        printf("child: my pid is %d, x = %d\n", getpid(), x);
        exit(7);
    }
    reap();
    printf("init: my x is still %d\n", x);
```

child 改 `x`，parent 的 `x` 不變：兩份記憶體。`init.c` 還測了 orphan、傳壞指標給 `wait`，以及一直 `fork` 到失敗。

## 4. 跟上一步比

| 檔案 | 改了什麼 | 為什麼 |
|---|---|---|
| `proc.c` | `proc_alloc`、`proc_fork`、`proc_wait`；`exit` 留下 zombie | |
| `vm.c` | `vm_copy` | fork 複製記憶體 |
| `kernel.h` | `parent`、`status` | |
| `syscall.c`、`syscall.h` | `fork`、`wait`；`exit` 帶 status | |
| `trap.c` | 被殺的 process status 是 -1 | |
| `main.c` | 只建立 init | |
| `user/` | `init.c` 取代之前三個程式 | |

```bash
diff -r -x build -x README.md step09-syscall step10-fork
```

## 5. 執行

```bash
cd step10-fork
make run
```

```text
mini-rv32os
child: my pid is 2, x = 2
init: wait returned pid 2, status 7
init: my x is still 1
init: wait returned pid 3, status 0
orphan: my parent is gone
init: wait returned pid 4, status 3
init: wait(kernel address) returned -1
init: wait returned pid 5, status 5
init: fork returned -1 after 15 children
init: wait without children returned -1
all processes done, free pages: 32759 (at start: 32759)
```

`NPROC` 是 16，init 佔一個，所以第 16 次 `fork` 失敗。最後的頁數和開始時一樣。

## 6. 常見錯誤和練習

- **忘了把 child 的 `a0` 設 0**：child 拿到 `a0` 原本的值，也就是呼叫時的第一個參數。我們的 `ulib.c` 剛好傳 0，錯誤會被藏起來。
- **parent 不呼叫 `wait`**：zombie 佔住 process 表，最後 `fork` 失敗。
- **複製 trapframe 之前就把 child 設成 RUNNABLE**：在有多個 hart 的系統上會出事。

練習：

1. 讓 init `fork` 兩個 child，各印幾次自己的 pid 並 `sleep`，觀察交錯。
2. 寫 `kill(pid)`。想想看：目標正在 `SLEEPING` 時該怎麼辦？

## 7. 下一步

到目前為止，資料全部在 RAM 裡。下一步讀寫磁碟，也讓鍵盤能輸入：[step11-disk](../step11-disk/README.md)
