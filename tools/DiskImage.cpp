#include "DiskImage.hpp"
#include <cstring>
#include <fstream>
#include <iterator>

DiskImage::DiskImage()
{
    this->format();
}

void DiskImage::format()
{
    this->data.assign(static_cast<std::size_t>(NUM_DISK_BLOCKS) * BLOCK_SIZE, 0);

    SuperBlock sb;
    sb.magic = DISK_MAGIC;
    sb.numBlocks = NUM_DISK_BLOCKS;
    sb.dirStart = DISK_DIR_START;
    sb.dirBlocks = DISK_DIR_BLOCKS;
    sb.dataStart = DISK_DATA_START;
    sb.swapStart = DISK_SWAP_START;
    sb.swapBlocks = NUM_SWAP_BLOCKS;
    std::memcpy(this->data.data() + DISK_SUPERBLOCK * BLOCK_SIZE, &sb, sizeof(sb));
}

bool DiskImage::load(const std::string& path)
{
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) return false;

    // same geometry as this machine's disk
    std::size_t size = static_cast<std::size_t>(NUM_DISK_BLOCKS) * BLOCK_SIZE;
    if (static_cast<std::size_t>(file.tellg()) != size) return false;
    std::vector<Byte> bytes(size);
    file.seekg(0);
    if (!file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(size))) return false;

    SuperBlock sb;
    std::memcpy(&sb, bytes.data(), sizeof(sb));
    if (sb.magic != DISK_MAGIC || sb.numBlocks != NUM_DISK_BLOCKS) return false;

    this->data = std::move(bytes);
    return true;
}

bool DiskImage::save(const std::string& path) const
{
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file) return false;
    file.write(reinterpret_cast<const char*>(this->data.data()), static_cast<std::streamsize>(this->data.size()));
    return static_cast<bool>(file);
}

SuperBlock DiskImage::readSuperBlock() const
{
    SuperBlock sb;
    std::memcpy(&sb, this->data.data() + DISK_SUPERBLOCK * BLOCK_SIZE, sizeof(sb));
    return sb;
}

DirEntry DiskImage::readEntry(uint32_t index) const
{
    SuperBlock sb = this->readSuperBlock();
    std::size_t offset = static_cast<std::size_t>(sb.dirStart + index / DIR_ENTRIES_PER_BLOCK) * BLOCK_SIZE + (index % DIR_ENTRIES_PER_BLOCK) * sizeof(DirEntry);
    DirEntry entry;
    std::memcpy(&entry, this->data.data() + offset, sizeof(entry));
    return entry;
}

void DiskImage::writeEntry(uint32_t index, const DirEntry& entry)
{
    SuperBlock sb = this->readSuperBlock();
    std::size_t offset = static_cast<std::size_t>(sb.dirStart + index / DIR_ENTRIES_PER_BLOCK) * BLOCK_SIZE + (index % DIR_ENTRIES_PER_BLOCK) * sizeof(DirEntry);
    std::memcpy(this->data.data() + offset, &entry, sizeof(entry));
}

bool DiskImage::hasFile(const std::string& name) const
{
    SuperBlock sb = this->readSuperBlock();
    for (uint32_t i = 0; i < sb.dirBlocks * DIR_ENTRIES_PER_BLOCK; ++i)
    {
        DirEntry entry = this->readEntry(i);
        if (entry.used && std::strncmp(entry.name, name.c_str(), MAX_FILE_NAME_LENGTH) == 0) return true;
    }
    return false;
}

bool DiskImage::removeFile(const std::string& name)
{
    SuperBlock sb = this->readSuperBlock();
    for (uint32_t i = 0; i < sb.dirBlocks * DIR_ENTRIES_PER_BLOCK; ++i)
    {
        DirEntry entry = this->readEntry(i);
        if (!entry.used || std::strncmp(entry.name, name.c_str(), MAX_FILE_NAME_LENGTH) != 0) continue;

        std::memset(&entry, 0, sizeof(entry));
        this->writeEntry(i, entry);
        return true;
    }
    return false;
}

bool DiskImage::addHostFile(const std::string& name, const std::string& hostPath)
{
    std::ifstream file(hostPath, std::ios::binary);
    if (!file) return false;
    std::vector<Byte> contents((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    return this->addFile(name, contents);
}

bool DiskImage::addFile(const std::string& name, const std::vector<Byte>& contents)
{
    if (name.empty() || name.size() >= MAX_FILE_NAME_LENGTH || this->hasFile(name)) return false;
    SuperBlock sb = this->readSuperBlock();

    // blocks taken by existing files and a free directory slot
    std::vector<bool> used(sb.swapStart - sb.dataStart, false);
    uint32_t freeSlot = sb.dirBlocks * DIR_ENTRIES_PER_BLOCK;
    for (uint32_t i = 0; i < sb.dirBlocks * DIR_ENTRIES_PER_BLOCK; ++i)
    {
        DirEntry entry = this->readEntry(i);
        if (!entry.used)
        {
            if (freeSlot == sb.dirBlocks * DIR_ENTRIES_PER_BLOCK) freeSlot = i;
            continue;
        }
        for (uint32_t b = 0; b < blocksForSize(entry.sizeBytes); ++b) used[entry.startBlock - sb.dataStart + b] = true;
    }
    if (freeSlot == sb.dirBlocks * DIR_ENTRIES_PER_BLOCK) return false;

    // first fit, like the kernel
    uint32_t count = blocksForSize(static_cast<uint32_t>(contents.size()));
    uint32_t start = sb.dataStart;
    uint32_t run = 0;
    bool found = (count == 0);
    for (uint32_t i = 0; i < used.size() && !found; ++i)
    {
        run = used[i] ? 0 : run + 1;
        if (run == count)
        {
            start = sb.dataStart + i + 1 - count;
            found = true;
        }
    }
    if (!found) return false;

    std::memcpy(this->data.data() + static_cast<std::size_t>(start) * BLOCK_SIZE, contents.data(), contents.size());

    DirEntry entry;
    std::memset(&entry, 0, sizeof(entry));
    std::memcpy(entry.name, name.c_str(), name.size());
    entry.startBlock = start;
    entry.sizeBytes = static_cast<uint32_t>(contents.size());
    entry.used = 1;
    this->writeEntry(freeSlot, entry);
    return true;
}
