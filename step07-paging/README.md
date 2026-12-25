# Step 07：page table

[← step06-threads](../step06-threads/README.md) · [step08-user →](../step08-user/README.md)

## 1. 這一步要做什麼

建立 **page table**：一張「程式看到的位址」到「真正 RAM 位址」的對照表。這一步只建表，並在 kernel 裡用軟體查表檢查結果；下一步才讓 CPU 用它跑 user 程式。

## 2. 概念

### virtual address 和 physical address

user 程式發出的位址是 **virtual address**。硬體（MMU）每次存取記憶體時查 page table，換成 **physical address** 才送到 RAM。好處：

- 每個程式都以為自己從同一個位址開始。
- 表裡沒有的記憶體，程式碰不到。kernel 和其他程式就是這樣被保護的。
- 每一頁可以分別設定能讀、能寫、能執行。

轉換以 page（4 KB）為單位。RV32 的格式叫 **Sv32**。

```text
  our user address space (virtual)

  0x00400000  +----------------+  USER_STACK_TOP
              | stack          |  2 pages, R W
  0x003fe000  +----------------+
              | (not mapped)   |
              +----------------+
              | code, data     |
  0x00010000  +----------------+  USER_BASE
              | (not mapped)   |  catches null pointers
  0x00000000  +----------------+
```

### 兩層查表

32 位元的位址切成三段：

```text
   31           22 21           12 11            0
  +---------------+---------------+---------------+
  |    VPN[1]     |    VPN[0]     |    offset     |
  +---------------+---------------+---------------+
       10 bits         10 bits         12 bits
```

表分兩層，每張表 1024 個 entry，每個 4 bytes，剛好一個 page。

```mermaid
flowchart LR
    R["root address"] --> T1
    subgraph T1["level 1 table"]
        E1["entry VPN[1]"]
    end
    E1 --> T0
    subgraph T0["level 0 table"]
        E0["entry VPN[0]"]
    end
    E0 --> P["data page<br/>+ offset"]
```

分兩層是為了省記憶體。只用一層的話，每個程式要 4 MB 的表；兩層只需要替用到的區域建第二層。我們的 user 空間全在 0 到 4 MB，一張第一層加一張第二層就夠。

### page table entry（PTE）

```text
   31                        10 9 8  7   6   5   4   3   2   1   0
  +----------------------------+----+---+---+---+---+---+---+---+---+
  |    physical page number    |    | D | A | G | U | X | W | R | V |
  +----------------------------+----+---+---+---+---+---+---+---+---+
```

| bit | 意思 |
|---|---|
| V | 這個 entry 有效 |
| R W X | 可讀、可寫、可執行 |
| U | U-mode 可以用 |
| A D | 這頁被讀過、寫過 |

V 是 1 而 R、W、X 全是 0，表示它指向下一層的表，不是資料頁。

A 和 D 是給作業系統做記憶體置換用的。依規格，硬體可以自己設它們，也可以在它們是 0 時發出 page fault。我們不做置換，所以建立時直接設成 1，兩種硬體都不會有事。

## 3. 程式碼

### 拆位址

**`vm.c`**

```c
#define VPN1(va) ((va) >> 22)
#define VPN0(va) (((va) >> 12) & 0x3ff)
#define PTE_COUNT 1024

// A page table entry holds a physical page number from bit 10 up.
#define PA_TO_PTE(pa) (((pa) >> 12) << 10)
#define PTE_TO_PA(pte) (((pte) >> 10) << 12)
```

`va`、`pa` 是 virtual、physical address。PTE 存的是 page number（位址除以 4096），放在 bit 10 以上。

### walk

**`vm.c`**

```c
    uint32_t *pte = &pagetable[VPN1(va)];
    if ((*pte & PTE_V) == 0)
    {
        if (!alloc)
        {
            return 0;
        }
        uint32_t *table = kalloc();
        if (table == 0)
        {
            return 0;
        }
        // R, W and X all clear: this entry points to the next table.
        *pte = PA_TO_PTE((uint32_t)table) | PTE_V;
    }

    uint32_t *table = (uint32_t *)PTE_TO_PA(*pte);
    return &table[VPN0(va)];
```

