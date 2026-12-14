// Minimal FILE* over fds + printf/scanf family. No buffering except
// single-char pushback; binary-safe reads/writes via syscalls.
#include "stdio.h"
#include "stdlib.h"
#include "string.h"
#include "sys/stat.h"
#include "syscall.h"

FILE __stdin_file = {0, 0, -1};
FILE __stdout_file = {1, 0, -1};
FILE __stderr_file = {2, 0, -1};

int errno = 0;

int isatty(int fd)
{
    (void)fd;
    return 0;
}

int fileno(FILE* f)
{
    if (f == (FILE*)0) return -1;
    return f->fd;
}

int mkdir(const char* path, unsigned int mode)
{
    (void)path;
    (void)mode;
    return -1; // no directories in v1 (config/save writes fail safe)
}

int stat(const char* path, struct stat* buf)
{
    (void)path;
    (void)buf;
    return -1;
}

FILE* fopen(const char* path, const char* mode)
{
    if (path == (const char*)0 || mode == (const char*)0) return (FILE*)0;
    int fd = -1;
    if (mode[0] == 'r')
    {
        if (mode[1] == '+' || (mode[1] != '\0' && mode[2] == '+'))
            return (FILE*)0; // v1: read-only files
        fd = open(path);
    }
    else
    {
        return (FILE*)0; // v1: no creation from FILE* (saves disabled)
    }
    if (fd < 0) return (FILE*)0;
    FILE* f = (FILE*)malloc(sizeof(FILE));
    if (f == (FILE*)0)
    {
        close(fd);
        return (FILE*)0;
    }
    f->fd = fd;
    f->eof = 0;
    f->pushback = -1;
    return f;
}

int fclose(FILE* f)
{
    if (f == (FILE*)0) return -1;
    if (f == stdin || f == stdout || f == stderr) return 0;
    int r = close(f->fd);
    return (r == 0) ? 0 : -1;
}

size_t fread(void* ptr, size_t size, size_t nmemb, FILE* f)
{
    if (f == (FILE*)0 || ptr == (void*)0 || size == 0 || nmemb == 0) return 0;
    size_t total = size * nmemb;
    unsigned char* out = (unsigned char*)ptr;
    size_t got = 0;

    if (f->pushback >= 0 && total > 0)
    {
        out[0] = (unsigned char)f->pushback;
        f->pushback = -1;
        got = 1;
    }
    if (got < total)
    {
        int n = read(f->fd, out + got, (int)(total - got));
        if (n < 0) n = 0;
        got += (size_t)n;
        if (got < total) f->eof = 1;
    }
    return got / size;
}

size_t fwrite(const void* ptr, size_t size, size_t nmemb, FILE* f)
{
    if (f == (FILE*)0 || ptr == (const void*)0 || size == 0 || nmemb == 0) return 0;
    size_t total = size * nmemb;
    int n = write(f->fd, (void*)ptr, (int)total);
    if (n < 0) n = 0;
    return (size_t)n / size;
}

int fseek(FILE* f, long offset, int whence)
{
    if (f == (FILE*)0) return -1;
    if (whence != SEEK_SET && whence != SEEK_CUR && whence != SEEK_END) return -1;
    int pos = seek(f->fd, (int)offset, whence);
    if (pos < 0) return -1;
    f->eof = 0;
    f->pushback = -1;
    return 0;
}

long ftell(FILE* f)
{
    if (f == (FILE*)0) return -1;
    return (long)tell(f->fd);
}

int feof(FILE* f)
{
    if (f == (FILE*)0) return 1;
    return f->eof;
}

int fgetc(FILE* f)
{
    unsigned char c;
    if (fread(&c, 1, 1, f) != 1) return EOF;
    return (int)c;
}

int ungetc(int c, FILE* f)
{
    if (f == (FILE*)0 || c == EOF) return EOF;
    if (f->pushback >= 0) return EOF;
    f->pushback = c & 0xFF;
    f->eof = 0;
    return c;
}

