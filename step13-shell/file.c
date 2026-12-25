#include "kernel.h"

// Open files. A file descriptor is a process's index into its own ofile[],
// which points here; after fork, parent and child point to the same entry.
#define NFILE 32

static struct file files[NFILE];

struct file *file_alloc(void)
{
    for (struct file *f = files; f < files + NFILE; f++)
    {
        if (f->ref == 0)
        {
            memset(f, 0, sizeof(*f));
            f->ref = 1;
            return f;
        }
    }
    return 0;
}

struct file *file_dup(struct file *f)
{
    f->ref++;
    return f;
}

void file_close(struct file *f)
{
    assert(f->ref > 0);
    f->ref--;
}

int file_in_use(int ino)
{
    for (struct file *f = files; f < files + NFILE; f++)
    {
        if (f->ref > 0 && f->type == FILE_DISK && f->ino == ino)
        {
            return 1;
        }
    }
    return 0;
}

// Reads from the file into user memory at addr.
int file_read(struct file *f, uint32_t addr, uint32_t n)
{
    if (!f->readable)
    {
        return -1;
    }
    if (f->type == FILE_CONSOLE)
    {
        return console_read(current->pagetable, addr, n);
    }

    char *page = kalloc(); // too big for the kernel stack
    if (page == 0)
    {
        return -1;
    }
    int result = 0;
    uint32_t done = 0;

    // Holding the lock also keeps f->off right when two processes share f.
    fs_lock();
    while (done < n)
    {
        uint32_t chunk = n - done < PAGE_SIZE ? n - done : PAGE_SIZE;
        int got = fs_read(f->ino, page, f->off, chunk);
        if (got < 0 || copy_to_user(current->pagetable, addr + done, page, got) < 0)
        {
            result = -1;
            break;
        }
        f->off += got;
        done += got;
        if ((uint32_t)got < chunk)
        {
            break; // end of file
        }
    }
    fs_unlock();

    kfree(page);
    return result < 0 ? -1 : (int)done;
}

// Writes n bytes of user memory at addr to the file.
int file_write(struct file *f, uint32_t addr, uint32_t n)
{
    if (!f->writable)
    {
        return -1;
    }
    char *page = kalloc();
    if (page == 0)
    {
        return -1;
    }
    int result = 0;
    uint32_t done = 0;

    if (f->type == FILE_DISK)
    {
        fs_lock();
    }
    while (done < n)
    {
        uint32_t chunk = n - done < PAGE_SIZE ? n - done : PAGE_SIZE;
        if (copy_from_user(current->pagetable, page, addr + done, chunk) < 0)
        {
            result = -1;
            break;
        }

        int put = chunk;
        if (f->type == FILE_CONSOLE)
        {
            for (uint32_t i = 0; i < chunk; i++)
            {
                uart_putc(page[i]);
            }
        }
        else
        {
            put = fs_write(f->ino, page, f->off, chunk);
            if (put < 0)
            {
                result = done == 0 ? -1 : 0; // report what got there
                break;
            }
            f->off += put;
        }
        done += put;
        if ((uint32_t)put < chunk)
        {
            break; // full
        }
    }
    if (f->type == FILE_DISK)
    {
        fs_unlock();
    }

    kfree(page);
    return result < 0 ? -1 : (int)done;
}
