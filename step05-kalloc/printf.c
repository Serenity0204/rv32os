#include "kernel.h"
#include "riscv.h"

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

// Supports %d %u %x %p %s %c %%.
static void kvprintf(const char *fmt, va_list args)
{
    for (; *fmt != '\0'; fmt++)
    {
        if (*fmt != '%')
        {
            uart_putc(*fmt);
            continue;
        }

        fmt++;
        if (*fmt == '\0')
        {
            break;
        }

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
        case 'u':
            print_uint(va_arg(args, uint32_t), 10, 1);
            break;
        case 'x':
            print_uint(va_arg(args, uint32_t), 16, 1);
            break;
        case 'p':
            uart_puts("0x");
            print_uint((uint32_t)va_arg(args, void *), 16, 8);
            break;
        case 's':
            uart_puts(va_arg(args, const char *));
            break;
        case 'c':
            uart_putc(va_arg(args, int));
            break;
        case '%':
            uart_putc('%');
            break;
        default:
            // Unknown: print it as written, so the mistake is visible.
            uart_putc('%');
            uart_putc(*fmt);
            break;
        }
    }
}

void kprintf(const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    kvprintf(fmt, args);
    va_end(args);
}

void panic_at(const char *file, int line, const char *fmt, ...)
{
    va_list args;

    // Nothing else may run from here on.
    csr_clear(mstatus, MSTATUS_MIE);

    kprintf("PANIC at %s:%d: ", file, line);
    va_start(args, fmt);
    kvprintf(fmt, args);
    va_end(args);
    kprintf("\n");

    shutdown(1);
}