char* fgets(char* s, int n, FILE* f)
{
    if (s == (char*)0 || n <= 1 || f == (FILE*)0) return (char*)0;
    int i = 0;
    while (i < n - 1)
    {
        int c = fgetc(f);
        if (c == EOF) break;
        s[i++] = (char)c;
        if (c == '\n') break;
    }
    if (i == 0) return (char*)0;
    s[i] = '\0';
    return s;
}

int fputs(const char* s, FILE* f)
{
    if (s == (const char*)0 || f == (FILE*)0) return EOF;
    size_t len = strlen(s);
    if (fwrite(s, 1, len, f) != len) return EOF;
    return 0;
}

int fputc(int c, FILE* f)
{
    unsigned char ch = (unsigned char)c;
    if (fwrite(&ch, 1, 1, f) != 1) return EOF;
    return c;
}

int fflush(FILE* f)
{
    (void)f;
    return 0; // unbuffered: nothing to flush
}

int remove(const char* path)
{
    (void)path;
    return -1; // v1: read-only guest FS surface (saves fail safe via NULL)
}

int rename(const char* oldpath, const char* newpath)
{
    (void)oldpath;
    (void)newpath;
    return -1;
}

// --- minimal printf core: %s %d %i %u %x %c %%, width, zero-pad, '-' ---

static char* out_num(char* p, char* end, unsigned int u, int base, int width, int zero, int neg, int prec)
{
    char tmp[12];
    int len = 0;
    const char* digits = "0123456789abcdef";
    if (u == 0)
        tmp[len++] = '0';
    else
        while (u > 0 && len < 12)
        {
            tmp[len++] = digits[u % (unsigned int)base];
            u /= (unsigned int)base;
        }
    if (prec >= 0)
    {
        zero = 0; // precision overrides zero-pad flag
        while (len < prec && len < 12) tmp[len++] = '0';
    }
    int total = len + (neg ? 1 : 0);
    if (!zero)
        while (total < width && p < end)
        {
            *p++ = ' ';
            total++;
        }
    if (neg && p < end) *p++ = '-';
    if (zero)
        while (total < width && p < end)
        {
            *p++ = '0';
            total++;
        }
    while (len > 0 && p < end) *p++ = tmp[--len];
    return p;
}

static int format_core(char* out, size_t size, const char* fmt, __builtin_va_list args)
{
    char* p = out;
    char* end = (size > 0) ? out + size - 1 : out;
    while (*fmt != '\0')
    {
        if (*fmt != '%')
        {
            if (p < end) *p++ = *fmt;
            fmt++;
            continue;
        }
        fmt++;
        int left = 0, zero = 0, width = 0, prec = -1;
        if (*fmt == '-')
        {
            left = 1;
            fmt++;
        }
        if (*fmt == '0')
        {
            zero = 1;
            fmt++;
        }
        while (*fmt >= '0' && *fmt <= '9')
        {
            width = width * 10 + (*fmt - '0');
            fmt++;
        }
        if (*fmt == '.')
        {
            fmt++;
            prec = 0;
            while (*fmt >= '0' && *fmt <= '9')
            {
                prec = prec * 10 + (*fmt - '0');
                fmt++;
            }
        }
        (void)left;
        char spec = *fmt++;
        if (spec == 's')
        {
            const char* s = __builtin_va_arg(args, const char*);
            if (s == (const char*)0) s = "(null)";
            int len = (int)strlen(s);
            if (prec >= 0 && len > prec) len = prec;
            int pad = width - len;
            if (pad < 0) pad = 0;
            while (pad-- > 0 && p < end) *p++ = ' ';
            while (len-- > 0 && p < end) *p++ = *s++;
        }
        else if (spec == 'c')
        {
            int c = __builtin_va_arg(args, int);
            if (p < end) *p++ = (char)c;
        }
        else if (spec == 'd' || spec == 'i')
        {
            int v = __builtin_va_arg(args, int);
            int neg = 0;
            unsigned int u;
            if (v < 0)
            {
                neg = 1;
                u = (unsigned int)(-(v + 1)) + 1u;
            }
            else
                u = (unsigned int)v;
            p = out_num(p, end, u, 10, width, zero, neg, prec);
        }
        else if (spec == 'u')
        {
            unsigned int u = __builtin_va_arg(args, unsigned int);
            p = out_num(p, end, u, 10, width, zero, 0, prec);
        }
        else if (spec == 'x')
        {
            unsigned int u = __builtin_va_arg(args, unsigned int);
            p = out_num(p, end, u, 16, width, zero, 0, prec);
        }
        else if (spec == 'p')
        {
            unsigned int u = __builtin_va_arg(args, unsigned int);
            if (p < end) *p++ = '0';
            if (p < end) *p++ = 'x';
            p = out_num(p, end, u, 16, width, zero, 0, prec);
        }
        else if (spec == '%')
        {
            if (p < end) *p++ = '%';
        }
        else
        {
            if (p < end) *p++ = '%';
            if (p < end) *p++ = spec;
        }
    }
    if (size > 0) *p = '\0';
    return (int)(p - out);
}

