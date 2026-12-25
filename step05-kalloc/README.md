# Step 05：分配記憶體

[← step04-timer](../step04-timer/README.md) · [step06-threads →](../step06-threads/README.md)

## 1. 這一步要做什麼

做一個 page allocator：`kalloc()` 給你一塊 4 KB 的記憶體，`kfree()` 還回來。之後的 stack、page table、user 程式的記憶體，全部從這裡拿。

## 2. 概念

### 哪些記憶體是空的

QEMU 給我們 128 MB 的 RAM。kernel 自己只用了最前面一小段，`kernel_end`（Step 01 的 linker script 定義的）之後全部沒人用：

```text
  0x80000000  +------------------+
              | kernel           |  text, data, bss, boot stack
  kernel_end  +------------------+
              | page             |
              | page             |  free memory, cut into 4 KB pages
              | ...              |
              | page             |
  0x88000000  +------------------+  RAM_END
```

### 為什麼固定 4 KB

大小固定的話，分配器非常簡單：任何一塊空的 page 都一樣好，不會有「總量夠但切得太碎」的問題。而且 4 KB 正好是之後 page table 管理記憶體的單位。

### free list

把空的 page 串成 linked list。串列節點要放在哪？直接放在空 page 自己的開頭：反正那塊記憶體現在沒人用。所以 allocator 只需要一個指標和一個計數器。

```text
  free_list
      |
      v
  +----------+      +----------+      +----------+
  | next  o--|----> | next  o--|----> | next = 0 |
  |          |      |          |      |          |
  |  (free)  |      |  (free)  |      |  (free)  |
  +----------+      +----------+      +----------+
```

`kalloc` 從開頭拿一個，`kfree` 插回開頭，都是固定幾道指令。

```mermaid
flowchart LR
    A["kalloc_init"] -- "kfree every page" --> L["free list"]
    L -- "kalloc: pop, zero" --> U["in use"]
    U -- "kfree: push" --> L
```

完整版的 rv32os 用的是 buddy allocator（可以分配連續的多個 page）加上 slab allocator（分配小物件）。我們只需要一次一個 page。

## 3. 程式碼

### 串列

**`kalloc.c`**

```c
// A free page stores the link to the next free page in its own first bytes,
// so the list needs no memory of its own.
struct free_page
{
    struct free_page *next;
};

static struct free_page *free_list;
static uint32_t free_count;
```

### 開機時建立

**`kalloc.c`**

```c
void kalloc_init(void)
{
    for (uint32_t addr = (uint32_t)kernel_end; addr < RAM_END; addr += PAGE_SIZE)
    {
        kfree((void *)addr);
    }
}
```

不另外寫初始化邏輯：把每一頁都「還」一次就好。約三萬兩千頁，每頁只寫一個指標，一瞬間就做完。RAM 大小寫死在 `RAM_END`（真的 kernel 會從 device tree 讀）。

### kfree

**`kalloc.c`**

```c
    uint32_t addr = (uint32_t)page;
    assert(addr % PAGE_SIZE == 0);
    assert(addr >= (uint32_t)kernel_end && addr < RAM_END);

    struct free_page *p = page;
    p->next = free_list;
    free_list = p;
    free_count++;
```

還回一個錯的位址，串列就壞了，之後會在完全無關的地方出事。兩個 `assert` 讓問題當場現形。

### kalloc

**`kalloc.c`**

```c
    struct free_page *p = free_list;
    if (p == 0)
    {
        return 0;
    }
    free_list = p->next;
    free_count--;

    // Cleared here, when a page is used, not for all of RAM at boot.
    memset(p, 0, PAGE_SIZE);
    return p;
```

回傳前清成 0，理由有兩個：舊內容可能是別人的資料；而且之後的 page table 要求沒用到的欄位是 0。清零放在分配時做，開機就不用把 128 MB 全部寫一遍。記憶體用完回傳 0，呼叫的人要檢查。

### memset 和 memcpy

**`string.c`**

```c
void *memset(void *dst, int c, size_t n)
{
    char *d = dst;
    for (size_t i = 0; i < n; i++)
    {
        d[i] = c;
    }
    return dst;
}
```

沒有 libc，自己寫。即使你沒呼叫，compiler 也可能為了複製 struct 之類的事產生對 `memcpy` 的呼叫。Step 01 的 `-fno-tree-loop-distribute-patterns` 就是避免它把這個迴圈又換成呼叫 `memset`，變成無窮遞迴。

### 試用

**`main.c`**

```c
    a[0] = 1234;
    kfree(a);
    uint32_t *c = kalloc(); // the page just freed comes back first
    kprintf("c = %p, c[0] = %u\n", c, c[0]);
```

## 4. 跟上一步比

| 檔案 | 改了什麼 | 為什麼 |
|---|---|---|
| `kalloc.c`（新） | free list | 分配記憶體 |
| `string.c`（新） | `memset`、`memcpy` | 沒有 libc |
| `kernel.h` | `PAGE_SIZE`、`RAM_END`、新函式 | |
| `main.c` | 改成示範分配 | |

```bash
diff -r -x build -x README.md step04-timer step05-kalloc
```

## 5. 執行

```bash
cd step05-kalloc
make run
```

```text
mini-rv32os
free pages: 32762
a = 0x87fff000, b = 0x87ffe000
free pages: 32760
c = 0x87fff000, c[0] = 0
free pages: 32762
```

`kalloc_init` 從低位址往高位址插，所以先拿到的是最高的那頁。`c` 拿回剛剛還掉的 `a`，而且內容已經清成 0。

## 6. 常見錯誤和練習

- **同一頁 `kfree` 兩次**：串列會繞出一個圈，同一頁被分給兩個人。我們的 `assert` 抓不到這個。
- **`kfree` 之後繼續使用**：開頭的 4 bytes 已經被拿去放 `next`。
- **忘了檢查 `kalloc` 回傳 0**。

練習：

1. 寫一個迴圈一直 `kalloc` 直到回傳 0，數一數拿到幾頁。
2. 讓 `kfree` 先把整頁填成 `0x55`，這樣「還掉後還在用」比較容易被發現。

## 7. 下一步

有記憶體可以當 stack 了，下一步讓 kernel 同時跑兩件事：[step06-threads](../step06-threads/README.md)
