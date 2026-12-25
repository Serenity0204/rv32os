# Step 02：kprintf、panic 和關機

[← step01-boot](../step01-boot/README.md) · [step03-trap →](../step03-trap/README.md)

## 1. 這一步要做什麼

kernel 出錯時，你唯一的線索通常就是它印出來的字。這一步先把除錯工具做好：

- `kprintf`：kernel 版的 `printf`。
- `panic` 和 `assert`：發現不該發生的狀況時，印出檔名和行號後停機。
- `shutdown`：讓 QEMU 自己結束，不用再按 `Ctrl-A x`。

## 2. 概念

### 參數數量不固定的函式

`kprintf("%d %s", x, s)` 的參數數量每次都不同。C 用 `stdarg.h` 處理：`va_start` 找到第一個「`...`」參數，`va_arg(args, type)` 依序取出下一個。函式本身不知道有幾個參數、各是什麼型別，全靠 format 字串告訴它。

`stdarg.h` 是 compiler 提供的，不是 libc，所以 bare metal 也能用。

### 把數字變成字元

以 10 進位印 `305`：一直除以 10 取餘數，得到 `5`、`0`、`3`，順序是反的，所以先存進陣列，再倒著印。16 進位就是除以 16。

```text
  value   value % 10   buf
  305     5            "5"
  30      0            "50"
  3       3            "503"   -> print backwards: 305
```

### panic

kernel 發現自己的狀態不對時（例如拿到不可能的值），繼續跑只會讓問題越來越難找。最好的做法是馬上停下來，說出在哪裡出事。

```mermaid
flowchart TD
    A["assert(cond)"] -- "cond is false" --> P["panic_at(file, line, message)"]
    B["panic(message)"] --> P
    P --> C["print the message"] --> D["shutdown(1)"]
    D --> E["QEMU exits with status 1"]
```

### 怎麼讓 QEMU 關機

QEMU virt 在 `0x100000` 有一個 **test device**。寫 32 位元的值進去，QEMU 就結束，並回傳 exit status，很適合自動測試：

```text
   31                 16 15                  0
  +---------------------+---------------------+
  |     exit status     |       command       |
  +---------------------+---------------------+
   command 0x5555: exit with status 0 (success)
   command 0x3333: exit with the status in bits 31..16
```

這是模擬器才有的裝置。真的電腦要透過韌體或電源管理晶片關機。

## 3. 程式碼

### kprintf

**`printf.c`**

```c
static void print_uint(uint32_t value, uint32_t base, int min_digits)
{
    char buf[32];
    int n = 0;

    // Digits come out last first.
    do
    {
        buf[n++] = "0123456789abcdef"[value % base];
        value /= base;
    } while (value != 0 || n < min_digits);

    while (n > 0)
    {
        uart_putc(buf[--n]);
    }
}
```

用 `do ... while` 是為了讓 0 也印出一個 `0`。`min_digits` 用來補零，印位址時固定印 8 位比較好讀。

主迴圈一個字元一個字元讀 format：一般字元直接印，遇到 `%` 就看下一個字元。

**`printf.c`**

```c
        switch (*fmt)
        {
        case 'd':
        {
            int value = va_arg(args, int);
            uint32_t magnitude = value;
            if (value < 0)
            {
                uart_putc('-');
                magnitude = -magnitude;
            }
            print_uint(magnitude, 10, 1);
            break;
        }
```

負數先印 `-`，再印絕對值。取負號用 `uint32_t` 做：`int` 最小值 `-2147483648` 的絕對值放不進 `int`，但放得進 `uint32_t`。

**`printf.c`**

```c
        case 'p':
            uart_puts("0x");
            print_uint((uint32_t)va_arg(args, void *), 16, 8);
            break;
```

真正做事的是 `kvprintf`，它收 `va_list`，所以 `kprintf` 和 `panic_at` 可以共用：

**`printf.c`**

```c
void kprintf(const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    kvprintf(fmt, args);
    va_end(args);
}
```

### panic 和 assert

**`kernel.h`**

```c
#define panic(...) panic_at(__FILE__, __LINE__, __VA_ARGS__)
#define assert(cond) ((cond) ? (void)0 : panic("assertion failed: %s", #cond))
```

`panic` 必須是巨集，`__FILE__` 和 `__LINE__` 才會是呼叫它的地方，而不是 `printf.c`。`#cond` 把條件的原始碼變成字串。

**`printf.c`**

```c
    kprintf("PANIC at %s:%d: ", file, line);
    va_start(args, fmt);
    kvprintf(fmt, args);
    va_end(args);
    kprintf("\n");

    shutdown(1);
```

`panic_at` 和 `shutdown` 在宣告上標了 `noreturn`，告訴 compiler 它們不會回來。

### shutdown

**`power.c`**

```c
    if (code == 0)
    {
        TEST_DEVICE = TEST_PASS;
    }
    else
    {
        TEST_DEVICE = ((uint32_t)code << 16) | TEST_FAIL;
    }
```

### 試用

**`main.c`**

```c
extern char kernel_end[]; // from kernel.ld

static int boot_count; // not initialized, so it lives in .bss

void kmain(void)
{
    // boot.S cleared .bss, so this must be zero.
    assert(boot_count == 0);
    boot_count++;
```

`kernel_end` 是 linker script 定義的符號，我們要的是它的「位址」，所以宣告成陣列，直接寫名字就得到位址。

**`main.c`**

```c
    kprintf("kernel ends at %p\n", kernel_end);
    kprintf("formats: %d %u %x %s %c %%\n", -42, 3000000000u, 0xbeefu, "string", 'A');

    shutdown(0);
```

## 4. 跟上一步比

| 檔案 | 改了什麼 | 為什麼 |
|---|---|---|
| `printf.c`（新） | `kprintf`、`panic_at` | 除錯 |
| `power.c`（新） | `shutdown` | 讓 QEMU 結束 |
| `kernel.h` | 新的宣告和 `panic`、`assert` 巨集 | 給其他檔案用 |
| `main.c` | 改成示範新功能 | |

`Makefile` 用 `*.c` 找檔案，所以加新檔案不用改它。在專案根目錄看差異：

```bash
diff -r -x build -x README.md step01-boot step02-printf
```

## 5. 執行

```bash
cd step02-printf
make run
```

```text
mini-rv32os
Hello from the kernel!
kernel ends at 0x80006000
formats: -42 3000000000 beef string A %
```

這次 QEMU 會自己結束。`kernel ends at` 的數字可能因 compiler 版本而不同。

## 6. 常見錯誤和練習

- **format 和參數對不上**：`kprintf("%s", 5)` 會把 5 當成位址去讀，印出垃圾或當掉。我們的 `kprintf` 沒有請 compiler 幫忙檢查。
- **用了沒支援的格式**：`%08x`、`%ld` 這裡都沒有，需要的話自己加。
- **`panic` 一定要給訊息**：至少要有 format 字串。

練習：

1. 在 `kmain` 加一行 `assert(1 + 1 == 3);`，看看輸出，再用 `echo $?` 看 `make run` 的結果。
2. 幫 `kprintf` 加上 `%b`（二進位）。

## 7. 下一步

現在如果 kernel 執行到不合法的指令，什麼都不會印。下一步讓 CPU 出事時交給我們處理：[step03-trap](../step03-trap/README.md)