int vsnprintf(char* out, size_t size, const char* fmt, __builtin_va_list args)
{
    if (out == (char*)0 || size == 0 || fmt == (const char*)0) return 0;
    return format_core(out, size, fmt, args);
}

int sprintf(char* out, const char* fmt, ...)
{
    __builtin_va_list args;
    __builtin_va_start(args, fmt);
    // bounded: guest addresses live below 64MB, so +1MB never wraps
    int n = format_core(out, (size_t)0x100000, fmt, args);
    __builtin_va_end(args);
    return n;
}

int snprintf(char* out, size_t size, const char* fmt, ...)
{
    __builtin_va_list args;
    __builtin_va_start(args, fmt);
    int n = format_core(out, size, fmt, args);
    __builtin_va_end(args);
    return n;
}

static int vprintf_to(void (*emit)(void*, const char*, int), void* ctx, const char* fmt, __builtin_va_list args)
{
    char tmp[1024];
    int n = format_core(tmp, sizeof(tmp), fmt, args);
    emit(ctx, tmp, n);
    return n;
}

static void emit_file(void* ctx, const char* data, int n)
{
    FILE* f = (FILE*)ctx;
    if (n > 0) fwrite(data, 1, (size_t)n, f);
}

int printf(const char* fmt, ...)
{
    __builtin_va_list args;
    __builtin_va_start(args, fmt);
    int n = vprintf_to(emit_file, stdout, fmt, args);
    __builtin_va_end(args);
    return n;
}

int fprintf(FILE* f, const char* fmt, ...)
{
    if (f == (FILE*)0) return -1;
    __builtin_va_list args;
    __builtin_va_start(args, fmt);
    int n = vprintf_to(emit_file, f, fmt, args);
    __builtin_va_end(args);
    return n;
}

int vfprintf(FILE* f, const char* fmt, __builtin_va_list args)
{
    if (f == (FILE*)0) return -1;
    return vprintf_to(emit_file, f, fmt, args);
}

int puts(const char* s)
{
    if (s == (const char*)0) s = "(null)";
    if (fputs(s, stdout) == EOF) return EOF;
    if (fputc('\n', stdout) == EOF) return EOF;
    return 0;
}

// --- minimal scanf: %d %i %u %x %o %s %c %[...] + width + ws skipping ---

static int scan_value(const char** sp, const char** fp, __builtin_va_list args, int* assigned);

int sscanf(const char* str, const char* fmt, ...)
{
    __builtin_va_list args;
    __builtin_va_start(args, fmt);
    int assigned = 0;
    scan_value(&str, &fmt, args, &assigned);
    __builtin_va_end(args);
    return assigned;
}

