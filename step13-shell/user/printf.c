#include "user.h"

// Text is collected here and written with one system call, so the output of
// two processes does not mix inside a line.
struct output
{
    int fd;
    char buf[128];
    uint32_t n;
};

static void put(struct output *out, char c)
{
    if (out->n == sizeof(out->buf))
    {
        write(out->fd, out->buf, out->n);
        out->n = 0;
    }
    out->buf[out->n++] = c;
}

static void put_uint(struct output *out, uint32_t value, uint32_t base)
{
    char digits[32];
    int n = 0;
    do
    {
        digits[n++] = "0123456789abcdef"[value % base];
        value /= base;
    } while (value != 0);

    while (n > 0)
    {
        put(out, digits[--n]);
    }
}

// Supports %d %u %x %s %c %%.
static void vprint(int fd, const char *fmt, va_list args)
{
    struct output out;
    out.fd = fd;
    out.n = 0;

    for (; *fmt != '\0'; fmt++)
    {
        if (*fmt != '%' || fmt[1] == '\0')
        {
            put(&out, *fmt);
            continue;
        }

        fmt++;
        if (*fmt == 'd')
        {
            int value = va_arg(args, int);
            uint32_t magnitude = value;
            if (value < 0)
            {
                put(&out, '-');
                magnitude = -magnitude;
            }
            put_uint(&out, magnitude, 10);
        }
        else if (*fmt == 'u')
        {
            put_uint(&out, va_arg(args, uint32_t), 10);
        }
        else if (*fmt == 'x')
        {
            put_uint(&out, va_arg(args, uint32_t), 16);
        }
        else if (*fmt == 's')
        {
            for (const char *s = va_arg(args, const char *); *s != '\0'; s++)
            {
                put(&out, *s);
            }
        }
        else if (*fmt == 'c')
        {
            put(&out, va_arg(args, int));
        }
        else
        {
            put(&out, *fmt);
        }
    }

    write(fd, out.buf, out.n);
}

void printf(const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    vprint(1, fmt, args);
    va_end(args);
}

void dprintf(int fd, const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    vprint(fd, fmt, args);
    va_end(args);
}
