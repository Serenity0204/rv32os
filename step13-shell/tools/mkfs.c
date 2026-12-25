// Runs on the host: makes a disk image holding the given files.
//   mkfs image blocks file...
// A file gets its name without the directory and without ".elf".
// The numbers are written in the host's byte order, so the host must be
// little endian like RISC-V.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../fs.h"

static void die(const char *message, const char *what)
{
    fprintf(stderr, "mkfs: %s: %s\n", message, what);
    exit(1);
}

int main(int argc, char **argv)
{
    if (argc < 3)
    {
        die("usage", "mkfs image blocks file...");
    }
    uint32_t nblocks = atoi(argv[2]);
    if (nblocks <= DATA_BLOCK || nblocks > BLOCK_SIZE * 8)
    {
        die("bad number of blocks", argv[2]);
    }

    uint8_t *disk = calloc(nblocks, BLOCK_SIZE);
    if (disk == NULL)
    {
        die("out of memory", argv[2]);
    }
    struct superblock *super = (struct superblock *)disk;
    super->magic = FS_MAGIC;
    super->nblocks = nblocks;
    uint8_t *bitmap = disk + BITMAP_BLOCK * BLOCK_SIZE;
    struct dirent *dir = (struct dirent *)(disk + DIR_BLOCK * BLOCK_SIZE);

    uint32_t next = DATA_BLOCK; // the next free block
    int ino = 0;
    for (int arg = 3; arg < argc; arg++, ino++)
    {
        const char *slash = strrchr(argv[arg], '/');
        const char *name = slash != NULL ? slash + 1 : argv[arg];
        size_t len = strlen(name);
        if (len > 4 && strcmp(name + len - 4, ".elf") == 0)
        {
            len -= 4;
        }
        if (ino == NFILES || len >= NAME_LEN)
        {
            die("too many files or name too long", name);
        }
        memcpy(dir[ino].name, name, len);

        FILE *in = fopen(argv[arg], "rb");
        if (in == NULL)
        {
            die("cannot open", argv[arg]);
        }
        static uint8_t content[MAX_FILE_SIZE + 1];
        uint32_t size = fread(content, 1, sizeof(content), in);
        fclose(in);
        if (size > MAX_FILE_SIZE)
        {
            die("file too big", argv[arg]);
        }
        dir[ino].size = size;

        for (uint32_t off = 0; off < size; off += BLOCK_SIZE, next++)
        {
            if (next == nblocks)
            {
                die("disk full", argv[arg]);
            }
            uint32_t n = size - off < BLOCK_SIZE ? size - off : BLOCK_SIZE;
            memcpy(disk + next * BLOCK_SIZE, content + off, n);
            dir[ino].blocks[off / BLOCK_SIZE] = next;
        }
    }

    // Blocks 0 to next - 1 are in use.
    for (uint32_t b = 0; b < next; b++)
    {
        bitmap[b / 8] |= 1 << (b % 8);
    }

    FILE *out = fopen(argv[1], "wb");
    if (out == NULL || fwrite(disk, BLOCK_SIZE, nblocks, out) != nblocks || fclose(out) != 0)
    {
        die("cannot write", argv[1]);
    }
    free(disk);
    return 0;
}