static int scan_value(const char** sp, const char** fp, __builtin_va_list args, int* assigned)
{
    const char* s = *sp;
    const char* f = *fp;
    while (*f != '\0')
    {
        if (*f == ' ' || *f == '\t' || *f == '\n')
        {
            while (*s == ' ' || *s == '\t' || *s == '\n') s++;
            f++;
            continue;
        }
        if (*f != '%')
        {
            if (*s != *f) break;
            s++;
            f++;
            continue;
        }
        f++;
        int width = 0;
        while (*f >= '0' && *f <= '9')
        {
            width = width * 10 + (*f - '0');
            f++;
        }
        if (*f == '[')
        {
            f++;
            int negate = 0;
            if (*f == '^')
            {
                negate = 1;
                f++;
            }
            char set[128];
            int setlen = 0;
            if (*f == ']')
            {
                if (setlen < 127) set[setlen++] = *f;
                f++;
            }
            while (*f != '\0' && *f != ']' && setlen < 127) set[setlen++] = *f++;
            if (*f == ']') f++;
            char* out = __builtin_va_arg(args, char*);
            int n = 0;
            while (*s != '\0' && (width == 0 || n < width))
            {
                int k, hit = 0;
                for (k = 0; k < setlen; ++k)
                    if (*s == set[k])
                    {
                        hit = 1;
                        break;
                    }
                if (negate) hit = !hit;
                if (!hit) break;
                out[n++] = *s++;
            }
            out[n] = '\0';
            if (n == 0) break;
            (*assigned)++;
            continue;
        }
        char spec = *f++;
        if (spec == 's')
        {
            while (*s == ' ' || *s == '\t' || *s == '\n') s++;
            char* out = __builtin_va_arg(args, char*);
            int n = 0;
            while (*s != '\0' && *s != ' ' && *s != '\t' && *s != '\n' && (width == 0 || n < width))
                out[n++] = *s++;
            out[n] = '\0';
            if (n == 0) break;
            (*assigned)++;
        }
        else if (spec == 'c')
        {
            char* out = __builtin_va_arg(args, char*);
            int n = (width == 0) ? 1 : width;
            int i;
            for (i = 0; i < n; ++i)
            {
                if (*s == '\0') break;
                out[i] = *s++;
            }
            if (i == 0) break;
            (*assigned)++;
        }
        else if (spec == 'd' || spec == 'i' || spec == 'u' || spec == 'x' || spec == 'X' || spec == 'o')
        {
            while (*s == ' ' || *s == '\t' || *s == '\n') s++;
            int neg = 0;
            if (*s == '+' || *s == '-')
            {
                if (*s == '-') neg = 1;
                s++;
            }
            int base = 10;
            if (spec == 'x' || spec == 'X') base = 16;
            else if (spec == 'o') base = 8;
            else if (spec == 'i')
            {
                if (*s == '0' && (s[1] == 'x' || s[1] == 'X'))
                {
                    base = 16;
                    s += 2;
                }
                else if (*s == '0')
                    base = 8;
            }
            unsigned int v = 0;
            int digits = 0;
            while (*s != '\0' && (width == 0 || digits < width))
            {
                int d = -1;
                if (*s >= '0' && *s <= '9') d = *s - '0';
                else if (*s >= 'a' && *s <= 'f') d = *s - 'a' + 10;
                else if (*s >= 'A' && *s <= 'F') d = *s - 'A' + 10;
                if (d < 0 || d >= base) break;
                v = v * (unsigned int)base + (unsigned int)d;
                s++;
                digits++;
            }
            if (digits == 0) break;
            int* out = __builtin_va_arg(args, int*);
            *out = neg ? -(int)v : (int)v;
            (*assigned)++;
        }
        else if (spec == '%')
        {
            if (*s != '%') break;
            s++;
        }
        else
            break;
    }
    *sp = s;
    *fp = f;
    return *assigned;
}

int fscanf(FILE* f, const char* fmt, ...)
{
    // Line-oriented: read one line, scan it (covers config-file usage).
    char line[256];
    if (fgets(line, sizeof(line), f) == (char*)0) return EOF;
    __builtin_va_list args;
    __builtin_va_start(args, fmt);
    int assigned = 0;
    const char* s = line;
    const char* fp = fmt;
    scan_value(&s, &fp, args, &assigned);
    __builtin_va_end(args);
    return assigned;
}

int scanf(const char* fmt, ...)
{
    char line[256];
    if (fgets(line, sizeof(line), stdin) == (char*)0) return EOF;
    __builtin_va_list args;
    __builtin_va_start(args, fmt);
    int assigned = 0;
    const char* s = line;
    const char* fp = fmt;
    scan_value(&s, &fp, args, &assigned);
    __builtin_va_end(args);
    return assigned;
}
