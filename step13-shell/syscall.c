#include "kernel.h"

// The open file behind a descriptor, or 0.
static struct file *fd_file(uint32_t fd)
{
    return fd < NOFILE ? current->ofile[fd] : 0;
}

static int sys_read(uint32_t fd, uint32_t addr, uint32_t n)
{
    struct file *f = fd_file(fd);
    return f == 0 ? -1 : file_read(f, addr, n);
}

static int sys_write(uint32_t fd, uint32_t addr, uint32_t n)
{
    struct file *f = fd_file(fd);
    return f == 0 ? -1 : file_write(f, addr, n);
}

// Returns the lowest free descriptor for the named file.
static int sys_open(uint32_t path, uint32_t mode)
{
    char name[NAME_LEN];
    if (copy_str_from_user(current->pagetable, name, path, sizeof(name)) < 0 ||
        (mode != O_READ && mode != O_WRITE))
    {
        return -1;
    }

    // Get the descriptor and the file first: after that, nothing can fail
    // once the file on disk has been emptied.
    int fd = 0;
    while (fd < NOFILE && current->ofile[fd] != 0)
    {
        fd++;
    }
    struct file *f = fd < NOFILE ? file_alloc() : 0;
    if (f == 0)
    {
        return -1;
    }

    fs_lock();
    int ino = mode == O_WRITE ? fs_create(name) : fs_lookup(name);
    if (ino >= 0 && mode == O_WRITE && fs_truncate(ino) < 0)
    {
        ino = -1;
    }
    fs_unlock();
    if (ino < 0)
    {
        file_close(f);
        return -1;
    }

    f->type = FILE_DISK;
    f->ino = ino;
    f->readable = mode == O_READ;
    f->writable = mode == O_WRITE;
    current->ofile[fd] = f;
    return fd;
}

static int sys_close(uint32_t fd)
{
    struct file *f = fd_file(fd);
    if (f == 0)
    {
        return -1;
    }
    file_close(f);
    current->ofile[fd] = 0;
    return 0;
}

// A file that is open stays: its entry could be given to a new file while
// somebody still reads or writes through it.
static int sys_unlink(uint32_t path)
{
    char name[NAME_LEN];
    if (copy_str_from_user(current->pagetable, name, path, sizeof(name)) < 0)
    {
        return -1;
    }

    fs_lock();
    int result = -1;
    int ino = fs_lookup(name);
    if (ino >= 0 && !file_in_use(ino))
    {
        result = fs_unlink(ino);
    }
    fs_unlock();
    return result;
}

// Describes directory entry number i. Returns 1, 0 if the entry is free, or -1
// past the last one.
static int sys_list(uint32_t i, uint32_t addr)
{
    if (i >= NFILES)
    {
        return -1;
    }
    struct fileinfo info;
    fs_lock();
    int used = fs_stat(i, &info);
    fs_unlock();
    if (used && copy_to_user(current->pagetable, addr, &info, sizeof(info)) < 0)
    {
        return -1;
    }
    return used;
}

// Copies path and the argument strings into the kernel, then replaces the
// program.
static int sys_exec(uint32_t path, uint32_t uargv)
{
    char name[NAME_LEN];
    if (copy_str_from_user(current->pagetable, name, path, sizeof(name)) < 0)
    {
        return -1;
    }
    char *page = kalloc(); // all argument strings together must fit in it
    if (page == 0)
    {
        return -1;
    }

    char *argv[MAXARG];
    int argc = 0;
    uint32_t used = 0;
    int result = -1;
    while (1)
    {
        uint32_t arg;
        if (copy_from_user(current->pagetable, &arg, uargv + argc * sizeof(arg), sizeof(arg)) < 0)
        {
            break;
        }
        if (arg == 0) // the end of argv
        {
            fs_lock();
            int ino = fs_lookup(name);
            fs_unlock();
            if (ino >= 0)
            {
                result = proc_exec(ino, argc, argv);
            }
            break;
        }
        if (argc == MAXARG)
        {
            break;
        }
        int len = copy_str_from_user(current->pagetable, page + used, arg, PAGE_SIZE - used);
        if (len < 0)
        {
            break;
        }
        argv[argc++] = page + used;
        used += len + 1;
    }

    kfree(page);
    return result;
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
    case SYS_read:
        result = sys_read(tf->a0, tf->a1, tf->a2);
        break;
    case SYS_open:
        result = sys_open(tf->a0, tf->a1);
        break;
    case SYS_close:
        result = sys_close(tf->a0);
        break;
    case SYS_exec:
        result = sys_exec(tf->a0, tf->a1);
        break;
    case SYS_unlink:
        result = sys_unlink(tf->a0);
        break;
    case SYS_list:
        result = sys_list(tf->a0, tf->a1);
        break;
    case SYS_freepages:
        result = free_pages();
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