`walk` 做的事跟硬體查表一樣：用 `VPN[1]` 查第一層，找到第二層的表，回傳 `VPN[0]` 那一格的指標。kernel 在 M-mode，位址不經轉換，所以能直接用 physical address 當指標。`kalloc` 回傳清成 0 的 page，新表裡每一格的 V 都是 0。

### map

**`vm.c`**

```c
    uint32_t *pte = walk(pagetable, va, 1);
    if (pte == 0)
    {
        return -1;
    }
    assert((*pte & PTE_V) == 0); // not mapped twice

    *pte = PA_TO_PTE(pa) | perm | PTE_V | PTE_A | PTE_D;
    return 0;
```

### 查詢

**`vm.c`**

```c
uint32_t vm_translate(uint32_t *pagetable, uint32_t va, uint32_t perm)
{
    uint32_t *pte = walk(pagetable, va, 0);
    if (pte == 0 || (*pte & PTE_V) == 0 || (*pte & perm) != perm)
    {
        return 0;
    }
    return PTE_TO_PA(*pte) + va % PAGE_SIZE;
}
```

回答「這個 virtual address 用這些權限存取，會到哪個 physical address」。之後檢查 user 傳進來的指標也靠它。

### 釋放

**`vm.c`**

```c
        uint32_t *table = (uint32_t *)PTE_TO_PA(pagetable[i]);
        for (int j = 0; j < PTE_COUNT; j++)
        {
            if (table[j] & PTE_V)
            {
                kfree((void *)PTE_TO_PA(table[j]));
            }
        }
        kfree(table);
```

表裡映射的每一頁都屬於這個位址空間，所以連資料頁一起還。

### 試用

**`main.c`**

```c
    assert(vm_map(pagetable, USER_BASE, (uint32_t)code, PTE_R | PTE_X | PTE_U) == 0);
    assert(vm_map(pagetable, USER_STACK_TOP - PAGE_SIZE, (uint32_t)stack,
                  PTE_R | PTE_W | PTE_U) == 0);
```

程式碼可讀可執行、不可寫；stack 可讀寫、不可執行。

**`main.c`**

```c
    show(pagetable, USER_BASE, PTE_X, "exec ");
    show(pagetable, USER_BASE + 0x123, PTE_R, "read ");
    show(pagetable, USER_BASE, PTE_W, "write");
    show(pagetable, USER_STACK_TOP - 4, PTE_W, "write");
    show(pagetable, USER_STACK_TOP, PTE_R, "read ");
    show(pagetable, 0x80000000, PTE_R, "read "); // the kernel
```

## 4. 跟上一步比

| 檔案 | 改了什麼 | 為什麼 |
|---|---|---|
| `vm.c`（新） | `walk`、`vm_map`、`vm_translate`、`vm_free` | page table |
| `kernel.h` | PTE bit、user 位址配置 | |
| `main.c` | 建表、查表、釋放 | |

thread 的程式（`proc.c`）留著，下一步會改成跑 user 程式。

```bash
diff -r -x build -x README.md step06-threads step07-paging
```

## 5. 執行

```bash
cd step07-paging
make run
```

```text
mini-rv32os
table 0x87fff000, code page 0x87ffe000, stack page 0x87ffd000
pages used: 4
exec  0x00010000 -> 0x87ffe000
read  0x00010123 -> 0x87ffe123
write 0x00010000 -> not allowed
write 0x003ffffc -> 0x87ffdffc
read  0x00400000 -> not allowed
read  0x80000000 -> not allowed
free pages: 32761 (at start: 32761)
```

用掉 4 頁：第一層表、第二層表、code、stack。offset（低 12 bit）轉換前後相同。全部還掉後頁數回到原本的值。

## 6. 常見錯誤和練習

- **PTE 裡放了位址本身**：要放 page number 並左移 10 位。
- **指向下一層的 entry 多設了 R、W 或 X**：硬體會把它當成一個 4 MB 的大頁。
- **只設 W 沒設 R**：規格保留的組合，存取會 fault。

練習：

1. 把一頁映射到 `0x00800000`，「pages used」會變多少？為什麼？
2. 寫 `vm_print`，走訪整張表，印出所有映射和權限。

## 7. 下一步

表建好了。下一步讓 CPU 真的用它，跑第一個 user 程式：[step08-user](../step08-user/README.md)
