#pragma once
#include "BlockDriver.hpp"
#include "DiskLayout.hpp"
#include "HashMap.hpp"
#include "String.hpp"
#include "Vector.hpp"
#include "VFSInterface.hpp"

// flat filesystem (layout in DiskLayout.hpp): contiguous extents, first-fit; directory cached at mount, written through
class StubFileSystem : public VFSInterface
{
public:
    StubFileSystem(BlockDriver* disk);
    ~StubFileSystem() = default;

    bool mountImpl() override;
    FileHandleInterface* openImpl(const klib::String& filename) override;
    bool createFileImpl(const klib::String& filename, size_t sizeBytes) override;
    bool removeFileImpl(const klib::String& filename) override;

private:
    struct FileMetadata
    {
        klib::String name;
        Addr startBlock;
        size_t sizeBytes;
        uint32_t dirIndex;
    };

private:
    BlockDriver* disk;
    klib::HashMap<klib::String, FileMetadata> fileTable;
    SuperBlock superBlock;
    klib::Vector<bool> blockUsed;
    klib::Vector<bool> dirUsed;

    bool allocateExtent(uint32_t count, uint32_t& startBlock);
    void markExtent(uint32_t startBlock, uint32_t count, bool used);
    void writeDirEntry(uint32_t index, const DirEntry& entry);
};
