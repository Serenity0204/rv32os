#pragma once

#include <stdint.h>

// The layout of the disk. The kernel and tools/mkfs.c both use this file.
//
//   block 0      superblock
//   block 1      bitmap: one bit per block, 1 = in use
//   block 2      directory: NFILES entries
//   block 3 ...  file data
#define FS_MAGIC 0x3153464d // "MFS1"
#define BLOCK_SIZE 4096
#define BITMAP_BLOCK 1
#define DIR_BLOCK 2
#define DATA_BLOCK 3

#define NFILES 64
#define NAME_LEN 28 // including the final 0
#define FILE_BLOCKS 8
#define MAX_FILE_SIZE (FILE_BLOCKS * BLOCK_SIZE)

struct superblock
{
    uint32_t magic;
    uint32_t nblocks; // size of the whole disk
};

// One file. Its number (ino) is its place in the directory.
struct dirent
{
    char name[NAME_LEN]; // empty: the entry is free
    uint32_t size;
    uint32_t blocks[FILE_BLOCKS]; // 0: no block
};
_Static_assert(sizeof(struct dirent) * NFILES == BLOCK_SIZE, "the directory is one block");
