#pragma once
#include "DiskInterface.hpp"
#include "DiskLayout.hpp"
#include "VFSInterface.hpp"
#include <map>
#include <string>
#include <vector>

// flat filesystem on the disk (layout in DiskLayout.hpp): every file is one contiguous extent,
// allocated first-fit; the directory is cached at mount and written through on create/remove
class StubFileSystem : public VFSInterface
{
public:
    StubFileSystem(DiskInterface* disk);
    ~StubFileSystem() = default;

    bool mountImpl() override;
    FileHandleInterface* openImpl(const std::string& filename) override;
    bool createFileImpl(const std::string& filename, std::size_t sizeBytes) override;
    bool removeFileImpl(const std::string& filename) override;

private:
    struct FileMetadata
    {
        std::string name;
        Addr startBlock;
        std::size_t sizeBytes;
        // slot in the on-disk directory
        uint32_t dirIndex;
    };

private:
    DiskInterface* disk;
    std::map<std::string, FileMetadata> fileTable;
    SuperBlock superBlock;
    // data area blocks in use, indexed from superBlock.dataStart
    std::vector<bool> blockUsed;
    std::vector<bool> dirUsed;

    // first-fit run of count free data blocks, false when the disk is full
    bool allocateExtent(uint32_t count, uint32_t& startBlock);
    void markExtent(uint32_t startBlock, uint32_t count, bool used);
    void writeDirEntry(uint32_t index, const DirEntry& entry);
};
