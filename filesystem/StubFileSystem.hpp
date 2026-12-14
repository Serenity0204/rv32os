#pragma once
#include "DiskInterface.hpp"
#include "DiskLayout.hpp"
#include "HashMap.hpp"
#include "String.hpp"
#include "Vector.hpp"
#include "VFSInterface.hpp"

// flat filesystem on the disk (layout in DiskLayout.hpp): every file is one contiguous extent,
// allocated first-fit; the directory is cached at mount and written through on create/remove
class StubFileSystem : public VFSInterface
{
public:
    StubFileSystem(DiskInterface* disk);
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
        // slot in the on-disk directory
        uint32_t dirIndex;
    };

private:
    DiskInterface* disk;
    klib::HashMap<klib::String, FileMetadata> fileTable;
    SuperBlock superBlock;
    // data area blocks in use, indexed from superBlock.dataStart
    klib::Vector<bool> blockUsed;
    klib::Vector<bool> dirUsed;

    // first-fit run of count free data blocks, false when the disk is full
    bool allocateExtent(uint32_t count, uint32_t& startBlock);
    void markExtent(uint32_t startBlock, uint32_t count, bool used);
    void writeDirEntry(uint32_t index, const DirEntry& entry);
};
