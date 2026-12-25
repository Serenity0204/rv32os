#include "user.h"

// Puts the number and the arguments where the kernel looks for them.
static int syscall(uint32_t number, uint32_t arg0, uint32_t arg1, uint32_t arg2)
{
    register uint32_t a0 asm("a0") = arg0;
    register uint32_t a1 asm("a1") = arg1;
    register uint32_t a2 asm("a2") = arg2;
    register uint32_t a7 asm("a7") = number;

    asm volatile("ecall" : "+r"(a0) : "r"(a1), "r"(a2), "r"(a7) : "memory");
    return a0;
}

int write(int fd, const void *buf, uint32_t n)
{
    return syscall(SYS_write, fd, (uint32_t)buf, n);
}

void exit(int status)
{
    syscall(SYS_exit, status, 0, 0);
    while (1)
    {
    }
}

int getpid(void)
{
    return syscall(SYS_getpid, 0, 0, 0);
}

int sleep(uint32_t ticks)
{
    return syscall(SYS_sleep, ticks, 0, 0);
}

int fork(void)
{
    return syscall(SYS_fork, 0, 0, 0);
}

int wait(int *status)
{
    return syscall(SYS_wait, (uint32_t)status, 0, 0);
}

int read(int fd, void *buf, uint32_t n)
{
    return syscall(SYS_read, fd, (uint32_t)buf, n);
}

int open(const char *path, int mode)
{
    return syscall(SYS_open, (uint32_t)path, mode, 0);
}

int close(int fd)
{
    return syscall(SYS_close, fd, 0, 0);
}

int exec(const char *path, char **argv)
{
    return syscall(SYS_exec, (uint32_t)path, (uint32_t)argv, 0);
}

int unlink(const char *path)
{
    return syscall(SYS_unlink, (uint32_t)path, 0, 0);
}

int list(int i, struct fileinfo *info)
{
    return syscall(SYS_list, i, (uint32_t)info, 0);
}

int freepages(void)
{
    return syscall(SYS_freepages, 0, 0, 0);
}

int strcmp(const char *a, const char *b)
{
    while (*a != '\0' && *a == *b)
    {
        a++;
        b++;
    }
    return (unsigned char)*a - (unsigned char)*b;
}
