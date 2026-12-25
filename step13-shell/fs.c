#include "kernel.h"

// All functions here except fs_init and prog_read expect the caller to hold
// the lock.
static struct superblock super;
static uint8_t *bitmap;    // copy of block 1
static struct dirent *dir; // copy of block 2
static uint8_t *data;      // one data block on its way
static int locked;

// A lock that may be held while sleeping for the disk.
void fs_lock(void)
{
    while (locked)
    {
        sleep(&locked);
    }
    locked = 1;
}

void fs_unlock(void)
{
    locked = 0;
    wakeup(&locked);
}

int fs_init(void)
{
    bitmap = kalloc();
    dir = kalloc();
    data = kalloc();
    assert(bitmap != 0 && dir != 0 && data != 0);

    if (disk_rw(0, data, 0) < 0)
    {
        return -1;
    }
    memcpy(&super, data, sizeof(super));
    if (super.magic != FS_MAGIC || super.nblocks > BLOCK_SIZE * 8)
    {
        return -1;
    }
    if (disk_rw(BITMAP_BLOCK, bitmap, 0) < 0 || disk_rw(DIR_BLOCK, dir, 0) < 0)
    {
        return -1;
    }
    return 0;
}

static int bad_ino(int ino)
{
    return ino < 0 || ino >= NFILES || dir[ino].name[0] == '\0';
}

// Returns the ino of the file, or -1.
int fs_lookup(const char *name)
{
    for (int ino = 0; ino < NFILES; ino++)
    {
        if (!bad_ino(ino) && strncmp(dir[ino].name, name, NAME_LEN) == 0)
        {
            return ino;
        }
    }
    return -1;
}

// Returns the ino of the file, making an empty one if there is none. -1 when the
// directory is full. name is shorter than NAME_LEN.
int fs_create(const char *name)
{
    int ino = fs_lookup(name);
    if (ino >= 0 || name[0] == '\0')
    {
        return ino;
    }
    for (ino = 0; ino < NFILES; ino++)
    {
        if (dir[ino].name[0] == '\0')
        {
            memset(&dir[ino], 0, sizeof(dir[ino]));
            memcpy(dir[ino].name, name, strlen(name));
            return disk_rw(DIR_BLOCK, dir, 1) < 0 ? -1 : ino;
        }
    }
    return -1;
}

// Returns a free block and marks it used, or 0 when the disk is full.
static uint32_t alloc_block(void)
{
    for (uint32_t b = DATA_BLOCK; b < super.nblocks; b++)
    {
        if ((bitmap[b / 8] & (1 << (b % 8))) == 0)
        {
            bitmap[b / 8] |= 1 << (b % 8);
            return b;
        }
    }
    return 0;
}

static void free_block(uint32_t b)
{
    bitmap[b / 8] &= ~(1 << (b % 8));
}

// Makes the file empty.
int fs_truncate(int ino)
{
    if (bad_ino(ino))
    {
        return -1;
    }
    for (int i = 0; i < FILE_BLOCKS; i++)
    {
        if (dir[ino].blocks[i] != 0)
        {
            free_block(dir[ino].blocks[i]);
            dir[ino].blocks[i] = 0;
        }
    }
    dir[ino].size = 0;

    // Directory first: a block must never be free while a file still has it.
    if (disk_rw(DIR_BLOCK, dir, 1) < 0 || disk_rw(BITMAP_BLOCK, bitmap, 1) < 0)
    {
        return -1;
    }
    return 0;
}

// Removes the file. Its directory entry and its blocks can be used again.
int fs_unlink(int ino)
{
    if (fs_truncate(ino) < 0)
    {
        return -1;
    }
    dir[ino].name[0] = '\0';
    return disk_rw(DIR_BLOCK, dir, 1);
}

int fs_stat(int ino, struct fileinfo *info)
{
    if (bad_ino(ino))
    {
        return 0;
    }
    _Static_assert(sizeof(info->name) == NAME_LEN, "fileinfo holds a whole name");
    memcpy(info->name, dir[ino].name, NAME_LEN);
    info->size = dir[ino].size;
    return 1;
}

// Returns the number of bytes read, 0 at the end of the file, or -1.
int fs_read(int ino, void *buf, uint32_t off, uint32_t n)
{
    if (bad_ino(ino))
    {
        return -1;
    }
    struct dirent *d = &dir[ino];
    if (off >= d->size || off >= MAX_FILE_SIZE)
    {
        return 0;
    }
    if (n > d->size - off)
    {
        n = d->size - off;
    }
    if (n > MAX_FILE_SIZE - off)
    {
        n = MAX_FILE_SIZE - off;
    }

    uint32_t done = 0;
    while (done < n)
    {
        uint32_t b = d->blocks[(off + done) / BLOCK_SIZE];
        uint32_t start = (off + done) % BLOCK_SIZE;
        uint32_t chunk = n - done < BLOCK_SIZE - start ? n - done : BLOCK_SIZE - start;
        if (b == 0)
        {
            memset((uint8_t *)buf + done, 0, chunk); // a hole reads as zeros
        }
        else
        {
            if (disk_rw(b, data, 0) < 0)
            {
                return -1;
            }
            memcpy((uint8_t *)buf + done, data + start, chunk);
        }
        done += chunk;
    }
    return done;
}

// Returns the number of bytes written. That is less than n when the file or the
// disk is full, and -1 if nothing could be written.
int fs_write(int ino, const void *buf, uint32_t off, uint32_t n)
{
    if (bad_ino(ino))
    {
        return -1;
    }
    struct dirent *d = &dir[ino];

    uint32_t done = 0;
    while (done < n && off + done < MAX_FILE_SIZE)
    {
        uint32_t i = (off + done) / BLOCK_SIZE;
        uint32_t start = (off + done) % BLOCK_SIZE;
        uint32_t chunk = n - done < BLOCK_SIZE - start ? n - done : BLOCK_SIZE - start;

        uint32_t b = d->blocks[i];
        if (b == 0)
        {
            b = alloc_block();
            if (b == 0)
            {
                break;
            }
            memset(data, 0, BLOCK_SIZE);
        }
        else if (disk_rw(b, data, 0) < 0)
        {
            break;
        }

        memcpy(data + start, (const uint8_t *)buf + done, chunk);
        if (disk_rw(b, data, 1) < 0)
        {
            if (d->blocks[i] == 0)
            {
                free_block(b);
            }
            break;
        }
        d->blocks[i] = b;
        done += chunk;
    }

    if (done > 0)
    {
        if (off + done > d->size)
        {
            d->size = off + done;
        }
        // Data, then bitmap, then directory: an entry never names a block that
        // is still marked free.
        if (disk_rw(BITMAP_BLOCK, bitmap, 1) < 0 || disk_rw(DIR_BLOCK, dir, 1) < 0)
        {
            return -1;
        }
    }
    return done > 0 || n == 0 ? (int)done : -1;
}

// What elf.c reads programs with.
int prog_read(int ino, void *buf, uint32_t off, uint32_t n)
{
    fs_lock();
    int result = fs_read(ino, buf, off, n);
    fs_unlock();
    return result;
}
