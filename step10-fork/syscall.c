#include "kernel.h"
#include "syscall.h"

// Only fd 1, the console.
static int sys_write(int fd, uint32_t addr, uint32_t n)
{
    if (fd != 1)
    {
        return -1;
    }

    char buf[64];
    for (uint32_t done = 0; done < n;)
    {
        uint32_t chunk = n - done < sizeof(buf) ? n - done : sizeof(buf);
        if (copy_from_user(current->pagetable, buf, addr + done, chunk) < 0)
        {
            return -1;
        }
        for (uint32_t i = 0; i < chunk; i++)
        {
            uart_putc(buf[i]);
        }
        done += chunk;
    }
    return n;
}

static int sys_sleep(uint32_t n)
{
    uint32_t start = ticks;
    while (ticks - start < n)
    {
        sleep((void *)&ticks); // the timer wakes us at every tick
    }
    return 0;
}

// The number is in a7, the arguments in a0 to a2, the result goes to a0.
void syscall(struct trapframe *tf)
{
    int result = -1;

    switch (tf->a7)
    {
    case SYS_write:
        result = sys_write(tf->a0, tf->a1, tf->a2);
        break;
    case SYS_exit:
        proc_exit(tf->a0);
    case SYS_fork:
        result = proc_fork();
        break;
    case SYS_wait:
        result = proc_wait(tf->a0);
        break;
    case SYS_getpid:
        result = current->pid;
        break;
    case SYS_sleep:
        result = sys_sleep(tf->a0);
        break;
    default:
        kprintf("pid %d: unknown system call %u\n", current->pid, tf->a7);
        break;
    }

    tf->a0 = result;
}
