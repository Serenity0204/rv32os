#pragma once
#include "Common.hpp"

// on-disk layout shared by the kernel filesystem and the host tools (mkdisk, the simulator):
// block 0 superblock | directory blocks | data blocks (files, contiguous extents) | swap (tail)
const uint32_t DISK_MAGIC = 0x53465652; // "RVFS"
const uint32_t DISK_SUPERBLOCK = 0;
const uint32_t DISK_DIR_START = 1;
const uint32_t DISK_DIR_BLOCKS = 4;
const uint32_t DISK_DATA_START = DISK_DIR_START + DISK_DIR_BLOCKS;
const uint32_t DISK_SWAP_START = NUM_DISK_BLOCKS - NUM_SWAP_BLOCKS;

struct SuperBlock
{
    uint32_t magic;
    uint32_t numBlocks;
    uint32_t dirStart;
    uint32_t dirBlocks;
    uint32_t dataStart;
    uint32_t swapStart;
    uint32_t swapBlocks;
};

// one file, entries never straddle a block
struct DirEntry
{
    char name[MAX_FILE_NAME_LENGTH]; // NUL terminated, so at most 127 characters
    uint32_t startBlock;
    uint32_t sizeBytes;
    uint32_t used;
};

const uint32_t DIR_ENTRIES_PER_BLOCK = BLOCK_SIZE / sizeof(DirEntry);
const uint32_t DISK_MAX_FILES = DISK_DIR_BLOCKS * DIR_ENTRIES_PER_BLOCK;

// blocks an extent of sizeBytes takes
inline uint32_t blocksForSize(uint32_t sizeBytes)
{
    return static_cast<uint32_t>((sizeBytes + BLOCK_SIZE - 1) / BLOCK_SIZE);
}
