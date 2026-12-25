#include "StubFileSystem.hpp"
#include "Common.hpp"
#include "DiskFileHandle.hpp"
#include "Mem.hpp"

StubFileSystem::StubFileSystem(BlockDriver* disk) : disk(disk), superBlock()
{
}

bool StubFileSystem::mountImpl()
{
    klib::Vector<Byte> block(BLOCK_SIZE);
    this->disk->readBlock(DISK_SUPERBLOCK, block);
    klib::memCopy(&this->superBlock, block.data(), sizeof(SuperBlock));

    const SuperBlock& sb = this->superBlock;
    if (sb.magic != DISK_MAGIC || sb.numBlocks > this->disk->numBlocks()) return false;
    if (sb.dirStart == 0 || sb.dirStart + sb.dirBlocks > sb.dataStart || sb.dataStart > sb.swapStart) return false;
    if (sb.swapStart + sb.swapBlocks > sb.numBlocks) return false;

    this->fileTable.clear();
    this->blockUsed.assign(sb.swapStart - sb.dataStart, false);
    this->dirUsed.assign(sb.dirBlocks * DIR_ENTRIES_PER_BLOCK, false);

    for (uint32_t b = 0; b < sb.dirBlocks; ++b)
    {
        this->disk->readBlock(sb.dirStart + b, block);
        for (uint32_t i = 0; i < DIR_ENTRIES_PER_BLOCK; ++i)
        {
            DirEntry entry;
            klib::memCopy(&entry, block.data() + i * sizeof(DirEntry), sizeof(DirEntry));
            if (!entry.used) continue;

            uint32_t count = blocksForSize(entry.sizeBytes);
            if (entry.startBlock < sb.dataStart || entry.startBlock + count > sb.swapStart) continue;
            entry.name[MAX_FILE_NAME_LENGTH - 1] = '\0';

            FileMetadata meta;
            meta.name = entry.name;
            meta.startBlock = entry.startBlock;
            meta.sizeBytes = entry.sizeBytes;
            meta.dirIndex = b * DIR_ENTRIES_PER_BLOCK + i;
            this->fileTable[meta.name] = meta;
            this->dirUsed[meta.dirIndex] = true;
            this->markExtent(entry.startBlock, count, true);
        }
    }
    return true;
}

FileHandleInterface* StubFileSystem::openImpl(const klib::String& filename)
{
    if (!this->fileTable.count(filename)) return nullptr;

    FileMetadata meta = this->fileTable.at(filename);
    return new DiskFileHandle(this->disk, meta.startBlock, meta.sizeBytes);
}

bool StubFileSystem::createFileImpl(const klib::String& filename, size_t sizeBytes)
{
    if (this->fileTable.count(filename) > 0) return false;
    if (filename.empty() || filename.size() >= MAX_FILE_NAME_LENGTH || sizeBytes > this->blockUsed.size() * BLOCK_SIZE) return false;

    uint32_t dirIndex = 0;
    while (dirIndex < this->dirUsed.size() && this->dirUsed[dirIndex]) dirIndex++;
    if (dirIndex == this->dirUsed.size()) return false;

    // Ceiling division: (size + 4095) / 4096
    uint32_t blocksNeeded = blocksForSize(static_cast<uint32_t>(sizeBytes));

    uint32_t startBlock = 0;
    if (!this->allocateExtent(blocksNeeded, startBlock)) return false;
    this->markExtent(startBlock, blocksNeeded, true);

    // a new file reads as zeros, its blocks may hold a removed file
    klib::Vector<Byte> zero(BLOCK_SIZE, 0);
    for (uint32_t i = 0; i < blocksNeeded; ++i) this->disk->writeBlock(startBlock + i, zero);

    FileMetadata meta;
    meta.name = filename;
    meta.startBlock = startBlock;
    meta.sizeBytes = sizeBytes;
    meta.dirIndex = dirIndex;

    DirEntry entry;
    klib::memSet(&entry, 0, sizeof(entry));
    klib::memCopy(entry.name, filename.c_str(), filename.size());
    entry.startBlock = startBlock;
    entry.sizeBytes = static_cast<uint32_t>(sizeBytes);
    entry.used = 1;
    this->writeDirEntry(dirIndex, entry);

    this->fileTable[filename] = meta;
    this->dirUsed[dirIndex] = true;
    return true;
}

bool StubFileSystem::removeFileImpl(const klib::String& filename)
{
    if (!this->fileTable.count(filename)) return false;
    FileMetadata meta = this->fileTable.at(filename);

    this->markExtent(meta.startBlock, blocksForSize(static_cast<uint32_t>(meta.sizeBytes)), false);
    DirEntry entry;
    klib::memSet(&entry, 0, sizeof(entry));
    this->writeDirEntry(meta.dirIndex, entry);

    this->dirUsed[meta.dirIndex] = false;
    this->fileTable.erase(filename);
    return true;
}

bool StubFileSystem::allocateExtent(uint32_t count, uint32_t& startBlock)
{
    if (count == 0)
    {
        startBlock = this->superBlock.dataStart;
        return true;
    }

    uint32_t run = 0;
    for (uint32_t i = 0; i < this->blockUsed.size(); ++i)
    {
        run = this->blockUsed[i] ? 0 : run + 1;
        if (run == count)
        {
            startBlock = this->superBlock.dataStart + i + 1 - count;
            return true;
        }
    }
    return false;
}

void StubFileSystem::markExtent(uint32_t startBlock, uint32_t count, bool used)
{
    for (uint32_t i = 0; i < count; ++i) this->blockUsed[startBlock - this->superBlock.dataStart + i] = used;
}

void StubFileSystem::writeDirEntry(uint32_t index, const DirEntry& entry)
{
    klib::Vector<Byte> block(BLOCK_SIZE);
    uint32_t blockIndex = this->superBlock.dirStart + index / DIR_ENTRIES_PER_BLOCK;
    this->disk->readBlock(blockIndex, block);
    klib::memCopy(block.data() + (index % DIR_ENTRIES_PER_BLOCK) * sizeof(DirEntry), &entry, sizeof(DirEntry));
    this->disk->writeBlock(blockIndex, block);
}
